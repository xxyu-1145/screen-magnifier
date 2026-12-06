"""Run v1.2.1 regressions against the real app; preserve config and cursor.

Pixel/cursor acceptance requires the active desktop. --require-live-desktop
turns an unavailable desktop into a failure. Explorer recovery is simulated by
removing only this test app's tray icon, then sending TaskbarCreated.
"""
from __future__ import annotations

import _test_profile  # isolate APPDATA before resolving config paths

import ctypes as c
import ctypes.wintypes as w
import json
import subprocess
import sys
import time

import verify_v120 as h

u = h.u
u.GetForegroundWindow.restype = w.HWND
u.IsWindowEnabled.argtypes = [w.HWND]
u.GetDpiForWindow.argtypes = [w.HWND]
shell = c.WinDLL("shell32")


class GUID(c.Structure):
    _fields_ = [("a", w.DWORD), ("b", w.WORD), ("c", w.WORD), ("d", w.BYTE * 8)]


class IconID(c.Structure):
    _fields_ = [("cbSize", w.DWORD), ("hWnd", w.HWND), ("uID", w.UINT), ("guid", GUID)]


class IconData(c.Structure):
    _fields_ = [("cbSize", w.DWORD), ("hWnd", w.HWND), ("uID", w.UINT),
                ("uFlags", w.UINT), ("callback", w.UINT), ("icon", w.HICON),
                ("tip", w.WCHAR * 128), ("state", w.DWORD), ("stateMask", w.DWORD),
                ("info", w.WCHAR * 256), ("version", w.UINT), ("title", w.WCHAR * 64),
                ("infoFlags", w.DWORD), ("guid", GUID), ("balloon", w.HICON)]


shell.Shell_NotifyIconGetRect.argtypes = [c.POINTER(IconID), c.POINTER(w.RECT)]
shell.Shell_NotifyIconGetRect.restype = c.c_long
shell.Shell_NotifyIconW.argtypes = [w.DWORD, c.POINTER(IconData)]


def wait_for(predicate, seconds=3.0):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if predicate():
            return True
        time.sleep(0.05)
    return False


def activate_settings(hwnd):
    """Put the test UI over the automation host and click its title bar.

    The live desktop may have the Codex/ChatGPT window covering this app.
    ShowWindow(SW_SHOW) does not activate it, and desktop pixel checks would
    otherwise sample the unrelated foreground window. The temporary topmost
    placement exposes the real title bar to a physical click; callers restore
    ordinary z-order by ending this isolated test process.
    """
    rect = w.RECT()
    if not u.GetWindowRect(hwnd, c.byref(rect)):
        return False
    u.SetWindowPos.argtypes = [w.HWND, w.HWND, c.c_int, c.c_int, c.c_int, c.c_int, w.UINT]
    u.SetWindowPos.restype = w.BOOL
    u.GetWindowThreadProcessId.argtypes = [w.HWND, c.POINTER(w.DWORD)]
    u.GetWindowThreadProcessId.restype = w.DWORD
    u.AttachThreadInput.argtypes = [w.DWORD, w.DWORD, w.BOOL]
    u.AttachThreadInput.restype = w.BOOL
    u.BringWindowToTop.argtypes = [w.HWND]
    u.BringWindowToTop.restype = w.BOOL
    u.SetForegroundWindow.argtypes = [w.HWND]
    u.SetForegroundWindow.restype = w.BOOL
    if not u.SetWindowPos(hwnd, w.HWND(-1), 0, 0, 0, 0,
                          0x0001 | 0x0002 | 0x0010):  # NOSIZE | NOMOVE | NOACTIVATE
        return False
    foreground = u.GetForegroundWindow()
    foreground_tid = u.GetWindowThreadProcessId(foreground, None) if foreground else 0
    target_tid = u.GetWindowThreadProcessId(hwnd, None)
    attached = bool(foreground_tid and target_tid and foreground_tid != target_tid and
                    u.AttachThreadInput(foreground_tid, target_tid, True))
    u.BringWindowToTop(hwnd)
    u.SetForegroundWindow(hwnd)
    u.SetCursorPos(rect.left + 40, rect.top + 8)
    time.sleep(0.15)
    u.mouse_event(0x0002, 0, 0, 0, 0)
    time.sleep(0.05)
    u.mouse_event(0x0004, 0, 0, 0, 0)
    if attached:
        u.AttachThreadInput(foreground_tid, target_tid, False)
    return wait_for(lambda: u.GetForegroundWindow() == hwnd, seconds=1.0)


