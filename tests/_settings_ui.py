"""Shared native settings helpers; callers must import _test_profile first."""
import ctypes as c
import ctypes.wintypes as w
import time

u = c.WinDLL("user32", use_last_error=True)
u.GetParent.argtypes = [w.HWND]
u.GetParent.restype = w.HWND
u.GetDlgItem.argtypes = [w.HWND, c.c_int]
u.GetDlgItem.restype = w.HWND
u.GetWindowLongPtrW.argtypes = [w.HWND, c.c_int]
u.GetWindowLongPtrW.restype = c.c_ssize_t
u.SendMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
u.SendMessageW.restype = c.c_ssize_t


def reveal_control(hwnd):
    """Expand the owning drawer before an existing harness operates a field.

    Use the child's WS_VISIBLE bit: some capture suites deliberately hide the
    entire settings window and must keep it hidden while exercising commands.
    """
    if not hwnd or u.GetWindowLongPtrW(hwnd, -16) & 0x10000000:
        return
    ident = u.GetDlgCtrlID(hwnd)
    drawer = 1251 if 1100 <= ident <= 1124 else 1250
    toggle = u.GetDlgItem(u.GetParent(hwnd), drawer)
    if toggle:
        u.SendMessageW(toggle, 0x00F5, 0, 0)
        time.sleep(.15)


def set_drawers(parent, advanced=False, hotkeys=False):
    for toggle, probe, want in ((1250, 1210, advanced), (1251, 1100, hotkeys)):
        button = u.GetDlgItem(parent, toggle)
        child = u.GetDlgItem(parent, probe)
        if button and child and bool(u.GetWindowLongPtrW(child, -16) & 0x10000000) != want:
            u.SendMessageW(button, 0x00F5, 0, 0)
            time.sleep(.15)


def layout_issues(parent):
    """Check all shown children against the scrollable canvas, plus overlap.

    A child below the fold is valid only if the native scroll range reaches it.
    Text ink/width is checked separately by the v130 live typography tests.
    """
    class ScrollInfo(c.Structure):
        _fields_ = [("cbSize", w.UINT), ("fMask", w.UINT), ("nMin", c.c_int),
                    ("nMax", c.c_int), ("nPage", w.UINT), ("nPos", c.c_int),
                    ("nTrackPos", c.c_int)]
    rc = w.RECT()
    u.GetClientRect(parent, c.byref(rc))
    bounds, offsets = [rc.right, rc.bottom], [0, 0]
    for axis in (0, 1):
        info = ScrollInfo(c.sizeof(ScrollInfo), 0x17)
        # Windows retains a removed scrollbar's old SCROLLINFO. Its range is
        # irrelevant once the live frame is large enough and the style is off.
        present = u.GetWindowLongPtrW(parent, -16) & (0x100000 if axis == 0 else 0x200000)
        if present and u.GetScrollInfo(parent, axis, c.byref(info)) and info.nPage and info.nMax >= info.nPage:
            bounds[axis] = max(bounds[axis], info.nMax+1)
            offsets[axis] = info.nPos
    children, issues = [], []

    @c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def visit(hwnd, _):
        if not u.IsWindowVisible(hwnd):
            return True
        r = w.RECT()
        u.GetWindowRect(hwnd, c.byref(r))
        tl, br = w.POINT(r.left, r.top), w.POINT(r.right, r.bottom)
        u.ScreenToClient(parent, c.byref(tl))
        u.ScreenToClient(parent, c.byref(br))
        rect = tl.x+offsets[0], tl.y+offsets[1], br.x+offsets[0], br.y+offsets[1]
        text = c.create_unicode_buffer(512)
        u.GetWindowTextW(hwnd, text, 512)
        ident = u.GetDlgCtrlID(hwnd)
        if min(rect[:2]) < 0 or rect[2] > bounds[0] or rect[3] > bounds[1]:
            issues.append(f"unreachable id={ident} {text.value!r} {rect}, canvas={bounds}")
        if rect[2] <= rect[0] or rect[3] <= rect[1]:
            issues.append(f"empty id={ident}")
        children.append((ident, text.value, rect))
        return True
    u.EnumChildWindows(parent, visit, 0)
    for index, (ident, text, a) in enumerate(children):
        for other, caption, b in children[index+1:]:
            if min(a[2], b[2]) > max(a[0], b[0]) and min(a[3], b[3]) > max(a[1], b[1]):
                issues.append(f"overlap {ident} {text!r} / {other} {caption!r}")
    return issues


