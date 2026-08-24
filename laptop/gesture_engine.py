"""Background MediaPipe vision engine for Mimoru's integrated dashboard."""

from __future__ import annotations

import math
import queue
import threading
import time
from collections import Counter, deque
from dataclasses import dataclass
from pathlib import Path
from typing import Deque, Optional, Sequence

import cv2
import mediapipe as mp
import numpy as np

import config

HAND_CONNECTIONS = (
    (0,1),(1,2),(2,3),(3,4),(0,5),(5,6),(6,7),(7,8),
    (5,9),(9,10),(10,11),(11,12),(9,13),(13,14),(14,15),(15,16),
    (13,17),(17,18),(18,19),(19,20),(0,17),
)
POSE_CONNECTIONS = (
    (0,1),(1,2),(2,3),(3,7),(0,4),(4,5),(5,6),(6,8),(9,10),
    (11,12),(11,13),(13,15),(12,14),(14,16),(11,23),(12,24),(23,24),
    (23,25),(25,27),(24,26),(26,28),
)


@dataclass(frozen=True)
class VisionSnapshot:
    ready: bool = False
    status_text: str = "Not started"
    annotated_frame: Optional[np.ndarray] = None
    person_present: bool = False
    person_confidence: float = 0.0
    candidate_gesture: str = "NONE"
    stable_gesture: str = "NONE"
    gesture_confidence: float = 0.0
    gesture_triggered: bool = False
    processing_fps: float = 0.0
    processed_at: float = 0.0


@dataclass
class GestureObservation:
    name: str = "NONE"
    confidence: float = 0.0


class GestureStabilizer:
    def __init__(self) -> None:
        self.history: Deque[GestureObservation] = deque(maxlen=config.GESTURE_STABILITY_WINDOW_FRAMES)
        self.last_trigger_time = -1e9
        self.last_trigger_name = "NONE"
        self.neutral_streak = 0
        self.armed = True

    def update(self, observation: GestureObservation, now: float) -> tuple[GestureObservation, bool]:
        self.history.append(observation)
        if observation.name == "NONE":
            self.neutral_streak += 1
            if self.neutral_streak >= config.GESTURE_STABILITY_REQUIRED_FRAMES:
                self.armed = True
        else:
            self.neutral_streak = 0
        counts = Counter(item.name for item in self.history if item.name != "NONE")
        if not counts or self.neutral_streak >= config.GESTURE_STABILITY_REQUIRED_FRAMES:
            return GestureObservation(), False
        name, count = counts.most_common(1)[0]
        matching = [item for item in self.history if item.name == name]
        confidence = sum(item.confidence for item in matching) / len(matching)
        if count < config.GESTURE_STABILITY_REQUIRED_FRAMES:
            return GestureObservation("STABILIZING", count / max(1, len(self.history))), False
        stable = GestureObservation(name, confidence)
        ready = now - self.last_trigger_time >= config.GESTURE_COOLDOWN_SECONDS
        retrigger = self.armed or name != self.last_trigger_name
        triggered = ready and retrigger and observation.name == name
        if triggered:
            self.last_trigger_time = now
            self.last_trigger_name = name
            self.armed = False
        return stable, triggered


class WaveTracker:
    def __init__(self) -> None:
        self.samples: Deque[tuple[float, float]] = deque()
        self.detected_until = 0.0

    def clear(self) -> None:
        self.samples.clear()
        self.detected_until = 0.0

    def update(self, now: float, wrist_x: float, open_palm: bool) -> bool:
        if not open_palm:
            self.clear()
            return False
        self.samples.append((now, wrist_x))
        while self.samples and now - self.samples[0][0] > config.WAVE_HISTORY_SECONDS:
            self.samples.popleft()
        if len(self.samples) < config.WAVE_MIN_SAMPLES:
            return False
        xs = np.asarray([sample[1] for sample in self.samples], dtype=np.float32)
        horizontal_range = float(xs.max() - xs.min())
        differences = np.diff(xs)
        significant = differences[np.abs(differences) > 0.006]
        if len(significant) < 3:
            return now < self.detected_until
        signs = np.sign(significant)
        changes = int(np.sum(signs[1:] != signs[:-1]))
        detected = horizontal_range >= config.WAVE_MIN_HORIZONTAL_RANGE and changes >= config.WAVE_MIN_DIRECTION_CHANGES
        if detected:
            self.detected_until = now + 0.65
        return detected or now < self.detected_until


def _distance(a: object, b: object) -> float:
    return math.hypot(float(a.x) - float(b.x), float(a.y) - float(b.y))


