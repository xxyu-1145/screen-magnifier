"""End-to-end verification for v1.1.0 Tier-1 features (Scheme B: B1, B2, B3).

Covers:
  [1] B1 hotkeys: OS registration of PickRegion (Ctrl+Alt+G), ToggleFollowCursor
      (Ctrl+Alt+F), RecallSlot1~4 (Ctrl+Alt+Shift+1~4), unbound Ctrl+Alt+Z;
      PickRegion opens MagSelectionOverlay; RecallSlot1/2 switch saved slots;
      all 22 hotkey fields fit inside the settings window without overlap or
      clipping in both Chinese and English.
  [2] B2 Follow Cursor (Lens) mode: toggle via hotkey & checkbox; sampling center
      tracks live cursor across moves (including negative secondary monitor coords
      when present) while output window position stays fixed; zooming in follow
      mode keeps window size; exiting follow mode restores the original fixed
      selection losslessly without polluting saved slots 1~4.
  [3] B3 Launch at startup + Start minimized to tray: registry HKCU\\...\\Run
      write/quote/delete verification (always cleaned up on exit); --minimized
      CLI flag and start_minimized_to_tray config keep settings window hidden on
      launch while tray/hotkeys remain responsive and idle CPU stays low.

Run from the project root:  python tests/verify_v110.py
"""

from __future__ import annotations

import _test_profile  # isolate APPDATA before resolving config paths

import ctypes
import ctypes.wintypes as wt
import json
import os
import re
import shutil
import subprocess
import sys
import time
import winreg
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / "magnifier.exe"
CONFIG = Path(os.environ.get("APPDATA", "")) / "Magnifier" / "config.json"

RUN_SUBKEY = r"Software\Microsoft\Windows\CurrentVersion\Run"
RUN_VALUE = "ScreenMagnifier"

u = ctypes.WinDLL("user32", use_last_error=True)
k = ctypes.WinDLL("kernel32", use_last_error=True)

u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))

WM_HOTKEY = 0x0312
BM_CLICK = 0x00F5
BASE = 0x4000
MOD_ALT, MOD_CONTROL, MOD_SHIFT, MOD_NOREPEAT = 0x1, 0x2, 0x4, 0x4000
ERROR_HOTKEY_ALREADY_REGISTERED = 1409

ACT_TOGGLE = 0
ACT_ZOOM_IN = 3
ACT_RESET_SELECTION = 13
ACT_QUIT = 15
ACT_PICK_REGION = 16
ACT_RECALL_SLOT1 = 17
ACT_RECALL_SLOT2 = 18
ACT_RECALL_SLOT3 = 19
ACT_RECALL_SLOT4 = 20
ACT_TOGGLE_FOLLOW = 21

ID_LANG_ZH = 200
ID_LANG_EN = 201
ID_SLOT1 = 1050
ID_SLOT2 = 1051
ID_SAVE_SELECTION = 1054
ID_HOTKEY_FIRST = 1100
ID_FOLLOW_CURSOR = 1204
ID_SHOW_CURSOR = 1222
ID_SCALE_CURSOR = 1223
ID_LAUNCH_AT_STARTUP = 1230
ID_START_MINIMIZED = 1231


def kill_stray() -> None:
    subprocess.run(
        ["taskkill", "/F", "/IM", "magnifier.exe"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        check=False,
    )
    time.sleep(0.3)


def read_run_value() -> str | None:
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, RUN_SUBKEY, 0, winreg.KEY_READ) as key:
            val, _ = winreg.QueryValueEx(key, RUN_VALUE)
            return str(val)
    except FileNotFoundError:
        return None


def restore_run_value(original: str | None) -> None:
    if original is None:
        try:
            with winreg.OpenKey(
                winreg.HKEY_CURRENT_USER, RUN_SUBKEY, 0, winreg.KEY_SET_VALUE
            ) as key:
                winreg.DeleteValue(key, RUN_VALUE)
        except FileNotFoundError:
            pass
    else:
        with winreg.CreateKeyEx(
            winreg.HKEY_CURRENT_USER, RUN_SUBKEY, 0, winreg.KEY_SET_VALUE
        ) as key:
            winreg.SetValueEx(key, RUN_VALUE, 0, winreg.REG_SZ, original)