def text_fit_issues(parent):
    """Measure real GDI+ button glyphs and GDI EDIT/STATIC fonts at live DPI.

    Missing space for 'Rectangle' or 'Restore defaults' fails even if the
    control's rectangle itself is fully inside the scrollable canvas.
    """
    g = c.WinDLL("gdi32")
    gp = c.WinDLL("gdiplus")
    class Startup(c.Structure):
        _fields_ = [("version", w.UINT), ("callback", c.c_void_p),
                    ("suppress_thread", w.BOOL), ("suppress_codecs", w.BOOL)]
    class RectF(c.Structure):
        _fields_ = [("x", c.c_float), ("y", c.c_float),
                    ("width", c.c_float), ("height", c.c_float)]
    ptr = c.c_void_p
    gp.GdiplusStartup.argtypes = [c.POINTER(c.c_size_t), c.POINTER(Startup), ptr]
    gp.GdipCreateBitmapFromScan0.argtypes = [c.c_int, c.c_int, c.c_int, c.c_int, ptr, c.POINTER(ptr)]
    gp.GdipBitmapSetResolution.argtypes = [ptr, c.c_float, c.c_float]
    gp.GdipGetImageGraphicsContext.argtypes = [ptr, c.POINTER(ptr)]
    gp.GdipCreateFontFamilyFromName.argtypes = [w.LPCWSTR, ptr, c.POINTER(ptr)]
    gp.GdipCreateFont.argtypes = [ptr, c.c_float, c.c_int, c.c_int, c.POINTER(ptr)]
    gp.GdipMeasureString.argtypes = [ptr, w.LPCWSTR, c.c_int, ptr, c.POINTER(RectF), ptr,
                                  c.POINTER(RectF), ptr, ptr]
    for name in ("GdipDeleteFont", "GdipDeleteFontFamily", "GdipDeleteGraphics", "GdipDisposeImage"):
        getattr(gp, name).argtypes = [ptr]
    g.SelectObject.argtypes = [w.HDC, w.HANDLE]
    g.SelectObject.restype = w.HANDLE
    g.GetTextExtentPoint32W.argtypes = [w.HDC, w.LPCWSTR, c.c_int, c.POINTER(w.SIZE)]
    u.GetDC.argtypes = [w.HWND]
    u.GetDC.restype = w.HDC
    u.ReleaseDC.argtypes = [w.HWND, w.HDC]
    token = c.c_size_t()
    gp.GdiplusStartup(c.byref(token), c.byref(Startup(1)), None)
    bitmap, graphics, family = ptr(), ptr(), ptr()
    dpi = u.GetDpiForWindow(parent)
    scale = dpi/96
    gp.GdipCreateBitmapFromScan0(1, 1, 0, 0xE200B, None, c.byref(bitmap))
    gp.GdipBitmapSetResolution(bitmap, dpi, dpi)
    gp.GdipGetImageGraphicsContext(bitmap, c.byref(graphics))
    gp.GdipCreateFontFamilyFromName("Microsoft YaHei UI", None, c.byref(family))
    fonts = []
    for size in (10, 9):
        font = ptr()
        gp.GdipCreateFont(family, size, 0, 3, c.byref(font))
        fonts.append(font)

    def measure(text, small=False):
        bounds = RectF()
        result = gp.GdipMeasureString(graphics, text, len(text), fonts[small],
                                     c.byref(RectF(0, 0, 10000, 1000)), None,
                                     c.byref(bounds), None, None)
        if result:
            raise RuntimeError(f"GDI+ measure failed: {result}")
        return bounds.width, bounds.height

    issues = []
    @c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def visit(hwnd, _):
        if not u.IsWindowVisible(hwnd):
            return True
        cls = c.create_unicode_buffer(32)
        u.GetClassNameW(hwnd, cls, 32)
        ident = u.GetDlgCtrlID(hwnd)
        text = c.create_unicode_buffer(2048)
        u.SendMessageW(hwnd, 0xD, 2048, c.cast(text, ptr).value)
        caption = text.value
        if not caption or ident == 1400:  # multiline diagnostics are separate
            return True
        rc = w.RECT()
        u.GetClientRect(hwnd, c.byref(rc))
        width, height = rc.right, rc.bottom
        if cls.value == "Button":
            if ident in (1250, 1251):
                title, summary = caption.split("\t")
                a, ah = measure(title)
                b, bh = measure(summary, True)
                want, ink_h = a+b+44*scale, max(ah, bh)
            else:
                segments = (200 <= ident <= 201 or 1000 <= ident <= 1003 or
                            1020 <= ident <= 1023 or 1050 <= ident <= 1053 or
                            1206 <= ident <= 1208 or 1210 <= ident <= 1217 or
                            1240 <= ident <= 1247)
                want, ink_h = measure(caption, segments)
                toggles = {1034, 1201, 1202, 1204, 1205, 1209, 1233, 1234, *range(1220, 1225), *range(1230, 1233)}
                want += (39 if ident in toggles else 6 if segments else 12)*scale
            # MeasureString includes conservative glyph-side padding; allow one
            # physical pixel for antialiasing rounding, never an omitted glyph.
            if want > width+1 or ink_h > height+1:
                issues.append(f"text clipped id={ident} {caption!r}: ink={want:.1f}x{ink_h:.1f}, box={width}x{height}")
        else:
            dc = u.GetDC(hwnd)
            font = u.SendMessageW(hwnd, 0x31, 0, 0)
            old = g.SelectObject(dc, font)
            size = w.SIZE()
            g.GetTextExtentPoint32W(dc, caption, len(caption), c.byref(size))
            if ident == 1235:
                # Check the longest live states as well as the current Off text
                # in every language/theme/DPI matrix, without changing the UI.
                for state_text in ('已穿透 · 待唤回', 'Edge armed', 'Active'):
                    state_size = w.SIZE()
                    g.GetTextExtentPoint32W(dc, state_text, len(state_text), c.byref(state_size))
                    if state_size.cx > width+1 or state_size.cy > height+1:
                        issues.append(f"state text clipped id={ident} {state_text!r}: "
                                      f"ink={state_size.cx}x{state_size.cy}, box={width}x{height}")
            g.SelectObject(dc, old)
            u.ReleaseDC(hwnd, dc)
            if size.cx > width+1 or size.cy > height+1:
                issues.append(f"text clipped id={ident} {caption!r}: ink={size.cx}x{size.cy}, box={width}x{height}")
        return True
    try:
        u.EnumChildWindows(parent, visit, 0)
    finally:
        for font in fonts:
            gp.GdipDeleteFont(font)
        gp.GdipDeleteFontFamily(family)
        gp.GdipDeleteGraphics(graphics)
        gp.GdipDisposeImage(bitmap)
        gp.GdiplusShutdown(token)
    return issues