def _angle(a: object, b: object, c: object) -> float:
    ab = np.array([float(a.x)-float(b.x), float(a.y)-float(b.y)])
    cb = np.array([float(c.x)-float(b.x), float(c.y)-float(b.y)])
    denominator = np.linalg.norm(ab) * np.linalg.norm(cb)
    if denominator < 1e-8:
        return 0.0
    return math.degrees(math.acos(float(np.clip(np.dot(ab, cb) / denominator, -1.0, 1.0))))


def _finger_extended(landmarks: Sequence[object], mcp: int, pip: int, tip: int) -> bool:
    wrist = landmarks[0]
    return _angle(landmarks[mcp], landmarks[pip], landmarks[tip]) > 150.0 and _distance(wrist, landmarks[tip]) > _distance(wrist, landmarks[pip]) * 1.10


def _pointing(landmarks: Sequence[object]) -> tuple[str | None, float]:
    index = _finger_extended(landmarks, 5, 6, 8)
    middle = _finger_extended(landmarks, 9, 10, 12)
    ring = _finger_extended(landmarks, 13, 14, 16)
    pinky = _finger_extended(landmarks, 17, 18, 20)
    if not index or middle or ring or pinky:
        return None, 0.0
    dx = float(landmarks[8].x) - float(landmarks[5].x)
    dy = float(landmarks[8].y) - float(landmarks[5].y)
    if abs(dx) < config.POINTING_MIN_HORIZONTAL_COMPONENT or abs(dx) < abs(dy) * config.POINTING_HORIZONTAL_DOMINANCE:
        return None, 0.0
    name = "POINT_RIGHT" if dx > 0 else "POINT_LEFT"
    return name, min(1.0, abs(dx) / 0.22)


def _draw(frame: np.ndarray, sets: Sequence[Sequence[object]], connections: Sequence[tuple[int,int]], radius: int) -> None:
    h, w = frame.shape[:2]
    for landmarks in sets:
        for start, end in connections:
            if start < len(landmarks) and end < len(landmarks):
                a = (int(float(landmarks[start].x)*w), int(float(landmarks[start].y)*h))
                b = (int(float(landmarks[end].x)*w), int(float(landmarks[end].y)*h))
                cv2.line(frame, a, b, (80,220,120), 2, cv2.LINE_AA)
        for landmark in landmarks:
            point = (int(float(landmark.x)*w), int(float(landmark.y)*h))
            cv2.circle(frame, point, radius, (40,180,255), -1, cv2.LINE_AA)