def windows(pid: int, cls: str) -> list[tuple[int, bool, tuple[int, int, int, int]]]:
    res = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(h, _):
        o = wt.DWORD()
        u.GetWindowThreadProcessId(h, ctypes.byref(o))
        if o.value == pid:
            b = ctypes.create_unicode_buffer(256)
            u.GetClassNameW(h, b, 256)
            if b.value == cls:
                r = wt.RECT()
                u.GetWindowRect(h, ctypes.byref(r))
                res.append((h, bool(u.IsWindowVisible(h)), (r.left, r.top, r.right, r.bottom)))
        return True

    u.EnumWindows(cb, 0)
    return res


def find_child(pid: int, ctrl_id: int) -> int | None:
    found = [None]

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(h, _):
        if u.GetDlgCtrlID(h) == ctrl_id:
            found[0] = h
            return False
        return True

    for h, _, _ in windows(pid, "MagControlWindow"):
        u.EnumChildWindows(h, cb, 0)
    return found[0]


def child_texts(pid: int) -> list[str]:
    out = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(h, _):
        b = ctypes.create_unicode_buffer(4096)
        u.GetWindowTextW(h, b, 4096)
        if b.value:
            out.append(b.value.split("\n")[0])
        return True

    for h, _, _ in windows(pid, "MagControlWindow"):
        u.EnumChildWindows(h, cb, 0)
    return out


def status_line(pid: int) -> str:
    for t in child_texts(pid):
        if " fps" in t:
            return t
    return ""


def thread_ids(pid: int) -> list[int]:
    class TE(ctypes.Structure):
        _fields_ = [
            ("dwSize", wt.DWORD),
            ("cntUsage", wt.DWORD),
            ("th32ThreadID", wt.DWORD),
            ("th32OwnerProcessID", wt.DWORD),
            ("tpBasePri", ctypes.c_long),
            ("tpDeltaPri", ctypes.c_long),
            ("dwFlags", wt.DWORD),
        ]

    snap = k.CreateToolhelp32Snapshot(0x4, 0)
    out = []
    te = TE()
    te.dwSize = ctypes.sizeof(te)
    if k.Thread32First(snap, ctypes.byref(te)):
        while True:
            if te.th32OwnerProcessID == pid:
                out.append(te.th32ThreadID)
            te.dwSize = ctypes.sizeof(te)
            if not k.Thread32Next(snap, ctypes.byref(te)):
                break
    k.CloseHandle(snap)
    return out


def press(pid: int, action: int, settle: float = 1.0) -> None:
    for tid in thread_ids(pid):
        u.PostThreadMessageW(tid, WM_HOTKEY, BASE + action, 0)
    time.sleep(settle)


def owns_hotkey(mods: int, vk: int) -> bool:
    ctypes.set_last_error(0)
    if u.RegisterHotKey(None, 0x7F01, mods, vk):
        u.UnregisterHotKey(None, 0x7F01)
        return False
    return ctypes.get_last_error() == ERROR_HOTKEY_ALREADY_REGISTERED


def parse_selection(st: str) -> tuple[int, int, int, int] | None:
    m = re.search(r"(?:选区|Selection)\s+(\d+)x(\d+)\s+@\s+\((-?\d+),\s*(-?\d+)\)", st)
    if not m:
        return None
    return tuple(int(m.group(i)) for i in range(1, 5))


def parse_output(st: str) -> tuple[int, int] | None:
    m = re.search(r"(?:输出|Output)\s+(\d+)x(\d+)", st)
    if not m:
        return None
    return int(m.group(1)), int(m.group(2))


