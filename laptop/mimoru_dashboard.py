"""Mimoru Phase 7 integrated local demonstration dashboard."""

from __future__ import annotations

import queue
import time
import tkinter as tk
from tkinter import messagebox, ttk

import cv2
from PIL import Image, ImageTk

import config
from arbiter import ArbitrationDecision, CommandArbiter
from audio_receiver import VoiceWorker
from camera_receiver import MJPEGCamera
from gesture_engine import VisionWorker
from udp_client import ClientEvent, MimoruUdpClient


class MimoruDashboard:
    def __init__(self, root: tk.Tk) -> None:
        self.root = root
        self.root.title(config.WINDOW_TITLE)
        self._configure_window()
        self.root.protocol("WM_DELETE_WINDOW", self.close)

        self.camera = MJPEGCamera()
        self.vision = VisionWorker()
        self.voice = VoiceWorker()
        self.robot = MimoruUdpClient()
        self.arbiter = CommandArbiter(self._send_transport)

        self._closing = False
        self._last_camera_sequence = -1
        self._last_vision_submit = 0.0
        self._last_vision_event_time = 0.0
        self._photo: ImageTk.PhotoImage | None = None
        self._robot_state = "UNKNOWN"
        self._robot_rssi = "-"
        self._last_command = "NONE"
        self._last_source = "none"
        self._last_voice_text = "-"
        self._last_voice_confidence = 0.0
        self._last_gesture = "NONE"
        self._event_count = 0

        self.gesture_enabled = tk.BooleanVar(value=True)
        self.voice_enabled = tk.BooleanVar(value=True)
        self.automatic_enabled = tk.BooleanVar(value=True)

        self.camera_var = tk.StringVar(value="Starting...")
        self.microphone_var = tk.StringVar(value="Starting...")
        self.robot_var = tk.StringVar(value="Starting...")
        self.person_var = tk.StringVar(value="NO")
        self.gesture_var = tk.StringVar(value="NONE")
        self.voice_var = tk.StringVar(value="-")
        self.command_var = tk.StringVar(value="NONE")
        self.source_var = tk.StringVar(value="none")
        self.state_var = tk.StringVar(value="UNKNOWN")
        self.fps_var = tk.StringVar(value="Camera 0.0 | Vision 0.0")
        self.latency_var = tk.StringVar(value="-")
        self.priority_var = tk.StringVar(value="0")

        self._build_ui()
        self._bind_keys()
        self._start_services()
        self.root.after(config.UI_REFRESH_MS, self._refresh)

    def _configure_window(self) -> None:
        """Fit the dashboard inside the actual display instead of assuming 1440x850."""
        screen_w = max(800, self.root.winfo_screenwidth())
        screen_h = max(600, self.root.winfo_screenheight())

        try:
            requested_w, requested_h = (int(part) for part in config.WINDOW_GEOMETRY.lower().split("x", 1))
        except (AttributeError, ValueError):
            requested_w, requested_h = 1440, 850

        # Leave room for the Windows taskbar, borders and title bar.
        usable_w = max(800, screen_w - 32)
        usable_h = max(600, screen_h - 88)
        width = min(requested_w, usable_w)
        height = min(requested_h, usable_h)

        self._compact_ui = width < 1400 or height < 800
        self._video_fallback_width = max(420, int(width * 0.58))
        self._video_fallback_height = max(280, height - 150)

        x = max(0, (screen_w - width) // 2)
        y = max(0, (screen_h - height) // 2 - 12)
        self.root.geometry(f"{width}x{height}+{x}+{y}")
        self.root.minsize(min(980, usable_w), min(620, usable_h))

    def _build_ui(self) -> None:
        style = ttk.Style()
        try:
            style.theme_use("clam")
        except tk.TclError:
            pass

        compact = self._compact_ui
        status_size = 11 if compact else 13
        heading_size = 12 if compact else 15
        info_size = 10 if compact else 12
        command_size = 16 if compact else 20
        control_size = 10 if compact else 12
        button_pad_y = 5 if compact else 9

        style.configure("Status.TLabel", font=("Segoe UI", status_size, "bold"), padding=5 if compact else 8)
        style.configure("Heading.TLabel", font=("Segoe UI", heading_size, "bold"))
        style.configure("Info.TLabel", font=("Segoe UI", info_size))
        style.configure("Command.TLabel", font=("Segoe UI", command_size, "bold"))
        style.configure("Control.TButton", font=("Segoe UI", control_size, "bold"), padding=(8, button_pad_y))
        style.configure("Power.TButton", font=("Segoe UI", 11 if compact else 12, "bold"), padding=(8, 7 if compact else 9))

        outer = ttk.Frame(self.root, padding=7 if compact else 10)
        outer.pack(fill="both", expand=True)

        top = ttk.Frame(outer)
        top.pack(fill="x", pady=(0, 5 if compact else 8))
        self._status_card(top, "ESP32-CAM", self.camera_var, 0)
        self._status_card(top, "INMP441 Audio", self.microphone_var, 1)
        self._status_card(top, "Robot ESP32", self.robot_var, 2)
        for column in range(3):
            top.columnconfigure(column, weight=1)

        content = ttk.Frame(outer)
        content.pack(fill="both", expand=True)
        content.columnconfigure(0, weight=3, minsize=420)
        content.columnconfigure(1, weight=2, minsize=400)
        content.rowconfigure(0, weight=1)

        left = ttk.Frame(content)
        left.grid(row=0, column=0, sticky="nsew", padx=(0, 6 if compact else 8))
        self.video_label = tk.Label(
            left,
            bg="#111111",
            fg="white",
            text="Waiting for ESP32-CAM...",
            font=("Segoe UI", 15 if compact else 20),
        )
        self.video_label.pack(fill="both", expand=True)
        ttk.Label(left, textvariable=self.fps_var, style="Info.TLabel").pack(anchor="w", pady=(3, 0))

        # The right panel is scrollable as a final safety net for smaller screens
        # or Windows display scaling above 100%.
        right_shell = ttk.Frame(content)
        right_shell.grid(row=0, column=1, sticky="nsew")
        right_shell.rowconfigure(0, weight=1)
        right_shell.columnconfigure(0, weight=1)

        right_canvas = tk.Canvas(right_shell, highlightthickness=0, borderwidth=0)
        right_scroll = ttk.Scrollbar(right_shell, orient="vertical", command=right_canvas.yview)
        right = ttk.Frame(right_canvas)
        right_window = right_canvas.create_window((0, 0), window=right, anchor="nw")
        right_canvas.configure(yscrollcommand=right_scroll.set)
        right_canvas.grid(row=0, column=0, sticky="nsew")
        right_scroll.grid(row=0, column=1, sticky="ns")

        def _resize_scroll_region(_event: object | None = None) -> None:
            right_canvas.configure(scrollregion=right_canvas.bbox("all"))

        def _match_scroll_width(event: tk.Event) -> None:
            right_canvas.itemconfigure(right_window, width=event.width)

        right.bind("<Configure>", _resize_scroll_region)
        right_canvas.bind("<Configure>", _match_scroll_width)
        right_canvas.bind("<MouseWheel>", lambda event: right_canvas.yview_scroll(int(-event.delta / 120), "units"))

        telemetry = ttk.LabelFrame(right, text="Live Recognition", padding=6 if compact else 10)
        telemetry.pack(fill="x")
        if compact:
            self._info_pair(telemetry, "Person", self.person_var, "Gesture", self.gesture_var, 0)
            self._info_pair(telemetry, "Voice", self.voice_var, "Robot state", self.state_var, 1)
            self._info_pair(telemetry, "Latency", self.latency_var, "Source / priority", self.source_var, 2)
        else:
            self._info_row(telemetry, "Person", self.person_var, 0)
            self._info_row(telemetry, "Gesture", self.gesture_var, 1)
            self._info_row(telemetry, "Voice", self.voice_var, 2)
            self._info_row(telemetry, "Robot state", self.state_var, 3)
            self._info_row(telemetry, "Latency", self.latency_var, 4)
            self._info_row(telemetry, "Source / priority", self.source_var, 5)

        command_box = ttk.LabelFrame(right, text="Command Sent to Mimoru", padding=6 if compact else 10)
        command_box.pack(fill="x", pady=5 if compact else 8)
        ttk.Label(command_box, textvariable=self.command_var, style="Command.TLabel", anchor="center").pack(fill="x")

        toggles = ttk.Frame(right)
        toggles.pack(fill="x", pady=(0, 5 if compact else 8))
        ttk.Checkbutton(toggles, text="Gestures", variable=self.gesture_enabled).pack(side="left", padx=3)
        ttk.Checkbutton(toggles, text="Voice", variable=self.voice_enabled).pack(side="left", padx=3)
        ttk.Checkbutton(toggles, text="Automatic greeting / idle", variable=self.automatic_enabled).pack(side="left", padx=3)

        estop = tk.Button(
            right,
            text="EMERGENCY STOP  [ESC / SPACE]",
            command=self.emergency_stop,
            bg="#b00020",
            fg="white",
            activebackground="#d32f2f",
            activeforeground="white",
            font=("Segoe UI", 14 if compact else 17, "bold"),
            relief="raised",
            padx=8,
            pady=8 if compact else 14,
        )
        estop.pack(fill="x", pady=(0, 5 if compact else 8))

        # Put power controls high in the panel so ENABLE is never hidden below
        # the movement grid on a short laptop display.
        power = ttk.Frame(right)
        power.pack(fill="x", pady=(0, 5 if compact else 8))
        ttk.Button(
            power,
            text="ENABLE SERVOS",
            style="Power.TButton",
            command=lambda: self.manual_command("ENABLE"),
        ).pack(side="left", fill="x", expand=True, padx=(0, 3))
        ttk.Button(
            power,
            text="DISABLE SERVOS",
            style="Power.TButton",
            command=lambda: self.manual_command("DISABLE"),
        ).pack(side="left", fill="x", expand=True, padx=(3, 0))

        controls = ttk.LabelFrame(right, text="Manual Backup Controls", padding=5 if compact else 8)
        controls.pack(fill="x")
        buttons = [
            ("Stand [T]", "STAND", 0, 0), ("Forward [W]", "FORWARD", 0, 1), ("Rest [R]", "REST", 0, 2),
            ("Left [A]", "TURN_LEFT", 1, 0), ("Stop [X]", "STOP", 1, 1), ("Right [D]", "TURN_RIGHT", 1, 2),
            ("Wave [V]", "WAVE", 2, 0), ("Backward [S]", "BACKWARD", 2, 1), ("Greeting [G]", "GREETING", 2, 2),
            ("Curious [U]", "CURIOUS", 3, 0), ("Dance [C]", "DANCE", 3, 1), ("Idle [I]", "IDLE", 3, 2),
        ]
        for text, command, row, column in buttons:
            ttk.Button(
                controls,
                text=text,
                style="Control.TButton",
                command=lambda c=command: self.manual_command(c),
            ).grid(row=row, column=column, sticky="ew", padx=2 if compact else 3, pady=2 if compact else 3)
        for column in range(3):
            controls.columnconfigure(column, weight=1)

        log_frame = ttk.LabelFrame(right, text="Event Log", padding=4 if compact else 5)
        log_frame.pack(fill="both", expand=True, pady=(5 if compact else 8, 0))
        self.log = tk.Text(
            log_frame,
            height=4 if compact else 8,
            state="disabled",
            wrap="word",
            font=("Consolas", 8 if compact else 9),
        )
        log_scroll = ttk.Scrollbar(log_frame, orient="vertical", command=self.log.yview)
        self.log.configure(yscrollcommand=log_scroll.set)
        self.log.pack(side="left", fill="both", expand=True)
        log_scroll.pack(side="right", fill="y")

    @staticmethod
    def _status_card(parent: ttk.Frame, title: str, variable: tk.StringVar, column: int) -> None:
        frame = ttk.LabelFrame(parent, text=title, padding=5)
        frame.grid(row=0, column=column, sticky="ew", padx=4)
        ttk.Label(frame, textvariable=variable, style="Status.TLabel", anchor="center").pack(fill="x")

    @staticmethod
    def _info_row(parent: ttk.Frame, label: str, variable: tk.StringVar, row: int) -> None:
        ttk.Label(parent, text=f"{label}:", style="Heading.TLabel").grid(row=row, column=0, sticky="w", padx=(0, 8), pady=3)
        ttk.Label(parent, textvariable=variable, style="Info.TLabel", wraplength=300).grid(row=row, column=1, sticky="w", pady=3)
        parent.columnconfigure(1, weight=1)

    @staticmethod
    def _info_pair(
        parent: ttk.Frame,
        label_a: str,
        variable_a: tk.StringVar,
        label_b: str,
        variable_b: tk.StringVar,
        row: int,
    ) -> None:
        ttk.Label(parent, text=f"{label_a}:", style="Heading.TLabel").grid(
            row=row, column=0, sticky="w", padx=(0, 4), pady=2
        )
        ttk.Label(parent, textvariable=variable_a, style="Info.TLabel", wraplength=140).grid(
            row=row, column=1, sticky="w", padx=(0, 8), pady=2
        )
        ttk.Label(parent, text=f"{label_b}:", style="Heading.TLabel").grid(
            row=row, column=2, sticky="w", padx=(0, 4), pady=2
        )
        ttk.Label(parent, textvariable=variable_b, style="Info.TLabel", wraplength=170).grid(
            row=row, column=3, sticky="w", pady=2
        )
        parent.columnconfigure(1, weight=1)
        parent.columnconfigure(3, weight=1)

    def _bind_keys(self) -> None:
        mapping = {
            "w": "FORWARD", "s": "BACKWARD", "a": "TURN_LEFT", "d": "TURN_RIGHT",
            "x": "STOP", "t": "STAND", "r": "REST", "v": "WAVE", "g": "GREETING",
            "u": "CURIOUS", "c": "DANCE", "i": "IDLE",
        }
        for key, command in mapping.items():
            self.root.bind(f"<{key}>", lambda _event, c=command: self.manual_command(c))
            self.root.bind(f"<{key.upper()}>", lambda _event, c=command: self.manual_command(c))
        self.root.bind("<Escape>", lambda _event: self.emergency_stop())
        self.root.bind("<space>", lambda _event: self.emergency_stop())

    def _start_services(self) -> None:
        for name, start in (
            ("camera", self.camera.start),
            ("vision", self.vision.start),
            ("voice", self.voice.start),
            ("robot", self.robot.start),
        ):
            try:
                start()
                self._append_log(f"Started {name} service")
            except Exception as exc:
                self._append_log(f"ERROR starting {name}: {exc}")

    def _send_transport(self, command: str) -> object:
        if command == "STOP":
            self.robot.emergency_stop()
            return None
        return self.robot.send_command(command)

    def manual_command(self, command: str) -> None:
        decision = self.arbiter.submit("manual", command)
        self._handle_decision(decision)

    def emergency_stop(self) -> None:
        decision = self.arbiter.submit("emergency", "STOP")
        self._handle_decision(decision)

    def _handle_decision(self, decision: ArbitrationDecision | None) -> None:
        if decision is None:
            return
        if decision.accepted:
            self._last_command = decision.command
            self._last_source = decision.source
            self.command_var.set(decision.command)
            self.source_var.set(f"{decision.source} / {decision.priority}")
            self._append_log(f"SEND {decision.command} <- {decision.source} ({decision.reason})")
        elif decision.reason not in {"duplicate cooldown", "command already active"}:
            self._append_log(f"BLOCK {decision.command} <- {decision.source}: {decision.reason}")

    def _refresh(self) -> None:
        if self._closing:
            return
        now = time.perf_counter()
        self._refresh_camera_and_vision(now)
        self._refresh_voice()
        self._refresh_robot()
        self._refresh_statuses()
        self.root.after(config.UI_REFRESH_MS, self._refresh)

    def _refresh_camera_and_vision(self, now: float) -> None:
        camera = self.camera.snapshot(copy_frame=True)
        frame = camera.frame
        if frame is not None and camera.connected:
            if config.MIRROR_DISPLAY:
                frame = cv2.flip(frame, 1)
            interval = 1.0 / max(1.0, config.VISION_TARGET_FPS)
            if camera.sequence != self._last_camera_sequence and now - self._last_vision_submit >= interval:
                self._last_camera_sequence = camera.sequence
                self._last_vision_submit = now
                self.vision.submit(frame)
        vision = self.vision.snapshot()

        display_frame = vision.annotated_frame if vision.annotated_frame is not None else frame
        if display_frame is not None:
            self._show_frame(display_frame)

        self.person_var.set(f"{'YES' if vision.person_present else 'NO'} ({vision.person_confidence:.2f})")
        self.gesture_var.set(f"{vision.stable_gesture} ({vision.gesture_confidence:.2f})")
        self._last_gesture = vision.stable_gesture
        self.fps_var.set(f"Camera {camera.stream_fps:.1f} FPS | Vision {vision.processing_fps:.1f} FPS")

        if camera.connected and vision.ready:
            decision = self.arbiter.update_person(
                vision.person_present, self.automatic_enabled.get(), now
            )
            self._handle_decision(decision)

        if vision.gesture_triggered and vision.processed_at > self._last_vision_event_time:
            self._last_vision_event_time = vision.processed_at
            if self.gesture_enabled.get():
                command = config.GESTURE_TO_COMMAND.get(vision.stable_gesture)
                if command:
                    if not config.CAMERA_LEFT_MEANS_ROBOT_LEFT:
                        if command == "TURN_LEFT":
                            command = "TURN_RIGHT"
                        elif command == "TURN_RIGHT":
                            command = "TURN_LEFT"
                    self._handle_decision(self.arbiter.submit("gesture", command, now))

    def _refresh_voice(self) -> None:
        while True:
            try:
                event = self.voice.get_event_nowait()
            except queue.Empty:
                break
            self._last_voice_text = event.text or "-"
            self._last_voice_confidence = event.confidence
            if event.is_final:
                self.voice_var.set(f"{event.text or '-'} ({event.confidence:.2f})")
                if event.accepted and self.voice_enabled.get() and event.command:
                    source = "voice_stop" if event.command == "STOP" else "voice"
                    self._handle_decision(self.arbiter.submit(source, event.command))
                elif event.text:
                    self._append_log(f"VOICE ignored: {event.text} ({event.reason})")
            else:
                self.voice_var.set(f"Listening: {event.text}")

    def _refresh_robot(self) -> None:
        while True:
            try:
                event: ClientEvent = self.robot.get_event_nowait()
            except queue.Empty:
                break
            packet = event.packet
            if packet is not None:
                if packet.packet_type == "ACK" and len(packet.fields) >= 3:
                    command, result, motion = packet.fields[:3]
                    self._robot_state = motion
                    rtt = f" {event.round_trip_ms:.0f}ms" if event.round_trip_ms is not None else ""
                    self._append_log(f"ACK {command}: {result}; state={motion}{rtt}")
                    if motion in {"STAND", "REST", "STOPPED", "DISABLED"}:
                        self.arbiter.clear_motion_lock()
                elif packet.packet_type == "STATE" and len(packet.fields) >= 3:
                    self._robot_state, _link, self._robot_rssi = packet.fields[:3]
                elif packet.packet_type == "PONG" and len(packet.fields) >= 2:
                    self._robot_state, self._robot_rssi = packet.fields[:2]
            elif event.kind in {"error", "ack_timeout", "warning"}:
                self._append_log(f"{event.kind.upper()}: {event.message}")

    def _refresh_statuses(self) -> None:
        camera = self.camera.snapshot(copy_frame=False)
        vision = self.vision.snapshot()
        audio = self.voice.status()
        self.camera_var.set(f"{'CONNECTED' if camera.connected else 'OFFLINE'} | {camera.status_text}")
        mic_state = "CONNECTED" if audio.connected else "WAITING"
        self.microphone_var.set(f"{mic_state} | {audio.status_text} | level {audio.rms:.0f}")
        robot_state = "CONNECTED" if self.robot.connected else "OFFLINE"
        self.robot_var.set(f"{robot_state} | RSSI {self._robot_rssi} dBm")
        self.state_var.set(self._robot_state)
        rtt = self.robot.last_rtt_ms
        self.latency_var.set("-" if rtt is None else f"{rtt:.0f} ms")
        if not vision.ready and vision.status_text not in {"Not started", "Recognising"}:
            self.gesture_var.set(vision.status_text)

    def _show_frame(self, frame: object) -> None:
        image = frame
        height, width = image.shape[:2]

        # Fit the camera image to the space Tkinter actually gave the video pane.
        # The old fixed 900x506 target could force the whole dashboard beyond a
        # 1366x768 laptop display and hide the right/bottom controls.
        available_w = self.video_label.winfo_width()
        available_h = self.video_label.winfo_height()
        if available_w <= 10:
            available_w = self._video_fallback_width
        if available_h <= 10:
            available_h = self._video_fallback_height
        available_w = min(available_w, getattr(config, "VIDEO_WIDTH", available_w))
        available_h = min(available_h, getattr(config, "VIDEO_HEIGHT", available_h))

        scale = min(available_w / width, available_h / height)
        resized = cv2.resize(
            image,
            (max(1, int(width * scale)), max(1, int(height * scale))),
            interpolation=cv2.INTER_AREA,
        )
        rgb = cv2.cvtColor(resized, cv2.COLOR_BGR2RGB)
        pil = Image.fromarray(rgb)
        self._photo = ImageTk.PhotoImage(pil)
        self.video_label.configure(image=self._photo, text="")

    def _append_log(self, text: str) -> None:
        timestamp = time.strftime("%H:%M:%S")
        self.log.configure(state="normal")
        self.log.insert("end", f"[{timestamp}] {text}\n")
        self._event_count += 1
        if self._event_count > config.EVENT_LOG_LINES:
            self.log.delete("1.0", "2.0")
            self._event_count -= 1
        self.log.see("end")
        self.log.configure(state="disabled")

    def close(self) -> None:
        if self._closing:
            return
        self._closing = True
        try:
            self.robot.emergency_stop()
        except Exception:
            pass
        for stop in (self.camera.stop, self.vision.stop, self.voice.stop, self.robot.close):
            try:
                stop()
            except Exception:
                pass
        self.root.destroy()


def main() -> int:
    root = tk.Tk()
    app = MimoruDashboard(root)
    try:
        root.mainloop()
    except KeyboardInterrupt:
        app.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
