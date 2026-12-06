"""v1.3.0 real-desktop regressions. All configuration is isolated."""
from __future__ import annotations

import _test_profile  # must precede importing existing harnesses
import ctypes as c
import ctypes.wintypes as w
import json
import os
from pathlib import Path
import re
import sys
import time
os.environ["MAG_DIAG"] = "1"

import verify_v120 as h
from verify_v121 import activate_settings

u = h.u


def ensure_settings_foreground(hwnd):
    return u.GetForegroundWindow() == hwnd or activate_settings(hwnd)


def active_filter_name(status: str) -> str | None:
    match = re.search(r"active_filter=(\d+)", status)
    return {2: "Bilinear", 3: "Bicubic"}.get(int(match.group(1))) if match else None


def settings_paint_checks(check, spawned):
    """Catch lost primary roles, DPI-rescaled button buffers and covered rules.

    Expected colours are the public D-4 tokens, independent of the painter.
    Sample actual desktop pixels, not PrintWindow or source-code structure.
    """
    import hashlib
    import winreg
    from PIL import ImageGrab
    from _settings_ui import set_drawers, layout_issues, text_fit_issues
    from verify_multimonitor import enum_monitors
    from verify_visual import crop_virtual

    out = Path(os.environ.get("MAG_VALIDATION_DIR", h.ROOT / "build/v130-final-validation"))
    out.mkdir(parents=True, exist_ok=True)
    system_dark = False
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER,
                            r"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize") as key:
            system_dark = winreg.QueryValueEx(key, "AppsUseLightTheme")[0] == 0
    except OSError:
        pass
    palettes = {
        "swiss": ((24, 24, 27), (228, 228, 231), (255, 255, 255)),
        "fluent_light": ((0, 103, 192), (229, 231, 235), (255, 255, 255)),
        "fluent_dark": ((37, 99, 235), (53, 57, 69), (37, 40, 48)),
    }
    palettes["system"] = palettes["fluent_dark" if system_dark else "swiss"]
    monitors = enum_monitors()
    if "--require-live-desktop" in sys.argv:
        check("paint regression has a real 150% secondary monitor",
              any(not m["primary"] and m["dpi"] == 144 for m in monitors), str(monitors))
    h.CONFIG.parent.mkdir(parents=True, exist_ok=True)
    h.CONFIG.write_text('{"ui_theme":"swiss","language":"zh"}', encoding="utf-8")
    diagnostic = os.environ.pop("MAG_DIAG", None)
    records = []
    p = h.launch(tracker=spawned)
    try:
        parent = h.windows(p.pid, "MagControlWindow")[0][0]
        for monitor in sorted(monitors, key=lambda m: not m["primary"]):
            set_drawers(parent)
            l, t, _, _ = monitor["work"]
            u.SetWindowPos(parent, w.HWND(-1), l+40, t+40, 0, 0, 0x1 | 0x10)
            check(f"{monitor['dpi']} DPI: test window is foreground for pixel sampling",
                  ensure_settings_foreground(parent))
            time.sleep(.25)
            dpi = u.GetDpiForWindow(parent)
            check(f"paint window uses actual monitor DPI {monitor['dpi']}", dpi == monitor["dpi"])
            px = lambda value: (value*dpi+48)//96
            for lang_id, lang in ((200, "zh"), (201, "en")):
                h.settings_send(h.find_child(p.pid, lang_id), h.BM_CLICK, 0, 0)
                for index, (theme, (accent, separator, card)) in enumerate(palettes.items()):
                    set_drawers(parent, advanced=True)
                    h.settings_send(h.find_child(p.pid, 1244+index), h.BM_CLICK, 0, 0)
                    for expanded in (False, True):
                        set_drawers(parent, advanced=expanded, hotkeys=expanded)
                        u.SendMessageW(parent, 0x115, 6, 0)  # SB_TOP
                        # Keep hover/focus effects away from sampled backgrounds.
                        origin = w.POINT()
                        u.ClientToScreen(parent, c.byref(origin))
                        u.SetCursorPos(origin.x+px(4), origin.y+px(4))
                        u.RedrawWindow(parent, None, None, 0x1 | 0x100 | 0x80)
                        time.sleep(.15)
                        c.WinDLL("dwmapi").DwmFlush()
                        screen = ImageGrab.grab(all_screens=True)
                        client = w.RECT()
                        u.GetClientRect(parent, c.byref(client))
                        header = crop_virtual(screen, (origin.x, origin.y+px(52)-1,
                            origin.x+client.right, origin.y+px(52))).convert("RGB")
                        left = [header.getpixel((x, 0)) for x in range(px(16), client.right//2)]
                        right = [header.getpixel((x, 0)) for x in range(client.right//2, client.right-px(16))]
                        label = f"{dpi} DPI/{lang}/{theme}/{'expanded' if expanded else 'compact'}"
                        issues = layout_issues(parent) + text_fit_issues(parent)
                        check(f"{label}: all controls fit without overlap or truncation",
                              not issues, "; ".join(issues[:8]))
                        rule_ok = all(colour == separator for colour in left+right)
                        check(f"{label}: Header separator continuous across title and right half", rule_ok,
                              f"left={sum(x==separator for x in left)}/{len(left)}, "
                              f"right={sum(x==separator for x in right)}/{len(right)} expected={separator}")
                        drawer_ok = None
                        if not monitor["primary"]:
                            r = w.RECT()
                            u.GetWindowRect(h.find_child(p.pid, 1250), c.byref(r))
                            drawer = crop_virtual(screen, (r.left, r.top, r.right, r.bottom)).convert("RGB")
                            dw, dh = drawer.size
                            # Same text-free interior strip at both ends; a
                            # scaled image leaves page colour at right/bottom.
                            fill_points = ((px(20), px(4)), (dw-px(20)-1, px(4)),
                                           (px(20), dh-px(4)-1), (dw-px(20)-1, dh-px(4)-1))
                            fills = [drawer.getpixel(point) for point in fill_points]
                            # A 1px AA stroke distributes differently at the
                            # opposite half-pixel edges. Require a visible
                            # token-coloured stroke on every physical boundary,
                            # with comparable coverage, not identical profiles.
                            edges = [drawer.getpixel(point) for point in (
                                (0, dh//2), (dw-1, dh//2), (dw//2, 0), (dw//2, dh-1))]
                            contrast = max(abs(card[i]-separator[i]) for i in range(3))
                            drawer_ok = (all(colour == card for colour in fills) and
                                         all(max(abs(colour[i]-card[i]) for i in range(3)) >= contrast*.25 and
                                             all(min(card[i], separator[i]) <= colour[i] <=
                                                 max(card[i], separator[i]) for i in range(3))
                                             for colour in edges) and
                                         all(max(abs(edges[a][i]-edges[b][i]) for i in range(3)) <= contrast*.25
                                             for a, b in ((0, 1), (2, 3))))
                            check(f"{label}: drawer fills physical bounds 1:1 including right/bottom border",
                                  drawer_ok, f"fills={fills}, boundary pixels={edges}")
                        # Expanded footer is below the viewport: use the actual
                        # scrollbar before sampling the primary button.
                        if expanded:
                            u.SendMessageW(parent, 0x115, 7, 0)  # SB_BOTTOM
                            time.sleep(.15)
                        u.RedrawWindow(parent, None, None, 0x100 | 0x80)
                        c.WinDLL("dwmapi").DwmFlush()
                        r = w.RECT()
                        u.GetWindowRect(h.find_child(p.pid, 1301), c.byref(r))
                        button = crop_virtual(ImageGrab.grab(all_screens=True),
                                              (r.left, r.top, r.right, r.bottom)).convert("RGB")
                        bw, bh = button.size
                        # Corners/text/focus outline are deliberately excluded.
                        points = ((px(12), px(6)), (bw-px(12)-1, px(6)),
                                  (px(12), bh-px(6)-1), (bw-px(12)-1, bh-px(6)-1))
                        colours = [button.getpixel(point) for point in points]
                        accent_ok = all(colour == accent for colour in colours)
                        check(f"{label}: Start magnifier uses solid theme accent", accent_ok,
                              f"background={colours} expected={accent}")
                        records.append({"monitor": monitor, "dpi": dpi, "language": lang,
                                        "theme": theme, "expanded": expanded,
                                        "header_ok": rule_ok, "drawer_ok": drawer_ok,
                                        "accent_ok": accent_ok, "accent_pixels": colours})
        (out/"settings-paint-pixels.json").write_text(json.dumps({
            "binary_sha256": hashlib.sha256(h.EXE.read_bytes()).hexdigest(),
            "cases": records}, ensure_ascii=False, indent=2), encoding="utf-8")
    finally:
        h.stop_app(p)
        if diagnostic is not None:
            os.environ["MAG_DIAG"] = diagnostic


def settings_checks(check, spawned):
    """Drawer visibility/identity protects hidden settings from accidental input."""
    from _settings_ui import set_drawers, layout_issues, text_fit_issues, NativeTooltip
    from PIL import ImageGrab
    from verify_visual import crop_virtual
    out = Path(os.environ.get("MAG_VALIDATION_DIR", h.ROOT / "build/v130-final-validation"))
    out.mkdir(parents=True, exist_ok=True)
    h.CONFIG.parent.mkdir(parents=True, exist_ok=True)
    h.CONFIG.write_text('{"ui_theme":"swiss","language":"zh"}', encoding="utf-8")
    p = h.launch(tracker=spawned)
    try:
        parent = h.windows(p.pid, "MagControlWindow")[0][0]
        check("settings window activates for desktop assertions",
              ensure_settings_foreground(parent))
        controls = {i: h.find_child(p.pid, i) for i in (1250, 1251, 1210, 1100)}
        check("two native drawer buttons exist with stable IDs", all(controls.values()))
        check("advanced and all hotkeys start hidden", all(
            not u.IsWindowVisible(h.find_child(p.pid, i)) for i in [1210, *range(1100, 1125)]))
        if not all(controls.values()):
            return
        def rect():
            return h.windows(p.pid, "MagControlWindow")[0][2]
        compact = rect()
        set_drawers(parent, advanced=True, hotkeys=True)
        expanded = rect()
        check("drawers expand the window vertically", expanded[3]-expanded[1] > compact[3]-compact[1])
        check("expanded children keep their original HWNDs", all(
            h.find_child(p.pid, i) == controls[i] for i in (1210, 1100)))
        check("expanded advanced and hotkeys are visible", all(u.IsWindowVisible(controls[i]) for i in (1210, 1100)))
        set_drawers(parent)
        check("collapse restores compact height", rect()[3]-rect()[1] == compact[3]-compact[1])
        check("collapse retains all 25 fields", all(h.find_child(p.pid, i) for i in range(1100, 1125)))
        u.SendMessageW(controls[1100],0x201,1,0)
        text = c.create_unicode_buffer(128)
        u.SendMessageW(controls[1100],0xD,128,c.byref(text))
        check("hidden hotkey field cannot arm recording", text.value=="Ctrl+Alt+M" and h.owns_hotkey(3,ord("M")),text.value)
        # Queued commands from a hidden child must not change configuration.
        before = h.read_cfg().get("scale_filter", "Auto")
        u.SendMessageW(parent, 0x111, 1213, controls[1210])
        time.sleep(.2)
        check("hidden advanced control rejects queued click", h.read_cfg().get("scale_filter", "Auto") == before)
        work = w.RECT()
        u.SystemParametersInfoW(0x30, 0, c.byref(work), 0)
        check("default window fits compact work-area budget", compact[2]-compact[0] <= 1000 and
              compact[3]-compact[1] <= (work.bottom-work.top)*3//4, str(compact))
        # Place near work-area bottom to verify expansion repositions rather
        # than leaving the footer outside the active monitor.
        u.SetWindowPos(parent, None, compact[0], work.bottom-(compact[3]-compact[1])-2,
                       0, 0, 0x4 | 0x10 | 0x1)
        set_drawers(parent, advanced=True, hotkeys=True)
        full = rect()
        check("height expansion clamps to work_h-40 and work-area bottom",
              full[3]-full[1] <= work.bottom-work.top-40 and full[3] <= work.bottom, str(full))
        set_drawers(parent)
        compact = rect()
        check("collapse clears stale vertical scroll position", not (u.GetWindowLongPtrW(parent, -16) & 0x200000))
        u.ShowWindow(parent,0)
        set_drawers(parent,advanced=True)
        check("expanding drawer preserves previously hidden settings", not u.IsWindowVisible(parent))
        u.ShowWindow(parent,1)
        check("hidden expansion then show retains reachable controls", not layout_issues(parent),
              "; ".join(layout_issues(parent)[:3]))
        set_drawers(parent)

        themes = ("swiss", "fluent_light", "fluent_dark", "system")
        for lang_id, lang in ((200, "zh"), (201, "en")):
            h.settings_send(h.find_child(p.pid, lang_id), h.BM_CLICK, 0, 0)
            time.sleep(.15)
            for index, theme in enumerate(themes):
                set_drawers(parent, advanced=True)
                h.settings_send(h.find_child(p.pid, 1244+index), h.BM_CLICK, 0, 0)
                time.sleep(.2)
                check(f"{lang}: {theme} theme persists", h.read_cfg().get("ui_theme") == theme)
                import winreg
                system_dark = False
                try:
                    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize") as key:
                        system_dark = winreg.QueryValueEx(key,"AppsUseLightTheme")[0] == 0
                except OSError:
                    pass
                dark = theme=="fluent_dark" or (theme=="system" and system_dark)
                dwm = c.WinDLL("dwmapi")
                dwm.DwmGetWindowAttribute.argtypes=[w.HWND,w.DWORD,c.c_void_p,w.DWORD]
                immersive = w.BOOL()
                result = dwm.DwmGetWindowAttribute(parent,20,c.byref(immersive),c.sizeof(immersive))
                check(f"{lang}: {theme} DWM titlebar matches effective theme", result==0 and bool(immersive.value)==dark)
                for expanded in (False, True):
                    set_drawers(parent, advanced=expanded, hotkeys=expanded)
                    # The desktop may be in use. Raise only our test window
                    # while sampling; record an obscured sample as a failure.
                    u.SetWindowPos(parent,w.HWND(-1),0,0,0,0,0x1|0x2|0x10)
                    check(f"{lang}/{theme}/{expanded}: test window is foreground for pixel sampling",
                          ensure_settings_foreground(parent))
                    u.SendMessageW(parent, 0x115, 6, 0)  # SB_TOP
                    time.sleep(.12)
                    issues = layout_issues(parent) + text_fit_issues(parent)
                    check(f"{lang}/{theme}/{expanded}: complete text and reachable layout", not issues, "; ".join(issues[:8]))
                    state = "expanded" if expanded else "compact"
                    crop_virtual(ImageGrab.grab(all_screens=True), rect()).save(out / f"settings-{lang}-{theme}-{state}.png")
                    if expanded:
                        u.SendMessageW(parent, 0x115, 7, 0)  # SB_BOTTOM
                        time.sleep(.1)
                        crop_virtual(ImageGrab.grab(all_screens=True), rect()).save(out / f"settings-{lang}-{theme}-expanded-bottom.png")
                    if theme == "fluent_dark":
                        # Real pixels, covering normal EDIT and read-only chord
                        # controls (which send WM_CTLCOLORSTATIC on Windows).
                        for ident in ([1012, 1024, 1030, 1203] if not expanded else [1100, 1123]):
                            edit = h.find_child(p.pid, ident)
                            r = w.RECT()
                            u.GetWindowRect(edit, c.byref(r))
                            image = crop_virtual(ImageGrab.grab(all_screens=True), (r.left, r.top, r.right, r.bottom)).convert("RGB")
                            pixels = list(image.get_flattened_data())
                            dark = sum(max(pixel)<90 for pixel in pixels)/max(1,len(pixels))
                            light = sum(min(pixel)>150 for pixel in pixels)
                            check(f"{lang}: dark EDIT {ident} readable with dark fill", dark > .60 and light > 5,
                                  f"dark={dark:.2%}, light glyph pixels={light}")
                            check(f"EDIT {ident} has no native borders", not(u.GetWindowLongPtrW(edit,-16)&0x800000) and
                                  not(u.GetWindowLongPtrW(edit,-20)&0x200))
                    if not expanded:
                        from collections import Counter
                        field = h.find_child(p.pid,1030)
                        r = w.RECT()
                        u.GetWindowRect(field,c.byref(r))
                        image = crop_virtual(ImageGrab.grab(all_screens=True),(r.left,r.top,r.right,r.bottom)).convert("RGB")
                        expected = (24,26,31) if dark else (248,250,252) if theme=="fluent_light" else (244,244,245)
                        dominant = Counter(image.get_flattened_data()).most_common(1)[0][0]
                        check(f"{lang}: {theme} EDIT uses D-4 effective palette", dominant==expected,f"{dominant} expected {expected}")
        # Exercise the actual second monitor DPI rather than synthesising
        # WM_DPICHANGED (Windows rejects cross-process synthetic DPI changes).
        from verify_multimonitor import enum_monitors
        for monitor in enum_monitors():
            if monitor["primary"]:
                continue
            set_drawers(parent)
            l,t,r,b=monitor["work"]
            u.SetWindowPos(parent,None,l+40,t+40,0,0,0x1|0x4|0x10)
            time.sleep(.3)
            for expanded in (False,True):
                set_drawers(parent,advanced=expanded,hotkeys=expanded)
                issues=layout_issues(parent)+text_fit_issues(parent)
                check(f"secondary {u.GetDpiForWindow(parent)} DPI expanded={expanded}: full text and reachable layout",
                      not issues,"; ".join(issues[:6]))
                crop_virtual(ImageGrab.grab(all_screens=True),rect()).save(out/f"settings-secondary-{expanded}.png")
            set_drawers(parent)
            u.SetWindowPos(parent,None,work.left+80,work.top+40,0,0,0x1|0x4|0x10)
            time.sleep(.3)
        set_drawers(parent, advanced=True)
        h.settings_send(h.find_child(p.pid, 1247), h.BM_CLICK, 0, 0)
        # A real notification is safe to send; do not mutate the OS theme.
        setting = c.create_unicode_buffer("ImmersiveColorSet")
        u.SendMessageW(parent, 0x1A, 0, c.byref(setting))
        time.sleep(.1)
        check("System theme survives ImmersiveColorSet notification", p.poll() is None and h.read_cfg().get("ui_theme") == "system")
        set_drawers(parent)
        tips = h.windows(p.pid, "tooltips_class32")
        tooltip_count = u.SendMessageW(tips[0][0], 0x400+13, 0, 0) if tips else -1
        check("native Tooltip window owns all explanatory targets",
              bool(tips) and tooltip_count == 17,
              f"count={tooltip_count}, expected 17")
        if tips:
            native = NativeTooltip(p.pid, parent, tips[0][0])
            try:
                for lang_id, lang in ((200,"zh"), (201,"en")):
                    h.settings_send(h.find_child(p.pid,lang_id),h.BM_CLICK,0,0)
                    time.sleep(.15)
                    for ident, expected in ((1204,"fixed region"),(1209,"fixed region"),
                                            (1205,"proportionally"),
                                            (1206,"app beneath"),(1207,"app beneath"),(1208,"app beneath"),
                                            (1233,"window dimensions"),
                                            (1202,"milliseconds"),(1203,"milliseconds"),
                                            (1024,"preset 1"),(1027,"preset 4")):
                        value = native.text(h.find_child(p.pid,ident))
                        has_chinese = any("\u4e00"<=ch<="\u9fff" for ch in value)
                        valid = (expected in value and not has_chinese) if lang=="en" else has_chinese
                        check(f"{lang}: Tooltip {ident} uses current language", valid, value)
                    for i in range(4):
                        value = native.text(h.find_child(p.pid,1050+i))
                        check(f"{lang}: region slot {i+1} Tooltip has coordinates/size/shape",
                              (f"Slot {i+1}:" if lang=="en" else f"槽位 {i+1}：") in value and
                              "320×240 @(0, 0)" in value and
                              ("Rectangle" if lang=="en" else "矩形") in value, value)
                # Real hover verifies the native tooltip actually appears.
                target = h.find_child(p.pid,1204)
                r = w.RECT()
                u.GetWindowRect(target,c.byref(r))
                ensure_settings_foreground(parent)
                u.SetCursorPos(r.left+25,r.top+(r.bottom-r.top)//2)
                time.sleep(.9)
                check("Tooltip appears non-intrusively on real hover", bool(u.IsWindowVisible(tips[0][0])) and
                      u.GetForegroundWindow()==parent)
                # Shape/save must update slot preview without relaunch.
                h.settings_send(h.find_child(p.pid,1002),h.BM_CLICK,0,0)
                h.settings_send(h.find_child(p.pid,1054),h.BM_CLICK,0,0)
                time.sleep(.25)
                value = native.text(h.find_child(p.pid,1050))
                check("saved slot Tooltip updates its shape immediately", "Ellipse" in value, value)
                h.press(p.pid,13,settle=.25)
                h.settings_send(h.find_child(p.pid,1054),h.BM_CLICK,0,0)
                time.sleep(.2)
                slot = h.read_cfg()["selection_slots"][0]
                l,t,r,b=slot["bounds_px"]
                value=native.text(h.find_child(p.pid,1050))
                check("slot Tooltip updates coordinates and size after saving new selection",
                      f"{r-l}×{b-t} @({l}, {t})" in value,value)
            finally:
                native.close()
        # Both hints must use the actual rebound shortcut, and retranslate.
        set_drawers(parent, hotkeys=True)
        chord = h.find_child(p.pid,1101)
        ensure_settings_foreground(parent)
        u.SendMessageW(chord,0x201,1,0)
        try:
            u.keybd_event(0x11,0,0,0)
            time.sleep(.1)
            # Keep modifiers and the main key in the same native input queue;
            # mixing injected Ctrl with a sent WM_KEYDOWN races GetKeyState.
            u.keybd_event(ord("J"),0,0,0)
            u.keybd_event(ord("J"),0,2,0)
            deadline = time.monotonic()+2
            while time.monotonic()<deadline and h.read_cfg()["hotkeys"]["TogglePassThrough"] != [2,ord("J")]:
                time.sleep(.02)
        finally:
            u.keybd_event(0x11,0,2,0)
        check("recovery shortcut is actually recorded before checking hints",
              h.read_cfg()["hotkeys"]["TogglePassThrough"] == [2,ord("J")])
        set_drawers(parent)
        h.press(p.pid,h.ACT_TOGGLE,settle=.35)
        h.press(p.pid,1,settle=.35)
        for lang_id, lang in ((200,"zh"),(201,"en")):
            h.settings_send(h.find_child(p.pid,lang_id),h.BM_CLICK,0,0)
            time.sleep(.25)
            value = h.status_line(p.pid)
            check(f"{lang}: click-through hint uses rebound key and edge recovery", "Ctrl+J" in value and
                  ("停靠边缘" if lang=="zh" else "Dwell at an edge") in value, value[:200])
        h.press(p.pid,1,settle=.2)
        h.press(p.pid,h.ACT_TOGGLE_FREEZE,settle=.6)
        for lang_id, lang in ((200,"zh"),(201,"en")):
            h.settings_send(h.find_child(p.pid,lang_id),h.BM_CLICK,0,0)
            time.sleep(.25)
            value = h.status_line(p.pid)
            check(f"{lang}: frozen hint translates immediately", ("Shift+拖动" if lang=="zh" else "Shift+drag") in value and
                  (lang=="zh" or "Shift+拖动" not in value), value[:200])
    finally:
        h.stop_app(p)
    # Cold-start persistence is independent of the selected segment's paint.
    for theme in ("swiss", "fluent_light", "fluent_dark", "system"):
        cfg = json.loads(h.CONFIG.read_text(encoding="utf-8"))
        cfg["ui_theme"] = theme
        h.CONFIG.write_text(json.dumps(cfg),encoding="utf-8")
        p = h.launch(tracker=spawned)
        try:
            parent = h.windows(p.pid,"MagControlWindow")[0][0]
            u.SetWindowPos(parent,w.HWND(-1),0,0,0,0,0x1|0x2|0x10)
            time.sleep(.15)
            u.RedrawWindow(parent, None, None, 0x100 | 0x80)
            c.WinDLL("dwmapi").DwmFlush()
            edit = h.find_child(p.pid,1030)
            r = w.RECT()
            u.GetWindowRect(edit,c.byref(r))
            image = crop_virtual(ImageGrab.grab(all_screens=True),(r.left,r.top,r.right,r.bottom)).convert("RGB")
            dark = theme=="fluent_dark" or (theme=="system" and system_dark)
            expected = (24,26,31) if dark else (248,250,252) if theme=="fluent_light" else (244,244,245)
            dominant = Counter(image.get_flattened_data()).most_common(1)[0][0]
            check(f"cold start applies {theme} palette and collapsed drawers", h.read_cfg().get("ui_theme")==theme and
                  not u.IsWindowVisible(h.find_child(p.pid,1100)) and dominant==expected,f"field={dominant}")
        finally:
            h.stop_app(p)


def main():
    if h.find_running_magnifiers():
        print("ERROR: an existing magnifier is running; close it before testing")
        return 1
    cursor = w.POINT()
    if not u.GetCursorPos(c.byref(cursor)):
        print("ERROR: active desktop required; no checks skipped")
        return 1
    work = w.RECT()
    u.SystemParametersInfoW(0x30, 0, c.byref(work), 0)
    spawned = []
    swatch = None
    failures = checks = 0

    def check(label, ok, detail=""):
        nonlocal failures, checks
        checks += 1
        failures += not ok
        print(f"[{'PASS' if ok else 'FAIL'}] {label} {detail}", flush=True)

    def size(p):
        r = h.windows(p.pid, "MagOverlayWindow")[0][2]
        return r[2] - r[0], r[3] - r[1]

    def click(p, ident):
        hwnd = h.find_child(p.pid, ident)
        if not hwnd:
            raise RuntimeError(f"missing control {ident}")
        h.settings_send(hwnd, h.BM_CLICK, 0, 0)
        time.sleep(.2)

    def resize(p, width, height):
        # A preset changes native geometry before the 500ms settings sync.
        # Wait for that prior change to reach the EDITs; otherwise the pending
        # sync can overwrite our new dimensions just before Apply reads them.
        deadline = time.monotonic() + 3
        while time.monotonic() < deadline:
            fields = []
            for ident in (h.ID_OUT_W, h.ID_OUT_H):
                value = c.create_unicode_buffer(32)
                u.SendMessageW(h.find_child(p.pid, ident), h.WM_GETTEXT, len(value), c.byref(value))
                fields.append(int(value.value) if value.value.isdigit() else -1)
            if tuple(fields) == size(p):
                break
            time.sleep(.05)
        else:
            raise RuntimeError(f'output size controls are stale: fields={fields}, window={size(p)}')
        for ident, value in ((h.ID_OUT_W, width), (h.ID_OUT_H, height)):
            u.SendMessageW(h.find_child(p.pid, ident), 0x000C, 0,
                           c.create_unicode_buffer(str(value)))
        click(p, h.ID_OUT_APPLY)

    try:
        settings_paint_checks(check, spawned)
        if "--paint-only" in sys.argv:
            print(f"{checks-failures}/{checks} checks passed; {failures} failed; 0 skipped")
            return int(bool(failures))
        settings_checks(check, spawned)
        if "--settings-only" in sys.argv:
            print(f"{checks-failures}/{checks} checks passed; {failures} failed; 0 skipped")
            return int(bool(failures))
        cfg = {"selection_bounds_px": [100, 100, 420, 340],
               "factor_q16": 4 * 65536, "output_size_px": [400, 300],
               "output_position_auto": False, "output_position_px": [600, 400],
               "follow_cursor": True, "follow_cursor_floating": True,
               "keep_aspect_ratio": False, "show_cursor": False,
               "show_border": False, "exclude_self_from_capture": False, "target_fps": 60}
        h.CONFIG.parent.mkdir(parents=True, exist_ok=True)
        h.CONFIG.write_text(json.dumps(cfg), encoding="utf-8")
        u.SetCursorPos(work.left + 120, work.top + 120)
        p = h.launch(tracker=spawned)
        check("app starts", p.poll() is None)
        h.press(p.pid, h.ACT_TOGGLE, settle=.4)
        resize(p, 400, 300)
        h.press(p.pid, h.ACT_ZOOM_IN, settle=.3)
        check("manual 400x300 @4x becomes 500x375 @5x", size(p) == (500, 375), str(size(p)))
        h.press(p.pid, h.ACT_ZOOM_OUT, settle=.3)
        check("zoom round trip restores manual size", size(p) == (400, 300), str(size(p)))
        for _ in range(3):
            h.press(p.pid, h.ACT_ZOOM_IN, settle=.12)
            h.press(p.pid, h.ACT_ZOOM_OUT, settle=.12)
        check("repeated zoom has no rounding drift", size(p) == (400, 300), str(size(p)))
        resize(p, 1000, 750)
        for _ in range(4):
            h.press(p.pid, h.ACT_ZOOM_IN, settle=.12)
        sw, sh = size(p)
        capw, caph = (work.right-work.left)*70//100, (work.bottom-work.top)*70//100
        check("high zoom is capped to 70% of one work area", sw <= capw and sh <= caph,
              f"size={sw}x{sh}, cap={capw}x{caph}")
        check("cap preserves 4:3 aspect", abs(sw*3-sh*4) <= 4)
        for _ in range(4):
            h.press(p.pid, h.ACT_ZOOM_OUT, settle=.12)
        check("lowering after cap restores reference size", size(p) == (1000, 750), str(size(p)))
        from verify_multimonitor import enum_monitors
        monitors = enum_monitors()
        print("Measured topology:", monitors, flush=True)
        for monitor in monitors:
            if monitor["primary"]:
                continue
            l, t, r, b = monitor["work"]
            u.SetCursorPos((l+r)//2, (t+b)//2)
            time.sleep(.25)
            for _ in range(4):
                h.press(p.pid, h.ACT_ZOOM_IN, settle=.1)
            cap = min(2.5, max(120, (r-l)*70//100)/1000, max(120, (b-t)*70//100)/750)
            expected = int(1000*cap+.5), int(750*cap+.5)
            actual_rect = h.windows(p.pid, "MagOverlayWindow")[0][2]
            check("floating zoom uses cursor monitor work area (negative coordinates)",
                  size(p) == expected and actual_rect[0] >= l and actual_rect[1] >= t and
                  actual_rect[2] <= r and actual_rect[3] <= b, f"{actual_rect}; expected size={expected}")
            h.press(p.pid, 6, settle=.2)
            check("secondary cap preserves original size reference", size(p) == (1000, 750))
        u.SetCursorPos(work.left+120, work.top+120)
        time.sleep(.25)
        saved = json.loads(h.CONFIG.read_text(encoding="utf-8"))
        check("floating zoom preserves fixed position", saved["output_position_px"] == [600, 400], str(saved["output_position_px"]))
        click(p, h.ID_FLOATING_LENS)
        resize(p, 400, 300)
        before = size(p)
        h.press(p.pid, h.ACT_ZOOM_IN, settle=.3)
        check("fixed-window follow preserves output size", size(p) == before)
        saved = json.loads(h.CONFIG.read_text(encoding="utf-8"))
        check("fixed selection is preserved", saved["selection_bounds_px"] == cfg["selection_bounds_px"])
        click(p, h.ID_FOLLOW_CURSOR)
        h.press(p.pid, 6, settle=.2)  # preset 2 = 4x
        resize(p, 400, 300)
        overlay = h.windows(p.pid, "MagOverlayWindow")[0][0]
        before = h.windows(p.pid, "MagOverlayWindow")[0][2]
        def wheel(delta, ctrl=False):
            u.SendMessageW(overlay, 0x020A, ((delta & 0xffff) << 16) | (8 if ctrl else 0), 0)
            time.sleep(.18)
        wheel(60)
        check("half-notch does not zoom", h.read_cfg()["factor_q16"] == 4*65536)
        wheel(60)
        check("two half-notches zoom once", h.read_cfg()["factor_q16"] == 5*65536)
        wheel(-120)
        check("reverse wheel returns one zoom step", h.read_cfg()["factor_q16"] == 4*65536)
        for ident, mode in ((1207, "ctrl"), (1208, "off"), (1206, "direct")):
            button = h.find_child(p.pid, ident)
            check(f"wheel mode {mode} has a settings control", bool(button))
            if not button:
                continue
            click(p, ident)
            check(f"wheel mode {mode} persists", h.read_cfg().get("overlay_wheel_zoom") == mode)
            initial = h.read_cfg()["factor_q16"]
            wheel(120)
            check(f"{mode}: plain wheel policy", h.read_cfg()["factor_q16"] ==
                  (5*65536 if mode == "direct" else initial))
            if mode == "ctrl":
                wheel(120, True)
                check("Ctrl-only accepts Ctrl+wheel", h.read_cfg()["factor_q16"] == 5*65536)
                wheel(-120, True)
        h.press(p.pid, 6, settle=.2)
        resize(p, 400, 300)
        before = h.windows(p.pid, "MagOverlayWindow")[0][2]
        origin = h.read_cfg()["selection_bounds_px"]
        u.SendMessageW(overlay, 0x0201, 0x0005, (150 << 16) | 200)
        u.SendMessageW(overlay, 0x0200, 0x0005, (110 << 16) | 220)
        u.SendMessageW(overlay, 0x0202, 0x0004, (110 << 16) | 220)
        time.sleep(.3)
        expected = [origin[0]-5, origin[1]+10, origin[2]-5, origin[3]+10]
        check("Shift+drag pans source using inverse factor", h.read_cfg()["selection_bounds_px"] == expected,
              str(h.read_cfg()["selection_bounds_px"]))
        check("source pan leaves output window in place", h.windows(p.pid, "MagOverlayWindow")[0][2] == before)
        # Known source pattern: compare pixels rather than only saved settings.
        import tkinter as tk
        from PIL import ImageGrab, ImageChops
        from verify_visual import crop_virtual
        swatch = tk.Tk()
        swatch.overrideredirect(True)
        swatch.attributes("-topmost", True)
        swatch.geometry("500x500+20+20")
        canvas = tk.Canvas(swatch, width=500, height=500, highlightthickness=0)
        canvas.pack()
        for x in range(500):
            canvas.create_line(x, 0, x, 500, fill=f"#{32+x*17%192:02x}{32+x*29%192:02x}{32+x*41%192:02x}")
        swatch.update()
        cw = h.windows(p.pid, "MagControlWindow")[0][0]
        u.ShowWindow(cw, 0)
        # A child-free topmost swatch stays clear of the output at x >= 600.
        time.sleep(.5)
        def image():
            return crop_virtual(ImageGrab.grab(all_screens=True), h.windows(p.pid, "MagOverlayWindow")[0][2])
        def drag_pan(middle=False):
            down, up = (0x207, 0x208) if middle else (0x201, 0x202)
            flags = 0x10 if middle else 0x5
            u.SendMessageW(overlay, down, flags, (150 << 16) | 200)
            u.SendMessageW(overlay, 0x200, flags, (150 << 16) | 220)
            u.SendMessageW(overlay, up, 0, (150 << 16) | 220)
            time.sleep(.3)
        for follow in (False, True):
            if follow:
                click(p, h.ID_FOLLOW_CURSOR)
            u.SetCursorPos(work.left+250, work.top+250)
            swatch.update()
            saved_source = h.read_cfg()["selection_bounds_px"]
            time.sleep(.3)
            live_before = image()
            h.press(p.pid, h.ACT_TOGGLE_FREEZE, settle=.6)
            frozen_before = image()
            drag_pan()
            shifted = image()
            out = Path(os.environ.get("MAG_VALIDATION_DIR", h.ROOT / "build/v130-validation"))
            out.mkdir(parents=True, exist_ok=True)
            live_before.save(out / f"pan-{follow}-live.png")
            frozen_before.save(out / f"pan-{follow}-frozen.png")
            shifted.save(out / f"pan-{follow}-shifted.png")
            left = frozen_before.crop((8, 8, frozen_before.width-28, frozen_before.height-8))
            right = shifted.crop((28, 8, shifted.width-8, shifted.height-8))
            check(f"frozen {'follow' if follow else 'fixed'} pan shifts real pixels by 20px",
                  ImageChops.difference(left, right).getbbox() is None and
                  ImageChops.difference(frozen_before, shifted).getbbox() is not None,
                  f"rect={h.windows(p.pid, 'MagOverlayWindow')[0][2]}, diff={ImageChops.difference(left, right).getbbox()}")
            check("frozen pan does not persist selection", h.read_cfg()["selection_bounds_px"] == saved_source)
            h.press(p.pid, h.ACT_TOGGLE_FREEZE, settle=.5)
            image().save(out / f"pan-{follow}-restored.png")
            check("unfreeze clears transient pan and restores live view",
                  ImageChops.difference(live_before, image()).getbbox() is None)
        click(p, h.ID_FOLLOW_CURSOR)
        middle_origin = h.read_cfg()["selection_bounds_px"]
        drag_pan(True)
        check("unbound middle button pans source", h.read_cfg()["selection_bounds_px"][0] == middle_origin[0]-5)
        u.ShowWindow(cw, 4)
        h.press(p.pid, h.ACT_TOGGLE_FREEZE, settle=1)
        def frames():
            m = re.search(r"frames=(\d+)", h.status_line(p.pid))
            return int(m.group(1)) if m else -1
        a = frames()
        time.sleep(1.2)
        b = frames()
        check("unchanged frozen frame is not repeatedly presented", a >= 0 and b == a, f"{a}->{b}")
        h.press(p.pid, h.ACT_TOGGLE_FREEZE, settle=.3)
        # Inspect the real native menu, then exercise its command dispatch.
        pump = h.windows(p.pid, "MagHostPumpWindow")[0][0]
        u.SendMessageW.restype = c.c_ssize_t
        u.GetSubMenu.argtypes = [w.HMENU, c.c_int]
        u.GetSubMenu.restype = w.HMENU
        u.GetMenuItemCount.argtypes = [w.HMENU]
        u.GetMenuItemID.argtypes = [w.HMENU, c.c_int]
        u.GetMenuStringW.argtypes = [w.HMENU, w.UINT, w.LPWSTR, c.c_int, w.UINT]
        u.PostMessageW(overlay, 0x205, 0, (150 << 16) | 200)
        time.sleep(.3)
        menus = h.windows(p.pid, "#32768")
        check("right-click opens native context menu", bool(menus))
        if menus:
            menu = u.SendMessageW(menus[0][0], 0x01E1, 0, 0)
            count = u.GetMenuItemCount(menu)
            ids = [u.GetMenuItemID(menu, i) for i in range(count)]
            check("menu exposes picker and floating lens", 1002 in ids and 1011 in ids)
            subs = [u.GetSubMenu(menu, i) for i in range(count)]
            subs = [m for m in subs if m]
            check("menu has preset and colour submenus", len(subs) == 2)
            if len(subs) == 2:
                labels = []
                for i in range(u.GetMenuItemCount(subs[0])):
                    text = c.create_unicode_buffer(80)
                    u.GetMenuStringW(subs[0], i, text, 80, 0x400)
                    labels.append(text.value)
                check("native submenu displays current four presets", labels == ["2×", "4×", "8×", "10×"], str(labels))
        u.PostMessageW(pump, 0x1F, 0, 0)  # cancel TrackPopupMenu on its owner thread
        time.sleep(.2)
        def command(ident):
            u.SendMessageW(pump, h.WM_COMMAND, ident, 0)
            time.sleep(.25)
        command(1014)
        check("preset submenu command changes factor", h.read_cfg()["factor_q16"] == 8*65536)
        command(1017)
        check("colour submenu command changes filter", h.read_cfg()["color_filter"] == "Invert")
        command(1016)
        command(1011)
        check("floating menu enables follow and floating", h.read_cfg()["follow_cursor"] and h.read_cfg()["follow_cursor_floating"])
        click(p, h.ID_FOLLOW_CURSOR)
        command(1011)
        check("floating menu re-enables a remembered floating preference", h.read_cfg()["follow_cursor"] and h.read_cfg()["follow_cursor_floating"])
        if h.read_cfg()["follow_cursor_floating"]:
            click(p, h.ID_FLOATING_LENS)
        if h.read_cfg()["follow_cursor"]:
            click(p, h.ID_FOLLOW_CURSOR)
        # A bound middle button belongs to the global hotkey, not source pan.
        field = h.find_child(p.pid, 1122)
        h.settings_send(field, h.WM_LBUTTONDOWN, 1, 0)
        u.SendMessageW(field, 0x207, 0x10, 0)
        time.sleep(.3)
        bound_origin = h.read_cfg()["selection_bounds_px"]
        drag_pan(True)
        check("bound middle button does not pan", h.read_cfg()["selection_bounds_px"] == bound_origin)
        h.settings_send(field, h.WM_LBUTTONDOWN, 1, 0)
        u.SendMessageW(field, h.WM_KEYDOWN, 8, 0)
        time.sleep(.2)
        # In pass-through, real OS wheel input reaches a test window underneath.
        command(1013)
        resize(p, 400, 300)
        r = h.windows(p.pid, "MagOverlayWindow")[0][2]
        swatch.geometry(f"{r[2]-r[0]}x{r[3]-r[1]}+{r[0]}+{r[1]}")
        wheel_events = []
        native_clicks = []
        canvas.bind("<MouseWheel>", lambda event: wheel_events.append(event.delta))
        canvas.bind("<Button-1>", lambda event: native_clicks.append((event.x, event.y)))
        swatch.update()
        u.SetWindowPos(w.HWND(overlay), w.HWND(-1), 0, 0, 0, 0, 0x13)
        h.press(p.pid, h.ACT_TOGGLE_PASSTHROUGH, settle=.3)
        old_factor = h.read_cfg()["factor_q16"]
        u.SetCursorPos((r[0]+r[2])//2, (r[1]+r[3])//2)
        u.mouse_event(0x2, 0, 0, 0, 0)
        u.mouse_event(0x4, 0, 0, 0, 0)
        time.sleep(.2)
        swatch.update()
        check("pass-through forwards physical click to underlying app", bool(native_clicks), str(native_clicks))
        u.mouse_event(0x0800, 0, 0, 120, 0)
        time.sleep(.2)
        swatch.update()
        check("pass-through forwards physical wheel to underlying app", bool(wheel_events), str(wheel_events))
        check("pass-through wheel does not change magnification", h.read_cfg()["factor_q16"] == old_factor)
        h.press(p.pid, h.ACT_TOGGLE_PASSTHROUGH, settle=.3)
        swatch.geometry("500x500+20+20")
        swatch.update()
        # Independent scalar 4x4 Catmull-Rom oracle, compared to real pixels.
        from PIL import Image, ImageTk, ImageDraw, ImageFont
        import math
        pattern = Image.new("RGB", (500, 500))
        pattern.putdata([((x*37+y*11)%192+32, (x*13+y*31)%192+32, (x*7+y*23)%192+32)
                         for y in range(500) for x in range(500)])
        draw = ImageDraw.Draw(pattern)
        font = ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf", 15)
        bounds = h.read_cfg()["selection_bounds_px"]
        cx, cy = (bounds[0]+bounds[2])//2-20, (bounds[1]+bounds[3])//2-20
        text_box = draw.textbbox((0, 0), "Aa", font=font)
        draw.rectangle((cx-18, cy-12, cx+18, cy+12), fill="white")
        draw.text((cx-(text_box[0]+text_box[2])/2, cy-(text_box[1]+text_box[3])/2),
                  "Aa", fill="black", font=font)
        photo = ImageTk.PhotoImage(pattern, master=swatch)
        canvas.delete("all")
        canvas.create_image(0, 0, anchor="nw", image=photo)
        swatch.update()
        # A hidden settings window intentionally stops publishing diagnostics.
        # Keep it visible, away from both the source and output, so the filter
        # state belongs to the pixels captured below rather than an old label.
        probe_monitor = next((m for m in monitors if not m["primary"]), None)
        probe_x, probe_y = ((probe_monitor["work"][0]+20, probe_monitor["work"][1]+20)
                            if probe_monitor else (work.right-840, work.top+20))
        u.SetWindowPos(w.HWND(cw), w.HWND(0), probe_x, probe_y, 0, 0, 0x1|0x4|0x10)
        u.ShowWindow(cw, 4)
        def kernel(t):
            t = abs(t)
            return (1.5*t-2.5)*t*t+1 if t <= 1 else ((-.5*t+2.5)*t-4)*t+2 if t < 2 else 0
        for factor, preset in ((4, 1021), (8, 1022)):
            click(p, preset)
            resize(p, 400, 320)
            check(f'{factor}x pixel oracle uses the requested 400x320 aperture',
                  size(p) == (400, 320), f'actual={size(p)}')
            click(p, 1213)
            time.sleep(.5)
            bounds = h.read_cfg()["selection_bounds_px"]
            vw, vh = 400//factor, 320//factor
            left = bounds[0]+(bounds[2]-bounds[0]-vw)//2
            top = bounds[1]+(bounds[3]-bounds[1]-vh)//2
            # Demand rendering can leave the previous GPU timing cached on a
            # static source. Measure a fixed controlled changing interval,
            # keeping the probe outside all oracle sample footprints. Preserve
            # every fresh diagnostic sample; never retry until under budget.
            u.ShowWindow(cw, 4)
            u.SetWindowPos(w.HWND(overlay), w.HWND(-1), 0, 0, 0, 0, 0x13)
            start_frames = frames()
            probe = canvas.create_rectangle(left-20, top-20, left-19, top-19,
                                            fill="black", outline="")
            samples = []
            for sample in range(20):
                canvas.itemconfigure(probe, fill="white" if sample%2 else "black")
                swatch.update()
                time.sleep(.06)
                status = h.status_line(p.pid)
                tick = re.search(r"ticks=(\d+)", status)
                if tick and (not samples or samples[-1]["ticks"] != int(tick.group(1))):
                    samples.append({"ticks": int(tick.group(1)), "status": status})
            end_frames = frames()
            check(f"{factor}x Bicubic timing observes fresh controlled frames",
                  len(samples) >= 2 and end_frames > start_frames >= 0,
                  f"{start_frames}->{end_frames}, fresh snapshots={len(samples)}")
            (out/f"bicubic-{factor}x-timing.json").write_text(json.dumps(samples, indent=2), encoding="utf-8")
            # The UI publishes every 500ms; wait for a new snapshot with the
            # settings HWND still visible before sampling the output.
            time.sleep(.65)
            status_before = h.status_line(p.pid)
            filter_before = active_filter_name(status_before)
            screen = ImageGrab.grab(all_screens=True).convert("RGB")
            source = crop_virtual(screen, (left-2, top-2, left+vw+2, top+vh+2))
            actual = image().convert("RGB")
            status_after = h.status_line(p.pid)
            filter_after = active_filter_name(status_after)
            if filter_before != filter_after:
                time.sleep(.15)
                status_after = h.status_line(p.pid)
                screen = ImageGrab.grab(all_screens=True).convert("RGB")
                source = crop_virtual(screen, (left-2, top-2, left+vw+2, top+vh+2))
                actual = image().convert("RGB")
                filter_after = active_filter_name(status_after)
            effective_filter = filter_after or filter_before
            check(f"{factor}x Bicubic reports its effective sampling filter",
                  effective_filter in {"Bilinear", "Bicubic"}, status_after[-180:])
            gpu = re.search(r"gpu=([0-9.]+)ms", status_after)
            actual.save(out / f"bicubic-{factor}x.png")
            source.save(out / f"bicubic-{factor}x-source.png")
            errors = []
            oracle = kernel if effective_filter == "Bicubic" else lambda t: max(0.0, 1.0-abs(t))
            for y in range(24, 296, 23):
                for x in range(24, 376, 7):
                    px, py = 2+(x+.5)/factor-.5, 2+(y+.5)/factor-.5
                    ix, iy = math.floor(px), math.floor(py)
                    want = [0., 0., 0.]
                    for sy in range(iy-1, iy+3):
                        for sx in range(ix-1, ix+3):
                            weight = oracle(px-sx)*oracle(py-sy)
                            colour = source.getpixel((sx, sy))
                            for channel in range(3):
                                want[channel] += colour[channel]*weight
                    got = actual.getpixel((x, y))
                    errors.extend(abs(got[i]-max(0, min(255, round(want[i])))) for i in range(3))
            mean = sum(errors)/len(errors)
            oracle_name = "Catmull-Rom" if effective_filter == "Bicubic" else "linear"
            check(f"{factor}x {effective_filter or 'Bicubic'} matches independent {oracle_name} pixel oracle",
                  mean < .75 and max(errors) <= 3,
                  f"mean={mean:.3f}, max={max(errors)}")
            # A slow timestamp is valid when the documented safety fallback is
            # active; retain the raw value rather than retrying for a fast one.
            check(f"{factor}x GPU budget is met or the safety filter is active",
                  bool(gpu and 0 < float(gpu.group(1)) and
                       (float(gpu.group(1)) < 8 or effective_filter == "Bilinear")),
                  f"{gpu.group(0) if gpu else 'missing measurement'}, effective={effective_filter}")
            canvas.delete(probe)
            swatch.update()
        u.ShowWindow(cw, 0)
        # Layered pass-through must not survive into hidden/composition teardown.
        for i in range(3):
            if i == 1:
                h.press(p.pid, h.ACT_TOGGLE_PASSTHROUGH, settle=.2)
            h.press(p.pid, h.ACT_TOGGLE, settle=.5)
            h.press(p.pid, h.ACT_TOGGLE, settle=.6)
            u.ShowWindow(cw, 4)
            time.sleep(.6)
            check(f"lifecycle cycle {i+1}: UI pump and renderer resume after Off",
                  h.windows(p.pid, "MagOverlayWindow")[0][1] and
                  "conState=1" in h.status_line(p.pid), h.status_line(p.pid)[-170:])
            u.ShowWindow(cw, 0)
        # Restoring defaults must update the live input policy, not only JSON.
        click(p, 1208)
        click(p, 1304)
        check("restore defaults persists direct wheel mode", h.read_cfg()["overlay_wheel_zoom"] == "direct")
        wheel(120)
        check("restore defaults immediately restores direct wheel behavior",
              h.read_cfg()["factor_q16"] == 5*65536, str(h.read_cfg()["factor_q16"]/65536))
    finally:
        for p in spawned:
            h.stop_app(p)
        u.SetCursorPos(cursor.x, cursor.y)
        if swatch is not None:
            swatch.destroy()
    print(f"v1.3.0: {checks} checks, {failures} failures, 0 skipped", flush=True)
    return int(failures != 0)


if __name__ == "__main__":
    raise SystemExit(main())