def check_layout_no_clip_or_overlap(pid: int) -> list[str]:
    issues = []
    wins = windows(pid, "MagControlWindow")
    if not wins:
        return ["MagControlWindow missing"]
    parent = wins[0][0]
    crect = wt.RECT()
    u.GetClientRect(parent, ctypes.byref(crect))
    children: list[tuple[int, str, tuple[int, int, int, int]]] = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(h, _):
        if not u.IsWindowVisible(h):
            return True
        r = wt.RECT()
        u.GetWindowRect(h, ctypes.byref(r))
        tl = wt.POINT(r.left, r.top)
        br = wt.POINT(r.right, r.bottom)
        u.ScreenToClient(parent, ctypes.byref(tl))
        u.ScreenToClient(parent, ctypes.byref(br))
        cid = u.GetDlgCtrlID(h)
        txt = ctypes.create_unicode_buffer(128)
        u.GetWindowTextW(h, txt, 128)
        rect = (tl.x, tl.y, br.x, br.y)
        if tl.x < 0 or tl.y < 0 or br.x > crect.right or br.y > crect.bottom:
            issues.append(f"clipped id={cid} {txt.value!r} rect={rect} client=({crect.right},{crect.bottom})")
        if br.x <= tl.x or br.y <= tl.y:
            issues.append(f"empty id={cid} {txt.value!r} rect={rect}")
        children.append((cid, txt.value, rect))
        return True

    u.EnumChildWindows(parent, cb, 0)

    # Pairwise overlap check across all child controls.
    for i in range(len(children)):
        id_a, txt_a, ra = children[i]
        for j in range(i + 1, len(children)):
            id_b, txt_b, rb = children[j]
            ox = min(ra[2], rb[2]) - max(ra[0], rb[0])
            oy = min(ra[3], rb[3]) - max(ra[1], rb[1])
            if ox > 0 and oy > 0:
                issues.append(f"overlap id={id_a}({txt_a!r}) vs id={id_b}({txt_b!r}) {ox}x{oy}")
    return issues


def cpu_percent(pid: int, seconds: float = 1.5) -> float:
    h = k.OpenProcess(0x0400 | 0x1000, False, pid)
    if not h:
        return -1.0
    try:
        def times():
            c, e, kt, ut = wt.FILETIME(), wt.FILETIME(), wt.FILETIME(), wt.FILETIME()
            k.GetProcessTimes(h, ctypes.byref(c), ctypes.byref(e), ctypes.byref(kt), ctypes.byref(ut))
            return ((kt.dwHighDateTime << 32) | kt.dwLowDateTime) + (
                (ut.dwHighDateTime << 32) | ut.dwLowDateTime
            )

        t0 = times()
        w0 = time.perf_counter()
        time.sleep(seconds)
        t1 = times()
        w1 = time.perf_counter()
        return ((t1 - t0) / 1e7) / max(w1 - w0, 1e-6) * 100.0
    finally:
        k.CloseHandle(h)


def enumerate_monitors() -> list[tuple[int, int, int, int]]:
    out = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HMONITOR, wt.HDC, ctypes.POINTER(wt.RECT), wt.LPARAM)
    def cb(_hm, _dc, r, _):
        out.append((r.contents.left, r.contents.top, r.contents.right, r.contents.bottom))
        return True

    u.EnumDisplayMonitors(None, None, cb, 0)
    return out


def launch(args: list[str] | None = None, wait_visible_control: bool = True) -> subprocess.Popen:
    cmd = [str(EXE)] + (args or [])
    p = subprocess.Popen(cmd, cwd=str(ROOT))
    deadline = time.time() + 15.0
    while time.time() < deadline:
        if p.poll() is not None:
            break
        ctrls = windows(p.pid, "MagControlWindow")
        if ctrls and (not wait_visible_control or ctrls[0][1]):
            break
        time.sleep(0.15)
    time.sleep(0.8)
    return p


def stop_app(p: subprocess.Popen) -> int:
    if p.poll() is None:
        press(p.pid, ACT_QUIT, settle=0.8)
        try:
            return p.wait(timeout=8)
        except subprocess.TimeoutExpired:
            p.terminate()
            try:
                return p.wait(timeout=4)
            except subprocess.TimeoutExpired:
                p.kill()
                return -1
    return p.returncode