class NativeTooltip:
    """Read callback text through the real tooltip's TTM_GETTEXTW protocol.

    WM_USER payloads are not marshalled between processes, so TOOLINFO and its
    destination buffer must live in the target process. This is test-only code.
    """
    class ToolInfo(c.Structure):
        _fields_ = [("cbSize", w.UINT), ("uFlags", w.UINT), ("hwnd", w.HWND),
                    ("uId", c.c_size_t), ("rect", w.RECT), ("hinst", w.HINSTANCE),
                    ("lpszText", c.c_void_p), ("lParam", w.LPARAM), ("reserved", c.c_void_p)]

    def __init__(self, pid, parent, tooltip):
        self.parent, self.tooltip = parent, tooltip
        self.k = c.WinDLL("kernel32", use_last_error=True)
        self.k.OpenProcess.argtypes = [w.DWORD, w.BOOL, w.DWORD]
        self.k.OpenProcess.restype = w.HANDLE
        self.k.VirtualAllocEx.argtypes = [w.HANDLE, c.c_void_p, c.c_size_t, w.DWORD, w.DWORD]
        self.k.VirtualAllocEx.restype = c.c_void_p
        self.k.WriteProcessMemory.argtypes = [w.HANDLE, c.c_void_p, c.c_void_p, c.c_size_t, c.c_void_p]
        self.k.ReadProcessMemory.argtypes = [w.HANDLE, c.c_void_p, c.c_void_p, c.c_size_t, c.c_void_p]
        self.k.VirtualFreeEx.argtypes = [w.HANDLE, c.c_void_p, c.c_size_t, w.DWORD]
        self.k.CloseHandle.argtypes = [w.HANDLE]
        self.process = self.k.OpenProcess(0x38, False, pid)
        self.memory = self.k.VirtualAllocEx(self.process, None, 16384, 0x3000, 4)
        if not self.process or not self.memory:
            self.close()
            raise c.WinError(c.get_last_error())

    def text(self, control):
        info = self.ToolInfo(c.sizeof(self.ToolInfo), 0x11, self.parent, control)
        info.lpszText = self.memory+4096
        empty = c.create_string_buffer(8192)
        if not self.k.WriteProcessMemory(self.process, self.memory+4096, empty, 8192, None):
            raise c.WinError(c.get_last_error())
        if not self.k.WriteProcessMemory(self.process, self.memory, c.byref(info), c.sizeof(info), None):
            raise c.WinError(c.get_last_error())
        u.SendMessageW(self.tooltip, 0x400+56, 4096, self.memory)  # TTM_GETTEXTW
        text = c.create_unicode_buffer(4096)
        if not self.k.ReadProcessMemory(self.process, self.memory+4096, text, 8192, None):
            raise c.WinError(c.get_last_error())
        return text.value

    def close(self):
        if getattr(self, "memory", None):
            self.k.VirtualFreeEx(self.process, self.memory, 0, 0x8000)
            self.memory = None
        if getattr(self, "process", None):
            self.k.CloseHandle(self.process)
            self.process = None