class VisionWorker:
    def __init__(self) -> None:
        self._input: queue.Queue[np.ndarray] = queue.Queue(maxsize=1)
        self._stop = threading.Event()
        self._thread = threading.Thread(target=self._run, name="MimoruVision", daemon=True)
        self._lock = threading.Lock()
        self._snapshot = VisionSnapshot()

    def start(self) -> None:
        self._thread.start()

    def stop(self) -> None:
        self._stop.set()
        self._thread.join(timeout=2.0)

    def submit(self, frame: np.ndarray) -> None:
        try:
            self._input.put_nowait(frame.copy())
        except queue.Full:
            try:
                self._input.get_nowait()
            except queue.Empty:
                pass
            try:
                self._input.put_nowait(frame.copy())
            except queue.Full:
                pass

    def snapshot(self) -> VisionSnapshot:
        with self._lock:
            frame = self._snapshot.annotated_frame
            return VisionSnapshot(**{**self._snapshot.__dict__, "annotated_frame": frame.copy() if frame is not None else None})

    def _set_snapshot(self, snapshot: VisionSnapshot) -> None:
        with self._lock:
            self._snapshot = snapshot

    def _run(self) -> None:
        try:
            self._verify_model(config.GESTURE_MODEL_PATH)
            self._verify_model(config.POSE_MODEL_PATH)
            base = mp.tasks.BaseOptions
            mode = mp.tasks.vision.RunningMode
            gesture = mp.tasks.vision.GestureRecognizer.create_from_options(
                mp.tasks.vision.GestureRecognizerOptions(
                    base_options=base(model_asset_path=str(config.GESTURE_MODEL_PATH)),
                    running_mode=mode.VIDEO,
                    num_hands=2,
                    min_hand_detection_confidence=config.MIN_HAND_DETECTION_CONFIDENCE,
                    min_hand_presence_confidence=config.MIN_HAND_PRESENCE_CONFIDENCE,
                    min_tracking_confidence=config.MIN_HAND_TRACKING_CONFIDENCE,
                )
            )
            pose = mp.tasks.vision.PoseLandmarker.create_from_options(
                mp.tasks.vision.PoseLandmarkerOptions(
                    base_options=base(model_asset_path=str(config.POSE_MODEL_PATH)),
                    running_mode=mode.VIDEO,
                    num_poses=1,
                    min_pose_detection_confidence=config.MIN_POSE_DETECTION_CONFIDENCE,
                    min_pose_presence_confidence=config.MIN_POSE_PRESENCE_CONFIDENCE,
                    min_tracking_confidence=config.MIN_POSE_TRACKING_CONFIDENCE,
                )
            )
        except Exception as exc:
            self._set_snapshot(VisionSnapshot(status_text=f"Vision unavailable: {exc}"))
            return

        stabilizer = GestureStabilizer()
        trackers = [WaveTracker(), WaveTracker()]
        pose_result = None
        frame_count = 0
        fps_start = time.perf_counter()
        fps_frames = 0
        fps = 0.0

        while not self._stop.is_set():
            try:
                frame = self._input.get(timeout=0.15)
            except queue.Empty:
                continue
            now = time.perf_counter()
            frame_count += 1
            rgb = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
            image = mp.Image(image_format=mp.ImageFormat.SRGB, data=np.ascontiguousarray(rgb))
            timestamp_ms = int(now * 1000)
            try:
                gesture_result = gesture.recognize_for_video(image, timestamp_ms)
                if frame_count % config.POSE_EVERY_N_FRAMES == 0 or pose_result is None:
                    pose_result = pose.detect_for_video(image, timestamp_ms)
            except RuntimeError as exc:
                self._set_snapshot(VisionSnapshot(status_text=f"Inference error: {exc}"))
                continue

            person, person_confidence, both_raised = self._evaluate_person(pose_result)
            observation = self._evaluate_gesture(gesture_result, both_raised, person_confidence, trackers, now)
            stable, triggered = stabilizer.update(observation, now)
            annotated = frame.copy()
            _draw(annotated, getattr(pose_result, "pose_landmarks", []) or [], POSE_CONNECTIONS, 2)
            _draw(annotated, getattr(gesture_result, "hand_landmarks", []) or [], HAND_CONNECTIONS, 4)

            fps_frames += 1
            elapsed = now - fps_start
            if elapsed >= 0.75:
                fps = fps_frames / elapsed
                fps_frames = 0
                fps_start = now
            self._set_snapshot(VisionSnapshot(
                ready=True,
                status_text="Recognising",
                annotated_frame=annotated,
                person_present=person,
                person_confidence=person_confidence,
                candidate_gesture=observation.name,
                stable_gesture=stable.name,
                gesture_confidence=stable.confidence,
                gesture_triggered=triggered,
                processing_fps=fps,
                processed_at=now,
            ))

        gesture.close()
        pose.close()

    @staticmethod
    def _verify_model(path: Path) -> None:
        if not path.exists() or path.stat().st_size < 100_000:
            raise FileNotFoundError(f"Missing model {path.name}; run download_models.py")

    @staticmethod
    def _evaluate_person(result: object) -> tuple[bool, float, bool]:
        sets = getattr(result, "pose_landmarks", None)
        if not sets:
            return False, 0.0, False
        landmarks = sets[0]
        confidence = sum(float(getattr(landmarks[i], "visibility", 0.0)) for i in (0,11,12,23,24)) / 5.0
        present = confidence >= config.PERSON_VISIBILITY_THRESHOLD
        both = False
        if present:
            visible = all(float(getattr(landmarks[i], "visibility", 0.0)) >= 0.45 for i in (11,12,15,16))
            both = visible and float(landmarks[15].y) < float(landmarks[11].y) - config.BOTH_HANDS_RAISED_MARGIN and float(landmarks[16].y) < float(landmarks[12].y) - config.BOTH_HANDS_RAISED_MARGIN
        return present, confidence, both

    @staticmethod
    def _top_category(result: object, index: int) -> tuple[str, float]:
        try:
            category = result.gestures[index][0]
            return str(category.category_name), float(category.score)
        except (AttributeError, IndexError, TypeError):
            return "None", 0.0

    def _evaluate_gesture(self, result: object, both_raised: bool, person_confidence: float, trackers: list[WaveTracker], now: float) -> GestureObservation:
        if both_raised:
            return GestureObservation("BOTH_HANDS_RAISED", person_confidence)
        best = GestureObservation()
        hands = getattr(result, "hand_landmarks", []) or []
        for index, landmarks in enumerate(hands):
            while index >= len(trackers):
                trackers.append(WaveTracker())
            category, score = self._top_category(result, index)
            open_palm = category == "Open_Palm" and score >= config.MIN_OPEN_PALM_SCORE
            if trackers[index].update(now, float(landmarks[0].x), open_palm):
                candidate = GestureObservation("WAVING", max(score, 0.75))
            else:
                direction, confidence = _pointing(landmarks)
                candidate = GestureObservation(direction, confidence) if direction else GestureObservation("OPEN_PALM", score) if open_palm else GestureObservation()
            if candidate.confidence > best.confidence:
                best = candidate
        for tracker in trackers[len(hands):]:
            tracker.clear()
        return best
