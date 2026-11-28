"""Capture the saved ThreeOriginal level from an already-running UE editor.

Default: Three_ReferenceCamera -> Saved/Screenshots/ThreeOriginal.png
AW_CAPTURE_SCENERY=1: reference/scenery cameras -> SceneryCourt/SceneryPanorama/SceneryKeep.
"""
from pathlib import Path
import os
import struct
import time
import unreal as ue

MAP = '/Game/Maps/ThreeOriginal'
WIDTH = 1600
HEIGHT = 900
SHOT_DELAY = 1.0
SETTLE_FRAMES = 30
DEFAULT_SETTLE_SECONDS = 8.0
SCENERY_SETTLE_SECONDS = 2.0
SHOT_TIMEOUT_SECONDS = 30.0
VERIFY_STABLE_FRAMES = 2
PNG_SIGNATURE = b'\x89PNG\r\n\x1a\n'
SCENERY_MODE = os.environ.get('AW_CAPTURE_SCENERY') == '1'

DEFAULT_SHOTS = [('Three_ReferenceCamera', 'ThreeOriginal.png')]
SCENERY_SHOTS = [
    ('Three_ReferenceCamera', 'SceneryCourt.png'),
    ('Three_SceneryPanorama', 'SceneryPanorama.png'),
    ('Three_SceneryKeep', 'SceneryKeep.png'),
]


def file_signature(path):
    try:
        stat = path.stat()
    except FileNotFoundError:
        return None
    return stat.st_mtime_ns, stat.st_ctime_ns, stat.st_size


def png_dimensions(path):
    """Return complete-PNG dimensions, or None while the file is absent/incomplete."""
    try:
        with path.open('rb') as stream:
            header = stream.read(24)
            if len(header) != 24 or header[:8] != PNG_SIGNATURE or header[12:16] != b'IHDR':
                return None
            dimensions = struct.unpack('>II', header[16:24])
            stream.seek(-12, os.SEEK_END)
            tail = stream.read(12)
    except (FileNotFoundError, OSError):
        return None
    if len(tail) != 12 or tail[4:8] != b'IEND':
        return None
    return dimensions


class CaptureRunner:
    def __init__(self):
        self.editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
        world = self.editor.get_editor_world()
        world_path = world.get_path_name().split('.')[0]
        if world_path != MAP:
            raise ValueError(f'Unexpected capture world: {world.get_path_name()}')

        self.shots = SCENERY_SHOTS if SCENERY_MODE else DEFAULT_SHOTS
        self.settle_seconds = SCENERY_SETTLE_SECONDS if SCENERY_MODE else DEFAULT_SETTLE_SECONDS
        self.saved = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_saved_dir()))
        self.output_dir = self.saved / 'Screenshots'
        self.output_dir.mkdir(parents=True, exist_ok=True)

        wanted = {label for label, _ in self.shots}
        found = {label: [] for label in wanted}
        for actor in ue.get_editor_subsystem(ue.EditorActorSubsystem).get_all_level_actors():
            label = actor.get_actor_label()
            if label in found:
                found[label].append(actor)
        for label, actors in found.items():
            if len(actors) != 1:
                raise ValueError(f'Expected exactly one {label}; found {len(actors)}')
        self.cameras = {label: actors[0] for label, actors in found.items()}

        self.index = 0
        self.phase = 'idle'
        self.handle = None
        self.finished = False
        self.captured = []
        self._begin_shot()

    def start(self):
        ue.EditorPythonScripting.set_keep_python_script_alive(True)
        self.handle = ue.register_slate_post_tick_callback(self.tick)

    def _begin_shot(self):
        self.label, filename = self.shots[self.index]
        self.camera = self.cameras[self.label]
        self.output = self.output_dir / filename
        self.editor.set_level_viewport_camera_info(
            self.camera.get_actor_location(), self.camera.get_actor_rotation())
        self.phase = 'settle'
        self.settle_started = time.monotonic()
        self.settle_frames = 0
        self.deadline = self.settle_started + SHOT_TIMEOUT_SECONDS
        self.task = None
        self.before = None
        self.last_signature = None
        self.stable_frames = 0

    def _request_shot(self):
        # The editor may pump nested Slate ticks inside take_high_res_screenshot.
        # Do not poll a task until the call has actually returned it.
        self.phase = 'requesting'
        self.before = file_signature(self.output)
        self.task = ue.AutomationLibrary.take_high_res_screenshot(
            WIDTH, HEIGHT, str(self.output), camera=self.camera, delay=SHOT_DELAY)
        if self.task is None or not self.task.is_valid_task():
            raise RuntimeError(f'Could not start screenshot task for {self.label}')
        self.phase = 'capture'

    def _poll_shot(self):
        # A finished task is not enough: the PNG writer can trail task completion.
        if not self.task.is_task_done():
            return
        signature = file_signature(self.output)
        if signature is None or signature == self.before:
            self.last_signature = signature
            self.stable_frames = 0
            return
        dimensions = png_dimensions(self.output)
        if dimensions is None:
            self.last_signature = signature
            self.stable_frames = 0
            return
        if dimensions != (WIDTH, HEIGHT):
            raise ValueError(f'{self.output}: expected {WIDTH}x{HEIGHT}, got {dimensions}')
        if signature == self.last_signature:
            self.stable_frames += 1
        else:
            self.last_signature = signature
            self.stable_frames = 1
        if self.stable_frames < VERIFY_STABLE_FRAMES:
            return

        self.captured.append(str(self.output))
        if SCENERY_MODE:
            ue.log(f'Scenery capture {self.label}: {self.output}')
        else:
            ue.log(f'ThreeOriginal capture: {self.output}')
        self.index += 1
        if self.index == len(self.shots):
            self._finish()
        else:
            self._begin_shot()

    def tick(self, _delta_seconds):
        if self.finished:
            return
        try:
            now = time.monotonic()
            if now > self.deadline:
                raise TimeoutError(
                    f'{self.label} ({self.output}) did not finish within '
                    f'{SHOT_TIMEOUT_SECONDS:.0f}s')
            if self.phase == 'settle':
                self.settle_frames += 1
                if (self.settle_frames >= SETTLE_FRAMES
                        and now - self.settle_started >= self.settle_seconds):
                    self._request_shot()
            elif self.phase == 'capture':
                self._poll_shot()
        except Exception as error:
            self._finish(f'{type(error).__name__}: {error}')

    def _finish(self, error=None):
        if self.finished:
            return
        self.finished = True
        if self.handle is not None:
            try:
                ue.unregister_slate_post_tick_callback(self.handle)
            except Exception as unregister_error:
                ue.log_error(f'Could not unregister capture tick: {unregister_error}')
            self.handle = None
        if error is not None:
            ue.log_error(f'AW capture failed: {error}')
        elif SCENERY_MODE:
            ue.log('Scenery captures: ' + ', '.join(self.captured))
        try:
            ue.SystemLibrary.quit_editor()
        except Exception as quit_error:
            ue.log_error(f'Could not request editor exit: {type(quit_error).__name__}: {quit_error}')


try:
    runner = CaptureRunner()
    runner.start()
except Exception as error:
    ue.log_error(f'AW capture setup failed: {type(error).__name__}: {error}')
    try:
        ue.SystemLibrary.quit_editor()
    except Exception as quit_error:
        ue.log_error(f'Could not request editor exit: {type(quit_error).__name__}: {quit_error}')
    raise
