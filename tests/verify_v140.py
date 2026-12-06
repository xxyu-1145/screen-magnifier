import _test_profile  # noqa: F401  (must run before resolving APPDATA)

"""Isolated live-desktop acceptance for the v1.4.0 interactions."""
import argparse
import ctypes
import ctypes.wintypes as wt
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path
from typing import NamedTuple

ROOT = Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / "magnifier.exe"
CONFIG = Path(os.environ["APPDATA"]) / "Magnifier" / "config.json"
u = ctypes.WinDLL("user32", use_last_error=True)
k = ctypes.WinDLL("kernel32", use_last_error=True)
u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))

WS_OVERLAPPEDWINDOW = 0x00CF0000
WS_VISIBLE = 0x10000000
WS_CHILD = 0x40000000
WS_TABSTOP = 0x00010000
ES_MULTILINE = 0x0004
ES_AUTOVSCROLL = 0x0040
ES_WANTRETURN = 0x1000
EM_SETSEL = 0x00B1
WM_CHAR = 0x0102
WM_CLOSE = 0x0010
WM_MOUSEWHEEL = 0x020A
WM_XBUTTONDOWN = 0x020B
BM_CLICK = 0x00F5
BN_CLICKED = 0
SW_SHOW = 5
HWND_TOPMOST = ctypes.c_void_p(-1).value
SWP_NOMOVE = 0x0002
SWP_NOSIZE = 0x0001
MOD_NOREPEAT = 0x4000
ERROR_HOTKEY_ALREADY_REGISTERED = 1409
WM_HOTKEY = 0x0312
HOTKEY_BASE = 0x4000
HOLD_ACTION = 24
HOLD_VK = 0x87  # F24 is normally unclaimed and has no built-in desktop action.
ID_START_STOP = 1301
ID_FOLLOW_CURSOR = 1204
ID_FOLLOW_FOCUS = 1209
ID_HOLD_PEEK = 1124
ID_WHEEL_KEEP_SIZE = 1233
ID_HOTKEYS_TOGGLE = 1251
ID_STATUS = 1400
ID_STRICT = 1201
ID_RESTORE_DEFAULTS = 1304
ID_CLOSE_TO_TRAY = 1234
ID_PASS_THROUGH_STATUS = 1235

u.GetWindowThreadProcessId.argtypes = [wt.HWND, ctypes.POINTER(wt.DWORD)]
u.GetWindowThreadProcessId.restype = wt.DWORD
u.GetDlgCtrlID.argtypes = [wt.HWND]
u.GetDlgCtrlID.restype = ctypes.c_int
u.GetDlgItem.argtypes = [wt.HWND, ctypes.c_int]
u.GetDlgItem.restype = wt.HWND
u.SendMessageW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM]
u.SendMessageW.restype = ctypes.c_ssize_t
u.GetWindowTextW.argtypes = [wt.HWND, wt.LPWSTR, ctypes.c_int]
u.GetWindowTextW.restype = ctypes.c_int
u.GetClassNameW.argtypes = [wt.HWND, wt.LPWSTR, ctypes.c_int]
u.GetClassNameW.restype = ctypes.c_int
u.GetWindowRect.argtypes = [wt.HWND, ctypes.POINTER(wt.RECT)]
u.GetWindowRect.restype = wt.BOOL
u.ClientToScreen.argtypes = [wt.HWND, ctypes.POINTER(wt.POINT)]
u.ClientToScreen.restype = wt.BOOL
u.AttachThreadInput.argtypes = [wt.DWORD, wt.DWORD, wt.BOOL]
u.SetForegroundWindow.argtypes = [wt.HWND]
u.SetForegroundWindow.restype = wt.BOOL
u.GetForegroundWindow.restype = wt.HWND
u.SetFocus.argtypes = [wt.HWND]
u.SetFocus.restype = wt.HWND
u.SetCursorPos.argtypes = [ctypes.c_int, ctypes.c_int]
u.SetCursorPos.restype = wt.BOOL
u.GetCursorPos.argtypes = [ctypes.POINTER(wt.POINT)]
u.GetCursorPos.restype = wt.BOOL
u.CreateWindowExW.argtypes = [wt.DWORD, wt.LPCWSTR, wt.LPCWSTR, wt.DWORD,
                               ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                               wt.HWND, wt.HMENU, wt.HINSTANCE, wt.LPVOID]
u.CreateWindowExW.restype = wt.HWND
u.IsWindowVisible.argtypes = [wt.HWND]
u.IsWindowVisible.restype = wt.BOOL
u.SetWindowPos.argtypes = [wt.HWND, wt.HWND, ctypes.c_int, ctypes.c_int,
                           ctypes.c_int, ctypes.c_int, wt.UINT]
u.SetWindowPos.restype = wt.BOOL
u.ShowWindow.argtypes = [wt.HWND, ctypes.c_int]
u.UpdateWindow.argtypes = [wt.HWND]
u.DestroyWindow.argtypes = [wt.HWND]
u.PostMessageW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM]
u.PostThreadMessageW.argtypes = [wt.DWORD, wt.UINT, wt.WPARAM, wt.LPARAM]
u.GetMessageW.argtypes = [ctypes.POINTER(wt.MSG), wt.HWND, wt.UINT, wt.UINT]
u.GetMessageW.restype = wt.BOOL
u.TranslateMessage.argtypes = [ctypes.POINTER(wt.MSG)]
u.DispatchMessageW.argtypes = [ctypes.POINTER(wt.MSG)]
u.UnregisterHotKey.argtypes = [wt.HWND, ctypes.c_int]
u.keybd_event.argtypes = [wt.BYTE, wt.BYTE, wt.DWORD, ctypes.c_size_t]
u.mouse_event.argtypes = [wt.DWORD, wt.DWORD, wt.DWORD, wt.DWORD, ctypes.c_size_t]
u.RegisterHotKey.argtypes = [wt.HWND, ctypes.c_int, wt.UINT, wt.UINT]
u.EnumWindows.argtypes = [ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM), wt.LPARAM]
u.NotifyWinEvent.argtypes = [wt.DWORD, wt.HWND, wt.LONG, wt.LONG]
u.GetDesktopWindow.restype = wt.HWND
u.GetPropW.argtypes = [wt.HWND, wt.LPCWSTR]
u.GetPropW.restype = wt.HANDLE
u.ScreenToClient.argtypes = [wt.HWND, ctypes.POINTER(wt.POINT)]
k.GetCurrentThreadId.restype = wt.DWORD
k.GetModuleHandleW.argtypes = [wt.LPCWSTR]
k.GetModuleHandleW.restype = wt.HMODULE


class GUIThreadInfo(ctypes.Structure):
    _fields_ = [
        ("cbSize", wt.DWORD), ("flags", wt.DWORD),
        ("hwndActive", wt.HWND), ("hwndFocus", wt.HWND),
        ("hwndCapture", wt.HWND), ("hwndMenuOwner", wt.HWND),
        ("hwndMoveSize", wt.HWND), ("hwndCaret", wt.HWND),
        ("rcCaret", wt.RECT),
    ]


u.GetGUIThreadInfo.argtypes = [wt.DWORD, ctypes.POINTER(GUIThreadInfo)]
u.GetGUIThreadInfo.restype = wt.BOOL


def child_ids(hwnd: int) -> set[int]:
    ids: set[int] = set()
    callback_t = ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)

    @callback_t
    def visit(child, _):
        ids.add(u.GetDlgCtrlID(child))
        return True

    u.EnumChildWindows(hwnd, visit, 0)
    return ids


