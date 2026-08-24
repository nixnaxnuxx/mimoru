"""Priority-based command arbitration for Mimoru.

The arbiter is deliberately independent from the network transport so it can be
tested without a robot. It prevents lower-priority automatic behaviours from
interrupting manual or voice commands and records every decision.
"""

from __future__ import annotations

import time
from dataclasses import dataclass
from typing import Callable

import config

PRIORITY = {
    "idle": 10,
    "auto_person": 20,
    "gesture": 30,
    "voice": 40,
    "manual": 50,
    "voice_stop": 90,
    "emergency": 100,
}


@dataclass(frozen=True)
class ArbitrationDecision:
    accepted: bool
    source: str
    command: str
    reason: str
    priority: int
    timestamp: float


class CommandArbiter:
    def __init__(self, sender: Callable[[str], object]) -> None:
        self._sender = sender
        self.current_command = "NONE"
        self.current_source = "none"
        self.current_priority = 0
        self.busy_until = 0.0
        self.last_sent_at = 0.0
        self._last_by_key: dict[tuple[str, str], float] = {}
        self._last_auto_greeting = -1e9
        self._person_present = False
        started = time.monotonic()
        self._person_last_seen = started
        self._person_absent_since = started
        self._greeting_armed = True
        self._last_idle = -1e9
        self._last_activity = time.monotonic()

    def submit(self, source: str, command: str, now: float | None = None) -> ArbitrationDecision:
        now = time.monotonic() if now is None else now
        command = command.strip().upper()
        priority = PRIORITY.get(source, 0)
        if priority <= 0:
            return ArbitrationDecision(False, source, command, "unknown source", priority, now)
        if command not in config.COMMAND_DURATION_SECONDS:
            return ArbitrationDecision(False, source, command, "unknown command", priority, now)

        if command == "STOP":
            source = "emergency" if source == "emergency" else "voice_stop" if source == "voice_stop" else source
            priority = PRIORITY.get(source, priority)
            self._sender("STOP")
            self.current_command = "STOP"
            self.current_source = source
            self.current_priority = priority
            self.busy_until = now
            self.last_sent_at = now
            self._last_activity = now
            return ArbitrationDecision(True, source, command, "immediate stop", priority, now)

        duplicate_key = (source, command)
        last_duplicate = self._last_by_key.get(duplicate_key, -1e9)
        if now - last_duplicate < config.GENERAL_DUPLICATE_COOLDOWN_SECONDS:
            return ArbitrationDecision(False, source, command, "duplicate cooldown", priority, now)

        still_busy = now < self.busy_until
        if still_busy and priority < self.current_priority:
            return ArbitrationDecision(
                False, source, command,
                f"blocked by {self.current_source}:{self.current_command}",
                priority, now,
            )
        if still_busy and priority == self.current_priority and command == self.current_command:
            return ArbitrationDecision(False, source, command, "command already active", priority, now)

        self._sender(command)
        self.current_command = command
        self.current_source = source
        self.current_priority = priority
        duration = config.COMMAND_DURATION_SECONDS[command]
        self.busy_until = now + duration
        self.last_sent_at = now
        self._last_activity = now
        self._last_by_key[duplicate_key] = now
        if command != "IDLE":
            self._last_idle = -1e9
        return ArbitrationDecision(True, source, command, "accepted", priority, now)

    def update_person(self, present: bool, automatic_enabled: bool, now: float | None = None) -> ArbitrationDecision | None:
        now = time.monotonic() if now is None else now
        decision: ArbitrationDecision | None = None

        if present:
            self._person_last_seen = now
            if not self._person_present:
                self._person_present = True
                if (
                    automatic_enabled
                    and self._greeting_armed
                    and now - self._last_auto_greeting >= config.AUTO_GREETING_COOLDOWN_SECONDS
                ):
                    decision = self.submit("auto_person", "WAVE", now)
                    if decision.accepted:
                        self._last_auto_greeting = now
                        self._greeting_armed = False
            self._person_absent_since = now
        else:
            if self._person_present:
                self._person_present = False
                self._person_absent_since = now
            if now - self._person_absent_since >= config.PERSON_ABSENCE_RESET_SECONDS:
                self._greeting_armed = True

            no_person_for = now - self._person_last_seen
            if (
                automatic_enabled
                and no_person_for >= config.IDLE_AFTER_NO_PERSON_SECONDS
                and now - self._last_idle >= config.IDLE_REPEAT_SECONDS
            ):
                candidate = self.submit("idle", "IDLE", now)
                if candidate.accepted:
                    self._last_idle = now
                    decision = candidate

        return decision

    def clear_motion_lock(self, now: float | None = None) -> None:
        now = time.monotonic() if now is None else now
        self.busy_until = now
        self.current_priority = 0

    @property
    def remaining_busy_seconds(self) -> float:
        return max(0.0, self.busy_until - time.monotonic())