def main():
    if h.find_running_magnifiers():
        print("ERROR: an existing magnifier is running; no changes made")
        return 1
    backup = h.CONFIG.read_bytes() if h.CONFIG.exists() else None
    cursor = w.POINT()
    have_cursor = bool(u.GetCursorPos(c.byref(cursor)))
    spawned = []
    swatch = None
    failures = 0
    skipped = 0

    def check(label, ok, detail=""):
        nonlocal failures
        print(f"[{'PASS' if ok else 'FAIL'}] {label}" + (f" -- {detail}" if detail else ""), flush=True)
        failures += not ok

    def skip(label, detail):
        nonlocal skipped
        if "--require-live-desktop" in sys.argv:
            check(label, False, detail)
        else:
            skipped += 1
            print(f"[SKIP] {label} -- {detail}", flush=True)

    try:
        work = w.RECT()
        u.SystemParametersInfoW(0x0030, 0, c.byref(work), 0)
        ox, oy = work.right - 600, work.top + 400
        sx, sy = work.left + 40, work.top + 40
        cfg = {"selection_bounds_px": [sx, sy, sx + 320, sy + 240],
               "selection_shape": "Rectangle", "factor_q16": 2 * 65536,
               "output_size_px": [400, 300], "output_position_auto": False,
               "output_position_px": [ox, oy], "keep_aspect_ratio": True,
               "show_border": True, "show_cursor": False,
               "exclude_self_from_capture": False, "scale_filter": "Point",
               "target_fps": 60, "language": "zh-CN", "ui_theme": "swiss"}
        h.CONFIG.parent.mkdir(parents=True, exist_ok=True)
        h.CONFIG.write_text(json.dumps(cfg), encoding="utf-8")
        p = h.launch(tracker=spawned)
        check("app starts", p.poll() is None)
        cw = h.windows(p.pid, "MagControlWindow")[0][0]
        pump = h.windows(p.pid, "MagHostPumpWindow")[0][0]
        freeze = h.find_child(p.pid, h.ID_FREEZE_BTN)
        copy = h.find_child(p.pid, h.ID_COPY_BTN)
        check("Off disables Freeze and Copy", not u.IsWindowEnabled(freeze) and not u.IsWindowEnabled(copy))
        from PIL import ImageGrab
        from verify_visual import crop_virtual

        def button_ink(hwnd):
            r = w.RECT()
            u.GetWindowRect(hwnd, c.byref(r))
            image = crop_virtual(ImageGrab.grab(all_screens=True), (r.left, r.top, r.right, r.bottom)).convert("RGB")
            interior = image.crop((5, 5, image.width - 5, image.height - 5))
            return sum(max(pixel) < 80 for pixel in interior.get_flattened_data())

        disabled_ink = [button_ink(freeze), button_ink(copy)]
        h.press(p.pid, h.ACT_COPY_MAGNIFIED, settle=0.4)
        check("Off copy hotkey explains how to proceed", "开启放大" in h.status_line(p.pid))
        h.press(p.pid, h.ACT_TOGGLE_FREEZE, settle=0.4)
        check("Off freeze hotkey explains how to proceed", "冻结" in h.status_line(p.pid))

        text = c.create_unicode_buffer(128)
        h.settings_send(h.find_child(p.pid, 1103), h.WM_GETTEXT, 128, c.byref(text))
        check("friendly default zoom shortcut", text.value == "Ctrl+Alt+=", text.value)

        # Raw tray notifications exercise the app's real dispatch/visibility.
        u.ShowWindow(cw, 0)
        u.PostMessageW(pump, 0x8000 + 42, 1, h.WM_LBUTTONUP)
        check("tray single click opens settings", wait_for(lambda: u.IsWindowVisible(cw)))
        check("settings title bar activates above the automation host",
              activate_settings(cw))
        u.ShowWindow(cw, 0)
        second = subprocess.Popen([str(h.EXE)], cwd=str(h.ROOT))
        spawned.append(second)
        try:
            code = second.wait(timeout=4)
        except subprocess.TimeoutExpired:
            code = None
            second.terminate()
            second.wait(timeout=4)
        check("second launch exits 0 and wakes settings", code == 0 and wait_for(lambda: u.IsWindowVisible(cw)))
        foreground = wait_for(lambda: u.GetForegroundWindow() == cw, seconds=1.0)
        check("second launch brings settings to foreground", foreground,
              f"foreground={int(u.GetForegroundWindow() or 0)}, settings={cw}")
        u.ShowWindow(cw, 0)
        second = subprocess.Popen([str(h.EXE), "--minimized"], cwd=str(h.ROOT))
        spawned.append(second)
        try:
            code = second.wait(timeout=4)
        except subprocess.TimeoutExpired:
            code = None
            second.terminate()
            second.wait(timeout=4)
        check("second --minimized stays silent", code == 0 and not u.IsWindowVisible(cw))

        ident = IconID(c.sizeof(IconID), pump, 1)
        rect = w.RECT()
        check("tray icon registered with shell", shell.Shell_NotifyIconGetRect(c.byref(ident), c.byref(rect)) == 0)
        data = IconData()
        data.cbSize, data.hWnd, data.uID = c.sizeof(data), pump, 1
        removed = bool(shell.Shell_NotifyIconW(2, c.byref(data)))
        check("simulate Explorer removing test icon", removed and shell.Shell_NotifyIconGetRect(c.byref(ident), c.byref(rect)) != 0)
        taskbar = u.RegisterWindowMessageW("TaskbarCreated")
        u.PostMessageW(pump, taskbar, 0, 0)
        check("TaskbarCreated reinstalls missing icon", wait_for(lambda: shell.Shell_NotifyIconGetRect(c.byref(ident), c.byref(rect)) == 0))
        h.settings_send(pump, taskbar, 0, 0)
        check("duplicate TaskbarCreated keeps icon usable", shell.Shell_NotifyIconGetRect(c.byref(ident), c.byref(rect)) == 0)

        u.PostMessageW(pump, 0x8000 + 42, 1, 0x0203)
        check("tray double click still shows magnifier", wait_for(lambda: h.windows(p.pid, "MagOverlayWindow")[0][1]))
        u.PostMessageW(pump, 0x8000 + 42, 1, 0x0203)
        check("tray double click still hides magnifier", wait_for(lambda: not h.windows(p.pid, "MagOverlayWindow")[0][1]))

        import tkinter as tk
        from PIL import ImageGrab

        swatch = tk.Tk()
        swatch.overrideredirect(True)
        swatch.geometry(f"600x400+{sx}+{sy}")
        swatch.configure(bg="#408060")
        swatch.attributes("-topmost", True)
        swatch.update()
        u.ShowWindow(cw, 0)
        h.press(p.pid, h.ACT_TOGGLE, settle=1.3)
        # Hidden settings deliberately defer UI sync. Verify the controls once
        # visible, exactly when a user can interact with them.
        u.ShowWindow(cw, 1)
        check("settings window is foreground for desktop pixel sampling",
              activate_settings(cw))
        check("On enables Freeze and Copy", wait_for(lambda: u.IsWindowEnabled(freeze) and u.IsWindowEnabled(copy)))
        enabled_ink = [button_ink(freeze), button_ink(copy)]
        check("Off action labels are visibly muted", all(on > 20 and off < on / 4 for off, on in zip(disabled_ink, enabled_ink)),
              f"disabled dark pixels={disabled_ink}, enabled={enabled_ink}")
        u.ShowWindow(cw, 0)
        ov = h.windows(p.pid, "MagOverlayWindow")[0][0]

        # Resolve every update from the drag start; opposite edges must not move.
        def drag(x, y, dx, dy, ctrl=False):
            r = w.RECT()
            u.GetWindowRect(ov, c.byref(r))
            start_x, start_y = r.left + x, r.top + y
            h.settings_send(ov, 0x0201, 1, (y & 65535) << 16 | (x & 65535))
            for i in range(1, 5):
                now = w.RECT()
                u.GetWindowRect(ov, c.byref(now))
                cx, cy = start_x + dx * i // 4 - now.left, start_y + dy * i // 4 - now.top
                h.settings_send(ov, 0x0200, 1 | (8 if ctrl else 0), (cy & 65535) << 16 | (cx & 65535))
                time.sleep(0.06)
            h.settings_send(ov, 0x0202, 0, 0)
            time.sleep(0.25)
            u.GetWindowRect(ov, c.byref(r))
            return r.left, r.top, r.right, r.bottom

        right = drag(399, 150, 80, 0)
        check("right drag anchors left/top and keeps 4:3", right == (ox, oy, ox + 480, oy + 360), str(right))
        corner = drag(right[2] - right[0] - 1, right[3] - right[1] - 1, -80, -60)
        check("corner shrink anchors opposite corner", corner == (ox, oy, ox + 400, oy + 300), str(corner))
        unlocked = drag(399, 150, 80, 0, ctrl=True)
        check("Ctrl temporarily unlocks a locked ratio", unlocked == (ox, oy, ox + 480, oy + 300), str(unlocked))
        drag(unlocked[2] - unlocked[0] - 1, 150, -80, 0, ctrl=True)
        u.ShowWindow(cw, 1)
        time.sleep(0.2)
        h.settings_send(h.find_child(p.pid, 1034), h.BM_CLICK, 0, 0)
        time.sleep(0.2)
        u.ShowWindow(cw, 0)
        unlocked = drag(399, 150, 80, 0)
        check("unchecked ratio resizes only the grabbed axis", unlocked == (ox, oy, ox + 480, oy + 300), str(unlocked))
        drag(unlocked[2] - unlocked[0] - 1, 150, -80, 0)
        locked = drag(399, 150, 80, 0, ctrl=True)
        check("Ctrl temporarily locks an unchecked ratio", locked == (ox, oy, ox + 480, oy + 360), str(locked))
        drag(locked[2] - locked[0] - 1, locked[3] - locked[1] - 1, -80, -60, ctrl=True)
        u.ShowWindow(cw, 1)
        time.sleep(0.2)
        h.settings_send(h.find_child(p.pid, 1034), h.BM_CLICK, 0, 0)
        time.sleep(0.2)
        u.ShowWindow(cw, 0)

        # Pixel samples are independently specified solid colours. They catch
        # an outline that is merely an antialiasing tint or has the wrong width.
        from verify_visual import crop_virtual

        def shot():
            swatch.update()
            time.sleep(0.3)
            r = h.windows(p.pid, "MagOverlayWindow")[0][2]
            return crop_virtual(ImageGrab.grab(all_screens=True), r).convert("RGB")

        def close(actual, expected):
            return max(abs(a - b) for a, b in zip(actual, expected)) <= 2

        first = shot()
        centre = first.getpixel((first.width // 2, first.height // 2))
        live_pixels = close(centre, (64, 128, 96))
        if live_pixels:
            out = h.ROOT / "build" / "v121"
            out.mkdir(exist_ok=True)
            for shape, ctrl_id in [("rectangle", 1000), ("circle", 1001), ("ellipse", 1002), ("rounded", 1003)]:
                h.settings_send(h.find_child(p.pid, ctrl_id), h.BM_CLICK, 0, 0)
                time.sleep(0.3)
                image = shot()
                # At the top centre every shape has the same tangent/border.
                x, y = image.width // 2, 1
                blue = image.getpixel((x, y))
                check(f"{shape}: clear blue inner border", close(blue, (46, 158, 255)), str(blue))
                border_px = (2 * u.GetDpiForWindow(ov) + 48) // 96
                check(f"{shape}: border leaves interior unchanged", close(image.getpixel((x, border_px + 2)), (64, 128, 96)))
                h.settings_send(h.find_child(p.pid, h.ID_SHOW_BORDER), h.BM_CLICK, 0, 0)
                plain = shot().getpixel((x, y))
                check(f"{shape}: border toggle restores source", close(plain, (64, 128, 96)), str(plain))
                h.settings_send(h.find_child(p.pid, h.ID_SHOW_BORDER), h.BM_CLICK, 0, 0)
                h.press(p.pid, h.ACT_TOGGLE_FREEZE, settle=0.6)
                image = shot()
                amber = image.getpixel((x, y))
                check(f"{shape}: frozen border is amber", close(amber, (245, 158, 36)), str(amber))
                image.save(out / f"{shape}-frozen.png")
                h.settings_send(h.find_child(p.pid, h.ID_SHOW_BORDER), h.BM_CLICK, 0, 0)
                check(f"{shape}: frozen border can be hidden", close(shot().getpixel((x, y)), (64, 128, 96)))
                h.settings_send(h.find_child(p.pid, h.ID_SHOW_BORDER), h.BM_CLICK, 0, 0)
                h.press(p.pid, h.ACT_TOGGLE_FREEZE, settle=0.4)
        else:
            skip("four shapes: border on/off and freeze pixels", f"source centre unavailable: {centre}")

        # Resizing the actual docked lens must not adopt its cursor-relative
        # position as the saved fixed-window position.
        if have_cursor and u.SetCursorPos(work.left + 900, work.top + 500):
            h.press(p.pid, h.ACT_TOGGLE_FOLLOW, settle=0.4)
            h.settings_send(h.find_child(p.pid, h.ID_FLOATING_LENS), h.BM_CLICK, 0, 0)
            time.sleep(0.5)
            h.press(p.pid, h.ACT_TOGGLE_FREEZE, settle=0.6)
            dock = h.windows(p.pid, "MagOverlayWindow")[0][2]
            resized = drag(dock[2] - dock[0] - 1, 100, 80, 0)
            check("frozen Floating Lens drag anchors the actual lens",
                  resized[:2] == dock[:2] and resized[2] - resized[0] == dock[2] - dock[0] + 80,
                  f"{dock} -> {resized}")
            h.press(p.pid, h.ACT_TOGGLE_FREEZE, settle=0.4)
            h.settings_send(h.find_child(p.pid, h.ID_FLOATING_LENS), h.BM_CLICK, 0, 0)
            h.press(p.pid, h.ACT_TOGGLE_FOLLOW, settle=0.4)
            fixed = h.windows(p.pid, "MagOverlayWindow")[0][2]
            check("leaving Floating Lens preserves fixed-window position", fixed[:2] == (ox, oy), str(fixed))
        else:
            skip("Floating Lens resize and restore", "SetCursorPos unavailable")

        h.press(p.pid, h.ACT_TOGGLE, settle=0.5)
        u.ShowWindow(cw, 1)
        check("turning Off immediately disables active buttons", wait_for(lambda: not u.IsWindowEnabled(freeze) and not u.IsWindowEnabled(copy)))
        for lang_id, lang in [(h.ID_LANG_EN, "EN"), (h.ID_LANG_ZH, "ZH")]:
            h.settings_send(h.find_child(p.pid, lang_id), h.BM_CLICK, 0, 0)
            time.sleep(0.2)
            check(f"{lang}: Off buttons remain disabled", not u.IsWindowEnabled(freeze) and not u.IsWindowEnabled(copy))
            issues = h.check_layout_no_clip_or_overlap(p.pid)
            check(f"{lang}: no layout clipping/overlap", not issues, "; ".join(issues[:8]))

        field = h.find_child(p.pid, h.ID_HOTKEY_FIRST + h.ACT_COPY_MAGNIFIED)
        if u.GetAsyncKeyState(0x11) & 0x8000:
            skip("record punctuation shortcuts", "Ctrl is already held by the user")
        else:
            if not activate_settings(cw):
                raise RuntimeError('settings activation failed before punctuation recording')
            def chord_text():
                h.settings_send(field, h.WM_GETTEXT, 128, c.byref(text))
                return text.value
            for vk, label in [(0xBB, "="), (0xBD, "-"), (0xBC, ","), (0xBF, "/"), (0xDB, "["), (0xDC, "\\"), (0x6B, "Num+")]:
                h.settings_send(field, h.WM_LBUTTONDOWN, 1, 0)
                try:
                    # Keep both keys on the native input queue. A sent main
                    # key mixed with an injected modifier can observe stale
                    # per-thread key state and open a bare-key warning.
                    u.keybd_event(0x11, u.MapVirtualKeyW(0x11, 0), 0, 0)
                    time.sleep(0.15)
                    u.keybd_event(vk, u.MapVirtualKeyW(vk, 0), 0, 0)
                    u.keybd_event(vk, u.MapVirtualKeyW(vk, 0), 2, 0)
                    time.sleep(0.15)
                finally:
                    u.keybd_event(0x11, u.MapVirtualKeyW(0x11, 0), 2, 0)
                wait_for(lambda: chord_text() == f'Ctrl+{label}', seconds=1.0)
                h.settings_send(field, h.WM_GETTEXT, 128, c.byref(text))
                check(f"recording Ctrl+{label} shows friendly text", text.value == f"Ctrl+{label}", text.value)
                # Preserve a failed assertion, but do not leave the harness
                # blocked behind an unexpected warning for later cases.
                for dialog, _, _ in h.windows(p.pid, '#32770'):
                    u.SendMessageW(dialog, h.WM_COMMAND, 7, 0)  # IDNO
    finally:
        if swatch is not None:
            swatch.destroy()
        for proc in reversed(spawned):
            if proc.poll() is None:
                h.stop_app(proc)
        if backup is None:
            h.CONFIG.unlink(missing_ok=True)
        else:
            h.CONFIG.write_bytes(backup)
        check("original config restored", (h.CONFIG.read_bytes() if h.CONFIG.exists() else None) == backup)
        if have_cursor:
            u.SetCursorPos(cursor.x, cursor.y)
            current = w.POINT()
            check("original cursor restored", bool(u.GetCursorPos(c.byref(current))) and (current.x, current.y) == (cursor.x, cursor.y))
        check("test processes exited", all(proc.poll() is not None for proc in spawned))
    print(f"{'PASS' if failures == 0 else 'FAIL'}: {failures} failures, {skipped} skipped")
    return int(failures != 0)


if __name__ == "__main__":
    sys.exit(main())