def own_window(pid: int, wanted_class: str) -> int:
    found = 0
    callback_t = ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)

    @callback_t
    def visit(hwnd, _):
        nonlocal found
        owner = wt.DWORD()
        u.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid:
            name = ctypes.create_unicode_buffer(128)
            u.GetClassNameW(hwnd, name, len(name))
            if name.value == wanted_class:
                found = hwnd
        return True

    u.EnumWindows(visit, 0)
    return found


def own_control(hwnd: int, ident: int) -> int:
    return int(u.GetDlgItem(hwnd, ident) or 0)


def text(hwnd: int) -> str:
    buffer = ctypes.create_unicode_buffer(4096)
    u.GetWindowTextW(hwnd, buffer, len(buffer))
    return buffer.value


def edit_text(hwnd: int) -> str:
    # GetWindowText cannot read another process's EDIT contents.
    buffer = ctypes.create_unicode_buffer(512)
    u.SendMessageW(hwnd, 0x000D, len(buffer), ctypes.cast(buffer, ctypes.c_void_p).value)
    return buffer.value


def press_control(hwnd: int, ident: int) -> bool:
    control = own_control(hwnd, ident)
    if not control:
        return False
    u.SendMessageW(control, BM_CLICK, 0, 0)
    time.sleep(0.15)
    return True


class TrackSample(NamedTuple):
    source: str
    x: int
    y: int
    focus_thread: int
    focus_hooks: int
    focus_events: int
    focus_samples: int
    focus_scheduled: int
    focus_timer_fired: int
    input_thread: int
    ll_hook: bool
    peek_held: bool
    key_events: int
    peek_presses: int
    peek_poll_releases: int
    peek_input_releases: int


def parse_track_status(status: str) -> TrackSample | None:
    match = re.search(
        r"\[track=(fixed|mouse|focus):(-?\d+),(-?\d+) "
        r"focus_thread=(\d+) focus_hooks=(\d+) focus_events=(\d+) "
        r"focus_samples=(\d+) focus_scheduled=(\d+) focus_timer_fired=(\d+) "
        r"input_thread=(\d+) ll_hook=(\d+) peek_held=(\d+) key_events=(\d+) "
        r"peek_presses=(\d+) peek_poll_releases=(\d+) peek_input_releases=(\d+)\]",
        status,
    )
    if not match:
        return None
    values = [int(match.group(i)) for i in range(2, 11)]
    return TrackSample(
        match.group(1), *values, bool(int(match.group(11))), bool(int(match.group(12))),
        *(int(match.group(i)) for i in range(13, 17)),
    )


def app_track(hwnd: int) -> TrackSample | None:
    return parse_track_status(text(own_control(hwnd, ID_STATUS)))


def wait_app_track(hwnd: int, timeout: float = 2.0) -> TrackSample | None:
    deadline = time.monotonic() + timeout
    sample = None
    while time.monotonic() < deadline:
        sample = app_track(hwnd)
        if sample:
            return sample
        time.sleep(0.05)
    return sample


def wait_track(hwnd: int, source: str, expected: tuple[int, int] | None = None,
               timeout: float = 4.0, tolerance: int = 3) -> tuple[bool, str]:
    deadline = time.monotonic() + timeout
    last = ""
    while time.monotonic() < deadline:
        last = text(own_control(hwnd, ID_STATUS))
        sample = app_track(hwnd)
        if sample and sample.source == source:
            if expected is None or (abs(sample.x - expected[0]) <= tolerance and
                                    abs(sample.y - expected[1]) <= tolerance):
                return True, last
        time.sleep(0.1)
    return False, last


def wait_window_visibility(hwnd: int, visible: bool, timeout: float = 2.0) -> bool:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if bool(u.IsWindowVisible(hwnd)) == visible:
            return True
        time.sleep(0.02)
    return bool(u.IsWindowVisible(hwnd)) == visible


