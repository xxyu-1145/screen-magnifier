"""End-to-end verification for v1.2.0 features (P0 + P1 + P2).

Covers:
  [1] Settings window 3-column rebalanced layout: all 24 hotkey fields
      (1100..1123), indices 22/23 default Unbound, ZH/EN zero clipping & zero
      overlap, height <= 3/4 of primary work area.
  [2] P0-1 & P0-2: Show border live toggle; Backspace/Delete in hotkey chord
      field clears to Unbound and releases OS global hotkey registration.
  [3] P0-3: Target FPS presets (including Follow Screen = 0), RoundedRectangle
      corner-radius slider enable-gating & persistence, Start in pass-through
      checkbox & cold-start verification.
  [4] P1-1: Freeze frame toggle (hotkey 22 / footer button / tray cmd 1009)
      with status indicator; Copy magnified view (hotkey 23 / button / cmd
      1010) writes a valid 32-bit CF_DIB matching the overlay window size.
  [5] P1-2 & P2-2 & P2-1(crosshair): Opacity slider (20..100%), Color filter
      (Normal / Invert / GrayHighContrast), Centre crosshair checkbox.
  [6] P2-1(floating lens): Enable-gating on Follow Cursor; live window tracking
      through click-through with edge-flip, zoom sizing, left/right edge recovery,
      and lossless restoration of fixed window position.

Run from the project root:  python tests/verify_v120.py [--require-live-desktop] [--layout-only]
"""

from __future__ import annotations

import ctypes
import ctypes.wintypes as wt
import json
import os
import re
import struct
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / "magnifier.exe"
CONFIG = Path(os.environ.get("APPDATA", "")) / "Magnifier" / "config.json"

u = ctypes.WinDLL("user32", use_last_error=True)
k = ctypes.WinDLL("kernel32", use_last_error=True)
u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))

u.OpenClipboard.argtypes = [wt.HWND]
u.OpenClipboard.restype = wt.BOOL
u.CloseClipboard.argtypes = []
u.CloseClipboard.restype = wt.BOOL
u.EmptyClipboard.argtypes = []
u.EmptyClipboard.restype = wt.BOOL
u.EnumClipboardFormats.argtypes = [wt.UINT]
u.EnumClipboardFormats.restype = wt.UINT
u.GetClipboardData.argtypes = [wt.UINT]
u.GetClipboardData.restype = wt.HANDLE
u.SetClipboardData.argtypes = [wt.UINT, wt.HANDLE]
u.SetClipboardData.restype = wt.HANDLE
u.CopyImage.argtypes = [wt.HANDLE, wt.UINT, ctypes.c_int, ctypes.c_int, wt.UINT]
u.CopyImage.restype = wt.HANDLE
u.IsClipboardFormatAvailable.argtypes = [wt.UINT]
u.IsClipboardFormatAvailable.restype = wt.BOOL
u.GetWindowLongPtrW.argtypes = [wt.HWND, ctypes.c_int]
u.GetWindowLongPtrW.restype = ctypes.c_ssize_t
k.GlobalLock.argtypes = [wt.HGLOBAL]
k.GlobalLock.restype = ctypes.c_void_p
k.GlobalUnlock.argtypes = [wt.HGLOBAL]
k.GlobalUnlock.restype = wt.BOOL
k.GlobalSize.argtypes = [wt.HGLOBAL]
k.GlobalSize.restype = ctypes.c_size_t
k.GlobalAlloc.argtypes = [wt.UINT, ctypes.c_size_t]
k.GlobalAlloc.restype = wt.HGLOBAL
k.GlobalFree.argtypes = [wt.HGLOBAL]
k.GlobalFree.restype = wt.HGLOBAL
k.CreateToolhelp32Snapshot.argtypes = [wt.DWORD, wt.DWORD]
k.CreateToolhelp32Snapshot.restype = wt.HANDLE
k.CloseHandle.argtypes = [wt.HANDLE]
k.CloseHandle.restype = wt.BOOL
g = ctypes.WinDLL("gdi32", use_last_error=True)
g.GetPaletteEntries.argtypes = [wt.HANDLE, wt.UINT, wt.UINT, ctypes.c_void_p]
g.GetPaletteEntries.restype = wt.UINT
g.CreatePalette.argtypes = [ctypes.c_void_p]
g.CreatePalette.restype = wt.HANDLE
g.CopyEnhMetaFileW.argtypes = [wt.HANDLE, wt.LPCWSTR]
g.CopyEnhMetaFileW.restype = wt.HANDLE
g.DeleteEnhMetaFile.argtypes = [wt.HANDLE]
g.DeleteEnhMetaFile.restype = wt.BOOL
g.DeleteObject.argtypes = [wt.HANDLE]
g.DeleteObject.restype = wt.BOOL
ole = ctypes.WinDLL("ole32", use_last_error=True)
ole.OleInitialize.argtypes = [ctypes.c_void_p]
ole.OleInitialize.restype = ctypes.c_long
ole.OleUninitialize.argtypes = []
ole.OleGetClipboard.argtypes = [ctypes.POINTER(ctypes.c_void_p)]
ole.OleGetClipboard.restype = ctypes.c_long
ole.OleSetClipboard.argtypes = [ctypes.c_void_p]
ole.OleSetClipboard.restype = ctypes.c_long
ole.OleFlushClipboard.argtypes = []
ole.OleFlushClipboard.restype = ctypes.c_long

CF_DIB = 8
CF_BITMAP = 2
CF_METAFILEPICT = 3
CF_PALETTE = 9
CF_ENHMETAFILE = 14
CF_OWNERDISPLAY = 0x80
CF_DSPBITMAP = 0x82
CF_DSPMETAFILEPICT = 0x83
CF_DSPENHMETAFILE = 0x8E
IMAGE_BITMAP = 0
LR_CREATEDIBSECTION = 0x2000
GMEM_MOVEABLE = 0x0002
GMEM_ZEROINIT = 0x0040
PALETTE_CAPACITY = 256
WM_GETTEXT = 0x000D
WM_HOTKEY = 0x0312
WM_KEYDOWN = 0x0100
WM_COMMAND = 0x0111
WM_LBUTTONDOWN = 0x0201
WM_LBUTTONUP = 0x0202
BM_CLICK = 0x00F5
BASE = 0x4000
MOD_ALT, MOD_CONTROL, MOD_NOREPEAT = 0x1, 0x2, 0x4000
ERROR_HOTKEY_ALREADY_REGISTERED = 1409

ACT_TOGGLE = 0
ACT_TOGGLE_PASSTHROUGH = 1
ACT_ZOOM_IN = 3
ACT_ZOOM_OUT = 4
ACT_GROW_WIDTH = 9
ACT_QUIT = 15
ACT_TOGGLE_FOLLOW = 21
ACT_TOGGLE_FREEZE = 22
ACT_COPY_MAGNIFIED = 23

ID_LANG_ZH = 200
ID_LANG_EN = 201
ID_SHAPE_RECT = 1000
ID_SHAPE_ROUNDED = 1003
ID_OUT_W = 1030
ID_OUT_H = 1031
ID_OUT_APPLY = 1032
ID_CORNER_SLIDER = 1040
ID_OPACITY_SLIDER = 1042
ID_HOTKEY_FIRST = 1100
ID_FOLLOW_CURSOR = 1204
ID_FLOATING_LENS = 1205
ID_FPS_FOLLOW = 1214
ID_FPS_60 = 1216
ID_FPS_120 = 1217
ID_SHOW_BORDER = 1221
ID_SHOW_CROSSHAIR = 1224
ID_START_PASS_THROUGH = 1232
ID_CFILTER_NORMAL = 1240
ID_CFILTER_INVERT = 1241
ID_CFILTER_CONTRAST = 1242
ID_FREEZE_BTN = 1305
ID_COPY_BTN = 1306
ID_QUIT_BTN = 1303

CMD_TOGGLE_FREEZE = 1009
CMD_COPY_MAGNIFIED = 1010

WM_HSCROLL = 0x0114
WM_VSCROLL = 0x0115
WM_GETMINMAXINFO = 0x0024
SB_HORZ = 0
SB_VERT = 1
SB_RIGHT = 7
SB_BOTTOM = 7
GWL_STYLE = -16
WS_HSCROLL = 0x00100000
WS_VSCROLL = 0x00200000


