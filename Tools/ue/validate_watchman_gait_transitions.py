#!/usr/bin/env python3
"""Offline, deterministic self-check for the UE Watchman gait transitions.

This is not a gameplay test and does not import Unreal. It mirrors the
presentation-only footfall contract in AshCharactersGait.cpp so transitions can
be measured without a heavy UE run. The real gait GLB is also inspected to
prove that the checked clip durations are the shipped asset data.

Run:
  python3 Tools/ue/validate_watchman_gait_transitions.py
"""
from __future__ import annotations

import json
import math
import struct
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterable

DT = 1.0 / 60.0
TWO_PI = 2.0 * math.pi
FOOT_HALF_WIDTH = 0.105
TOE_OUT = 0.085
WALK_SPEED = 1.8
SPRINT_SPEED = 3.1
FIXED_EPS = 1.0e-6


def clamp(value: float, low: float, high: float) -> float:
    return max(low, min(high, value))


def damp(current: float, target: float, rate: float, dt: float) -> float:
    return current + (target - current) * (1.0 - math.exp(-rate * dt))


def ease(value: float) -> float:
    t = clamp(value, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def wrap01(value: float) -> float:
    value = value % 1.0
    return value + 1.0 if value < 0.0 else value


def delta_angle(a: float, b: float) -> float:
    return math.atan2(math.sin(b - a), math.cos(b - a))


@dataclass
class Vec3:
    x: float = 0.0
    y: float = 0.0
    z: float = 0.0

    def __add__(self, other: "Vec3") -> "Vec3":
        return Vec3(self.x + other.x, self.y + other.y, self.z + other.z)

    def __sub__(self, other: "Vec3") -> "Vec3":
        return Vec3(self.x - other.x, self.y - other.y, self.z - other.z)

    def __mul__(self, value: float) -> "Vec3":
        return Vec3(self.x * value, self.y * value, self.z * value)

    __rmul__ = __mul__

    def __truediv__(self, value: float) -> "Vec3":
        return Vec3(self.x / value, self.y / value, self.z / value)

    def dot(self, other: "Vec3") -> float:
        return self.x * other.x + self.z * other.z

    def size(self) -> float:
        return math.sqrt(self.x * self.x + self.z * self.z)

    def planar(self) -> "Vec3":
        return Vec3(self.x, 0.0, self.z)

    def clamped(self, maximum: float) -> "Vec3":
        length = self.size()
        if length <= maximum or length < FIXED_EPS:
            return Vec3(self.x, self.y, self.z)
        scale = maximum / length
        return Vec3(self.x * scale, self.y, self.z * scale)


def sim_forward(yaw: float) -> Vec3:
    return Vec3(math.sin(yaw), 0.0, math.cos(yaw))


def sim_right(yaw: float) -> Vec3:
    return Vec3(math.cos(yaw), 0.0, -math.sin(yaw))


@dataclass
class Foot:
    position: Vec3 = field(default_factory=Vec3)
    yaw: float = 0.0
    pitch: float = 0.0
    planted: bool = True
    plant_id: int = 0


@dataclass
class Swing:
    active: bool = False
    pivot: bool = False
    stopping: bool = False
    redirected: bool = False
    launch_step: bool = False
    start: Vec3 = field(default_factory=Vec3)
    target: Vec3 = field(default_factory=Vec3)
    target_at_lift: Vec3 = field(default_factory=Vec3)
    start_yaw: float = 0.0
    target_yaw: float = 0.0
    start_pitch: float = 0.0
    target_pitch: float = 0.0
    alpha: float = 0.0
    stop_duration: float = 0.18
    duration: float = 0.24


@dataclass
class Metrics:
    plant_counts: list[int] = field(default_factory=lambda: [0, 0])
    max_plant_slip: float = 0.0
    max_target_step: float = 0.0
    max_foot_reach: float = 0.0
    max_swing_pitch: float = 0.0
    max_landing_weight: float = 0.0
    max_compression: float = 0.0
    max_flight: float = 0.0
    max_brace: float = 0.0
    max_turn_recovery: float = 0.0
    max_stride_step: float = 0.0
    max_settle_lift: float = 0.0
    max_normal_target_drift: float = 0.0
    max_settle_steps: int = 0
    dual_airborne_quiet_frames: int = 0
    reset_count: int = 0
    start_frames: int = 0
    stop_frames: int = 0
    reverse_frames: int = 0
    direction_change_frames: int = 0
    last_stride: float = 0.62


class GaitOracle:
    def __init__(self) -> None:
        self.output = {
            "speed": 0.0,
            "forward": 0.0,
            "lateral": 0.0,
            "turn": 0.0,
            "phase": 0.0,
            "stride": 0.34,
            "cadence": 0.0,
            "pelvis": 0.0,
            "compression": 0.0,
            "brace": 0.0,
            "flight": 0.0,
            "support": 0.0,
            "swing": 0.0,
            "weights": [1.0, 0.0, 0.0, 0.0],
            "landing": [0.0, 0.0],
            "accel_forward": 0.0,
            "accel_lateral": 0.0,
            "starting": False,
            "stopping": False,
            "reversing": False,
            "direction_changed": False,
            "reset": False,
        }
        self.feet = [Foot(plant_id=0), Foot(plant_id=1)]
        self.swings = [Swing(), Swing()]
        self.metrics = Metrics()
        self.previous_location = Vec3()
        self.previous_yaw = 0.0
        self.smoothed_speed = 0.0
        self.smoothed_forward = 0.0
        self.smoothed_lateral = 0.0
        self.smoothed_turn = 0.0
        self.side_gait_blend = 0.0
        self.reverse_gait_blend = 0.0
        self.previous_smoothed_forward = 0.0
        self.previous_smoothed_lateral = 0.0
        self.previous_travel_direction = Vec3()
        self.accel_forward = 0.0
        self.accel_lateral = 0.0
        self.compression = 0.0
        self.brace = 0.0
        self.flight = 0.0
        self.support = 0.0
        self.swing = 0.0
        self.jog = 0.0
        self.run = 0.0
        self.sprint = 0.0
        self.activity = 0.0
        self.pivot_weight = 0.0
        self.stop_timer = 0.0
        self.turn_recovery = 0.0
        self.pivot_cooldown = 0.0
        self.landing_compression = 0.5
        self.settle_cooldown = 0.0
        self.settle_steps = 0
        self.next_pivot_foot = 1
        self.initialized = False
        self.was_moving = False
        self.previous_feet: list[Foot] | None = None

    @property
    def phase(self) -> float:
        return float(self.output["phase"])

    @property
    def stride(self) -> float:
        return float(self.output["stride"])

    @property
    def cadence(self) -> float:
        return float(self.output["cadence"])

    @property
    def weights(self) -> list[float]:
        return list(self.output["weights"])

    def reset(self) -> None:
        self.__init__()

    def initialize(self, location: Vec3, yaw: float) -> None:
        self.reset()
        forward = sim_forward(yaw)
        right = sim_right(yaw)
        for side in range(2):
            sign = -1.0 if side == 0 else 1.0
            foot = self.feet[side]
            foot.position = location + right * (FOOT_HALF_WIDTH * sign) + forward * 0.015
            foot.yaw = yaw + TOE_OUT * sign
            foot.pitch = 0.0
            foot.planted = True
            foot.plant_id = side
        self.previous_location = location
        self.previous_yaw = yaw
        self.output["phase"] = 0.0
        self.output["reset"] = True
        self.metrics.reset_count += 1
        self.initialized = True

    def aim_swing(self, side: int, location: Vec3, velocity: Vec3, yaw: float,
                  stride: float, travel_to_contact: float) -> tuple[Vec3, float]:
        sign = -1.0 if side == 0 else 1.0
        speed = velocity.size()
        direction = velocity / speed if speed > 0.05 else sim_forward(yaw)
        right = sim_right(yaw)
        cycle_seconds = 2.0 * stride / max(speed, 0.25)
        remaining_seconds = clamp(travel_to_contact, 0.0, 1.0) * cycle_seconds
        predicted_root = location + velocity * remaining_seconds
        ahead = velocity.dot(sim_forward(yaw)) / speed if speed > FIXED_EPS else 1.0
        side_gait = self.side_gait_blend
        reverse_blend = self.reverse_gait_blend
        span = (0.80 + (1.12 - 0.80) * self.run) * (1.0 - side_gait) + 0.78 * side_gait
        forward_lead = 1.0 - span * 0.5
        lead_fraction = (forward_lead * (1.0 - reverse_blend) + 0.51 * reverse_blend) \
            * (1.0 - side_gait) + 0.36 * side_gait
        target = predicted_root + direction * (stride * lead_fraction) + right * (FOOT_HALF_WIDTH * sign)
        target.y = predicted_root.y
        return target, yaw + TOE_OUT * sign

    def plant_foot(self, side: int) -> None:
        foot = self.feet[side]
        foot.planted = True
        foot.pitch = 0.0
        self.output["landing"][side] = 0.0
        foot.plant_id += 1
        self.swings[side] = Swing()
        self.compression = max(self.compression, self.landing_compression)
        self.settle_cooldown = 0.06
        self.metrics.plant_counts[side] += 1

    def begin_swing(self, side: int, location: Vec3, velocity: Vec3, yaw: float,
                    stride: float, travel_to_contact: float) -> None:
        swing = Swing()
        swing.active = True
        swing.start = self.feet[side].position
        swing.start_yaw = self.feet[side].yaw
        swing.start_pitch = self.feet[side].pitch
        swing.target, swing.target_yaw = self.aim_swing(
            side, location, velocity, yaw, stride, travel_to_contact)
        swing.target_at_lift = Vec3(swing.target.x, swing.target.y, swing.target.z)
        swing.alpha = 0.0
        self.swings[side] = swing
        self.feet[side].planted = False
        self.output["landing"][side] = 0.0

    def stance_target(self, side: int, location: Vec3, yaw: float) -> tuple[Vec3, float]:
        sign = -1.0 if side == 0 else 1.0
        target = location + sim_right(yaw) * (FOOT_HALF_WIDTH * sign) + sim_forward(yaw) * 0.015
        target.y = location.y
        return target, yaw + TOE_OUT * sign

    def begin_settle_step(self, side: int, location: Vec3, yaw: float) -> None:
        swing = Swing()
        swing.active = True
        swing.stopping = True
        swing.redirected = True
        foot = self.feet[side]
        swing.start = foot.position
        swing.start_yaw = foot.yaw
        swing.start_pitch = foot.pitch
        swing.target, swing.target_yaw = self.stance_target(side, location, yaw)
        swing.alpha = 0.0
        swing.stop_duration = clamp(0.16 + 0.12 * math.hypot(swing.target.x - swing.start.x, swing.target.z - swing.start.z), 0.18, 0.30)
        self.swings[side] = swing
        foot.planted = False
        self.output["landing"][side] = 0.0
        self.settle_steps += 1

    def begin_pivot(self, side: int, location: Vec3, yaw: float) -> None:
        sign = -1.0 if side == 0 else 1.0
        swing = Swing()
        swing.active = True
        swing.pivot = True
        swing.duration = 0.24
        swing.start = self.feet[side].position
        swing.target = location + sim_right(yaw) * (FOOT_HALF_WIDTH * sign) + sim_forward(yaw) * 0.01
        swing.start_yaw = self.feet[side].yaw
        swing.target_yaw = yaw + TOE_OUT * sign
        swing.start_pitch = self.feet[side].pitch
        self.swings[side] = swing
        self.feet[side].planted = False

    def update_weights(self, dt: float, moving: bool) -> None:
        recovery = clamp(self.turn_recovery / 0.32, 0.0, 1.0)
        jog_target = clamp((self.smoothed_forward - 1.8) / 0.67, 0.0, 1.0) * (1.0 - 0.35 * recovery)
        run_target = clamp((self.smoothed_forward - 1.85) / (3.1 - 1.85), 0.0, 1.0) * (1.0 - 0.45 * recovery)
        sprint_target = clamp((self.smoothed_forward - 2.47) / (3.1 - 2.47), 0.0, 1.0) * (1.0 - 0.65 * recovery)
        self.jog = damp(self.jog, jog_target, 9.0 if moving else 20.0, dt)
        self.run = damp(self.run, run_target, 9.0 if moving else 20.0, dt)
        self.sprint = damp(self.sprint, sprint_target, 9.0 if moving else 20.0, dt)
        self.activity = damp(self.activity, clamp(self.output["speed"] / 1.35, 0.0, 1.0), 13.0, dt)
        amount = clamp(self.activity + self.pivot_weight * 0.68, 0.0, 1.0)
        walk = (1.0 - self.jog) * (1.0 - self.sprint) * amount
        jog = self.jog * (1.0 - self.sprint) * amount
        sprint = self.sprint * amount
        if self.pivot_weight > 0.01:
            walk = max(walk, self.pivot_weight * 0.72)
        idle = max(0.0, 1.0 - walk - jog - sprint)
        total = idle + walk + jog + sprint
        if total > FIXED_EPS:
            idle, walk, jog, sprint = idle / total, walk / total, jog / total, sprint / total
        else:
            idle, walk, jog, sprint = 1.0, 0.0, 0.0, 0.0
        self.output["weights"] = [idle, walk, jog, sprint]
        self.output["pivot"] = self.pivot_weight

    def update(self, location: Vec3, yaw: float, dt: float = DT) -> None:
        if dt <= 0.0:
            return
        if not self.initialized:
            self.initialize(location, yaw)
            return
        self.output["reset"] = False
        delta = location - self.previous_location
        planar_distance = math.hypot(delta.x, delta.z)
        if planar_distance > max(0.65, dt * 4.5) or abs(location.y - self.previous_location.y) > 0.55:
            self.initialize(location, yaw)
            return

        raw_speed = planar_distance / dt
        measured_speed = clamp(raw_speed, 0.0, 4.0)
        velocity = (Vec3(delta.x, 0.0, delta.z) / planar_distance * measured_speed
                    if planar_distance > FIXED_EPS else Vec3())
        delta_yaw = delta_angle(self.previous_yaw, yaw)
        moving = measured_speed > 0.035
        travel_direction = velocity / measured_speed if moving else Vec3()
        had_direction = self.previous_travel_direction.size() > 1.0e-2
        direction_dot = (self.previous_travel_direction.dot(travel_direction)
                         if had_direction and moving else 1.0)
        starting = moving and not self.was_moving and self.smoothed_speed < 0.34
        stopping_frame = not moving and self.was_moving
        reversing = moving and had_direction and direction_dot < -0.15
        direction_changed = moving and had_direction and direction_dot < 0.72 and self.smoothed_speed > 0.33

        self.turn_recovery = max(0.0, self.turn_recovery - dt)
        if direction_changed:
            self.turn_recovery = 0.32
        if moving and abs(delta_yaw) / dt > 3.0:
            self.turn_recovery = max(self.turn_recovery, 0.18)
        recovery = clamp(self.turn_recovery / 0.32, 0.0, 1.0)

        old_forward, old_lateral = self.previous_smoothed_forward, self.previous_smoothed_lateral
        self.smoothed_speed = damp(self.smoothed_speed, measured_speed if moving else 0.0,
                                   14.0 if moving else 23.0, dt)
        raw_forward = velocity.dot(sim_forward(yaw)) if moving else 0.0
        raw_lateral = velocity.dot(sim_right(yaw)) if moving else 0.0
        self.smoothed_forward = damp(self.smoothed_forward, raw_forward, 10.0, dt)
        self.smoothed_lateral = damp(self.smoothed_lateral, raw_lateral, 10.0, dt)
        self.smoothed_turn = damp(self.smoothed_turn, clamp(delta_yaw / dt, -5.0, 5.0), 10.0, dt)
        self.accel_forward = damp(self.accel_forward,
                                  clamp((self.smoothed_forward - old_forward) / dt, -12.0, 12.0), 9.0, dt)
        self.accel_lateral = damp(self.accel_lateral,
                                  clamp((self.smoothed_lateral - old_lateral) / dt, -12.0, 12.0), 9.0, dt)
        self.compression *= math.exp(-16.0 * dt)

        ahead = velocity.dot(sim_forward(yaw)) / max(measured_speed, FIXED_EPS) if moving else 1.0
        target_side_gait = 1.0 - ease(clamp((abs(ahead) - 0.43) / 0.39, 0.0, 1.0))
        target_reverse_gait = 1.0 - target_side_gait if ahead < 0.0 else 0.0
        if starting:
            self.side_gait_blend = target_side_gait
            self.reverse_gait_blend = target_reverse_gait
        else:
            self.side_gait_blend = damp(self.side_gait_blend, target_side_gait, 18.0, dt)
            self.reverse_gait_blend = damp(self.reverse_gait_blend, target_reverse_gait, 18.0, dt)
        side_gait = self.side_gait_blend
        reverse_blend = self.reverse_gait_blend
        run_stride = (0.34 + (0.62 - 0.34) * clamp(self.smoothed_speed / 1.8, 0.0, 1.0)) * (1.0 - self.run) + 0.82 * self.run
        reverse_stride = 0.39 + (0.56 - 0.39) * clamp(self.smoothed_speed - 1.75, 0.0, 1.0)
        side_stride = 0.31 + (0.48 - 0.31) * clamp(self.smoothed_speed - 1.75, 0.0, 1.0)
        stride = (run_stride * (1.0 - reverse_blend) + reverse_stride * reverse_blend) * (1.0 - side_gait) + side_stride * side_gait
        stride = max(0.20, stride)
        self.metrics.max_stride_step = max(self.metrics.max_stride_step, abs(stride - self.metrics.last_stride))
        self.metrics.last_stride = stride

        if stopping_frame:
            self.stop_timer = 0.30
        elif moving:
            self.stop_timer = 0.0
        else:
            self.stop_timer = max(0.0, self.stop_timer - dt)
        self.pivot_cooldown = max(0.0, self.pivot_cooldown - dt)
        self.settle_cooldown = max(0.0, self.settle_cooldown - dt)
        if moving:
            self.settle_steps = 0

        previous_phase = self.phase
        next_phase = previous_phase
        if moving and self.stop_timer <= 0.0:
            next_phase = wrap01(previous_phase + planar_distance / (2.0 * stride))
        self.output.update({
            "phase": next_phase,
            "speed": self.smoothed_speed,
            "forward": self.smoothed_forward,
            "lateral": self.smoothed_lateral,
            "turn": self.smoothed_turn,
            "stride": stride,
            "cadence": self.smoothed_speed / (2.0 * stride) if moving and self.stop_timer <= 0.0 else 0.0,
            "accel_forward": self.accel_forward,
            "accel_lateral": self.accel_lateral,
            "starting": starting,
            "stopping": self.stop_timer > 0.0,
            "reversing": reversing,
            "direction_changed": direction_changed,
            "landing": [0.0, 0.0],
        })
        if starting:
            self.metrics.start_frames += 1
        if self.stop_timer > 0.0:
            self.metrics.stop_frames += 1
        if reversing:
            self.metrics.reverse_frames += 1
        if direction_changed:
            self.metrics.direction_change_frames += 1

        if direction_changed or reversing:
            for swing in self.swings:
                if swing.active and not swing.pivot and not swing.stopping:
                    swing.redirected = True

        if not moving and self.stop_timer > 0.0:
            left_swing = self.swings[0].active and not self.swings[0].pivot
            right_swing = self.swings[1].active and not self.swings[1].pivot
            recovery_side = None
            if left_swing and right_swing:
                recovery_side = 0 if self.swings[0].alpha >= self.swings[1].alpha else 1
            elif left_swing:
                recovery_side = 0
            elif right_swing:
                recovery_side = 1
            for side, swing in enumerate(self.swings):
                if not swing.active or swing.pivot or swing.stopping:
                    continue
                if side == recovery_side:
                    foot = self.feet[side]
                    swing.start = foot.position
                    swing.start_yaw = foot.yaw
                    swing.start_pitch = foot.pitch
                    swing.target, swing.target_yaw = self.stance_target(side, location, yaw)
                    swing.alpha = 0.0
                    swing.stopping = True
                    swing.redirected = True
                    distance = math.hypot(swing.target.x - swing.start.x, swing.target.z - swing.start.z)
                    swing.stop_duration = clamp(0.16 + 0.12 * distance, 0.18, 0.32)
                    self.settle_steps += 1
                else:
                    swing.stopping = True
                    swing.redirected = True
                    swing.stop_duration = 0.13 + 0.05 * side

        pivot_requested = (not moving and self.stop_timer <= 0.0 and self.smoothed_speed < 0.08
                           and self.pivot_cooldown <= 0.0 and not any(s.active for s in self.swings)
                           and all(f.planted for f in self.feet))
        need_pivot = pivot_requested and abs(delta_angle(yaw, self.feet[self.next_pivot_foot].yaw)) > 0.12
        if need_pivot:
            self.begin_pivot(self.next_pivot_foot, location, yaw)
        pivot_active = self.swings[0].pivot or self.swings[1].pivot
        self.pivot_weight = damp(self.pivot_weight, 1.0 if (need_pivot or pivot_active) else 0.0,
                                 24.0 if (need_pivot or pivot_active) else 10.0, dt)

        self.update_weights(dt, moving)
        self.landing_compression = 0.23 if (not moving and self.smoothed_speed < 0.34) else 0.50 + (0.88 - 0.50) * self.sprint

        for side, swing in enumerate(self.swings):
            foot = self.feet[side]
            if not swing.active:
                continue
            if swing.pivot:
                swing.alpha = clamp(swing.alpha + dt / swing.duration, 0.0, 1.0)
                alpha = ease(swing.alpha)
                foot.position = swing.start + (swing.target - swing.start) * alpha
                foot.position.y = (swing.start.y + (swing.target.y - swing.start.y) * alpha
                                   + math.sin(math.pi * alpha) * 0.045)
                foot.yaw = swing.start_yaw + delta_angle(swing.start_yaw, swing.target_yaw) * alpha
                foot.pitch = math.sin(math.pi * alpha) * 0.18
                if swing.alpha >= 1.0:
                    self.plant_foot(side)
                    self.next_pivot_foot = 1 - side
                    self.pivot_cooldown = 0.06
                continue
            contact_phase = 0.0 if side == 0 else 0.5
            crossed = self.crossed(previous_phase, next_phase, contact_phase) and moving and self.stop_timer <= 0.0
            if crossed:
                foot.position = swing.target
                foot.yaw = swing.target_yaw
                self.plant_foot(side)
                continue
            swing_fraction = (0.40 + (0.48 - 0.40) * self.jog) * (1.0 - self.sprint) + 0.56 * self.sprint
            travel_to_contact = clamp(self.to_contact(next_phase, contact_phase) / max(swing_fraction, 0.01), 0.0, 1.0)
            if moving and self.stop_timer <= 0.0 and not swing.stopping and swing.redirected:
                desired_target, desired_yaw = self.aim_swing(side, location, velocity, yaw, stride, travel_to_contact)
                fade_start = 0.70 if swing.redirected else 0.58
                fade = 1.0 - ease(clamp((swing.alpha - fade_start) / 0.24, 0.0, 1.0))
                steer_rate = 32.0 if swing.redirected else 23.0
                blend = (1.0 - math.exp(-steer_rate * dt)) * fade
                max_step = 0.06 if swing.redirected else 0.025
                applied = (desired_target - swing.target).clamped(max_step)
                swing.target = swing.target + applied * blend
                swing.target_yaw += delta_angle(swing.target_yaw, desired_yaw) * blend
                self.metrics.max_target_step = max(self.metrics.max_target_step, applied.size() * blend)
            if not swing.redirected and not swing.stopping:
                self.metrics.max_normal_target_drift = max(
                    self.metrics.max_normal_target_drift,
                    math.hypot(swing.target.x - swing.target_at_lift.x,
                               swing.target.z - swing.target_at_lift.z))
            if swing.stopping:
                swing.alpha = clamp(swing.alpha + dt / swing.stop_duration, 0.0, 1.0)
            else:
                swing.alpha = max(swing.alpha, clamp(1.0 - self.to_contact(next_phase, contact_phase) / swing_fraction, 0.0, 1.0))
            self.output["landing"][side] = ease(clamp((swing.alpha - 0.55) / 0.45, 0.0, 1.0))
            alpha = ease(swing.alpha)
            lift = 0.09 + (0.20 - 0.09) * self.sprint
            if swing.stopping:
                lift = 0.075
            elif swing.redirected:
                lift += 0.015
            if swing.launch_step:
                lift *= 0.85
            pitch_lift = 0.22 if swing.stopping else 0.42 + (0.68 - 0.42) * self.sprint
            foot.position = swing.start + (swing.target - swing.start) * alpha
            foot.position.y = swing.start.y + (swing.target.y - swing.start.y) * alpha + math.sin(math.pi * alpha) * lift
            foot.yaw = swing.start_yaw + delta_angle(swing.start_yaw, swing.target_yaw) * alpha
            foot.pitch = swing.start_pitch * (1.0 - alpha) + math.sin(math.pi * alpha) * pitch_lift
            if swing.stopping:
                self.metrics.max_settle_lift = max(self.metrics.max_settle_lift, math.sin(math.pi * alpha) * lift)
            self.metrics.max_swing_pitch = max(self.metrics.max_swing_pitch, foot.pitch)
            self.metrics.max_landing_weight = max(self.metrics.max_landing_weight, self.output["landing"][side])
            if swing.alpha >= 1.0:
                self.plant_foot(side)

        turn_pending = (abs(delta_angle(yaw, self.feet[0].yaw)) > 0.12
                        or abs(delta_angle(yaw, self.feet[1].yaw)) > 0.12)
        if (not moving and self.smoothed_speed < 0.08 and self.settle_cooldown <= 0.0
                and self.settle_steps < 2 and not any(s.active for s in self.swings)
                and all(f.planted for f in self.feet) and not need_pivot and not pivot_active
                and not turn_pending):
            desired = [self.stance_target(0, location, yaw)[0], self.stance_target(1, location, yaw)[0]]
            err0 = math.hypot(self.feet[0].position.x - desired[0].x, self.feet[0].position.z - desired[0].z)
            err1 = math.hypot(self.feet[1].position.x - desired[1].x, self.feet[1].position.z - desired[1].z)
            center = (self.feet[0].position + self.feet[1].position) * 0.5
            desired_center = location + sim_forward(yaw) * 0.015
            center_error = math.hypot(center.x - desired_center.x, center.z - desired_center.z)
            if max(err0, err1) > 0.14 or center_error > 0.10:
                self.begin_settle_step(0 if err0 >= err1 else 1, location, yaw)
                self.metrics.max_settle_steps = max(self.metrics.max_settle_steps, self.settle_steps)

        if moving and self.stop_timer <= 0.0:
            swing_fraction = (0.40 + (0.48 - 0.40) * self.jog) * (1.0 - self.sprint) + 0.56 * self.sprint
            swing_stride = max(0.34, stride * 0.72) if starting else stride
            first_side = 0
            if starting:
                if side_gait > 0.5:
                    first_side = 1 if self.smoothed_lateral >= 0.0 else 0
                else:
                    left_ahead = (self.feet[0].position - location).dot(travel_direction)
                    right_ahead = (self.feet[1].position - location).dot(travel_direction)
                    first_side = 0 if left_ahead <= right_ahead else 1
            for offset in range(2):
                side = (first_side + offset) % 2
                if not self.feet[side].planted:
                    continue
                contact_phase = 0.0 if side == 0 else 0.5
                distance = self.to_contact(next_phase, contact_phase)
                may_overlap = self.smoothed_speed > 2.35
                other_planted = self.feet[1 - side].planted
                start_preferred = starting and side == first_side
                if (distance <= swing_fraction or start_preferred) and (other_planted or may_overlap):
                    self.begin_swing(side, location, velocity, yaw, swing_stride, distance)
                    self.swings[side].launch_step = starting
                    self.swings[side].redirected = direction_changed or reversing
                    break

        left, right = self.feet
        support_target = 0.0 if left.planted == right.planted else (-1.0 if left.planted else 1.0)
        self.support = damp(self.support, support_target, 16.0, dt)
        airborne = not left.planted and not right.planted
        self.flight = damp(self.flight, self.sprint if airborne else 0.0, 26.0, dt)
        separation = ((left.position.x - right.position.x) * math.sin(yaw)
                      + (left.position.z - right.position.z) * math.cos(yaw))
        self.swing = damp(self.swing, clamp(separation / max(stride * 0.92, 0.01), -1.0, 1.0) * self.activity, 21.0, dt)
        turn_load = max(1.0 if self.turn_recovery > 0.0 else 0.0,
                        clamp((abs(self.smoothed_turn) - 0.75) / 3.5, 0.0, 1.0))
        stop_load = 0.85 if self.stop_timer > 0.0 else 0.0
        brace_target = max(turn_load, stop_load) * clamp(self.smoothed_speed / 1.8, 0.0, 1.0)
        self.brace = damp(self.brace, brace_target, 22.0 if brace_target > 0.01 else 10.0, dt)

        self.output.update({
            "pelvis": -1.35 * self.activity + math.sin(self.phase * TWO_PI * 2.0) * 0.7 * self.activity
                - 0.35 * self.pivot_weight - 2.4 * self.compression - 5.2 * self.brace + 2.2 * self.flight,
            "compression": self.compression,
            "brace": self.brace,
            "flight": self.flight,
            "support": self.support,
            "swing": self.swing,
            "turn_recovery": self.turn_recovery,
        })
        self.metrics.max_compression = max(self.metrics.max_compression, self.compression)
        self.metrics.max_flight = max(self.metrics.max_flight, self.flight)
        self.metrics.max_brace = max(self.metrics.max_brace, self.brace)
        self.metrics.max_turn_recovery = max(self.metrics.max_turn_recovery, self.turn_recovery)
        if not moving and self.smoothed_speed < 0.08 and not self.feet[0].planted and not self.feet[1].planted:
            self.metrics.dual_airborne_quiet_frames += 1

        # Quantified presentation invariants. Planted contacts must be world-locked.
        if self.previous_feet is not None:
            for side in range(2):
                old, new = self.previous_feet[side], self.feet[side]
                if old.planted and new.planted and old.plant_id == new.plant_id:
                    self.metrics.max_plant_slip = max(self.metrics.max_plant_slip,
                        math.hypot(new.position.x - old.position.x, new.position.z - old.position.z))
        for foot in self.feet:
            self.metrics.max_foot_reach = max(self.metrics.max_foot_reach,
                math.hypot(foot.position.x - location.x, foot.position.z - location.z))
        self.previous_feet = [
            Foot(Vec3(f.position.x, f.position.y, f.position.z), f.yaw, f.pitch, f.planted, f.plant_id)
            for f in self.feet
        ]
        self.previous_location = location
        self.previous_yaw = yaw
        self.previous_smoothed_forward = self.smoothed_forward
        self.previous_smoothed_lateral = self.smoothed_lateral
        self.previous_travel_direction = travel_direction
        self.was_moving = moving

    @staticmethod
    def to_contact(phase: float, contact_phase: float) -> float:
        distance = wrap01(contact_phase - phase)
        return distance + 1.0 if distance < 1.0e-4 else distance

    @staticmethod
    def crossed(previous_phase: float, current_phase: float, contact_phase: float) -> bool:
        if current_phase >= previous_phase:
            return previous_phase + 1.0e-4 < contact_phase <= current_phase + 1.0e-4
        return contact_phase > previous_phase + 1.0e-4 or contact_phase <= current_phase + 1.0e-4


@dataclass
class Scenario:
    name: str
    passed: bool
    facts: dict[str, float | int | bool | str]
    failures: list[str]


def drive(gait: GaitOracle, location: Vec3, velocity: tuple[float, float], seconds: float,
          yaw: float = 0.0, dt: float = DT) -> Vec3:
    steps = max(1, int(round(seconds / dt)))
    for _ in range(steps):
        location = location + Vec3(velocity[0], 0.0, velocity[1]) * dt
        gait.update(location, yaw, dt)
    return location


def setup() -> tuple[GaitOracle, Vec3]:
    gait = GaitOracle()
    at = Vec3(0.0, 0.0, 0.0)
    gait.update(at, 0.0)
    return gait, at


def foot_align_weight(planted: bool, stopping: bool, direction_changed: bool,
                      turn_recovery: float, landing_weight: float) -> float:
    if planted:
        return 1.0
    transitioning = stopping or direction_changed or turn_recovery > 0.01
    return 0.25 + 0.75 * landing_weight if transitioning else 0.0


def stance_metrics(gait: GaitOracle, at: Vec3, yaw: float = 0.0) -> tuple[float, float]:
    desired = [gait.stance_target(side, at, yaw)[0] for side in range(2)]
    errors = [
        math.hypot(gait.feet[side].position.x - desired[side].x,
                   gait.feet[side].position.z - desired[side].z)
        for side in range(2)
    ]
    center = (gait.feet[0].position + gait.feet[1].position) * 0.5
    desired_center = at + sim_forward(yaw) * 0.015
    center_error = math.hypot(center.x - desired_center.x, center.z - desired_center.z)
    return max(errors), center_error


def result(name: str, facts: dict[str, float | int | bool | str], checks: Iterable[tuple[str, bool]]) -> Scenario:
    checks = list(checks)
    failures = [label for label, passed in checks if not passed]
    return Scenario(name, not failures, facts, failures)


def run_scenarios() -> list[Scenario]:
    out: list[Scenario] = []

    # Start forward: the first moving frame starts exactly one swing and never
    # moves the other planted contact.
    gait, at = setup()
    at = drive(gait, at, (0.0, WALK_SPEED), DT)
    first_unplanted = sum(not foot.planted for foot in gait.feet)
    out.append(result("walk_start_forward", {
        "first_unplanted": first_unplanted,
        "starting": gait.output["starting"],
        "first_stride": gait.stride,
    }, [
        ("first moving frame has one swing", first_unplanted == 1),
        ("starting diagnostic", bool(gait.output["starting"])),
        ("launch stride <= steady walk stride", gait.stride <= 0.62 + 1e-6),
    ]))

    # A side launch must lead with the outside boot.
    for direction, side in ((-1.0, 0), (1.0, 1)):
        gait, at = setup()
        at = drive(gait, at, (direction * WALK_SPEED, 0.0), DT)
        outside_unplanted = not gait.feet[side].planted
        inside_planted = gait.feet[1 - side].planted
        out.append(result(f"strafe_start_{'left' if side == 0 else 'right'}", {
            "outside_unplanted": outside_unplanted,
            "inside_planted": inside_planted,
        }, [
            ("outside boot leads", outside_unplanted),
            ("inside boot remains planted", inside_planted),
        ]))

    # IK orientation weight contract: stable walk/sprint preserve the authored
    # swing roll; only planted contacts or stop/diagonal/reverse transitions align.
    normal_swing = foot_align_weight(False, False, False, 0.0, 0.0)
    planted = foot_align_weight(True, False, False, 0.0, 0.0)
    stop_early = foot_align_weight(False, True, False, 0.0, 0.0)
    stop_late = foot_align_weight(False, True, False, 0.0, 1.0)
    transition_late = foot_align_weight(False, False, False, 0.32, 1.0)
    out.append(result("ik_weight_contract", {
        "normal_swing": normal_swing,
        "planted": planted,
        "stop_early": stop_early,
        "stop_late": stop_late,
        "transition_late": transition_late,
    }, [
        ("normal swing does not use target alignment", normal_swing == 0.0),
        ("planted foot uses full target alignment", planted == 1.0),
        ("stop starts with light transition alignment", 0.25 <= stop_early <= 0.30),
        ("stop landing approaches planted alignment", stop_late >= 0.95),
        ("diagonal/reverse landing approaches planted alignment", transition_late >= 0.95),
    ]))

    # Steady walk and sprint must retain the existing Web-derived cadence data.
    gait, at = setup()
    at = drive(gait, at, (0.0, WALK_SPEED), 4.0)
    out.append(result("walk_steady", {
        "cadence_hz": gait.cadence,
        "stride_m": gait.stride,
        "walk_weight": gait.weights[1],
        "plants_left": gait.metrics.plant_counts[0],
        "plants_right": gait.metrics.plant_counts[1],
        "max_plant_slip_m": gait.metrics.max_plant_slip,
        "normal_target_drift_m": gait.metrics.max_normal_target_drift,
    }, [
        ("cadence within 1.45 +/- 0.16", abs(gait.cadence - 1.45) <= 0.16),
        ("stride within 0.62 +/- 0.06", abs(gait.stride - 0.62) <= 0.06),
        ("walk weight > 0.75", gait.weights[1] > 0.75),
        ("both boots alternate", gait.metrics.plant_counts[0] >= 2 and gait.metrics.plant_counts[1] >= 2),
        ("planted soles do not slip", gait.metrics.max_plant_slip < 1.0e-4),
        ("steady walk latches its landing target", gait.metrics.max_normal_target_drift < 1.0e-6),
    ]))

    gait, at = setup()
    at = drive(gait, at, (0.0, SPRINT_SPEED), 3.0)
    out.append(result("sprint_steady", {
        "cadence_hz": gait.cadence,
        "stride_m": gait.stride,
        "sprint_weight": gait.weights[3],
        "plants_left": gait.metrics.plant_counts[0],
        "plants_right": gait.metrics.plant_counts[1],
        "max_plant_slip_m": gait.metrics.max_plant_slip,
        "max_flight": gait.metrics.max_flight,
    }, [
        ("cadence > 1.7", gait.cadence > 1.7),
        ("cadence within 1.89 +/- 0.22", abs(gait.cadence - 1.89) <= 0.22),
        ("sprint weight > 0.70", gait.weights[3] > 0.70),
        ("both boots alternate", gait.metrics.plant_counts[0] >= 2 and gait.metrics.plant_counts[1] >= 2),
        ("planted soles do not slip", gait.metrics.max_plant_slip < 1.0e-4),
        ("sprint exposes flight", gait.metrics.max_flight > 0.05),
    ]))

    # Hard stop: finish the airborne boot with a short target steering tail.
    gait, at = setup()
    at = drive(gait, at, (0.0, WALK_SPEED), 1.5)
    closed_time = None
    final_errors = [-1.0, -1.0]
    final_center_error = -1.0
    for index in range(int(round(1.0 / DT))):
        gait.update(at, 0.0, DT)
        final_errors, final_center_error = stance_metrics(gait, at, 0.0)
        if (closed_time is None and gait.feet[0].planted and gait.feet[1].planted
                and final_errors <= 0.14 and final_center_error <= 0.10):
            closed_time = (index + 1) * DT
            break
    out.append(result("hard_stop", {
        "closed_time_s": closed_time if closed_time is not None else -1.0,
        "both_planted": gait.feet[0].planted and gait.feet[1].planted,
        "speed_mps": gait.output["speed"],
        "settle_steps": gait.settle_steps,
        "max_settle_lift_m": gait.metrics.max_settle_lift,
        "final_foot_error_max_m": final_errors,
        "final_center_error_m": final_center_error,
        "dual_airborne_quiet_frames": gait.metrics.dual_airborne_quiet_frames,
        "max_compression": gait.metrics.max_compression,
        "max_brace": gait.metrics.max_brace,
        "max_plant_slip_m": gait.metrics.max_plant_slip,
        "max_target_step_m": gait.metrics.max_target_step,
    }, [
        ("stop stance closes within 0.63 s", closed_time is not None and closed_time <= 0.63),
        ("both feet recover", gait.feet[0].planted and gait.feet[1].planted),
        ("feet finish near neutral stance", final_errors <= 0.14),
        ("stance center returns to root", final_center_error <= 0.10),
        ("one or two visible recovery steps", 1 <= gait.settle_steps <= 2),
        ("recovery foot actually lifts", gait.metrics.max_settle_lift > 0.05),
        ("never two quiet airborne feet", gait.metrics.dual_airborne_quiet_frames == 0),
        ("speed settles", gait.output["speed"] < 0.05),
        ("landing compression is present", gait.metrics.max_compression > 0.20),
        ("stop brace is present", gait.metrics.max_brace > 0.10),
        ("planted soles do not slip", gait.metrics.max_plant_slip < 1.0e-4),
        ("stop target steering is bounded", gait.metrics.max_target_step <= 0.06 + 1e-6),
    ]))

    # The review's actual sprint-stop beat: close the sprint scissor by a
    # visible single-support recovery, not by translating both planted soles.
    gait, at = setup()
    at = drive(gait, at, (0.0, SPRINT_SPEED), 1.0)
    for _ in range(int(round(0.63 / DT))):
        gait.update(at, 0.0, DT)
    sprint_error, sprint_center = stance_metrics(gait, at, 0.0)
    out.append(result("sprint_stop_0p63", {
        "both_planted": gait.feet[0].planted and gait.feet[1].planted,
        "settle_steps": gait.settle_steps,
        "max_settle_lift_m": gait.metrics.max_settle_lift,
        "final_foot_error_max_m": sprint_error,
        "final_center_error_m": sprint_center,
        "max_plant_slip_m": gait.metrics.max_plant_slip,
        "dual_airborne_quiet_frames": gait.metrics.dual_airborne_quiet_frames,
    }, [
        ("sprint stop closes within 0.63 s", gait.feet[0].planted and gait.feet[1].planted
            and sprint_error <= 0.14 and sprint_center <= 0.10),
        ("one or two visible recovery steps", 1 <= gait.settle_steps <= 2),
        ("recovery foot actually lifts", gait.metrics.max_settle_lift > 0.05),
        ("planted soles do not slip", gait.metrics.max_plant_slip < 1.0e-4),
        ("never two quiet airborne feet", gait.metrics.dual_airborne_quiet_frames == 0),
    ]))

    # The review's diagonal-stop beat uses the same closure contract.
    gait, at = setup()
    at = drive(gait, at, (0.0, WALK_SPEED), 1.0)
    diagonal = (WALK_SPEED / math.sqrt(2.0), WALK_SPEED / math.sqrt(2.0))
    at = drive(gait, at, diagonal, 1.0)
    for _ in range(int(round(0.63 / DT))):
        gait.update(at, 0.0, DT)
    diag_error, diag_center = stance_metrics(gait, at, 0.0)
    out.append(result("diag_stop_0p63", {
        "both_planted": gait.feet[0].planted and gait.feet[1].planted,
        "settle_steps": gait.settle_steps,
        "max_settle_lift_m": gait.metrics.max_settle_lift,
        "final_foot_error_max_m": diag_error,
        "final_center_error_m": diag_center,
        "max_plant_slip_m": gait.metrics.max_plant_slip,
        "dual_airborne_quiet_frames": gait.metrics.dual_airborne_quiet_frames,
    }, [
        ("diagonal stop closes within 0.63 s", gait.feet[0].planted and gait.feet[1].planted
            and diag_error <= 0.14 and diag_center <= 0.10),
        ("one or two visible recovery steps", 1 <= gait.settle_steps <= 2),
        ("recovery foot actually lifts", gait.metrics.max_settle_lift > 0.05),
        ("planted soles do not slip", gait.metrics.max_plant_slip < 1.0e-4),
        ("never two quiet airborne feet", gait.metrics.dual_airborne_quiet_frames == 0),
    ]))

    # Stationary pivot after the stop: both feet replant, no sole slip.
    gait, at = setup()
    at = drive(gait, at, (0.0, WALK_SPEED), 2.5)
    at = drive(gait, at, (0.0, 0.0), 1.0)
    plants_before_pivot = list(gait.metrics.plant_counts)
    phase_before_pivot = gait.phase
    at = drive(gait, at, (0.0, 0.0), 1.5, yaw=math.pi / 2.0)
    pivoted = [gait.metrics.plant_counts[i] > plants_before_pivot[i] for i in range(2)]
    yaw_error = abs(delta_angle(math.pi / 2.0, 0.5 * (gait.feet[0].yaw + gait.feet[1].yaw)))
    out.append(result("stop_pivot", {
        "replanted_left": pivoted[0],
        "replanted_right": pivoted[1],
        "yaw_error_rad": yaw_error,
        "both_planted": gait.feet[0].planted and gait.feet[1].planted,
        "phase_delta": abs(gait.phase - phase_before_pivot),
        "max_plant_slip_m": gait.metrics.max_plant_slip,
    }, [
        ("at least one boot replants", any(pivoted)),
        ("pivot finishes on two plants", gait.feet[0].planted and gait.feet[1].planted),
        ("boots approach the new facing", yaw_error < 0.22),
        ("pivot does not teleport phase", abs(gait.phase - phase_before_pivot) < 1.0),
        ("planted soles do not slip", gait.metrics.max_plant_slip < 1.0e-4),
    ]))

    # Reverse while sprinting: phase/contact must survive, the active swing is
    # redirected, and new plants must lie in the new travel direction.
    gait, at = setup()
    at = drive(gait, at, (0.0, SPRINT_SPEED), 1.0)
    phase_before = gait.phase
    plants_before = list(gait.metrics.plant_counts)
    at = drive(gait, at, (0.0, -WALK_SPEED), 1.0)
    reverse_forward = sim_forward(0.0) * -1.0
    new_plants = [(gait.feet[i].position - at).dot(reverse_forward)
                  for i in range(2)
                  if gait.metrics.plant_counts[i] > plants_before[i] and gait.feet[i].planted]
    out.append(result("sprint_reverse", {
        "reversing_frames": gait.metrics.reverse_frames,
        "direction_change_frames": gait.metrics.direction_change_frames,
        "phase_advanced": abs(gait.phase - phase_before),
        "new_plant_forward_min_m": min(new_plants) if new_plants else -1.0,
        "max_plant_slip_m": gait.metrics.max_plant_slip,
        "max_target_step_m": gait.metrics.max_target_step,
    }, [
        ("reverse is detected", gait.metrics.reverse_frames > 0),
        ("direction change is detected", gait.metrics.direction_change_frames > 0),
        ("phase did not teleport/reset", 0.0 < abs(gait.phase - phase_before) <= 1.0),
        ("a new plant follows the new direction", bool(new_plants) and min(new_plants) > 0.0),
        ("planted soles do not slip", gait.metrics.max_plant_slip < 1.0e-4),
        ("swing steering is bounded", gait.metrics.max_target_step <= 0.06 + 1e-6),
    ]))

    # Diagonal transition: smooth step length, walk-biased recovery, no skate.
    gait, at = setup()
    at = drive(gait, at, (0.0, WALK_SPEED), 1.0)
    # Measure only the change of direction, not the intentional launch stride.
    gait.metrics.last_stride = gait.stride
    gait.metrics.max_stride_step = 0.0
    diagonal = (WALK_SPEED / math.sqrt(2.0), WALK_SPEED / math.sqrt(2.0))
    at = drive(gait, at, diagonal, 1.0)
    out.append(result("diagonal_transition", {
        "direction_change_frames": gait.metrics.direction_change_frames,
        "max_turn_recovery": gait.metrics.max_turn_recovery,
        "max_stride_step_m": gait.metrics.max_stride_step,
        "walk_weight": gait.weights[1],
        "sprint_weight": gait.weights[3],
        "max_plant_slip_m": gait.metrics.max_plant_slip,
        "max_target_step_m": gait.metrics.max_target_step,
    }, [
        ("diagonal change detected", gait.metrics.direction_change_frames > 0),
        ("recovery is engaged", gait.metrics.max_turn_recovery >= 0.18),
        ("stride transition is bounded", gait.metrics.max_stride_step < 0.08),
        ("diagonal remains walk-biased", gait.weights[1] > gait.weights[3]),
        ("planted soles do not slip", gait.metrics.max_plant_slip < 1.0e-4),
        ("swing steering is bounded", gait.metrics.max_target_step <= 0.06 + 1e-6),
    ]))

    # Landing shape: swing pitch rises, contact is flat, hips compress.
    gait, at = setup()
    at = drive(gait, at, (0.0, SPRINT_SPEED), 1.0)
    contact_flat = all(abs(f.pitch) < 1.0e-6 for f in gait.feet if f.planted)
    out.append(result("sprint_landing", {
        "max_swing_pitch_rad": gait.metrics.max_swing_pitch,
        "max_landing_weight": gait.metrics.max_landing_weight,
        "max_compression": gait.metrics.max_compression,
        "max_flight": gait.metrics.max_flight,
        "contact_flat": contact_flat,
        "pelvis_cm": gait.output["pelvis"],
    }, [
        ("swing pitch exists", gait.metrics.max_swing_pitch > 0.30),
        ("landing load is exercised", gait.metrics.max_landing_weight > 0.80),
        ("sprint landing compresses", gait.metrics.max_compression > 0.50),
        ("flight is exercised", gait.metrics.max_flight > 0.05),
        ("contact pitch is flat", contact_flat),
        ("pelvis offset is finite", math.isfinite(gait.output["pelvis"])),
    ]))

    return out


def glb_animation_report(path: Path) -> tuple[dict[str, float], list[str]]:
    issues: list[str] = []
    if not path.is_file():
        return {}, [f"missing {path}"]
    raw = path.read_bytes()
    if len(raw) < 20 or raw[:4] != b"glTF":
        return {}, [f"not a GLB: {path}"]
    offset = 12
    doc = None
    binary = b""
    while offset + 8 <= len(raw):
        length, kind = struct.unpack_from("<II", raw, offset)
        offset += 8
        payload = raw[offset:offset + length]
        offset += length
        if kind == 0x4E4F534A:
            doc = json.loads(payload.decode("utf-8").rstrip("\x00 "))
        elif kind == 0x004E4942:
            binary = payload
    if doc is None:
        return {}, [f"no JSON chunk: {path}"]
    accessors = doc.get("accessors", [])
    views = doc.get("bufferViews", [])
    durations: dict[str, float] = {}
    for animation in doc.get("animations", []):
        times = []
        for sampler in animation.get("samplers", []):
            accessor = accessors[sampler["input"]]
            if "min" in accessor and "max" in accessor:
                times += [float(accessor["min"][0]), float(accessor["max"][0])]
        durations[str(animation.get("name", ""))] = max(times) if times else 0.0
    expected = {
        "AW_Watchman_Walk": 40.0 / 30.0,
        "AW_Watchman_Jog": 28.0 / 30.0,
        "AW_Watchman_Sprint": 20.0 / 30.0,
    }
    for name, seconds in expected.items():
        actual = durations.get(name)
        if actual is None:
            issues.append(f"missing animation {name}")
        elif abs(actual - seconds) > 0.03:
            issues.append(f"{name} duration {actual:.4f}s != {seconds:.4f}s")
    return durations, issues


def print_report(scenarios: list[Scenario], durations: dict[str, float], data_issues: list[str]) -> None:
    print("WATCHMAN_GAIT_TRANSITION_SELFCHECK")
    print("scenario,status,metrics")
    for scenario in scenarios:
        facts = " ".join(f"{key}={value:.5g}" if isinstance(value, float) else f"{key}={value}"
                         for key, value in scenario.facts.items())
        print(f"{scenario.name},{'PASS' if scenario.passed else 'FAIL'},{facts}")
        for failure in scenario.failures:
            print(f"  FAIL: {failure}")
    print("REAL_GAIT_GLB_CLIPS")
    for name, duration in sorted(durations.items()):
        print(f"  {name}: {duration:.6f}s")
    for issue in data_issues:
        print(f"  DATA_FAIL: {issue}")
    failures = [scenario.name for scenario in scenarios if not scenario.passed]
    if failures or data_issues:
        raise SystemExit(1)
    print("WATCHMAN_GAIT_TRANSITION_SELFCHECK_OK")


def main() -> None:
    project = Path(__file__).resolve().parents[2]
    glb = project / "Tools/ue/character_generated/hunter_gait.glb"
    durations, issues = glb_animation_report(glb)
    scenarios = run_scenarios()
    print_report(scenarios, durations, issues)


if __name__ == "__main__":
    main()
