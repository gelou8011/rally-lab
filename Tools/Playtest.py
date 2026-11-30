"""Exercise the packaged Win64 keyboard/mouse route on a private Windows desktop.

Run: python Tools/Playtest.py
Options: --exe <actual packaged binary> --output <new evidence directory>.
The game's opt-in capture flag only observes its HUD. Each transition below is
driven by native messages sent to the window of the process started here.
"""

import argparse
import ctypes as ct
from ctypes import wintypes as wt
from datetime import datetime
import hashlib
import json
from pathlib import Path
import shutil
import tempfile
import time
import uuid


def api(library, name, result, *arguments):
    function = getattr(library, name)
    function.restype = result
    function.argtypes = arguments
    return function


user = ct.WinDLL("user32", use_last_error=True)
kernel = ct.WinDLL("kernel32", use_last_error=True)
gdip = ct.WinDLL("gdiplus", use_last_error=True)
pointer = ct.c_void_p
desktop_callback = ct.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
create_desktop = api(user, "CreateDesktopW", wt.HANDLE, wt.LPCWSTR, pointer, pointer,
                     wt.DWORD, wt.DWORD, pointer)
set_desktop = api(user, "SetThreadDesktop", wt.BOOL, wt.HANDLE)
get_desktop = api(user, "GetThreadDesktop", wt.HANDLE, wt.DWORD)
close_desktop = api(user, "CloseDesktop", wt.BOOL, wt.HANDLE)
enum_windows = api(user, "EnumDesktopWindows", wt.BOOL, wt.HANDLE, desktop_callback, wt.LPARAM)
window_pid = api(user, "GetWindowThreadProcessId", wt.DWORD, wt.HWND, ct.POINTER(wt.DWORD))
window_class = api(user, "GetClassNameW", ct.c_int, wt.HWND, wt.LPWSTR, ct.c_int)
client_rect = api(user, "GetClientRect", wt.BOOL, wt.HWND, ct.POINTER(wt.RECT))
post = api(user, "PostMessageW", wt.BOOL, wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM)
scan_code = api(user, "MapVirtualKeyW", wt.UINT, wt.UINT, wt.UINT)
current_thread = api(kernel, "GetCurrentThreadId", wt.DWORD)
wait = api(kernel, "WaitForSingleObject", wt.DWORD, wt.HANDLE, wt.DWORD)
get_exit = api(kernel, "GetExitCodeProcess", wt.BOOL, wt.HANDLE, ct.POINTER(wt.DWORD))
terminate = api(kernel, "TerminateProcess", wt.BOOL, wt.HANDLE, wt.UINT)
close = api(kernel, "CloseHandle", wt.BOOL, wt.HANDLE)


class StartupInfo(ct.Structure):
    _fields_ = [
        ("cb", wt.DWORD), ("lpReserved", wt.LPWSTR), ("lpDesktop", wt.LPWSTR),
        ("lpTitle", wt.LPWSTR), ("dwX", wt.DWORD), ("dwY", wt.DWORD),
        ("dwXSize", wt.DWORD), ("dwYSize", wt.DWORD), ("dwXCountChars", wt.DWORD),
        ("dwYCountChars", wt.DWORD), ("dwFillAttribute", wt.DWORD), ("dwFlags", wt.DWORD),
        ("wShowWindow", wt.WORD), ("cbReserved2", wt.WORD), ("lpReserved2", pointer),
        ("hStdInput", wt.HANDLE), ("hStdOutput", wt.HANDLE), ("hStdError", wt.HANDLE),
    ]


class ProcessInfo(ct.Structure):
    _fields_ = [("process", wt.HANDLE), ("thread", wt.HANDLE),
                ("pid", wt.DWORD), ("tid", wt.DWORD)]


class GraphicsStartup(ct.Structure):
    _fields_ = [("version", wt.UINT), ("callback", pointer),
                ("suppressThread", wt.BOOL), ("suppressCodecs", wt.BOOL)]