class PALETTEENTRY(ctypes.Structure):
    _fields_ = [
        ("peRed", wt.BYTE),
        ("peGreen", wt.BYTE),
        ("peBlue", wt.BYTE),
        ("peFlags", wt.BYTE),
    ]


class LOGPALETTE(ctypes.Structure):
    _fields_ = [
        ("palVersion", wt.WORD),
        ("palNumEntries", wt.WORD),
        ("palPalEntry", PALETTEENTRY * PALETTE_CAPACITY),
    ]


class MINMAXINFO(ctypes.Structure):
    _fields_ = [
        ("ptReserved", wt.POINT),
        ("ptMaxSize", wt.POINT),
        ("ptMaxPosition", wt.POINT),
        ("ptMinTrackSize", wt.POINT),
        ("ptMaxTrackSize", wt.POINT),
    ]


class SCROLLINFO(ctypes.Structure):
    _fields_ = [
        ("cbSize", wt.DWORD),
        ("fMask", wt.DWORD),
        ("nMin", ctypes.c_int),
        ("nMax", ctypes.c_int),
        ("nPage", wt.UINT),
        ("nPos", ctypes.c_int),
        ("nTrackPos", ctypes.c_int),
    ]


def find_running_magnifiers() -> list[int]:
    class PE32W(ctypes.Structure):
        _fields_ = [
            ("dwSize", wt.DWORD),
            ("cntUsage", wt.DWORD),
            ("th32ProcessID", wt.DWORD),
            ("th32DefaultHeapID", ctypes.c_size_t),
            ("th32ModuleID", wt.DWORD),
            ("cntThreads", wt.DWORD),
            ("th32ParentProcessID", wt.DWORD),
            ("pcPriClassBase", ctypes.c_long),
            ("dwFlags", wt.DWORD),
            ("szExeFile", wt.WCHAR * 260),
        ]

    snap = k.CreateToolhelp32Snapshot(0x2, 0)  # TH32CS_SNAPPROCESS
    if not snap or snap == ctypes.c_void_p(-1).value:
        return []
    k.Process32FirstW.argtypes = [wt.HANDLE, ctypes.POINTER(PE32W)]
    k.Process32FirstW.restype = wt.BOOL
    k.Process32NextW.argtypes = [wt.HANDLE, ctypes.POINTER(PE32W)]
    k.Process32NextW.restype = wt.BOOL
    pids: list[int] = []
    pe = PE32W()
    pe.dwSize = ctypes.sizeof(pe)
    try:
        if k.Process32FirstW(snap, ctypes.byref(pe)):
            while True:
                if pe.szExeFile.casefold() in {"magnifier.exe", "screenmagnifier.exe"}:
                    pids.append(int(pe.th32ProcessID))
                pe.dwSize = ctypes.sizeof(pe)
                if not k.Process32NextW(snap, ctypes.byref(pe)):
                    break
    finally:
        k.CloseHandle(snap)
    return pids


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
    if not snap or snap == ctypes.c_void_p(-1).value:
        return out
    k.Thread32First.argtypes = [wt.HANDLE, ctypes.POINTER(TE)]
    k.Thread32First.restype = wt.BOOL
    k.Thread32Next.argtypes = [wt.HANDLE, ctypes.POINTER(TE)]
    k.Thread32Next.restype = wt.BOOL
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


def press(pid: int, action: int, settle: float = 0.8) -> None:
    for tid in thread_ids(pid):
        u.PostThreadMessageW(tid, WM_HOTKEY, BASE + action, 0)
    time.sleep(settle)


def owns_hotkey(mods: int, vk: int) -> bool:
    ctypes.set_last_error(0)
    if u.RegisterHotKey(None, 0x7F02, mods, vk):
        u.UnregisterHotKey(None, 0x7F02)
        return False
    return ctypes.get_last_error() == ERROR_HOTKEY_ALREADY_REGISTERED


def drag_slider(hwnd: int, frac: float) -> None:
    r = wt.RECT()
    u.GetClientRect(hwnd, ctypes.byref(r))
    thumb_r = r.bottom * 0.32
    x = int(thumb_r + frac * (r.right - 2 * thumb_r))
    lp = ((r.bottom // 2) << 16) | (x & 0xFFFF)
    u.SendMessageW(hwnd, WM_LBUTTONDOWN, 0x0001, lp)
    u.SendMessageW(hwnd, WM_LBUTTONUP, 0, lp)


def read_cfg() -> dict:
    return json.loads(CONFIG.read_text(encoding="utf-8"))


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
    for i in range(len(children)):
        id_a, txt_a, ra = children[i]
        for j in range(i + 1, len(children)):
            id_b, txt_b, rb = children[j]
            ox = min(ra[2], rb[2]) - max(ra[0], rb[0])
            oy = min(ra[3], rb[3]) - max(ra[1], rb[1])
            if ox > 0 and oy > 0:
                issues.append(f"overlap id={id_a}({txt_a!r}) vs id={id_b}({txt_b!r}) {ox}x{oy}")
    return issues


def clear_clipboard() -> bool:
    for _ in range(5):
        if u.OpenClipboard(None):
            u.EmptyClipboard()
            u.CloseClipboard()
            return True
        time.sleep(0.05)
    return False


def _global_bytes(handle: int) -> bytes | None:
    size = int(k.GlobalSize(handle))
    if size <= 0 or size > 512 * 1024 * 1024:
        return None
    ptr = k.GlobalLock(handle)
    if not ptr:
        return None
    try:
        return ctypes.string_at(ptr, size)
    finally:
        k.GlobalUnlock(handle)


def _palette_bytes(handle: int) -> bytes | None:
    entries = (PALETTEENTRY * PALETTE_CAPACITY)()
    count = int(g.GetPaletteEntries(handle, 0, PALETTE_CAPACITY, entries))
    if count <= 0:
        return None
    return ctypes.string_at(ctypes.addressof(entries), count * ctypes.sizeof(PALETTEENTRY))


def _copy_palette(handle: int) -> tuple[int | None, bytes | None]:
    data = _palette_bytes(handle)
    if data is None:
        return None, None
    count = len(data) // ctypes.sizeof(PALETTEENTRY)
    palette = LOGPALETTE()
    palette.palVersion = 0x300
    palette.palNumEntries = count
    ctypes.memmove(ctypes.addressof(palette.palPalEntry), data, len(data))
    duplicate = g.CreatePalette(ctypes.byref(palette))
    return (int(duplicate) if duplicate else None), data


def _release_clipboard_entry(entry: dict) -> None:
    handle = entry.get("handle")
    if not handle:
        return
    if entry["kind"] == "enhmetafile":
        g.DeleteEnhMetaFile(handle)
    elif entry["kind"] in {"bitmap", "palette"}:
        g.DeleteObject(handle)
    entry["handle"] = None


def _release_data_object(pointer: int | None) -> None:
    if not pointer:
        return
    vtable = ctypes.cast(
        ctypes.c_void_p(pointer), ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p))
    ).contents
    release = ctypes.WINFUNCTYPE(wt.ULONG, ctypes.c_void_p)(vtable[2])
    release(ctypes.c_void_p(pointer))


def _clipboard_formats() -> list[int] | None:
    for _ in range(5):
        if u.OpenClipboard(None):
            break
        time.sleep(0.05)
    else:
        return None
    try:
        formats = []
        fmt = 0
        while True:
            fmt = int(u.EnumClipboardFormats(fmt))
            if fmt == 0:
                return formats
            formats.append(fmt)
    finally:
        u.CloseClipboard()