def caret_center(root: int) -> tuple[int, int] | None:
    owner = wt.DWORD()
    tid = u.GetWindowThreadProcessId(root, ctypes.byref(owner))
    info = GUIThreadInfo()
    info.cbSize = ctypes.sizeof(info)
    if not u.GetGUIThreadInfo(tid, ctypes.byref(info)) or not info.hwndCaret:
        return None
    points = [wt.POINT(info.rcCaret.left, info.rcCaret.top),
              wt.POINT(info.rcCaret.right, info.rcCaret.bottom)]
    if not all(u.ClientToScreen(info.hwndCaret, ctypes.byref(point)) for point in points):
        return None
    return ((points[0].x + points[1].x) // 2, (points[0].y + points[1].y) // 2)


def focus_client(result_path: Path) -> int:
    root = u.CreateWindowExW(0, "STATIC", "Magnifier focus tracker test client",
                             WS_OVERLAPPEDWINDOW, 120, 120, 650, 430, None, None,
                             k.GetModuleHandleW(None), None)
    if not root:
        return 2
    edit = u.CreateWindowExW(0x00000200, "EDIT",
                             "first line\r\nsecond editable line\r\nthird line",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE |
                             ES_AUTOVSCROLL | ES_WANTRETURN | 0x10000000,
                             24, 32, 590, 230, root, ctypes.c_void_p(201),
                             k.GetModuleHandleW(None), None)
    button_a = u.CreateWindowExW(0, "BUTTON", "First focus button",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP, 24, 300, 220, 42,
                                 root, ctypes.c_void_p(202), k.GetModuleHandleW(None), None)
    button_b = u.CreateWindowExW(0, "BUTTON", "Second focus button",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP, 270, 300, 220, 42,
                                 root, ctypes.c_void_p(203), k.GetModuleHandleW(None), None)
    if not all((edit, button_a, button_b)):
        u.DestroyWindow(root)
        return 3
    u.SetWindowPos(root, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE)
    u.ShowWindow(root, SW_SHOW)
    u.UpdateWindow(root)
    result_path.write_text(json.dumps({
        "root": int(root), "edit": int(edit),
        "button_a": int(button_a), "button_b": int(button_b),
    }), encoding="utf-8")
    msg = wt.MSG()
    while u.GetMessageW(ctypes.byref(msg), None, 0, 0) > 0:
        u.TranslateMessage(ctypes.byref(msg))
        u.DispatchMessageW(ctypes.byref(msg))
    return 0


def activate(hwnd: int, control: int) -> None:
    rect = wt.RECT()
    u.GetWindowRect(control, ctypes.byref(rect))
    x, y = (rect.left + rect.right) // 2, (rect.top + rect.bottom) // 2
    u.SetCursorPos(x, y)
    u.mouse_event(0x0002, 0, 0, 0, 0)
    u.mouse_event(0x0004, 0, 0, 0, 0)
    time.sleep(0.15)
    owner = wt.DWORD()
    target_tid = u.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
    current_tid = k.GetCurrentThreadId()
    u.AttachThreadInput(current_tid, target_tid, True)
    u.SetForegroundWindow(hwnd)
    u.SetFocus(control)
    u.AttachThreadInput(current_tid, target_tid, False)
    time.sleep(0.2)


def click_control(hwnd: int, ident: int) -> bool:
    control = own_control(hwnd, ident)
    if not control:
        return False
    rect = wt.RECT()
    if not u.GetWindowRect(control, ctypes.byref(rect)):
        return False
    u.SetCursorPos((rect.left + rect.right) // 2, (rect.top + rect.bottom) // 2)
    u.mouse_event(0x0002, 0, 0, 0, 0)
    u.mouse_event(0x0004, 0, 0, 0, 0)
    time.sleep(0.15)
    return True


def recorded_side_binding(hwnd: int, button: int) -> bool:
    toggle = own_control(hwnd, ID_HOTKEYS_TOGGLE)
    if not toggle:
        return False
    activate(hwnd, toggle)
    field = own_control(hwnd, ID_HOLD_PEEK)
    if not field or not u.IsWindowVisible(field):
        return False
    activate(hwnd, field)
    # The settings edit subclass consumes real WM_XBUTTONDOWN while capture is
    # armed. Dispatch to that edit so the test covers its actual message path.
    u.SendMessageW(field, WM_XBUTTONDOWN, button << 16, 0)
    expected_vk = 0x05 if button == 1 else 0x06
    deadline = time.monotonic() + 3
    while time.monotonic() < deadline:
        try:
            saved = json.loads(CONFIG.read_text(encoding="utf-8"))
            if saved.get("hotkeys", {}).get("hold_to_peek") == [0, expected_vk]:
                return True
        except (OSError, json.JSONDecodeError):
            pass
        time.sleep(0.05)
    return False


def exercise_side_peek(exe: Path, button: int, capture: bool) -> tuple[bool, str]:
    vk = 0x05 if button == 1 else 0x06
    write_config(strict=False, hold_vk=0 if capture else vk, follow_focus=False)
    proc, settings, overlay = open_app(exe)
    try:
        bound = recorded_side_binding(settings, button) if capture else True
        before = json.loads(CONFIG.read_text(encoding="utf-8"))
        baseline = wait_app_track(settings)
        if baseline is None:
            return False, (f"diagnostic counters unavailable before mouse press; hotkey drawer="
                           f"{bool(own_control(settings, ID_HOTKEYS_TOGGLE))}")
        u.mouse_event(0x0080, 0, 0, button, 0)  # MOUSEEVENTF_XDOWN / Mouse4 or Mouse5
        opened = wait_window_visibility(overlay, True, timeout=1.5)
        time.sleep(0.40)
        held = app_track(settings)
        visible_during_hold = bool(u.IsWindowVisible(overlay))
        held_ok = bool(held and baseline and held.peek_held and
                       held.peek_presses >= baseline.peek_presses + 1 and
                       held.peek_poll_releases == baseline.peek_poll_releases and
                       held.peek_poll_releases == 0 and
                       held.peek_input_releases == baseline.peek_input_releases and
                       visible_during_hold)
        u.mouse_event(0x0100, 0, 0, button, 0)  # MOUSEEVENTF_XUP
        deadline = time.monotonic() + 2
        released = None
        while time.monotonic() < deadline:
            released = app_track(settings)
            if released and released.peek_input_releases >= baseline.peek_input_releases + 1:
                break
            time.sleep(0.03)
        closed = wait_window_visibility(overlay, False, timeout=2)
        after = json.loads(CONFIG.read_text(encoding="utf-8"))
        persistent_keys = ("follow_cursor", "selection_bounds_px", "selection_slots",
                           "selection_slot", "output_position_px", "output_position_auto")
        unchanged = all(before.get(key) == after.get(key) for key in persistent_keys)
        release_ok = bool(released and released.peek_input_releases == baseline.peek_input_releases + 1 and
                          released.peek_poll_releases == 0 and closed)
        label = "Mouse4/XBUTTON1" if button == 1 else "Mouse5/XBUTTON2"
        route = "settings capture/save" if capture else "cold-start config"
        ok = bound and opened and held_ok and release_ok and unchanged
        return ok, (f"{label} {route}: bound={bound}, opened={opened}, visible>=0.40s={visible_during_hold}, "
                    f"held={held}, released={released}, closed={closed}, config_unchanged={unchanged}")
    finally:
        stop_app(proc)


def exercise_single_key_capture(exe: Path) -> tuple[bool, str]:
    write_config(strict=False, hold_vk=0, follow_focus=False)
    proc, settings, overlay = open_app(exe)
    try:
        drawer = own_control(settings, ID_HOTKEYS_TOGGLE)
        field = own_control(settings, 1100)
        if not drawer or not field:
            return False, f"hotkey drawer={bool(drawer)}, first field={bool(field)}"
        activate(settings, drawer)
        if not u.IsWindowVisible(field):
            return False, "hotkey drawer did not reveal the first chord field"
        activate(settings, field)
        u.keybd_event(ord("A"), 0, 0, 0)
        u.keybd_event(ord("A"), 0, 2, 0)
        deadline = time.monotonic() + 2
        dialog = 0
        while time.monotonic() < deadline:
            dialog = own_window(proc.pid, "#32770")
            if dialog:
                break
            time.sleep(0.03)
        title = text(dialog) if dialog else ""
        warning_visible = bool(dialog and ("single-key" in title.lower() or "单键" in title))
        if dialog:
            yes = own_control(dialog, 6)  # IDYES
            if yes:
                u.SendMessageW(yes, BM_CLICK, 0, 0)
            else:
                u.SendMessageW(dialog, 0x0111, 6, 0)  # WM_COMMAND / IDYES
        deadline = time.monotonic() + 3
        persisted = False
        while time.monotonic() < deadline:
            try:
                saved = json.loads(CONFIG.read_text(encoding="utf-8"))
                persisted = any(value == [0, ord("A")]
                                for value in saved.get("hotkeys", {}).values())
                if persisted:
                    break
            except (OSError, json.JSONDecodeError):
                pass
            time.sleep(0.05)
        stop_app(proc)
        proc, settings, overlay = open_app(exe)
        u.keybd_event(ord("A"), 0, 0, 0)
        u.keybd_event(ord("A"), 0, 2, 0)
        fired = wait_window_visibility(overlay, True, timeout=1.5)
        return warning_visible and persisted and fired, (
            f"warning_before_bind={warning_visible}, title={title!r}, persisted={persisted}, "
            f"global_single_key_fired={fired}")
    finally:
        stop_app(proc)


def exercise_wheel_zoom_size(exe: Path, keep_size: bool) -> tuple[bool, str]:
    write_config(strict=False, hold_vk=0, follow_focus=False, wheel_keep_size=keep_size)
    config = json.loads(CONFIG.read_text(encoding="utf-8"))
    config["selection_bounds_px"] = [0, 0, 160, 120]
    config["output_size_px"] = [640, 480]
    config["factor_q16"] = 262144
    CONFIG.write_text(json.dumps(config), encoding="utf-8")
    proc, settings, overlay = open_app(exe)
    try:
        exposed = bool(own_control(settings, ID_WHEEL_KEEP_SIZE))
        persisted = json.loads(CONFIG.read_text(encoding="utf-8")).get(
            "wheel_zoom_keep_window_size") is keep_size
        press_control(settings, ID_START_STOP)
        before = wt.RECT()
        u.GetWindowRect(overlay, ctypes.byref(before))
        start_factor = json.loads(CONFIG.read_text(encoding="utf-8")).get("factor_q16")
        u.SendMessageW(overlay, WM_MOUSEWHEEL, ctypes.c_size_t(120 << 16).value, 0)
        deadline = time.monotonic() + 3
        factor_changed = False
        while time.monotonic() < deadline:
            saved = json.loads(CONFIG.read_text(encoding="utf-8"))
            if saved.get("factor_q16") != start_factor:
                factor_changed = True
                break
            time.sleep(0.05)
        after = wt.RECT()
        u.GetWindowRect(overlay, ctypes.byref(after))
        before_size = (before.right - before.left, before.bottom - before.top)
        after_size = (after.right - after.left, after.bottom - after.top)
        size_unchanged = before_size == after_size
        size_changed = before_size != after_size
        expected = size_unchanged if keep_size else size_changed
        return exposed and persisted and factor_changed and expected, (
            f"option_visible={exposed}, persisted={persisted}, factor_changed={factor_changed}, "
            f"keep_size={keep_size}, before={before_size}, after={after_size}")
    finally:
        stop_app(proc)


def send_chord(*keys: int) -> None:
    for key in keys:
        u.keybd_event(key, 0, 0, 0)
    time.sleep(0.04)
    for key in reversed(keys):
        u.keybd_event(key, 0, 2, 0)


def exercise_single_key_decline(exe: Path, escape: bool) -> tuple[bool, str]:
    """Declining must disarm capture and resume the original global chord."""
    write_config(strict=False, hold_vk=0, follow_focus=False)
    proc, settings, overlay = open_app(exe)
    try:
        from verify_v121 import activate_settings
        if not activate_settings(settings):
            return False, 'could not activate settings for decline regression'
        activate(settings, own_control(settings, ID_HOTKEYS_TOGGLE))
        field = own_control(settings, 1100)
        original = edit_text(field)
        before = json.loads(CONFIG.read_text(encoding='utf-8'))['hotkeys']
        activate(settings, field)
        send_chord(ord('J'))
        deadline = time.monotonic() + 2
        dialog = 0
        while time.monotonic() < deadline and not dialog:
            dialog = own_window(proc.pid, '#32770')
            time.sleep(0.03)
        if not dialog:
            return False, 'single-key warning did not appear'
        escape_kept_open = True
        if escape:
            u.SetForegroundWindow(dialog)
            send_chord(0x1B)
            time.sleep(0.2)
            # Native MB_YESNO has no Cancel action: Esc leaves it open.
            escape_kept_open = bool(own_window(proc.pid, '#32770'))
        u.SendMessageW(own_control(dialog, 7), BM_CLICK, 0, 0)  # IDNO
        time.sleep(0.25)
        dismissed = not bool(own_window(proc.pid, '#32770'))
        label = edit_text(field)
        after = json.loads(CONFIG.read_text(encoding='utf-8'))['hotkeys']
        send_chord(0x11, 0x12, ord('M'))
        fired = wait_window_visibility(overlay, True, timeout=2)
        return dismissed and escape_kept_open and before == after and bool(original) and label == original and fired, (
            f'dismissed={dismissed}, binding_unchanged={before == after}, '
            f'label={original!r}->{label!r}, original_global_hotkey_fired={fired}, '
            f'native_yesno_esc_kept_open={escape_kept_open}')
    finally:
        stop_app(proc)


def wait_focus_thread(settings: int, expected: int, timeout: float = 3) -> TrackSample | None:
    deadline = time.monotonic() + timeout
    sample = None
    while time.monotonic() < deadline:
        sample = app_track(settings)
        if (sample and sample.focus_thread == expected and
                (sample.focus_hooks > 0 if expected else sample.focus_hooks == 0)):
            return sample
        time.sleep(0.05)
    return sample


def exercise_focus_lifecycle(exe: Path, action: str) -> tuple[bool, str]:
    """All explicit fixed-region/default paths must synchronously stop focus."""
    write_config(strict=False, hold_vk=HOLD_VK, follow_focus=True)
    proc, settings, overlay = open_app(exe)
    try:
        if action == 'restore during peek':
            send_down = True
            u.keybd_event(HOLD_VK, 0, 0, 0)
            opened = wait_window_visibility(overlay, True)
            wait_track(settings, 'mouse', timeout=2)
            time.sleep(0.6)
        else:
            send_down = False
            press_control(settings, ID_START_STOP)
            opened = bool(u.IsWindowVisible(overlay))
        before = wait_focus_thread(settings, 1 if not send_down else 0)
        if action.startswith('restore'):
            press_control(settings, ID_RESTORE_DEFAULTS)
        elif action == 'recall fixed slot':
            press_control(settings, 1051)
        elif action == 'reset fixed selection':
            send_chord(0x11, 0x12, ord('R'))
        after = wait_focus_thread(settings, 0)
        saved = json.loads(CONFIG.read_text(encoding='utf-8'))
        stopped = bool(after and after.focus_thread == 0 and after.focus_hooks == 0)
        fixed = bool(after and after.source == 'fixed')
        before_ok = bool(before and before.focus_thread == (0 if send_down else 1) and
                         (before.peek_held if send_down else before.focus_hooks > 0))
        off_after_defaults = not bool(u.IsWindowVisible(overlay)) if send_down else True
        ok = (opened and before_ok and stopped and fixed and
              saved.get('follow_focus') is False and off_after_defaults)
        return ok, (f'before={before}, after={after}, follow_focus={saved.get("follow_focus")}, '
                    f'peek_restored_off={off_after_defaults}')
    finally:
        u.keybd_event(HOLD_VK, 0, 2, 0)
        stop_app(proc)


def exercise_wheel_then_hotkey(exe: Path) -> tuple[bool, str]:
    """A preserved 400x300@8x lens must grow to 500x375@10x."""
    write_config(strict=False, hold_vk=0, follow_focus=False, wheel_keep_size=True)
    saved = json.loads(CONFIG.read_text(encoding='utf-8'))
    saved.update(follow_cursor=True, follow_cursor_floating=True,
                 factor_q16=4 * 65536, output_size_px=[400, 300])
    CONFIG.write_text(json.dumps(saved), encoding='utf-8')
    proc, settings, overlay = open_app(exe)
    def size():
        rect = wt.RECT()
        u.GetWindowRect(overlay, ctypes.byref(rect))
        return rect.right - rect.left, rect.bottom - rect.top
    try:
        press_control(settings, ID_START_STOP)
        before = size()
        u.SendMessageW(overlay, WM_MOUSEWHEEL, ctypes.c_size_t(360 << 16).value, 0)
        deadline = time.monotonic() + 3
        while time.monotonic() < deadline:
            if json.loads(CONFIG.read_text(encoding='utf-8')).get('factor_q16') == 8 * 65536:
                break
            time.sleep(0.05)
        wheel_factor = json.loads(CONFIG.read_text(encoding='utf-8')).get('factor_q16')
        after_wheel = size()
        send_chord(0x11, 0x12, 0xBB)  # Ctrl+Alt+= / ZoomIn
        deadline = time.monotonic() + 3
        while time.monotonic() < deadline:
            if json.loads(CONFIG.read_text(encoding='utf-8')).get('factor_q16') == 10 * 65536:
                break
            time.sleep(0.05)
        after_factor = json.loads(CONFIG.read_text(encoding='utf-8')).get('factor_q16')
        after_key = size()
        return (before == after_wheel == (400, 300) and after_key == (500, 375) and
                wheel_factor == 8 * 65536 and after_factor == 10 * 65536), (
            f'factor=4->{wheel_factor / 65536:g}->{after_factor / 65536:g}, '
            f'size={before}->{after_wheel}->{after_key}, expected=(500, 375)')
    finally:
        stop_app(proc)


def write_config(strict: bool, hold_vk: int, *, follow_focus: bool = True,
                 wheel_keep_size: bool = False) -> None:
    CONFIG.parent.mkdir(parents=True, exist_ok=True)
    CONFIG.write_text(json.dumps({
        "version": 1, "follow_cursor": False, "follow_focus": follow_focus,
        "start_minimized_to_tray": False,
        "strict_compat_mode": strict,
        "wheel_zoom_keep_window_size": wheel_keep_size,
        "hotkeys": {"hold_to_peek": [0, hold_vk]},
    }), encoding="utf-8")


def open_app(exe: Path) -> tuple[subprocess.Popen, int, int]:
    env = os.environ.copy()
    env["MAG_DIAG"] = "1"
    proc = subprocess.Popen([str(exe)], env=env, cwd=str(ROOT))
    deadline = time.monotonic() + 10
    hwnd = 0
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            raise RuntimeError(f"app exited during startup: {proc.returncode}")
        hwnd = own_window(proc.pid, "MagControlWindow")
        if hwnd and {ID_HOLD_PEEK, ID_FOLLOW_FOCUS}.issubset(child_ids(hwnd)):
            # The app may still be completing startup when EnumWindows first
            # sees its hidden shell. These tests explicitly need the live UI.
            u.ShowWindow(hwnd, SW_SHOW)
            u.SetForegroundWindow(hwnd)
            overlay = own_window(proc.pid, "MagOverlayWindow")
            if overlay and u.IsWindowVisible(hwnd):
                return proc, hwnd, overlay
        time.sleep(0.05)
    proc.terminate()
    proc.wait(timeout=4)
    raise RuntimeError("app did not expose v1.4.0 test controls")


def stop_app(proc: subprocess.Popen) -> None:
    if proc.poll() is None:
        proc.terminate()
    try:
        proc.wait(timeout=5)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait(timeout=5)


def report(checks: list[dict[str, object]], name: str, ok: bool, detail: str = "") -> None:
    checks.append({"name": name, "passed": bool(ok), "detail": detail})
    print(("PASS" if ok else "FAIL") + " " + name + (": " + detail if detail else ""), flush=True)


def wait_saved(key: str, expected, timeout: float = 3) -> bool:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            if json.loads(CONFIG.read_text(encoding='utf-8')).get(key) == expected:
                return True
        except (OSError, json.JSONDecodeError):
            pass
        time.sleep(.04)
    return False


def exercise_capture_route(exe: Path, button: int, route: str) -> tuple[bool, str]:
    """Catch a message landing outside the inset EDIT, or a double-click."""
    write_config(strict=False, hold_vk=0, follow_focus=False)
    proc, settings, _ = open_app(exe)
    try:
        press_control(settings, ID_HOTKEYS_TOGGLE)
        u.SendMessageW(settings, 0x115, 7, 0)  # WM_VSCROLL / SB_BOTTOM
        field = own_control(settings, ID_HOLD_PEEK)
        # Arm through the EDIT unless this case specifically tests its padding.
        if route == 'padding-left-click':
            rect = wt.RECT()
            u.GetWindowRect(field, ctypes.byref(rect))
            point = wt.POINT(rect.left - 4, (rect.top + rect.bottom)//2)
            u.ScreenToClient(settings, ctypes.byref(point))
            u.PostMessageW(settings, 0x201, 1, (point.x & 0xffff) | ((point.y & 0xffff) << 16))
        else:
            u.SendMessageW(field, 0x201, 1, 0)
        time.sleep(.12)
        pending_text = edit_text(field)
        armed = '按' in pending_text or 'Press' in pending_text
        target, message, posted = field, WM_XBUTTONDOWN, False
        if route in ('parent-post', 'padding-left-click'):
            target, posted = settings, True
        elif route == 'label-post':
            candidates = []
            field_rect = wt.RECT()
            u.GetWindowRect(field, ctypes.byref(field_rect))
            @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
            def visit(child, _):
                cls, rect = ctypes.create_unicode_buffer(64), wt.RECT()
                u.GetClassNameW(child, cls, 64)
                u.GetWindowRect(child, ctypes.byref(rect))
                if (cls.value == 'Static' and rect.right <= field_rect.left and
                        min(rect.bottom, field_rect.bottom) > max(rect.top, field_rect.top)):
                    candidates.append((rect.right, child))
                return True
            u.EnumChildWindows(settings, visit, 0)
            if not candidates:
                return False, 'no adjacent native STATIC label found'
            target, posted = max(candidates)[1], True
        elif route == 'edit-double-send':
            message = 0x20D  # WM_XBUTTONDBLCLK
        elif route == 'parent-double-send':
            target, message = settings, 0x20D
        result = None
        if posted:
            u.PostMessageW(target, message, button << 16, 0)
        else:
            result = u.SendMessageW(target, message, button << 16, 0)
        vk = 5 if button == 1 else 6
        # A minimal old profile is expanded with defaults on its first save;
        # assert this chord's persisted value rather than the pre-save map size.
        deadline, chord = time.monotonic() + 3, None
        while time.monotonic() < deadline:
            chord = json.loads(CONFIG.read_text(encoding='utf-8')).get('hotkeys', {}).get('hold_to_peek')
            if chord == [0, vk]:
                break
            time.sleep(.04)
        saved = chord == [0, vk]
        return armed and saved and chord == [0, vk] and (posted or result != 0), (
            f'armed={armed}, route={route}, returned={result}, persisted={chord}, label={edit_text(field)!r}')
    finally:
        stop_app(proc)


def exercise_fixed_follow_wheel(exe: Path, mouse: bool, focus: bool,
                                keep: bool) -> tuple[bool, str]:
    write_config(strict=False, hold_vk=0, follow_focus=focus, wheel_keep_size=keep)
    saved = json.loads(CONFIG.read_text(encoding='utf-8'))
    saved.update(follow_cursor=mouse, follow_cursor_floating=False,
                 factor_q16=4*65536, output_size_px=[400, 300],
                 keep_aspect_ratio=False, output_position_auto=True)
    CONFIG.write_text(json.dumps(saved), encoding='utf-8')
    proc, settings, overlay = open_app(exe)
    def rect():
        r = wt.RECT()
        u.GetWindowRect(overlay, ctypes.byref(r))
        return (r.left, r.top, r.right-r.left, r.bottom-r.top)
    def wheel(delta, factor):
        u.SendMessageW(overlay, WM_MOUSEWHEEL, (delta & 0xffff) << 16, 0)
        return wait_saved('factor_q16', factor*65536)
    try:
        press_control(settings, ID_START_STOP)
        before = rect()
        up = wheel(120, 5)
        enlarged = rect()
        down = wheel(-120, 4)
        restored = rect()
        expected = (400, 300) if keep else (500, 375)
        centres = abs((2*before[0]+before[2])-(2*enlarged[0]+enlarged[2])) <= 1 and abs(
            (2*before[1]+before[3])-(2*enlarged[1]+enlarged[3])) <= 1
        ok = up and down and before[2:] == (400, 300) and enlarged[2:] == expected and restored[2:] == before[2:] and centres
        return ok, f'mouse={mouse}, focus={focus}, keep={keep}, rects={before}->{enlarged}->{restored}, centred={centres}'
    finally:
        stop_app(proc)


def exercise_pass_through_feedback(exe: Path, english: bool) -> tuple[bool, str]:
    write_config(strict=False, hold_vk=0, follow_focus=False)
    proc, settings, overlay = open_app(exe)
    try:
        press_control(settings, 201 if english else 200)
        label = own_control(settings, ID_PASS_THROUGH_STATUS)
        button = own_control(settings, 1200)
        samples = []
        def sample():
            time.sleep(.2)
            samples.append((text(label), bool(u.GetPropW(button, 'MagChecked'))))
        sample()  # Off
        press_control(settings, ID_START_STOP)
        sample()  # Interactive
        press_control(settings, 1200)
        sample()  # PassThrough
        r, previous = wt.RECT(), wt.POINT()
        u.GetWindowRect(overlay, ctypes.byref(r))
        u.GetCursorPos(ctypes.byref(previous))
        u.SetCursorPos(r.right-2, (r.top+r.bottom)//2)
        deadline = time.monotonic()+2
        edge_text = 'Edge armed' if english else '已穿透 · 待唤回'
        while time.monotonic() < deadline and text(label) != edge_text:
            time.sleep(.04)
        edge_sample = (text(label), bool(u.GetPropW(button, 'MagChecked')))
        edge_ok = edge_sample == (edge_text, True)
        # Leave the recovery strip before testing the ordinary toggle again.
        u.SetCursorPos(previous.x, previous.y)
        time.sleep(.15)
        # Language switch must immediately retranslate the current active state.
        press_control(settings, 200 if english else 201)
        sample()
        press_control(settings, 201 if english else 200)
        press_control(settings, 1200)
        sample()  # Interactive again
        off, active = ('Off', 'Active') if english else ('未穿透', '已穿透')
        other = '已穿透' if english else 'Active'
        expected = [(off, False), (off, False), (active, True), (other, True), (off, False)]
        caption = 'Toggle pass-through' if english else '切换鼠标穿透'
        return bool(label) and samples == expected and text(button) == caption and edge_ok, (
            f'language={"en" if english else "zh"}, samples={samples}, edge={edge_sample}, caption={text(button)!r}')
    finally:
        stop_app(proc)


def exercise_close_window(exe: Path, to_tray: bool) -> tuple[bool, str]:
    write_config(strict=False, hold_vk=HOLD_VK, follow_focus=False)
    # Old-config default is exercised for True; False is selected in the UI.
    proc, settings, overlay = open_app(exe)
    try:
        press_control(settings, 1250)
        control = own_control(settings, ID_CLOSE_TO_TRAY)
        # Missing old-profile keys are not written until a real config save.
        # Check the effective default shown by the native toggle, then behavior.
        default = bool(control and u.GetPropW(control, 'MagChecked'))
        if not to_tray:
            press_control(settings, ID_CLOSE_TO_TRAY)
            persisted = wait_saved('close_to_tray', False)
        else:
            persisted = default is True
        press_control(settings, ID_HOTKEYS_TOGGLE)
        field = own_control(settings, ID_HOLD_PEEK)
        u.SendMessageW(field, 0x201, 1, 0)
        time.sleep(.12)
        u.PostMessageW(settings, WM_CLOSE, 0, 0)
        if to_tray:
            hidden = wait_window_visibility(settings, False)
            time.sleep(.25)
            alive = proc.poll() is None
            u.keybd_event(HOLD_VK, 0, 0, 0)
            opened = wait_window_visibility(overlay, True)
            u.keybd_event(HOLD_VK, 0, 2, 0)
            closed = wait_window_visibility(overlay, False)
            return bool(control) and persisted and hidden and alive and opened and closed, (
                f'default={default}, hidden={hidden}, alive={alive}, global_peek_after_capture_close={opened}/{closed}')
        try:
            code = proc.wait(timeout=4)
        except subprocess.TimeoutExpired:
            code = None
        return bool(control) and persisted and code == 0, f'control={bool(control)}, persisted={persisted}, exit={code}'
    finally:
        u.keybd_event(HOLD_VK, 0, 2, 0)
        stop_app(proc)


def run_experience_checks(exe: Path, checks: list[dict[str, object]]) -> None:
    cases = []
    for button in (1, 2):
        for route in ('parent-post', 'label-post', 'edit-down-send', 'edit-double-send',
                      'parent-double-send', 'padding-left-click'):
            cases.append((f'Mouse{button+3} recording {route}', exercise_capture_route, (exe, button, route)))
    for mouse, focus in ((True, False), (False, True), (True, True)):
        for keep in (False, True):
            cases.append((f'fixed-follow wheel mouse={mouse} focus={focus} keep={keep}',
                          exercise_fixed_follow_wheel, (exe, mouse, focus, keep)))
    for english in (False, True):
        cases.append((f'pass-through feedback english={english}', exercise_pass_through_feedback, (exe, english)))
    for to_tray in (True, False):
        cases.append((f'WM_CLOSE close_to_tray={to_tray}', exercise_close_window, (exe, to_tray)))
    for name, fn, args in cases:
        try:
            ok, detail = fn(*args)
            report(checks, name, ok, detail)
        except Exception as exc:
            report(checks, name, False, repr(exc))


def run_acceptance(exe: Path, out: Path, live: bool, experience_only: bool = False) -> int:
    out.mkdir(parents=True, exist_ok=True)
    checks: list[dict[str, object]] = []
    report(checks, "v1.4.0 executable exists", exe.exists(), str(exe))
    if not exe.exists():
        return 1

    if experience_only:
        run_experience_checks(exe, checks)
        (out / 'verify_v140.json').write_text(json.dumps(checks, indent=2), encoding='utf-8')
        return 0 if all(item['passed'] for item in checks) else 1

    focus_proc: subprocess.Popen | None = None
    app_proc: subprocess.Popen | None = None
    try:
        write_config(strict=False, hold_vk=HOLD_VK)
        app_proc, settings, overlay = open_app(exe)
        report(checks, "settings window is live with controls 1124 and 1209",
               {ID_HOLD_PEEK, ID_FOLLOW_FOCUS}.issubset(child_ids(settings)))
        report(checks, "wheel zoom fixed-size option is exposed",
               ID_WHEEL_KEEP_SIZE in child_ids(settings))
        saved = json.loads(CONFIG.read_text(encoding="utf-8"))
        report(checks, "new config keys survive app load",
               saved.get("follow_focus") is True and
               "hold_to_peek" in saved.get("hotkeys", {}))
        ctypes.set_last_error(0)
        hotkey_probe = u.RegisterHotKey(None, 0x7F01, MOD_NOREPEAT, HOLD_VK)
        hotkey_error = ctypes.get_last_error()
        if hotkey_probe:
            u.UnregisterHotKey(None, 0x7F01)
        hold_chord_reserved = (not hotkey_probe and
                               hotkey_error == ERROR_HOTKEY_ALREADY_REGISTERED)
        report(checks, "keyboard Hold-to-Peek chord is registered for safe hook pass-through",
               hold_chord_reserved, f"registered_by_app={hold_chord_reserved}, error={hotkey_error}")

        # Hold-to-Peek from Off: the low-level path is exercised by real global
        # keyboard-hook messages; cursor coordinates come from the live system.
        # Each standalone suite owns its cursor setup; do not inherit a prior
        # gate's edge-recovery position or a pointer clipped at a screen edge.
        u.SetCursorPos(u.GetSystemMetrics(0)//3, u.GetSystemMetrics(1)//3)
        before = json.loads(CONFIG.read_text(encoding="utf-8"))
        u.keybd_event(HOLD_VK, 0, 0, 0)
        opened = wait_window_visibility(overlay, True, timeout=1.5)
        held_diag = app_track(settings)
        deadline = time.monotonic() + 1.5
        while time.monotonic() < deadline and not (held_diag and held_diag.peek_held):
            time.sleep(0.05)
            held_diag = app_track(settings)
        time.sleep(0.25)
        pos = wt.POINT()
        u.GetCursorPos(ctypes.byref(pos))
        target = (pos.x + 35, pos.y + 27)
        if not u.SetCursorPos(*target):
            target = (pos.x - 35, pos.y - 27)
            u.SetCursorPos(*target)
        moved, status = wait_track(settings, "mouse", target, timeout=2.0, tolerance=2)
        actual_cursor = wt.POINT()
        u.GetCursorPos(ctypes.byref(actual_cursor))
        moved_sample = app_track(settings)
        u.keybd_event(HOLD_VK, 0, 2, 0)
        deadline = time.monotonic() + 2
        while time.monotonic() < deadline and u.IsWindowVisible(overlay):
            time.sleep(0.05)
        closed = not bool(u.IsWindowVisible(overlay))
        after = json.loads(CONFIG.read_text(encoding="utf-8"))
        persistent_keys = ("follow_cursor", "selection_bounds_px", "selection_slots",
                           "selection_slot", "output_position_px", "output_position_auto")
        unchanged = all(before.get(key) == after.get(key) for key in persistent_keys)
        report(checks, "Hold-to-Peek opens, follows the live cursor, then releases",
               opened and moved and closed, f"opened={opened}, moved={moved}, closed={closed}; "
               f"target={target}, actual=({actual_cursor.x},{actual_cursor.y}), sample={moved_sample}; {status[-250:]}")
        report(checks, "keyboard hook receives the configured hold chord while pressed",
               bool(held_diag and held_diag.ll_hook and held_diag.peek_held),
               f"input sample={held_diag}")
        report(checks, 'peek does not start an unused focus worker or WinEvent hooks',
               bool(held_diag and held_diag.peek_held and held_diag.focus_thread == 0 and
                    held_diag.focus_hooks == 0), f'sample={held_diag}')
        report(checks, "temporary peek leaves follow cursor and saved regions untouched",
               unchanged, "; ".join(f"{key}: {before.get(key)==after.get(key)}" for key in persistent_keys))

        # A held key while the lens is already active must never toggle it off.
        press_control(settings, ID_START_STOP)
        active_before = bool(u.IsWindowVisible(overlay))
        u.keybd_event(HOLD_VK, 0, 0, 0)
        time.sleep(0.25)
        u.keybd_event(HOLD_VK, 0, 2, 0)
        time.sleep(0.3)
        active_after = bool(u.IsWindowVisible(overlay))
        report(checks, "Hold-to-Peek does not close an already active magnifier",
               active_before and active_after, f"before={active_before}, after={active_after}")

        if not live:
            report(checks, "focus/caret coordinate regression", False,
                   "requires --require-live-desktop")
            report(checks, "focus thread stops when disabled and magnifier closes", False,
                   "requires --require-live-desktop")
        else:
            focus_info = out / "focus-client.json"
            focus_info.unlink(missing_ok=True)
            focus_proc = subprocess.Popen([sys.executable, str(Path(__file__).resolve()),
                                           "--focus-client", str(focus_info)],
                                          env=os.environ.copy(), cwd=str(ROOT),
                                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline and not focus_info.exists():
                time.sleep(0.05)
            client = json.loads(focus_info.read_text(encoding="utf-8"))
            root, edit = int(client["root"]), int(client["edit"])
            activate(root, edit)
            u.SendMessageW(edit, EM_SETSEL, 18, 18)
            u.SendMessageW(edit, WM_CHAR, ord("X"), 0)
            time.sleep(0.2)
            expected = caret_center(root)
            caret_ok, caret_status = wait_track(settings, "focus", expected, timeout=4) if expected else (False, "native caret unavailable")
            caret_sample = parse_track_status(caret_status)
            report(checks, "focus event debounce timer schedules and samples",
                   bool(caret_sample and caret_sample.focus_scheduled > 0 and
                        caret_sample.focus_timer_fired > 0 and caret_sample.focus_samples > 1),
                   f"sample={caret_sample}")
            report(checks, "focus-only follows the live text insertion point",
                   caret_ok and u.GetForegroundWindow() == root,
                   f"foreground={int(u.GetForegroundWindow() or 0)}, root={root}, expected={expected}; {caret_status[-250:]}")

            button = int(client["button_a"])
            activate(root, button)
            rect = wt.RECT()
            u.GetWindowRect(button, ctypes.byref(rect))
            expected_button = ((rect.left + rect.right) // 2, (rect.top + rect.bottom) // 2)
            button_ok, button_status = wait_track(settings, "focus", expected_button, timeout=4)
            report(checks, "UIA fallback follows a separate process focus button",
                   button_ok, f"expected={expected_button}; {button_status[-250:]}")
            # An external cursor/desktop event storm must not schedule UIA work.
            time.sleep(0.8)
            quiet_before = app_track(settings)
            for _ in range(20):
                u.NotifyWinEvent(0x800B, None, -9, 0)  # OBJID_CURSOR
                u.NotifyWinEvent(0x800B, u.GetDesktopWindow(), -4, 0)
            time.sleep(0.8)
            quiet_after = app_track(settings)
            report(checks, 'cursor and unrelated desktop location events do not resample focus',
                   bool(quiet_before and quiet_after and
                        quiet_after.focus_scheduled == quiet_before.focus_scheduled and
                        quiet_after.focus_samples == quiet_before.focus_samples),
                   f'before={quiet_before}; after={quiet_after}; injected_events=40')

            cursor_enabled = press_control(settings, ID_FOLLOW_CURSOR)
            current = wt.POINT()
            u.GetCursorPos(ctypes.byref(current))
            mouse_target = (current.x + 55, current.y + 31)
            u.SetCursorPos(*mouse_target)
            mouse_ok, mouse_status = wait_track(settings, "mouse", mouse_target, timeout=3, tolerance=2)
            u.NotifyWinEvent(0x800B, None, -9, 0)
            stable_samples = []
            stable_start = time.monotonic()
            while time.monotonic() - stable_start < 0.8:
                stable_samples.append(app_track(settings))
                time.sleep(0.08)
            report(checks, 'combined follow stays with mouse beyond focus debounce (>=0.35s)',
                   cursor_enabled and mouse_ok and all(
                       sample and sample.source == 'mouse' for sample in stable_samples),
                   f'duration={time.monotonic() - stable_start:.3f}s; samples={stable_samples}')
            activate(root, edit)
            u.SendMessageW(edit, EM_SETSEL, 28, 28)
            time.sleep(0.1)
            expected = caret_center(root)
            focus_again, focus_status = wait_track(settings, "focus", expected, timeout=4) if expected else (False, "caret unavailable")
            report(checks, "combined follow modes hand off mouse then focus",
                   cursor_enabled and mouse_ok and focus_again,
                   f"mouse={mouse_ok}; focus={focus_again}; {focus_status[-220:]}")
            parked = wt.POINT()
            u.GetCursorPos(ctypes.byref(parked))
            u.SetCursorPos(parked.x + 5, parked.y)
            time.sleep(0.8)
            jitter_sample = app_track(settings)
            report(checks, 'combined follow ignores 5px mouse jitter while focus owns the lens',
                   bool(focus_again and jitter_sample and jitter_sample.source == 'focus' and
                        expected and (jitter_sample.x, jitter_sample.y) == expected),
                   f'mouse=({parked.x},{parked.y})->({parked.x + 5},{parked.y}); '
                   f'expected_focus={expected}; sample={jitter_sample}')

            last_focus = app_track(settings)
            u.SetForegroundWindow(settings)
            time.sleep(0.8)
            self_sample = app_track(settings)
            report(checks, "settings-window interaction does not self-trigger focus tracking",
                   bool(last_focus and self_sample and self_sample.source == "focus" and
                        (self_sample.x, self_sample.y) == (last_focus.x, last_focus.y) and
                        u.GetForegroundWindow() == settings),
                   f"before={last_focus}; after={self_sample}")

            press_control(settings, ID_FOLLOW_FOCUS)
            disabled_status = ""
            deadline = time.monotonic() + 3
            while time.monotonic() < deadline:
                disabled_status = text(own_control(settings, ID_STATUS))
                sample = app_track(settings)
                if sample and sample.focus_thread == 0:
                    break
                time.sleep(0.1)
            sample = app_track(settings)
            stopped_on_disable = bool(sample and sample.focus_thread == 0)
            report(checks, "unchecking follow focus stops the tracker thread",
                   stopped_on_disable, disabled_status[-250:])

            press_control(settings, ID_FOLLOW_FOCUS)
            press_control(settings, ID_START_STOP)
            time.sleep(0.5)
            off_sample = app_track(settings)
            stopped_on_close = bool(off_sample and off_sample.focus_thread == 0 and
                                    not u.IsWindowVisible(overlay))
            report(checks, "closing the magnifier stops focus tracking and restores Off",
                   stopped_on_close, f"sample={off_sample}, visible={bool(u.IsWindowVisible(overlay))}")

    except Exception as exc:
        report(checks, "live v1.4.0 acceptance completed without harness error", False, repr(exc))
    finally:
        if focus_proc and focus_proc.poll() is None:
            client = json.loads(focus_info.read_text(encoding="utf-8")) if focus_info.exists() else {}
            if client.get("root"):
                u.PostMessageW(int(client["root"]), WM_CLOSE, 0, 0)
            try:
                focus_proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                focus_proc.kill()
                focus_proc.wait(timeout=3)
        if app_proc:
            stop_app(app_proc)

    # Strict mode consumes the same WM_HOTKEY path and polls the primary key
    # state to detect release; no low-level hook is allowed in this run.
    try:
        write_config(strict=True, hold_vk=HOLD_VK)
        strict_proc, strict_settings, strict_overlay = open_app(exe)
        sample = None
        deadline = time.monotonic() + 2
        while time.monotonic() < deadline:
            sample = app_track(strict_settings)
            if sample and sample.input_thread != 0:
                break
            time.sleep(0.1)
        input_tid = sample.input_thread if sample else 0
        low_level_active = bool(sample and sample.ll_hook)
        ctypes.set_last_error(0)
        probe = u.RegisterHotKey(None, 0x7F00, MOD_NOREPEAT, HOLD_VK)
        if probe:
            u.UnregisterHotKey(None, 0x7F00)
        registered_elsewhere = not probe and ctypes.get_last_error() == ERROR_HOTKEY_ALREADY_REGISTERED
        u.keybd_event(HOLD_VK, 0, 0, 0)
        if input_tid:
            u.PostThreadMessageW(input_tid, WM_HOTKEY, HOTKEY_BASE + HOLD_ACTION,
                                 (HOLD_VK << 16) | MOD_NOREPEAT)
        time.sleep(0.3)
        strict_open = bool(u.IsWindowVisible(strict_overlay))
        u.keybd_event(HOLD_VK, 0, 2, 0)
        deadline = time.monotonic() + 2
        while time.monotonic() < deadline and u.IsWindowVisible(strict_overlay):
            time.sleep(0.05)
        strict_closed = not bool(u.IsWindowVisible(strict_overlay))
        report(checks, "strict mode registers Hold-to-Peek and polls key release",
               registered_elsewhere and bool(input_tid) and not low_level_active and
               strict_open and strict_closed,
               f"registered={registered_elsewhere}, input_thread={input_tid}, hook={low_level_active}, opened={strict_open}, closed={strict_closed}")
        stop_app(strict_proc)
    except Exception as exc:
        report(checks, "strict compatibility release-poll regression", False, repr(exc))
        if "strict_proc" in locals():
            stop_app(strict_proc)

    # Exercise both XBUTTON identifiers through settings capture and cold-start
    # config, holding long enough to expose any false asynchronous release.
    for button, capture in ((1, True), (2, True), (1, False), (2, False)):
        name = ("Mouse4/XBUTTON1" if button == 1 else "Mouse5/XBUTTON2")
        route = "settings capture/save" if capture else "cold-start config"
        try:
            ok, detail = exercise_side_peek(exe, button, capture)
            report(checks, f"{name} Hold-to-Peek {route} sustains until input release", ok, detail)
        except Exception as exc:
            report(checks, f"{name} Hold-to-Peek {route} regression", False, repr(exc))

    try:
        ok, detail = exercise_single_key_capture(exe)
        report(checks, "bare single-key binding warns before save and works globally", ok, detail)
    except Exception as exc:
        report(checks, "bare single-key binding warning regression", False, repr(exc))

    for keep_size in (True, False):
        try:
            ok, detail = exercise_wheel_zoom_size(exe, keep_size)
            report(checks, f"wheel zoom output size policy keep={keep_size}", ok, detail)
        except Exception as exc:
            report(checks, f"wheel zoom output size policy keep={keep_size}", False, repr(exc))

    for escape in (False, True):
        name = ('native Yes/No ignores Esc, then IDNO cancels capture' if escape else
                'single-key warning IDNO cancels capture')
        try:
            ok, detail = exercise_single_key_decline(exe, escape)
            report(checks, name, ok, detail)
        except Exception as exc:
            report(checks, name, False, repr(exc))

    for action in ('restore defaults', 'recall fixed slot', 'reset fixed selection', 'restore during peek'):
        try:
            ok, detail = exercise_focus_lifecycle(exe, action)
            report(checks, action + ' stops focus tracking and clears runtime state', ok, detail)
        except Exception as exc:
            report(checks, action + ' focus lifecycle regression', False, repr(exc))
    try:
        ok, detail = exercise_wheel_then_hotkey(exe)
        report(checks, 'fixed-size wheel zoom refreshes the next floating keyboard zoom baseline', ok, detail)
    except Exception as exc:
        report(checks, 'wheel-to-keyboard floating zoom regression', False, repr(exc))

    run_experience_checks(exe, checks)
    (out / "verify_v140.json").write_text(json.dumps(checks, indent=2), encoding="utf-8")
    return 0 if checks and all(item["passed"] for item in checks) else 1


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", type=Path, default=EXE)
    parser.add_argument("--out", type=Path, default=ROOT / "build" / "v140-validation")
    parser.add_argument("--require-live-desktop", action="store_true")
    parser.add_argument("--focus-client", type=Path)
    parser.add_argument("--experience-only", action="store_true")
    args = parser.parse_args()
    if args.focus_client:
        return focus_client(args.focus_client)
    return run_acceptance(args.exe.resolve(), args.out, args.require_live_desktop, args.experience_only)


if __name__ == "__main__":
    raise SystemExit(main())