create_process = api(kernel, "CreateProcessW", wt.BOOL, wt.LPCWSTR, wt.LPWSTR, pointer,
                     pointer, wt.BOOL, wt.DWORD, pointer, wt.LPCWSTR,
                     ct.POINTER(StartupInfo), ct.POINTER(ProcessInfo))
gdip_start = api(gdip, "GdiplusStartup", ct.c_int, ct.POINTER(ct.c_size_t),
                 ct.POINTER(GraphicsStartup), pointer)
gdip_stop = api(gdip, "GdiplusShutdown", None, ct.c_size_t)
open_image = api(gdip, "GdipCreateBitmapFromFile", ct.c_int, wt.LPCWSTR, ct.POINTER(pointer))
close_image = api(gdip, "GdipDisposeImage", ct.c_int, pointer)
get_pixel = api(gdip, "GdipBitmapGetPixel", ct.c_int, pointer, ct.c_int, ct.c_int,
                ct.POINTER(wt.DWORD))


def checked(value):
    if not value:
        raise ct.WinError(ct.get_last_error())
    return value


def launch(executable, capture_dir, profile, desktop_name):
    startup = StartupInfo()
    startup.cb = ct.sizeof(startup)
    startup.lpDesktop = desktop_name
    process = ProcessInfo()
    # UE's Windows command parser expects quoted path values after '='.
    command = ct.create_unicode_buffer(
        f'"{executable}" -windowed -ResX=1280 -ResY=720 -ForceRes -NoSplash -NoSound '
        f'-NoScreenMessages -UserDir="{profile}" -RallyInputCapture="{capture_dir}"')
    checked(create_process(str(executable), command, None, None, False, 0, None,
                           str(executable.parent), ct.byref(startup), ct.byref(process)))
    close(process.thread)
    return process