def snapshot_clipboard() -> tuple[dict | None, str]:
    """Preserve native formats, with OLE fallback for delayed virtual-file data."""
    data_object = ctypes.c_void_p()
    ole_hr = int(ole.OleGetClipboard(ctypes.byref(data_object)))
    ole_pointer = int(data_object.value) if ole_hr >= 0 and data_object.value else None

    for _ in range(5):
        if u.OpenClipboard(None):
            break
        time.sleep(0.05)
    else:
        _release_data_object(ole_pointer)
        return None, "could not open the clipboard to preserve its current contents"

    snapshot: list[dict] = []
    formats: list[int] = []
    errors: list[str] = []
    try:
        fmt = 0
        while True:
            fmt = int(u.EnumClipboardFormats(fmt))
            if fmt == 0:
                break
            formats.append(fmt)
            source = u.GetClipboardData(fmt)
            if not source:
                errors.append(f"clipboard format {fmt} has no readable data handle")
                continue
            if fmt in {CF_METAFILEPICT, CF_DSPMETAFILEPICT, CF_OWNERDISPLAY}:
                errors.append(f"clipboard format {fmt} cannot be safely duplicated")
                continue
            if fmt in {CF_BITMAP, CF_DSPBITMAP}:
                duplicate = u.CopyImage(source, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION)
                if not duplicate:
                    errors.append(f"could not copy bitmap clipboard format {fmt}")
                    continue
                snapshot.append({"format": fmt, "kind": "bitmap", "handle": duplicate})
            elif fmt == CF_PALETTE:
                duplicate, data = _copy_palette(source)
                if not duplicate:
                    errors.append("could not copy the clipboard palette")
                    continue
                snapshot.append({
                    "format": fmt,
                    "kind": "palette",
                    "handle": duplicate,
                    "data": data,
                })
            elif fmt in {CF_ENHMETAFILE, CF_DSPENHMETAFILE}:
                duplicate = g.CopyEnhMetaFileW(source, None)
                if not duplicate:
                    errors.append(f"could not copy enhanced-metafile format {fmt}")
                    continue
                snapshot.append({"format": fmt, "kind": "enhmetafile", "handle": duplicate})
            else:
                data = _global_bytes(source)
                if data is None:
                    errors.append(
                        f"clipboard format {fmt} is not a safely copyable global-memory format"
                    )
                    continue
                snapshot.append({"format": fmt, "kind": "global", "data": data})
    finally:
        u.CloseClipboard()

    result = {"entries": snapshot, "formats": formats, "ole_object": None, "ole_fallback": False}
    if errors:
        if not ole_pointer:
            for entry in snapshot:
                _release_clipboard_entry(entry)
            return None, f"{'; '.join(errors)} (OLE preservation unavailable, HRESULT=0x{ole_hr & 0xffffffff:08x})"
        for entry in snapshot:
            _release_clipboard_entry(entry)
        result["entries"] = []
        result["ole_object"] = ole_pointer
        result["ole_fallback"] = True
    else:
        _release_data_object(ole_pointer)
    return result, ""


def restore_clipboard(snapshot: dict) -> tuple[bool, str]:
    """Restore the saved formats and verify their IDs and global-memory bytes."""
    entries = snapshot["entries"]
    expected_formats = snapshot["formats"]
    if snapshot["ole_fallback"]:
        pointer = snapshot["ole_object"]
        try:
            set_hr = int(ole.OleSetClipboard(ctypes.c_void_p(pointer)))
            if set_hr < 0:
                return False, f"OleSetClipboard failed: HRESULT=0x{set_hr & 0xffffffff:08x}"
            flush_hr = int(ole.OleFlushClipboard())
            if flush_hr < 0:
                return False, f"OleFlushClipboard failed: HRESULT=0x{flush_hr & 0xffffffff:08x}"
        finally:
            _release_data_object(pointer)
            snapshot["ole_object"] = None

        actual_formats = _clipboard_formats()
        if actual_formats is None:
            return False, "could not open the OLE-restored clipboard for verification"
        if set(actual_formats) != set(expected_formats):
            return False, f"clipboard formats differ: expected {expected_formats}, got {actual_formats}"
        return True, f"OLE-restored and verified {len(expected_formats)} clipboard format(s)"

    for _ in range(5):
        if u.OpenClipboard(None):
            break
        time.sleep(0.05)
    else:
        for entry in entries:
            _release_clipboard_entry(entry)
        return False, "could not reopen the clipboard for restoration"

    ok = bool(u.EmptyClipboard())
    error = "could not empty the test clipboard"
    try:
        if ok:
            for entry in entries:
                fmt = entry["format"]
                if entry["kind"] == "global":
                    data = entry["data"]
                    handle = k.GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, len(data))
                    if not handle:
                        ok, error = False, f"could not allocate data for clipboard format {fmt}"
                        break
                    ptr = k.GlobalLock(handle)
                    if not ptr:
                        k.GlobalFree(handle)
                        ok, error = False, f"could not lock data for clipboard format {fmt}"
                        break
                    try:
                        ctypes.memmove(ptr, data, len(data))
                    finally:
                        k.GlobalUnlock(handle)
                else:
                    handle = entry["handle"]
                if not u.SetClipboardData(fmt, handle):
                    if entry["kind"] == "global":
                        k.GlobalFree(handle)
                    ok, error = False, f"could not restore clipboard format {fmt}"
                    break
                if entry["kind"] != "global":
                    entry["handle"] = None  # ownership transferred to the clipboard
    finally:
        u.CloseClipboard()

    # Delete duplicates that were not transferred if restoration stopped early.
    for entry in entries:
        _release_clipboard_entry(entry)
    if not ok:
        return False, error

    for _ in range(5):
        if u.OpenClipboard(None):
            break
        time.sleep(0.05)
    else:
        return False, "restored clipboard could not be reopened for verification"
    try:
        actual_formats = []
        fmt = 0
        while True:
            fmt = int(u.EnumClipboardFormats(fmt))
            if fmt == 0:
                break
            actual_formats.append(fmt)
        if set(actual_formats) != set(expected_formats):
            return False, f"clipboard formats differ: expected {expected_formats}, got {actual_formats}"
        for entry in entries:
            if entry["kind"] == "global":
                current = u.GetClipboardData(entry["format"])
                if not current or _global_bytes(current) != entry["data"]:
                    return False, f"clipboard bytes differ for format {entry['format']}"
            elif entry["kind"] == "palette":
                current = u.GetClipboardData(entry["format"])
                if not current or _palette_bytes(current) != entry["data"]:
                    return False, f"clipboard palette differs for format {entry['format']}"
            elif not u.GetClipboardData(entry["format"]):
                return False, f"clipboard handle missing for format {entry['format']}"
    finally:
        u.CloseClipboard()
    return True, f"restored and verified {len(entries)} clipboard format(s)"