def main() -> int:
    require_live_cursor = "--require-live-cursor" in sys.argv[1:]
    if not EXE.exists():
        print(f"error: {EXE} not found; run ./build.sh release first")
        return 1

    kill_stray()

    backup_cfg = None
    if CONFIG.exists():
        backup_cfg = CONFIG.read_bytes()
    orig_run = read_run_value()
    orig_cursor = wt.POINT()
    cursor_api_ok = bool(u.GetCursorPos(ctypes.byref(orig_cursor)))

    failures = 0
    skipped = 0

    def check(label: str, ok: bool, detail: str = "") -> None:
        nonlocal failures
        tag = "PASS" if ok else "FAIL"
        print(f"    [{tag}] {label}" + (f" -- {detail}" if detail else ""))
        if not ok:
            failures += 1

    def skip(label: str, reason: str) -> None:
        nonlocal skipped, failures
        if require_live_cursor:
            print(f"    [FAIL] {label} -- {reason} (--require-live-cursor)")
            failures += 1
        else:
            print(f"    [SKIP] {label} -- {reason}")
            skipped += 1

    try:
        # Clean start
        if CONFIG.exists():
            CONFIG.unlink()
        restore_run_value(None)

        p = launch()
        try:
            # ===============================================================
            # [1] B1: New global hotkeys + 22-row UI layout (ZH & EN)
            # ===============================================================
            print("\n[1] B1: new global hotkeys, picker/slot actions, and 8-card layout")
            ca = MOD_CONTROL | MOD_ALT | MOD_NOREPEAT
            cas = MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT
            reg_ok = (
                owns_hotkey(ca, ord("G"))
                and owns_hotkey(ca, ord("F"))
                and all(owns_hotkey(cas, ord(ch)) for ch in "1234")
                and not owns_hotkey(ca, ord("Z"))
            )
            check("OS registers Ctrl+Alt+G/F and Ctrl+Alt+Shift+1..4 (Ctrl+Alt+Z free)", reg_ok)

            # All 22 hotkey edit fields exist
            all_22 = all(find_child(p.pid, ID_HOTKEY_FIRST + i) is not None for i in range(22))
            check("all 22 hotkey fields created (1100..1121)", all_22)

            # Zero clipping or overlap in Chinese
            zh_issues = check_layout_no_clip_or_overlap(p.pid)
            check("Chinese 8-card layout has no clipping or overlap", not zh_issues,
                  "; ".join(zh_issues[:3]))

            # Switch to English and check zero leftover Chinese & zero clip/overlap
            en_btn = find_child(p.pid, ID_LANG_EN)
            zh_btn = find_child(p.pid, ID_LANG_ZH)
            if en_btn:
                u.SendMessageW(en_btn, BM_CLICK, 0, 0)
                time.sleep(1.0)
            en_leftover = [
                t for t in child_texts(p.pid)
                if any("\u4e00" <= c <= "\u9fff" for c in t) and t != "中文"
            ]
            en_issues = check_layout_no_clip_or_overlap(p.pid)
            check("English switch translates all new labels", not en_leftover, str(en_leftover[:3]))
            check("English 8-card layout has no clipping or overlap", not en_issues,
                  "; ".join(en_issues[:3]))
            if zh_btn:
                u.SendMessageW(zh_btn, BM_CLICK, 0, 0)
                time.sleep(0.8)

            # PickRegion hotkey opens MagSelectionOverlayWindow, Esc closes it
            press(p.pid, ACT_PICK_REGION, settle=0.8)
            picker_wins = windows(p.pid, "MagSelectionOverlayWindow")
            picker_open = bool(picker_wins and picker_wins[0][1])
            check("PickRegion hotkey (16) opens MagSelectionOverlayWindow", picker_open)
            if picker_wins:
                u.PostMessageW(picker_wins[0][0], 0x0100, 0x1B, 0)  # WM_KEYDOWN VK_ESCAPE
                time.sleep(0.5)

            # RecallSlot1~2 hotkeys restore distinct kept regions
            sel_initial = parse_selection(status_line(p.pid))
            press(p.pid, ACT_RESET_SELECTION, settle=1.0)
            sel_reset = parse_selection(status_line(p.pid))
            save_btn = find_child(p.pid, ID_SAVE_SELECTION)
            if save_btn:
                u.SendMessageW(save_btn, BM_CLICK, 0, 0)  # saves reset selection into slot 1
                time.sleep(1.0)
            # Slot 2 still holds the initial shipped centred region
            press(p.pid, ACT_RECALL_SLOT2, settle=1.0)
            sel_s2 = parse_selection(status_line(p.pid))
            press(p.pid, ACT_RECALL_SLOT1, settle=1.0)
            sel_s1 = parse_selection(status_line(p.pid))
            check(
                "RecallSlot2 (18) & RecallSlot1 (17) switch saved selections",
                sel_initial is not None and sel_reset is not None
                and sel_s2 == sel_initial and sel_s1 == sel_reset,
                f"init={sel_initial} reset={sel_reset} s2={sel_s2} s1={sel_s1}",
            )

            # ===============================================================
            # [2] B2: Follow Cursor (Lens) mode
            # ===============================================================
            print("\n[2] B2: Follow Cursor (Lens) mode")
            fixed_before = parse_selection(status_line(p.pid))
            slots_before = json.loads(CONFIG.read_text(encoding="utf-8"))["selection_slots"]

            # Turn magnifier ON + enable Follow Cursor via hotkey
            press(p.pid, ACT_TOGGLE, settle=1.0)
            ov_before = windows(p.pid, "MagOverlayWindow")
            ov_rect_before = ov_before[0][2] if ov_before else None

            press(p.pid, ACT_TOGGLE_FOLLOW, settle=0.8)
            st_follow = status_line(p.pid)
            has_tag = ("跟随鼠标" in st_follow) or ("Follow" in st_follow)
            check("ToggleFollowCursor (21) activates follow mode", has_tag, st_follow[:120])

            # Move cursor to two targets (include secondary negative-coord monitor if available)
            monitors = enumerate_monitors()
            targets = [(600, 400)]
            neg_mon = next((m for m in monitors if m[0] < 0 or m[1] < 0), None)
            if neg_mon:
                targets.append(((neg_mon[0] + neg_mon[2]) // 2, (neg_mon[1] + neg_mon[3]) // 2))
            else:
                targets.append((950, 550))

            if not cursor_api_ok or not u.SetCursorPos(targets[0][0], targets[0][1]):
                err = ctypes.get_last_error()
                skip(
                    "sampling center tracks live cursor (incl. negative coords if dual)",
                    f"non-active desktop denied GetCursorPos/SetCursorPos (err={err})",
                )
            else:
                tracked_ok = True
                track_details = []
                for tx, ty in targets:
                    u.SetCursorPos(tx, ty)
                    time.sleep(0.8)
                    st_now = status_line(p.pid)
                    sel_now = parse_selection(st_now)
                    if sel_now is None:
                        tracked_ok = False
                        track_details.append(f"({tx},{ty})->None")
                    else:
                        w, h, lx, ly = sel_now
                        cx, cy = lx + w // 2, ly + h // 2
                        if abs(cx - tx) > 2 or abs(cy - ty) > 2:
                            tracked_ok = False
                        track_details.append(f"target=({tx},{ty}) center=({cx},{cy})")
                check("sampling center tracks live cursor (incl. negative coords if dual)",
                      tracked_ok, "; ".join(track_details))

            ov_after = windows(p.pid, "MagOverlayWindow")
            ov_rect_after = ov_after[0][2] if ov_after else None
            check("output window stays fixed while cursor moves",
                  ov_rect_before is not None and ov_rect_after == ov_rect_before,
                  f"before={ov_rect_before} after={ov_rect_after}")

            # Zooming in follow mode keeps lens window size intact
            out_before_zoom = parse_output(status_line(p.pid))
            factor_before = json.loads(CONFIG.read_text(encoding="utf-8"))["factor_q16"]
            press(p.pid, ACT_ZOOM_IN, settle=1.0)
            out_after_zoom = parse_output(status_line(p.pid))
            factor_after = json.loads(CONFIG.read_text(encoding="utf-8"))["factor_q16"]
            check("ZoomIn in follow mode raises factor while keeping window size",
                  factor_after > factor_before and out_after_zoom == out_before_zoom,
                  f"factor {factor_before}->{factor_after}, output {out_before_zoom}->{out_after_zoom}")

            # Exit Follow Cursor -> restores fixed selection losslessly without touching slots 1~4
            press(p.pid, ACT_TOGGLE_FOLLOW, settle=1.0)
            fixed_after = parse_selection(status_line(p.pid))
            cfg_after = json.loads(CONFIG.read_text(encoding="utf-8"))
            slots_after = cfg_after["selection_slots"]
            check("exiting follow mode restores fixed selection losslessly",
                  fixed_after == fixed_before and not cfg_after.get("follow_cursor", True),
                  f"before={fixed_before} after={fixed_after}")
            check("saved selection slots 1~4 are unpolluted",
                  slots_after == slots_before)

            # Also verify checkbox click toggles follow_cursor
            follow_chk = find_child(p.pid, ID_FOLLOW_CURSOR)
            if follow_chk:
                u.SendMessageW(follow_chk, BM_CLICK, 0, 0)
                time.sleep(0.8)
                chk_on = json.loads(CONFIG.read_text(encoding="utf-8")).get("follow_cursor") is True
                u.SendMessageW(follow_chk, BM_CLICK, 0, 0)
                time.sleep(0.8)
                chk_off = json.loads(CONFIG.read_text(encoding="utf-8")).get("follow_cursor") is False
                check("settings Follow Cursor checkbox toggles state & persists", chk_on and chk_off)
            else:
                check("settings Follow Cursor checkbox found", False)

            # Cursor overlay controls: default ON + scaled ON; toggling Show cursor
            # disables Scale cursor and persists both flags to config.json.
            show_cur_chk = find_child(p.pid, ID_SHOW_CURSOR)
            scale_cur_chk = find_child(p.pid, ID_SCALE_CURSOR)
            if show_cur_chk and scale_cur_chk:
                cfg0 = json.loads(CONFIG.read_text(encoding="utf-8"))
                def_ok = cfg0.get("show_cursor") is True and cfg0.get("scale_cursor") is True
                en_before = bool(u.IsWindowEnabled(scale_cur_chk))
                u.SendMessageW(scale_cur_chk, BM_CLICK, 0, 0)
                time.sleep(0.6)
                scale_off = json.loads(CONFIG.read_text(encoding="utf-8")).get("scale_cursor") is False
                u.SendMessageW(show_cur_chk, BM_CLICK, 0, 0)
                time.sleep(0.6)
                show_off = json.loads(CONFIG.read_text(encoding="utf-8")).get("show_cursor") is False
                en_when_off = bool(u.IsWindowEnabled(scale_cur_chk))
                u.SendMessageW(show_cur_chk, BM_CLICK, 0, 0)
                time.sleep(0.6)
                u.SendMessageW(scale_cur_chk, BM_CLICK, 0, 0)
                time.sleep(0.6)
                cfg_back = json.loads(CONFIG.read_text(encoding="utf-8"))
                back_ok = cfg_back.get("show_cursor") is True and cfg_back.get("scale_cursor") is True
                check(
                    "Show cursor & Scale cursor checkboxes toggle, gate enable state, and persist",
                    def_ok and en_before and scale_off and show_off and (not en_when_off) and back_ok,
                    f"def={def_ok} en_before={en_before} scale_off={scale_off} "
                    f"show_off={show_off} en_when_off={en_when_off} back={back_ok}",
                )
            else:
                check("Show cursor & Scale cursor checkboxes found", False)

            # Turn magnifier OFF before B3 checks
            press(p.pid, ACT_TOGGLE, settle=0.8)

            # ===============================================================
            # [3] B3: Launch at startup (HKCU\...\Run) + Start minimized
            # ===============================================================
            print("\n[3] B3: launch at startup registry & silent minimized launch")
            startup_chk = find_child(p.pid, ID_LAUNCH_AT_STARTUP)
            min_chk = find_child(p.pid, ID_START_MINIMIZED)
            if startup_chk and min_chk:
                u.SendMessageW(startup_chk, BM_CLICK, 0, 0)
                time.sleep(0.8)
                reg_on = read_run_value()
                cfg_on = json.loads(CONFIG.read_text(encoding="utf-8")).get("launch_at_startup")
                quoted_ok = (
                    reg_on is not None
                    and reg_on.startswith('"')
                    and reg_on.endswith('"')
                    and Path(reg_on.strip('"')).resolve() == EXE.resolve()
                )
                check("enabling Launch at startup writes quoted exe path to HKCU\\...\\Run",
                      quoted_ok and cfg_on is True,
                      f"reg={reg_on!r} cfg={cfg_on!r} status={status_line(p.pid)[-90:]!r}")

                u.SendMessageW(startup_chk, BM_CLICK, 0, 0)
                time.sleep(0.8)
                reg_off = read_run_value()
                cfg_off = json.loads(CONFIG.read_text(encoding="utf-8")).get("launch_at_startup")
                check("disabling Launch at startup removes HKCU\\...\\Run value",
                      reg_off is None and cfg_off is False, f"reg={reg_off!r}")

                # Enable start_minimized_to_tray via checkbox and verify persistence
                u.SendMessageW(min_chk, BM_CLICK, 0, 0)
                time.sleep(0.8)
                min_saved = json.loads(CONFIG.read_text(encoding="utf-8")).get(
                    "start_minimized_to_tray"
                )
                check("Start minimized to tray checkbox persists to config.json", min_saved is True)
            else:
                check("B3 startup checkboxes found", False)
        finally:
            code = stop_app(p)
            check("initial instance exited cleanly", code == 0, f"exit={code}")

        # 3b. Launch with config start_minimized_to_tray=true (no CLI flag)
        p_cfg_min = launch(args=[], wait_visible_control=False)
        try:
            ctrls = windows(p_cfg_min.pid, "MagControlWindow")
            hidden_on_cfg = bool(ctrls) and not ctrls[0][1]
            pump = windows(p_cfg_min.pid, "MagHostPumpWindow")
            time.sleep(2.5)  # allow startup probes to settle before measuring idle CPU
            idle_cpu = cpu_percent(p_cfg_min.pid, 2.0)
            check("start_minimized_to_tray=true keeps settings window hidden & tray alive",
                  hidden_on_cfg and bool(pump), f"ctrls={ctrls} pump={len(pump)}")
            check("hidden settings window stays near-zero idle CPU (< 3%)",
                  0.0 <= idle_cpu < 3.0, f"cpu={idle_cpu:.2f}%")
            # Hotkey still wakes magnifier while settings window stays hidden
            press(p_cfg_min.pid, ACT_TOGGLE, settle=1.0)
            ov = windows(p_cfg_min.pid, "MagOverlayWindow")
            check("magnifier still toggles on while launched minimized",
                  bool(ov) and ov[0][1])
            press(p_cfg_min.pid, ACT_TOGGLE, settle=0.6)
        finally:
            code = stop_app(p_cfg_min)
            check("config-minimized instance exited cleanly", code == 0, f"exit={code}")

        # 3c. Launch with --minimized CLI flag while start_minimized_to_tray=false
        cfg_data = json.loads(CONFIG.read_text(encoding="utf-8"))
        cfg_data["start_minimized_to_tray"] = False
        CONFIG.write_text(json.dumps(cfg_data, indent=2), encoding="utf-8")

        p_cli_min = launch(args=["--minimized"], wait_visible_control=False)
        try:
            ctrls = windows(p_cli_min.pid, "MagControlWindow")
            hidden_on_cli = bool(ctrls) and not ctrls[0][1]
            check("--minimized CLI flag keeps settings window hidden on startup",
                  hidden_on_cli, f"ctrls={ctrls}")

            # Tray CmdSettings (1005) wakes up the hidden settings window
            pumps = windows(p_cli_min.pid, "MagHostPumpWindow")
            woke = False
            if pumps:
                u.PostMessageW(pumps[0][0], 0x0111, 1005, 0)  # WM_COMMAND CmdSettings
                time.sleep(0.8)
                ctrls2 = windows(p_cli_min.pid, "MagControlWindow")
                woke = bool(ctrls2) and ctrls2[0][1]
            check("tray Settings command wakes up the hidden settings window", woke)

            # Tray CmdToggleFollowCursor (1008) toggles follow_cursor
            if pumps:
                u.PostMessageW(pumps[0][0], 0x0111, 1008, 0)  # WM_COMMAND CmdToggleFollowCursor
                time.sleep(0.8)
                tray_on = json.loads(CONFIG.read_text(encoding="utf-8")).get("follow_cursor") is True
                u.PostMessageW(pumps[0][0], 0x0111, 1008, 0)
                time.sleep(0.8)
                tray_off = json.loads(CONFIG.read_text(encoding="utf-8")).get("follow_cursor") is False
                check("tray Follow Cursor command toggles follow mode", tray_on and tray_off)
        finally:
            code = stop_app(p_cli_min)
            check("CLI-minimized instance exited cleanly", code == 0, f"exit={code}")

    finally:
        kill_stray()
        if cursor_api_ok:
            u.SetCursorPos(orig_cursor.x, orig_cursor.y)
        restore_run_value(orig_run)
        if backup_cfg is not None:
            CONFIG.parent.mkdir(parents=True, exist_ok=True)
            CONFIG.write_bytes(backup_cfg)
        elif CONFIG.exists():
            CONFIG.unlink()

    print("\n" + "=" * 54)
    if failures == 0:
        print(f"PASS ({skipped} skipped)" if skipped else "PASS")
    else:
        print(f"FAIL: {failures} check(s) failed ({skipped} skipped)")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