class GameWindow:
    def __init__(self, desktop, process):
        self.process = process
        self.handle = None

        @desktop_callback
        def inspect(handle, _):
            pid = wt.DWORD()
            window_pid(handle, ct.byref(pid))
            if pid.value == process.pid:
                name = ct.create_unicode_buffer(128)
                window_class(handle, name, len(name))
                rect = wt.RECT()
                if (name.value == "UnrealWindow" and client_rect(handle, ct.byref(rect)) and
                        rect.right >= 600 and rect.bottom >= 350):
                    self.handle = handle
                    return False
            return True

        end = time.monotonic() + 60
        while time.monotonic() < end:
            self.check_alive()
            enum_windows(desktop, inspect, 0)
            if self.handle:
                return
            time.sleep(0.15)
        raise TimeoutError("No sizeable UnrealWindow owned by the packaged game appeared")

    def check_alive(self):
        if wait(self.process.process, 0) != 0x102:
            code = wt.DWORD()
            checked(get_exit(self.process.process, ct.byref(code)))
            raise RuntimeError(f"The packaged game exited early (0x{code.value:08X})")

    def message(self, kind, key, data):
        self.check_alive()
        pid = wt.DWORD()
        window_pid(self.handle, ct.byref(pid))
        if pid.value != self.process.pid:
            raise RuntimeError("Game window owner changed")
        checked(post(self.handle, kind, key, data))

    def key(self, vk):
        bits = (scan_code(vk, 0) << 16) | 1
        self.message(0x100, vk, bits)
        time.sleep(0.08)
        self.message(0x101, vk, bits | (3 << 30))

    def center_point(self, dx=0, dy=0):
        rect = wt.RECT()
        checked(client_rect(self.handle, ct.byref(rect)))
        return (rect.right // 2 + dx) | ((rect.bottom // 2 + dy) << 16)

    def click(self, right=False):
        center = self.center_point()
        self.message(0x204 if right else 0x201, 2 if right else 1, center)
        time.sleep(0.08)
        self.message(0x205 if right else 0x202, 0, center)


def event_lines(folder):
    try:
        return (folder / "input-events.txt").read_text("utf-8").splitlines()
    except (FileNotFoundError, PermissionError):
        return []


def await_event(target, folder, event):
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        target.check_alive()
        if event in event_lines(folder):
            return
        time.sleep(0.009)
    raise TimeoutError(f"Game did not report {event!r}; observed {event_lines(folder)[-12:]}")


def first_return(target, folder, steps):
    await_event(target, folder, "swing-cue")
    time.sleep(0.045)
    target.click()
    await_event(target, folder, "paddle-contact")
    await_event(target, folder, "legal-return")
    steps.append({"action": "left click on first swing cue", "events": ["paddle-contact", "legal-return"]})
    print("First ball: native left click -> paddle contact -> legal return", flush=True)


def check_mouse_axes(target, folder):
    before = len(event_lines(folder))
    for dx, dy in ((0, 0), (12, 5), (22, 10), (28, 15)):
        target.message(0x200, 0, target.center_point(dx, dy))
        time.sleep(0.05)
    time.sleep(0.1)
    return sorted({e for e in event_lines(folder)[before:] if e in ("axis-y", "axis-z")})


def inspect_frame(path, screen):
    data = path.read_bytes()
    if not data.startswith(b"\x89PNG\r\n\x1a\n") or data[-8:-4] != b"IEND":
        raise ValueError("Screenshot is incomplete")
    width = int.from_bytes(data[16:20], "big")
    height = int.from_bytes(data[20:24], "big")
    scale = min(width / 1280, height / 720)
    if scale <= 0:
        raise ValueError("Screenshot has zero area")
    vw, vh = width / scale, height / scale
    # These aqua fills are visible HUD elements, sampled away from text.
    probes = {
        "welcome": (vw * 0.0375 + 250, (vh - 594) / 2 + 543),
        "workshop": (vw * 0.0375 + 206, (vh - 592) / 2 + 567),
        "playing": (50, 25),
        "paused": ((vw - 420) / 2 + 164, (vh - 277) / 2 + 230),
    }
    x, y = probes[screen]
    image = pointer()
    if open_image(str(path), ct.byref(image)) != 0:
        raise ValueError("Could not decode the captured image")
    try:
        def pixel(px, py):
            color = wt.DWORD()
            if get_pixel(image, round(px * scale), round(py * scale), ct.byref(color)) != 0:
                raise ValueError("Could not sample a HUD pixel")
            return tuple((color.value >> shift) & 255 for shift in (16, 8, 0))

        colors = [pixel(x + dx, y) for dx in (-3, 0, 3)]
        if not any(g > 140 and g - r > 35 and b - r > 20 for r, g, b in colors):
            raise ValueError(f"Expected the {screen} aqua HUD marker at {(x, y)}, found {colors}")
        result = {"file": path.name, "size": [width, height], "hud_rgb": colors[1],
                  "sha256": hashlib.sha256(data).hexdigest()}
        if screen == "playing":
            # The bottom-right panel labels the actual stroke mode, independent
            # of ball animation. Compare this crop across the native right click.
            def glyphs(x0, y0, x1, y1):
                pixels = bytes(min(pixel(px, py)) > 145
                               for py in range(round(y0), round(y1), 2)
                               for px in range(round(x0), round(x1), 2))
                return hashlib.sha256(pixels).hexdigest()
            result["stroke_label"] = glyphs(vw - 152, vh - 58, vw - 39, vh - 32)
            result["score_label"] = glyphs(38, 51, 153, 100)
        return result
    finally:
        close_image(image)


def observe(window, folder, index, screen, action, steps):
    path = folder / f"{index:02}-{screen}.png"
    end = time.monotonic() + (65 if index == 1 else 20)
    detail = "No capture arrived"
    while time.monotonic() < end:
        window.check_alive()
        if path.is_file():
            try:
                result = inspect_frame(path, screen)
                result.update(screen=screen, action=action)
                steps.append(result)
                print(f"{index:02} {action} -> {screen} ({path.name})", flush=True)
                return result
            except (ValueError, OSError) as error:
                detail = str(error)
        time.sleep(0.15)
    raise TimeoutError(f"{action} -> {screen}: {detail}")


def run(executable, folder, report):
    name = "RallyLab-Input-" + uuid.uuid4().hex
    original = checked(get_desktop(current_thread()))
    desktop = checked(create_desktop(name, None, None, 0, 0x1ff, None))
    token = ct.c_size_t()
    process = None
    try:
        checked(set_desktop(desktop))
        if gdip_start(ct.byref(token), ct.byref(GraphicsStartup(1, None, False, False)), None):
            raise RuntimeError("Unable to initialize the Windows PNG decoder")
        with tempfile.TemporaryDirectory(prefix="RallyLab-Input-") as profile:
            process = launch(executable, folder, profile, name)
            report["pid"] = process.pid
            try:
                target = GameWindow(desktop, process)
                steps = report["steps"]
                observe(target, folder, 1, "welcome", "launch", steps)
                target.key(0x0D)
                playing = observe(target, folder, 2, "playing", "Enter", steps)
                first_return(target, folder, steps)
                # Captured UE viewports normally use raw input. Posted motion
                # cannot synthesize device-level raw input on a private desktop.
                # Record precisely which axes actually moved the paddle.
                report["observed_mouse_axes"] = check_mouse_axes(target, folder)
                target.click(right=True)
                target.key(0x09)
                observe(target, folder, 3, "workshop", "right click, Tab", steps)
                target.key(0x09)
                changed = observe(target, folder, 4, "playing", "Tab", steps)
                if changed["stroke_label"] == playing["stroke_label"]:
                    raise RuntimeError("Right click did not change the visible stroke label")
                if changed["score_label"] == playing["score_label"]:
                    raise RuntimeError("A legal left-click return did not update the visible score")
                target.key(ord("P"))
                observe(target, folder, 5, "paused", "P", steps)
                target.key(ord("P"))
                observe(target, folder, 6, "playing", "P", steps)
                target.key(ord("P"))
                observe(target, folder, 7, "paused", "P", steps)
                target.key(ord("X"))
                if wait(process.process, 12000) != 0:
                    raise TimeoutError("X did not exit the paused game")
                steps.append({"screen": "closed", "action": "X"})
                report["passed"] = True
            finally:
                if wait(process.process, 0) == 0x102:
                    terminate(process.process, 1)
                    wait(process.process, 5000)
                close(process.process)
                if not report["passed"]:
                    for pattern in ("*.log", "CrashContext.runtime-xml"):
                        for file in Path(profile).rglob(pattern):
                            shutil.copyfile(file, folder / file.name)
    finally:
        if token.value:
            gdip_stop(token)
        set_desktop(original)
        close_desktop(desktop)


def main():
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=root / "Builds/Windows/RallyLab/Binaries"
                        / "Win64/RallyLab-Win64-Shipping.exe")
    parser.add_argument("--output", type=Path, help="A new directory for PNGs and the result JSON")
    args = parser.parse_args()
    executable = args.exe.resolve(strict=True)
    if executable.parent.name.lower() != "win64" or executable.suffix.lower() != ".exe":
        parser.error("--exe must name the game binary under Binaries/Win64")
    folder = (args.output or root / "Saved/Playtests" /
              datetime.now().strftime("%Y%m%d-%H%M%S-%f")).resolve()
    folder.mkdir(parents=True, exist_ok=False)
    report = {"passed": False, "executable": str(executable), "steps": []}
    try:
        run(executable, folder, report)
    except (OSError, RuntimeError, ValueError) as error:
        report["error"] = str(error)
        print(f"FAIL: {error}", flush=True)
    finally:
        (folder / "result.json").write_text(json.dumps(report, ensure_ascii=False, indent=2),
                                            encoding="utf-8")
        print(f"Evidence: {folder}", flush=True)
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