def read_clipboard_dib() -> tuple[int, int, int, int, int, int, tuple[float, float, float] | None] | None:
    for _ in range(5):
        if u.OpenClipboard(None):
            try:
                if not u.IsClipboardFormatAvailable(CF_DIB):
                    return None
                h = u.GetClipboardData(CF_DIB)
                if not h:
                    return None
                size = k.GlobalSize(h)
                ptr = k.GlobalLock(h)
                if not ptr or size < 40:
                    return None
                try:
                    header = ctypes.string_at(ptr, 40)
                    bi_size, w, h_px, planes, bpp, comp, _img_sz = struct.unpack_from(
                        "<IiiHHII", header, 0
                    )
                    abs_h = abs(h_px)
                    center_rgb: tuple[float, float, float] | None = None
                    need = bi_size + w * abs_h * 4
                    if bpp == 32 and comp == 0 and w > 8 and abs_h > 8 and size >= need:
                        buf = ctypes.string_at(ptr, need)
                        cx0 = max(4, w // 2 - 24)
                        cx1 = min(w - 4, w // 2 + 24)
                        cy0 = max(4, abs_h // 2 - 24)
                        cy1 = min(abs_h - 4, abs_h // 2 + 24)
                        sr = sg = sb = cnt = 0
                        step = 2
                        for y in range(cy0, cy1, step):
                            row_off = bi_size + y * w * 4
                            for x in range(cx0, cx1, step):
                                off = row_off + x * 4
                                sb += buf[off]
                                sg += buf[off + 1]
                                sr += buf[off + 2]
                                cnt += 1
                        if cnt > 0:
                            center_rgb = (sr / cnt, sg / cnt, sb / cnt)
                    return (w, abs_h, bpp, int(size), bi_size, comp, center_rgb)
                finally:
                    k.GlobalUnlock(h)
            finally:
                u.CloseClipboard()
        time.sleep(0.05)
    return None


def launch(args: list[str] | None = None, tracker: list[subprocess.Popen] | None = None) -> subprocess.Popen:
    p = subprocess.Popen([str(EXE)] + (args or []), cwd=str(ROOT))
    if tracker is not None:
        tracker.append(p)
    deadline = time.time() + 15.0
    while time.time() < deadline:
        if p.poll() is not None:
            break
        ctrls = windows(p.pid, "MagControlWindow")
        if ctrls and ctrls[0][1]:
            break
        time.sleep(0.15)
    time.sleep(0.9)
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
    require_live = "--require-live-desktop" in sys.argv[1:]
    if not EXE.exists():
        print(f"error: {EXE} not found; run ./build.sh release first")
        return 1

    existing = find_running_magnifiers()
    if existing:
        print(
            f"error: magnifier.exe is already running (PIDs {existing}); "
            "close it before running verify_v120.py so this harness does not disrupt your session"
        )
        return 1

    ole_init_hr = int(ole.OleInitialize(None))
    if ole_init_hr < 0:
        print(f"error: OLE clipboard initialization failed: HRESULT=0x{ole_init_hr & 0xffffffff:08x}")
        return 1

    clipboard_backup, clipboard_error = snapshot_clipboard()
    if clipboard_backup is None:
        print(f"error: cannot safely preserve clipboard: {clipboard_error}; no test changes made")
        ole.OleUninitialize()
        return 1

    orig_cursor = wt.POINT()
    cursor_api_ok = bool(u.GetCursorPos(ctypes.byref(orig_cursor)))
    if not cursor_api_ok:
        restore_ok, restore_detail = restore_clipboard(clipboard_backup)
        print("error: cannot capture the original cursor position; no test changes made")
        if not restore_ok:
            print(f"error: clipboard snapshot cleanup failed: {restore_detail}")
        ole.OleUninitialize()
        return 1

    spawned: list[subprocess.Popen] = []
    backup_cfg = CONFIG.read_bytes() if CONFIG.exists() else None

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
        if require_live:
            print(f"    [FAIL] {label} -- {reason} (--require-live-desktop)")
            failures += 1
        else:
            print(f"    [SKIP] {label} -- {reason}")
            skipped += 1

    try:
        if CONFIG.exists():
            CONFIG.unlink()

        work = wt.RECT()
        u.SystemParametersInfoW(0x0030, 0, ctypes.byref(work), 0)
        work_w = work.right - work.left
        work_h = work.bottom - work.top

        p = launch(tracker=spawned)
        try:
            # ===============================================================
            # [1] Layout & 24 hotkey fields
            # ===============================================================
            print("\n[1] 3-column rebalanced layout & 24 hotkey fields (ZH/EN)")
            cw = windows(p.pid, "MagControlWindow")
            cw_w = cw[0][2][2] - cw[0][2][0] if cw else 0
            cw_h = cw[0][2][3] - cw[0][2][1] if cw else 0
            max_h = work_h * 3 // 4
            check(
                "settings window height <= 3/4 of primary work area",
                bool(cw) and cw_w > cw_h and cw_h <= max_h,
                f"{cw_w}x{cw_h} on {work_w}x{work_h} (limit <= {max_h})",
            )

            all_24 = all(find_child(p.pid, ID_HOTKEY_FIRST + i) is not None for i in range(24))
            check("all 24 hotkey fields created (1100..1123)", all_24)

            def get_text(hwnd: int | None) -> str:
                if not hwnd:
                    return ""
                b = ctypes.create_unicode_buffer(128)
                u.SendMessageW(hwnd, WM_GETTEXT, 128, ctypes.byref(b))
                return b.value

            f22 = get_text(find_child(p.pid, ID_HOTKEY_FIRST + 22))
            f23 = get_text(find_child(p.pid, ID_HOTKEY_FIRST + 23))
            check("ToggleFreeze (22) & CopyMagnified (23) default Unbound",
                  f22 in ("未设置", "unbound") and f23 in ("未设置", "unbound"),
                  f"22={f22!r} 23={f23!r}")

            zh_issues = check_layout_no_clip_or_overlap(p.pid)
            check("Chinese layout has zero clipping and zero overlap", not zh_issues,
                  "; ".join(zh_issues[:3]))

            en_btn = find_child(p.pid, ID_LANG_EN)
            zh_btn = find_child(p.pid, ID_LANG_ZH)
            if en_btn:
                u.SendMessageW(en_btn, BM_CLICK, 0, 0)
                time.sleep(0.9)
            en_leftover = [
                t for t in child_texts(p.pid)
                if any("\u4e00" <= c <= "\u9fff" for c in t) and t != "中文"
            ]
            en_issues = check_layout_no_clip_or_overlap(p.pid)
            check("English switch translates all v1.2.0 controls", not en_leftover,
                  str(en_leftover[:3]))
            check("English layout has zero clipping and zero overlap", not en_issues,
                  "; ".join(en_issues[:3]))

            # Narrow-window accessibility checks independently constrain each
            # axis, then verify that the corresponding scrollbar reaches the
            # controls at the far edge.
            if cw:
                ch = cw[0][0]
                original_rect = wt.RECT()
                u.GetWindowRect(ch, ctypes.byref(original_rect))
                mmi = MINMAXINFO()
                u.SendMessageW(ch, WM_GETMINMAXINFO, 0, ctypes.byref(mmi))
                min_w = mmi.ptMinTrackSize.x
                min_h = mmi.ptMinTrackSize.y
                u.SetWindowPos(ch, None, original_rect.left, original_rect.top,
                               min_w, cw_h, 0x0002 | 0x0004 | 0x0010)
                time.sleep(0.5)
                hsi = SCROLLINFO()
                hsi.cbSize = ctypes.sizeof(hsi)
                hsi.fMask = 0x17  # SIF_ALL
                has_h = bool(u.GetScrollInfo(ch, SB_HORZ, ctypes.byref(hsi))) and hsi.nMax > hsi.nPage
                style_narrow = u.GetWindowLongPtrW(ch, GWL_STYLE)
                u.SendMessageW(ch, WM_HSCROLL, SB_RIGHT, 0)
                time.sleep(0.4)
                quit_btn = find_child(p.pid, ID_QUIT_BTN)
                right_reachable = False
                if quit_btn:
                    qr = wt.RECT()
                    u.GetWindowRect(quit_btn, ctypes.byref(qr))
                    pt_l = wt.POINT(qr.left + 2, qr.top + 2)
                    pt_r = wt.POINT(qr.right - 2, qr.bottom - 2)
                    u.ScreenToClient(ch, ctypes.byref(pt_l))
                    u.ScreenToClient(ch, ctypes.byref(pt_r))
                    cr = wt.RECT()
                    u.GetClientRect(ch, ctypes.byref(cr))
                    right_reachable = (
                        0 <= pt_l.x < pt_r.x <= cr.right
                        and 0 <= pt_l.y < pt_r.y <= cr.bottom
                    )
                u.SetWindowPos(ch, None, original_rect.left, original_rect.top,
                               cw_w, min_h, 0x0002 | 0x0004 | 0x0010)
                time.sleep(0.5)
                vsi = SCROLLINFO()
                vsi.cbSize = ctypes.sizeof(vsi)
                vsi.fMask = 0x17
                has_v = bool(u.GetScrollInfo(ch, SB_VERT, ctypes.byref(vsi))) and vsi.nMax > vsi.nPage
                style_short = u.GetWindowLongPtrW(ch, GWL_STYLE)
                u.SendMessageW(ch, WM_VSCROLL, SB_BOTTOM, 0)
                time.sleep(0.4)
                quit_btn = find_child(p.pid, ID_QUIT_BTN)
                v_reachable = False
                if quit_btn:
                    qr = wt.RECT()
                    u.GetWindowRect(quit_btn, ctypes.byref(qr))
                    pt_l = wt.POINT(qr.left + 2, qr.top + 2)
                    pt_r = wt.POINT(qr.right - 2, qr.bottom - 2)
                    u.ScreenToClient(ch, ctypes.byref(pt_l))
                    u.ScreenToClient(ch, ctypes.byref(pt_r))
                    cr = wt.RECT()
                    u.GetClientRect(ch, ctypes.byref(cr))
                    v_reachable = (
                        0 <= pt_l.x < pt_r.x <= cr.right
                        and 0 <= pt_l.y < pt_r.y <= cr.bottom
                    )
                u.SetWindowPos(ch, None, original_rect.left, original_rect.top,
                               cw_w, cw_h, 0x0002 | 0x0004 | 0x0010)
                time.sleep(0.5)
                check(
                    "horizontal scrollbar appears and reaches right-side controls when width is constrained",
                    min_w < cw_w and has_h and bool(style_narrow & WS_HSCROLL) and right_reachable,
                    f"style=0x{style_narrow & 0xffffffff:08x} min_w={min_w} cw_w={cw_w} hscroll={has_h} ({hsi.nMin}..{hsi.nMax} page={hsi.nPage}) reachable={right_reachable}",
                )
                check(
                    "vertical scrollbar appears and reaches footer controls when height is constrained",
                    min_h < cw_h and has_v and bool(style_short & WS_VSCROLL) and v_reachable,
                    f"style=0x{style_short & 0xffffffff:08x} min_h={min_h} cw_h={cw_h} vscroll={has_v} ({vsi.nMin}..{vsi.nMax} page={vsi.nPage}) reachable={v_reachable}",
                )

            if zh_btn:
                u.SendMessageW(zh_btn, BM_CLICK, 0, 0)
                time.sleep(0.7)

            # Run the real window/layout assertions in isolation. This mode is
            # safe for a quick desktop check and skips clipboard/pointer tests.
            if "--layout-only" in sys.argv[1:]:
                code = stop_app(p)
                check("layout-only instance exited cleanly", code == 0, f"exit={code}")
                if failures == 0:
                    print("PASS: layout-only checks")
                else:
                    print(f"FAIL: {failures} layout check(s)")
                return 0 if failures == 0 else 1

            # ===============================================================
            # [2] P0-1 show_border & P0-2 Backspace/Delete hotkey unbind
            # ===============================================================
            print("\n[2] P0: show_border toggle & Backspace/Delete hotkey unbind")
            border_chk = find_child(p.pid, ID_SHOW_BORDER)
            if border_chk:
                u.SendMessageW(border_chk, BM_CLICK, 0, 0)
                time.sleep(0.6)
                b_off = read_cfg().get("show_border") is False
                u.SendMessageW(border_chk, BM_CLICK, 0, 0)
                time.sleep(0.6)
                b_on = read_cfg().get("show_border") is True
                check("show_border checkbox toggles and persists live", b_off and b_on)
            else:
                check("show_border checkbox found", False)

            # Unbind GrowWidth (index 9, Ctrl+Alt+Right = VK_RIGHT 0x27) using Backspace
            ca = MOD_CONTROL | MOD_ALT | MOD_NOREPEAT
            owned_before = owns_hotkey(ca, 0x27)
            gw_edit = find_child(p.pid, ID_HOTKEY_FIRST + ACT_GROW_WIDTH)
            if gw_edit:
                u.SendMessageW(gw_edit, WM_LBUTTONDOWN, 0x0001, 0)
                time.sleep(0.3)
                u.SendMessageW(gw_edit, WM_KEYDOWN, 0x08, 0)  # VK_BACK
                time.sleep(0.8)
                gw_cfg = read_cfg().get("hotkeys", {}).get("GrowWidth")
                gw_txt = get_text(gw_edit)
                owned_after = owns_hotkey(ca, 0x27)
                check(
                    "Backspace unbinds hotkey to [0, 0] and releases OS registration",
                    owned_before and gw_cfg == [0, 0] and gw_txt in ("未设置", "unbound")
                    and (not owned_after),
                    f"before={owned_before} cfg={gw_cfg} txt={gw_txt!r} after={owned_after}",
                )
            else:
                check("GrowWidth hotkey edit found", False)

            # ===============================================================
            # [3] P0-3 FPS presets (Follow Screen), corner radius, start_in_pass_through
            # ===============================================================
            print("\n[3] P0: FPS (Follow Screen), corner radius slider, start_in_pass_through")
            fps_follow = find_child(p.pid, ID_FPS_FOLLOW)
            fps_120 = find_child(p.pid, ID_FPS_120)
            fps_60 = find_child(p.pid, ID_FPS_60)
            if fps_follow and fps_120 and fps_60:
                u.SendMessageW(fps_follow, BM_CLICK, 0, 0)
                time.sleep(0.6)
                v_auto = read_cfg().get("target_fps")
                u.SendMessageW(fps_120, BM_CLICK, 0, 0)
                time.sleep(0.6)
                v_120 = read_cfg().get("target_fps")
                u.SendMessageW(fps_60, BM_CLICK, 0, 0)
                time.sleep(0.6)
                v_60 = read_cfg().get("target_fps")
                check("target_fps Follow Screen (0) / 120 / 60 buttons persist",
                      v_auto == 0 and v_120 == 120 and v_60 == 60,
                      f"auto={v_auto} 120={v_120} 60={v_60}")
            else:
                check("target_fps preset buttons found", False)

            corner_slider = find_child(p.pid, ID_CORNER_SLIDER)
            shape_rounded = find_child(p.pid, ID_SHAPE_ROUNDED)
            shape_rect = find_child(p.pid, ID_SHAPE_RECT)
            if corner_slider and shape_rounded and shape_rect:
                en_rect = bool(u.IsWindowEnabled(corner_slider))
                u.SendMessageW(shape_rounded, BM_CLICK, 0, 0)
                time.sleep(0.6)
                en_round = bool(u.IsWindowEnabled(corner_slider))
                drag_slider(corner_slider, 0.5)
                time.sleep(0.7)
                rad = read_cfg().get("selection_corner_radius_px", -1)
                u.SendMessageW(shape_rect, BM_CLICK, 0, 0)
                time.sleep(0.5)
                check(
                    "corner radius slider gates on RoundedRectangle and persists",
                    (not en_rect) and en_round and rad > 20,
                    f"en_rect={en_rect} en_round={en_round} radius={rad}",
                )
            else:
                check("corner radius slider & shape buttons found", False)

            # ===============================================================
            # [4] P1-1 Freeze frame & Copy magnified view (CF_DIB)
            # ===============================================================
            print("\n[4] P1: Freeze frame & Copy magnified view (CF_DIB)")
            # Copy while magnifier is Off -> notice asks to start magnifier
            copy_btn = find_child(p.pid, ID_COPY_BTN)
            freeze_btn = find_child(p.pid, ID_FREEZE_BTN)
            if copy_btn:
                check("freeze/copy buttons are disabled while Off",
                      not u.IsWindowEnabled(copy_btn) and not u.IsWindowEnabled(freeze_btn))
                press(p.pid, ACT_COPY_MAGNIFIED, settle=0.1)
                time.sleep(0.7)
                st_off_copy = status_line(p.pid)
                check("copy while Off shows helpful notice without crashing",
                      ("开启放大" in st_off_copy) or ("Start magnifier" in st_off_copy),
                      st_off_copy[-80:])

            # Turn magnifier ON
            press(p.pid, ACT_TOGGLE, settle=1.5)
            ov = windows(p.pid, "MagOverlayWindow")
            ov_visible = bool(ov and ov[0][1])
            check("magnifier turns on for freeze/copy tests", ov_visible)

            def copy_and_read_dib(trigger=None) -> tuple[int, int, int, int, int, int, tuple[float, float, float] | None] | None:
                clear_clipboard()
                if trigger is None:
                    press(p.pid, ACT_COPY_MAGNIFIED, settle=1.0)
                else:
                    trigger()
                    time.sleep(1.0)
                return read_clipboard_dib()

            # Real pixel-level Freeze verification across all three entry points:
            # hotkey (22), tray command (1009), and settings footer button (1305).
            pumps = windows(p.pid, "MagHostPumpWindow")
            if ov_visible and cursor_api_ok:
                import tkinter as tk

                sel_rect = read_cfg().get("selection_bounds_px", [0, 0, 320, 240])
                sx0, sy0, sx1, sy1 = [int(v) for v in sel_rect]
                u.SetCursorPos(work.left + 8, work.top + 8)
                swatch = tk.Tk()
                try:
                    swatch.overrideredirect(True)
                    swatch.attributes("-topmost", True)
                    swatch.geometry(f"{max(32, sx1 - sx0)}x{max(32, sy1 - sy0)}+{sx0}+{sy0}")
                    canvas = tk.Canvas(
                        swatch,
                        width=max(32, sx1 - sx0),
                        height=max(32, sy1 - sy0),
                        highlightthickness=0,
                        bg="#ff2020",
                    )
                    canvas.pack()
                    swatch.update()
                    time.sleep(0.8)

                    dib_red = copy_and_read_dib()
                    rgb_red = dib_red[6] if dib_red else None
                    is_red = lambda c: c is not None and c[0] > 180 and c[1] < 70 and c[2] < 70
                    is_green = lambda c: c is not None and c[1] > 180 and c[0] < 70 and c[2] < 70
                    is_blue = lambda c: c is not None and c[2] > 180 and c[0] < 70 and c[1] < 95
                    check(
                        "live magnified CF_DIB reflects red source swatch before freeze",
                        is_red(rgb_red),
                        f"rgb={rgb_red}",
                    )

                    # Entry 1: Hotkey 22 engages freeze; changing source to green must not change output.
                    press(p.pid, ACT_TOGGLE_FREEZE, settle=0.8)
                    st_frozen = status_line(p.pid)
                    is_frozen_ui = ("已冻结" in st_frozen) or ("Frozen" in st_frozen)
                    canvas.configure(bg="#20ff20")
                    swatch.update()
                    time.sleep(0.8)
                    dib_frozen_hk = copy_and_read_dib()
                    rgb_frozen_hk = dib_frozen_hk[6] if dib_frozen_hk else None
                    check(
                        "Freeze hotkey (22) locks GPU pixels (stays red after source turns green)",
                        is_frozen_ui and is_red(rgb_frozen_hk),
                        f"ui={is_frozen_ui} rgb={rgb_frozen_hk}",
                    )

                    # Entry 2: Tray command 1009 unfreezes; output must update to green.
                    if pumps:
                        u.PostMessageW(pumps[0][0], WM_COMMAND, CMD_TOGGLE_FREEZE, 0)
                        time.sleep(0.9)
                    st_unfrozen = status_line(p.pid)
                    dib_unfrozen_tray = copy_and_read_dib()
                    rgb_unfrozen_tray = dib_unfrozen_tray[6] if dib_unfrozen_tray else None
                    check(
                        "tray CmdToggleFreeze (1009) unfreezes and output updates to green",
                        ("已冻结" not in st_unfrozen)
                        and ("Frozen" not in st_unfrozen)
                        and is_green(rgb_unfrozen_tray),
                        f"rgb={rgb_unfrozen_tray}",
                    )

                    # Entry 3: Settings footer button (1305) freezes (stays green when source turns blue)
                    # and clicking it again unfreezes (updates to blue).
                    if freeze_btn:
                        u.SendMessageW(freeze_btn, BM_CLICK, 0, 0)
                        time.sleep(0.8)
                        st_btn_frozen = status_line(p.pid)
                        btn_frozen_ui = ("已冻结" in st_btn_frozen) or ("Frozen" in st_btn_frozen)
                        canvas.configure(bg="#2040ff")
                        swatch.update()
                        time.sleep(0.8)
                        dib_frozen_btn = copy_and_read_dib()
                        rgb_frozen_btn = dib_frozen_btn[6] if dib_frozen_btn else None
                        check(
                            "settings Freeze button (1305) locks GPU pixels (stays green after source turns blue)",
                            btn_frozen_ui and is_green(rgb_frozen_btn),
                            f"ui={btn_frozen_ui} rgb={rgb_frozen_btn}",
                        )

                        u.SendMessageW(freeze_btn, BM_CLICK, 0, 0)
                        time.sleep(0.9)
                        st_btn_live = status_line(p.pid)
                        dib_live_btn = copy_and_read_dib()
                        rgb_live_btn = dib_live_btn[6] if dib_live_btn else None
                        check(
                            "settings Freeze button (1305) unfreezes and output updates to blue",
                            ("已冻结" not in st_btn_live)
                            and ("Frozen" not in st_btn_live)
                            and is_blue(rgb_live_btn),
                            f"rgb={rgb_live_btn}",
                        )
                    else:
                        check("settings Freeze button (1305) found", False)
                finally:
                    swatch.destroy()
            else:
                # Non-active / sandbox desktop: still exercise UI state transitions
                # without faking pixel-freeze verification.
                press(p.pid, ACT_TOGGLE_FREEZE, settle=0.8)
                st_frozen = status_line(p.pid)
                if pumps:
                    u.PostMessageW(pumps[0][0], WM_COMMAND, CMD_TOGGLE_FREEZE, 0)
                    time.sleep(0.8)
                if freeze_btn:
                    u.SendMessageW(freeze_btn, BM_CLICK, 0, 0)
                    time.sleep(0.6)
                    u.SendMessageW(freeze_btn, BM_CLICK, 0, 0)
                    time.sleep(0.6)
                skip(
                    "GPU Freeze pixel invariance across hotkey / tray / settings button",
                    f"non-active desktop cannot run live capture pixel check (status={st_frozen[:60]!r})",
                )

            # Copy magnified view to clipboard (CF_DIB): verify success AND failure handling
            if ov_visible:
                ov_w = ov[0][2][2] - ov[0][2][0]
                ov_h = ov[0][2][3] - ov[0][2][1]
                dib = copy_and_read_dib()
                st_copied = status_line(p.pid)
                if dib is None and not cursor_api_ok:
                    skip("CopyMagnified writes valid 32-bit CF_DIB",
                         "non-active desktop had no captured frame to render/copy")
                else:
                    expected_tag = f"({ov_w}x{ov_h})"
                    status_ok = (
                        ("已复制放大画面" in st_copied or "Copied view" in st_copied)
                        and expected_tag in st_copied
                    )
                    dib_ok = (
                        dib is not None
                        and dib[0] == ov_w
                        and dib[1] == ov_h
                        and dib[2] == 32
                        and dib[3] >= 40 + ov_w * ov_h * 4
                        and dib[4] == 40
                        and dib[5] == 0  # BI_RGB
                    )
                    check(
                        "CopyMagnified (23) writes 32-bit CF_DIB matching overlay size & reports success",
                        dib_ok and status_ok,
                        f"dib={dib[:6] if dib else None} expected=({ov_w},{ov_h},32,BI_RGB) status={st_copied[-70:]!r}",
                    )

                    def valid_copy_result(candidate, status):
                        valid_dib = (
                            candidate is not None
                            and candidate[0] == ov_w
                            and candidate[1] == ov_h
                            and candidate[2] == 32
                            and candidate[3] >= 40 + ov_w * ov_h * 4
                            and candidate[4] == 40
                            and candidate[5] == 0
                        )
                        reported = (
                            ("已复制放大画面" in status or "Copied view" in status)
                            and expected_tag in status
                        )
                        return valid_dib and reported

                    dib_button = (
                        copy_and_read_dib(lambda: u.SendMessageW(copy_btn, BM_CLICK, 0, 0))
                        if copy_btn else None
                    )
                    st_button = status_line(p.pid)
                    check(
                        "settings Copy button writes matching CF_DIB and reports success",
                        copy_btn is not None and valid_copy_result(dib_button, st_button),
                        f"dib={dib_button[:6] if dib_button else None} status={st_button[-70:]!r}",
                    )

                    if pumps:
                        dib_tray = copy_and_read_dib(
                            lambda: u.PostMessageW(pumps[0][0], WM_COMMAND, CMD_COPY_MAGNIFIED, 0)
                        )
                        st_tray = status_line(p.pid)
                        tray_ok = valid_copy_result(dib_tray, st_tray)
                    else:
                        dib_tray = None
                        st_tray = ""
                        tray_ok = False
                    check(
                        "tray Copy magnified command writes matching CF_DIB and reports success",
                        tray_ok,
                        f"dib={dib_tray[:6] if dib_tray else None} status={st_tray[-70:]!r}",
                    )

                    # Failure path: hold the clipboard lock from our process while
                    # requesting a copy so OpenClipboard retries exhaust cleanly
                    # and the UI reports CopyFailed without crashing.
                    if u.OpenClipboard(None):
                        try:
                            press(p.pid, ACT_COPY_MAGNIFIED, settle=0.9)
                        finally:
                            u.CloseClipboard()
                        time.sleep(0.7)
                        st_fail = status_line(p.pid)
                        fail_reported = (
                            "复制放大画面失败" in st_fail
                            or "Failed to copy magnified view" in st_fail
                        )
                        check(
                            "CopyMagnified surfaces failure notice when clipboard is busy",
                            fail_reported,
                            st_fail[-80:],
                        )
                    else:
                        skip("CopyMagnified surfaces failure notice when clipboard is busy",
                             "harness could not lock clipboard")

            # ===============================================================
            # [5] P1-2 Opacity, P2-2 Color filter, P2-1 Crosshair
            # ===============================================================
            print("\n[5] P1/P2: Opacity slider, Color filter, Centre crosshair")
            op_slider = find_child(p.pid, ID_OPACITY_SLIDER)
            if op_slider:
                drag_slider(op_slider, 0.5)
                time.sleep(0.7)
                op_mid = read_cfg().get("window_opacity_pct", 100)
                drag_slider(op_slider, 1.0)
                time.sleep(0.7)
                op_full = read_cfg().get("window_opacity_pct", 0)
                check("opacity slider updates window_opacity_pct live & persists",
                      50 <= op_mid <= 70 and op_full == 100,
                      f"mid={op_mid}% full={op_full}%")
            else:
                check("opacity slider found", False)

            cf_inv = find_child(p.pid, ID_CFILTER_INVERT)
            cf_con = find_child(p.pid, ID_CFILTER_CONTRAST)
            cf_nor = find_child(p.pid, ID_CFILTER_NORMAL)
            if cf_inv and cf_con and cf_nor:
                u.SendMessageW(cf_inv, BM_CLICK, 0, 0)
                time.sleep(0.5)
                c1 = read_cfg().get("color_filter")
                u.SendMessageW(cf_con, BM_CLICK, 0, 0)
                time.sleep(0.5)
                c2 = read_cfg().get("color_filter")
                u.SendMessageW(cf_nor, BM_CLICK, 0, 0)
                time.sleep(0.5)
                c3 = read_cfg().get("color_filter")
                check("color filter switches Invert / GrayHighContrast / Normal",
                      c1 == "Invert" and c2 == "GrayHighContrast" and c3 == "Normal",
                      f"{c1} -> {c2} -> {c3}")
            else:
                check("color filter buttons found", False)

            xhair = find_child(p.pid, ID_SHOW_CROSSHAIR)
            if xhair:
                u.SendMessageW(xhair, BM_CLICK, 0, 0)
                time.sleep(0.5)
                x_on = read_cfg().get("show_crosshair") is True
                u.SendMessageW(xhair, BM_CLICK, 0, 0)
                time.sleep(0.5)
                x_off = read_cfg().get("show_crosshair") is False
                check("centre crosshair checkbox toggles & persists", x_on and x_off)
            else:
                check("centre crosshair checkbox found", False)

            # ===============================================================
            # [6] P2-1 Floating Lens sub-mode & lossless window restoration
            # ===============================================================
            print("\n[6] P2: Floating Lens tracking, zoom sizing & edge recovery")
            follow_chk = find_child(p.pid, ID_FOLLOW_CURSOR)
            float_chk = find_child(p.pid, ID_FLOATING_LENS)
            if follow_chk and float_chk:
                en_without_follow = bool(u.IsWindowEnabled(float_chk))
                fixed_rect = windows(p.pid, "MagOverlayWindow")[0][2]
                fixed_pos_cfg = read_cfg().get("output_position_px")

                u.SendMessageW(follow_chk, BM_CLICK, 0, 0)
                time.sleep(0.6)
                en_with_follow = bool(u.IsWindowEnabled(float_chk))
                check("Floating Lens checkbox enables only when Follow Cursor is ON",
                      (not en_without_follow) and en_with_follow)

                u.SendMessageW(float_chk, BM_CLICK, 0, 0)
                time.sleep(0.6)
                if not cursor_api_ok or not u.SetCursorPos(work.left + 120, work.top + 120):
                    skip("Floating Lens tracks through pass-through and recovers from a work-area edge",
                         "non-active desktop denied SetCursorPos")
                else:
                    # Shrink overlay to 400x300 so old and new floating positions
                    # are well separated for edge-dwell non-overlap verification.
                    orig_sz = (fixed_rect[2] - fixed_rect[0], fixed_rect[3] - fixed_rect[1])
                    w_edit = find_child(p.pid, ID_OUT_W)
                    h_edit = find_child(p.pid, ID_OUT_H)
                    apply_btn = find_child(p.pid, ID_OUT_APPLY)
                    if w_edit and h_edit and apply_btn:
                        u.SendMessageW(w_edit, 0x000C, 0, ctypes.create_unicode_buffer("400"))
                        u.SendMessageW(h_edit, 0x000C, 0, ctypes.create_unicode_buffer("300"))
                        u.SendMessageW(apply_btn, BM_CLICK, 0, 0)
                        time.sleep(0.6)

                    u.SetCursorPos(work.left + 120, work.top + 120)
                    time.sleep(0.7)
                    r_tl = windows(p.pid, "MagOverlayWindow")[0][2]

                    # Follow Cursor keeps the selected source aperture stable,
                    # so changing zoom must resize the lens to keep that aperture
                    # visible at the requested scale.
                    cfg_zoom_before = read_cfg()
                    selection = cfg_zoom_before.get("selection_bounds_px", [0, 0, 320, 240])
                    source_w = int(selection[2]) - int(selection[0])
                    source_h = int(selection[3]) - int(selection[1])
                    factor_before = int(cfg_zoom_before["factor_q16"])

                    def expected_factor_size(factor: int) -> tuple[int, int]:
                        virtual_w = max(1, u.GetSystemMetrics(78))
                        virtual_h = max(1, u.GetSystemMetrics(79))
                        width = (source_w * factor + 32768) // 65536
                        height = (source_h * factor + 32768) // 65536
                        return min(width, virtual_w), min(height, virtual_h)

                    press(p.pid, ACT_ZOOM_IN, settle=0.6)
                    r_zoomed = windows(p.pid, "MagOverlayWindow")[0][2]
                    factor_zoomed = int(read_cfg()["factor_q16"])
                    press(p.pid, ACT_ZOOM_OUT, settle=0.6)
                    r_zoom_restored = windows(p.pid, "MagOverlayWindow")[0][2]
                    factor_restored = int(read_cfg()["factor_q16"])
                    size_zoomed = (r_zoomed[2] - r_zoomed[0], r_zoomed[3] - r_zoomed[1])
                    size_restored = (
                        r_zoom_restored[2] - r_zoom_restored[0],
                        r_zoom_restored[3] - r_zoom_restored[1],
                    )
                    expected_zoomed = expected_factor_size(factor_zoomed)
                    expected_restored = expected_factor_size(factor_before)
                    check("Floating Lens resizes with zoom and returns to its factor-based size",
                          factor_zoomed > factor_before and factor_restored == factor_before
                          and size_zoomed == expected_zoomed
                          and size_restored == expected_restored,
                          f"factor={factor_before}->{factor_zoomed}->{factor_restored} "
                          f"size={r_tl}->{size_zoomed}->{size_restored} "
                          f"expected={expected_zoomed}->{expected_restored}")

                    u.SetCursorPos(work.right - 80, work.bottom - 80)
                    time.sleep(0.7)
                    r_br = windows(p.pid, "MagOverlayWindow")[0][2]
                    moved = r_tl != r_br
                    flipped_inside = (
                        r_br[0] >= work.left
                        and r_br[1] >= work.top
                        and r_br[2] <= work.right
                        and r_br[3] <= work.bottom
                        and r_br[0] < work.right - 80
                    )
                    check("Floating Lens moves with cursor and flips inside screen edge",
                          moved and flipped_inside,
                          f"tl={r_tl} br={r_br} work=({work.left},{work.top},{work.right},{work.bottom})")

                    # Enter PassThrough while Floating Lens is active: the lens
                    # still follows the cursor; dwelling on the monitor edge
                    # arms recovery, clicking recovers Interactive, then it
                    # resumes tracking.
                    press(p.pid, ACT_TOGGLE_PASSTHROUGH, settle=0.8)
                    st_pt = status_line(p.pid)
                    r_before_pt_move = windows(p.pid, "MagOverlayWindow")[0][2]
                    in_pt = ("鼠标穿透" in st_pt) or ("click-through" in st_pt)
                    u.SetCursorPos(work.left + 240, work.top + 240)
                    time.sleep(0.7)
                    r_following_pt = windows(p.pid, "MagOverlayWindow")[0][2]
                    check("PassThrough keeps Floating Lens following the cursor",
                          in_pt and r_following_pt != r_before_pt_move,
                          f"before={r_before_pt_move} after={r_following_pt} status={st_pt[:80]}")

                    # In click-through follow mode, recover at the monitor edge
                    # instead of the moving lens border.
                    u.SetCursorPos(work.left + 2, work.top + work_h // 2)
                    time.sleep(1.1)
                    r_armed = windows(p.pid, "MagOverlayWindow")[0][2]
                    st_armed = status_line(p.pid)
                    is_armed = ("边缘唤回" in st_armed) or ("armed" in st_armed)
                    check("dwelling on monitor edge arms Floating Lens recovery",
                          is_armed,
                          f"rect={r_armed} cursor=({work.left + 2},{work.top + work_h // 2}) "
                          f"status={st_armed[:80]}")

                    # The armed lens is placed at the cursor so a click restores
                    # Interactive, then moving confirms follow resumes.
                    u.mouse_event(0x0002, 0, 0, 0, 0)  # LEFTDOWN
                    time.sleep(0.05)
                    u.mouse_event(0x0004, 0, 0, 0, 0)  # LEFTUP
                    time.sleep(0.7)
                    st_inter = status_line(p.pid)
                    is_inter = ("可操作" in st_inter) or ("interactive" in st_inter)
                    u.SetCursorPos(work.left + 160, work.top + 160)
                    time.sleep(0.7)
                    r_resumed = windows(p.pid, "MagOverlayWindow")[0][2]
                    check("clicking armed Floating Lens returns to Interactive and resumes tracking",
                          is_inter and r_resumed != r_armed and r_resumed[0] > r_armed[0],
                          f"inter={is_inter} armed={r_armed} resumed={r_resumed}")

                    # Repeat recovery at the right work-area edge. The pointer
                    # must land inside the half-open window rect or this click
                    # will pass through to the desktop below.
                    press(p.pid, ACT_TOGGLE_PASSTHROUGH, settle=0.8)
                    right_cursor = (work.right - 2, work.top + work_h // 2)
                    if not u.SetCursorPos(*right_cursor):
                        skip("right-edge Floating Lens recovery keeps the cursor inside and clickable",
                             "active desktop denied SetCursorPos at the right work-area edge")
                    else:
                        time.sleep(1.1)
                        r_armed_right = windows(p.pid, "MagOverlayWindow")[0][2]
                        st_armed_right = status_line(p.pid)
                        is_armed_right = ("边缘唤回" in st_armed_right) or ("armed" in st_armed_right)
                        pointer_inside = (
                            r_armed_right[0] <= right_cursor[0] < r_armed_right[2]
                            and r_armed_right[1] <= right_cursor[1] < r_armed_right[3]
                        )
                        check("right-edge dwell arms and places the pointer inside Floating Lens",
                              is_armed_right and pointer_inside,
                              f"cursor={right_cursor} rect={r_armed_right} "
                              f"status={st_armed_right[:80]}")
                        u.mouse_event(0x0002, 0, 0, 0, 0)  # LEFTDOWN
                        time.sleep(0.05)
                        u.mouse_event(0x0004, 0, 0, 0, 0)  # LEFTUP
                        time.sleep(0.7)
                        st_inter_right = status_line(p.pid)
                        is_inter_right = (("可操作" in st_inter_right)
                                          or ("interactive" in st_inter_right))
                        check("clicking at the right edge restores Floating Lens interaction",
                              is_inter_right,
                              f"status={st_inter_right[:80]}")

                    # Restore original window size before verifying lossless fixed-position restore.
                    if w_edit and h_edit and apply_btn:
                        u.SendMessageW(w_edit, 0x000C, 0, ctypes.create_unicode_buffer(str(orig_sz[0])))
                        u.SendMessageW(h_edit, 0x000C, 0, ctypes.create_unicode_buffer(str(orig_sz[1])))
                        u.SendMessageW(apply_btn, BM_CLICK, 0, 0)
                        time.sleep(0.6)

                # Turn off Floating Lens & Follow Cursor -> fixed position restored
                u.SendMessageW(float_chk, BM_CLICK, 0, 0)
                time.sleep(0.7)
                restored_rect = windows(p.pid, "MagOverlayWindow")[0][2]
                restored_pos_cfg = read_cfg().get("output_position_px")
                u.SendMessageW(follow_chk, BM_CLICK, 0, 0)
                time.sleep(0.5)
                check("disabling Floating Lens restores fixed window position losslessly",
                      restored_rect == fixed_rect and restored_pos_cfg == fixed_pos_cfg,
                      f"fixed={fixed_rect} restored={restored_rect}")
            else:
                check("Follow Cursor & Floating Lens checkboxes found", False)

            # Enable start_in_pass_through for the cold-start test below
            spt_chk = find_child(p.pid, ID_START_PASS_THROUGH)
            if spt_chk:
                u.SendMessageW(spt_chk, BM_CLICK, 0, 0)
                time.sleep(0.7)
                check("start_in_pass_through checkbox persists",
                      read_cfg().get("start_in_pass_through") is True)
            else:
                check("start_in_pass_through checkbox found", False)

        finally:
            code = stop_app(p)
            check("initial instance exited cleanly", code == 0, f"exit={code}")

        # Cold-start check for start_in_pass_through = true
        p2 = launch(tracker=spawned)
        try:
            time.sleep(0.8)
            ov2 = windows(p2.pid, "MagOverlayWindow")
            st2 = status_line(p2.pid)
            pt_state = ("鼠标穿透" in st2) or ("click-through" in st2)
            # On a non-active/sandbox desktop capture fails immediately and
            # transitions PassThrough -> Suspended while keeping the overlay
            # visible and click-through. Require exact PassThrough on live desktop.
            if not pt_state and (not cursor_api_ok) and bool(ov2 and ov2[0][1]) and (
                ("已暂停" in st2) or ("suspended" in st2)
            ):
                skip("start_in_pass_through=true launches active in pass-through state",
                     "overlay launched visible, then non-active desktop capture loss entered Suspended")
            else:
                check("start_in_pass_through=true launches active in pass-through state",
                      bool(ov2 and ov2[0][1]) and pt_state,
                      st2[:100])
        finally:
            code2 = stop_app(p2)
            check("pass-through cold-start instance exited cleanly", code2 == 0, f"exit={code2}")

    finally:
        for proc in spawned:
            if proc.poll() is None:
                try:
                    stop_app(proc)
                except Exception as exc:
                    check("test instance cleanup completed", False, str(exc))
        spawned_pids = {proc.pid for proc in spawned}
        for proc in spawned:
            if proc.poll() is None:
                subprocess.run(
                    ["taskkill", "/F", "/PID", str(proc.pid)],
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                    check=False,
                )
        deadline = time.monotonic() + 3.0
        while time.monotonic() < deadline:
            alive = [proc.pid for proc in spawned if proc.poll() is None]
            if not alive:
                break
            time.sleep(0.1)
        try:
            remaining = find_running_magnifiers()
            check("no magnifier test process remains", not remaining,
                  f"PIDs={remaining}; test PIDs={sorted(spawned_pids)}")
        except Exception as exc:
            check("no magnifier test process remains", False, str(exc))

        cursor_restored = False
        cursor_check = wt.POINT()
        try:
            cursor_restored = bool(u.SetCursorPos(orig_cursor.x, orig_cursor.y))
            cursor_restored = cursor_restored and bool(u.GetCursorPos(ctypes.byref(cursor_check)))
            cursor_restored = cursor_restored and (cursor_check.x, cursor_check.y) == (
                orig_cursor.x,
                orig_cursor.y,
            )
        except Exception as exc:
            check("original cursor position restored", False, str(exc))
        else:
            check(
                "original cursor position restored",
                cursor_restored,
                f"expected=({orig_cursor.x},{orig_cursor.y}) "
                f"actual=({cursor_check.x},{cursor_check.y})",
            )

        try:
            if backup_cfg is not None:
                CONFIG.parent.mkdir(parents=True, exist_ok=True)
                CONFIG.write_bytes(backup_cfg)
            elif CONFIG.exists():
                CONFIG.unlink()
            config_restored = (
                CONFIG.read_bytes() == backup_cfg if backup_cfg is not None else not CONFIG.exists()
            )
            check("original config.json state restored", config_restored)
        except Exception as exc:
            check("original config.json state restored", False, str(exc))

        try:
            clipboard_restored, clipboard_detail = restore_clipboard(clipboard_backup)
            check("original clipboard restored and verified", clipboard_restored, clipboard_detail)
        except Exception as exc:
            check("original clipboard restored and verified", False, str(exc))
        finally:
            ole.OleUninitialize()

    print("\n" + "=" * 54)
    if failures == 0:
        print(f"PASS ({skipped} skipped)" if skipped else "PASS")
    else:
        print(f"FAIL: {failures} check(s) failed ({skipped} skipped)")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
