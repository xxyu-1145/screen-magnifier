import _test_profile  # noqa: F401 -- isolate APPDATA before importing app harnesses

"""Real settings capture, modal cancellation/replacement and config-load regression."""
import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import time

import verify_v140 as h
from verify_v121 import activate_settings

u = h.u
if u.IsWindow.argtypes is None:
    u.IsWindow.argtypes = [h.wt.HWND]
    u.IsWindow.restype = h.wt.BOOL
ROOT = h.ROOT
HOTKEY_NAMES = ('ToggleMagnifier TogglePassThrough CycleShape ZoomIn ZoomOut Preset1 Preset2 '
                'Preset3 Preset4 GrowWidth ShrinkWidth GrowHeight ShrinkHeight ResetSelection '
                'CenterOutput Quit PickRegion RecallSlot1 RecallSlot2 RecallSlot3 RecallSlot4 '
                'ToggleFollowCursor ToggleFreeze CopyMagnified hold_to_peek').split()


def wait_for(predicate, timeout=3.0):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        result = predicate()
        if result:
            return result
        time.sleep(.04)
    return None


def saved_hotkeys():
    try:
        return json.loads(h.CONFIG.read_text(encoding='utf-8'))['hotkeys']
    except (OSError, KeyError, json.JSONDecodeError):
        return {}


def configure(lang, kind, duplicate=False):
    h.write_config(strict=False, hold_vk=0, follow_focus=False)
    cfg = json.loads(h.CONFIG.read_text(encoding='utf-8'))
    chord = {'combo': [3, ord('M')], 'single': [0, ord('J')],
             'mouse4': [0, 5], 'mouse5': [0, 6],
             'right': [0, 2], 'middle': [0, 4]}[kind]
    cfg.update(language=lang, close_to_tray=True)
    cfg['hotkeys'] = {name: [0, 0] for name in HOTKEY_NAMES}
    cfg['hotkeys'].update(ToggleMagnifier=chord, ToggleFreeze=chord if duplicate else [0, 0])
    h.CONFIG.write_text(json.dumps(cfg), encoding='utf-8')
    return chord


def send_binding(settings, kind):
    if kind == 'combo':
        h.send_chord(0x11, 0x12, ord('M'))
    elif kind == 'single':
        h.send_chord(ord('J'))
    else:
        message, wp = {'mouse4': (0x020B, 1 << 16), 'mouse5': (0x020B, 2 << 16),
                       'right': (0x0204, 0), 'middle': (0x0207, 0)}[kind]
        # Native queued messages exercise the production whole-window capture path.
        u.PostMessageW(settings, message, wp, 0)


def trigger_binding(kind):
    if kind in ('combo', 'single'):
        h.send_chord(*((0x11, 0x12, ord('M')) if kind == 'combo' else (ord('J'),)))
    else:
        down, up, data = {'mouse4': (0x0080, 0x0100, 1), 'mouse5': (0x0080, 0x0100, 2),
                          'right': (0x0008, 0x0010, 0), 'middle': (0x0020, 0x0040, 0)}[kind]
        u.mouse_event(down, 0, 0, data, 0)
        u.mouse_event(up, 0, 0, data, 0)


def dialog_body(dialog, timeout=2.0):
    callback_t = ctypes.WINFUNCTYPE(h.wt.BOOL, h.wt.HWND, h.wt.LPARAM)
    deadline = time.monotonic() + timeout
    while True:
        texts = []
        has_static = False

        @callback_t
        def visit(child, _):
            nonlocal has_static
            value = h.text(child)
            if value:
                texts.append(value)
                cls = ctypes.create_unicode_buffer(32)
                if u.GetClassNameW(child, cls, 32) > 0 and cls.value.lower() == 'static':
                    has_static = True
            return True

        u.EnumChildWindows(dialog, visit, 0)
        if has_static or time.monotonic() >= deadline or not u.IsWindow(dialog):
            return ' | '.join(texts)
        time.sleep(0.05)


def answer(dialog, yes):
    button = h.own_control(dialog, 6 if yes else 7)
    u.PostMessageW(button, h.BM_CLICK, 0, 0)


def check_case(exe, out, lang, kind, decisions, same=False, close_modal=False):
    chord = configure(lang, kind)
    proc, settings, overlay = h.open_app(exe)
    events = []
    try:
        activate_settings(settings)
        h.activate(settings, h.own_control(settings, h.ID_HOTKEYS_TOGGLE))
        field = h.own_control(settings, 1100 if same else 1122)
        old_label = h.edit_text(field)
        before = saved_hotkeys()
        h.activate(settings, field)
        armed = h.edit_text(field) != old_label
        send_binding(settings, kind)
        if same:
            time.sleep(.5)
            no_dialog = not h.own_window(proc.pid, '#32770')
            unchanged = saved_hotkeys() == before and h.edit_text(field) == old_label
            trigger_binding(kind)
            resumed = h.wait_window_visibility(overlay, True, 2)
            return armed and no_dialog and unchanged and resumed, dict(
                armed=armed, no_dialog=no_dialog, unchanged=unchanged, global_resumed=resumed)
        expected_title = '快捷键冲突' if lang == 'zh' else 'Hotkey conflict'
        dialog = wait_for(lambda: h.own_window(proc.pid, '#32770'), 2)
        if not dialog:
            return False, dict(armed=armed, error='duplicate confirmation missing', saved=saved_hotkeys())
        body = dialog_body(dialog)
        title_ok = h.text(dialog) == expected_title
        key_name = {'combo': 'Ctrl+Alt+M', 'single': 'J', 'mouse4': 'Mouse4',
                    'mouse5': 'Mouse5', 'right': 'MouseRight', 'middle': 'MouseMiddle'}[kind]
        owner_name = '显示 / 隐藏放大镜' if lang == 'zh' else 'Show / hide'
        details_ok = key_name in body and owner_name in body
        default_no = (u.SendMessageW(dialog, 0x0400, 0, 0) & 0xffff) == 7
        events.append(dict(title=h.text(dialog), body=body, default_no=default_no))
        if kind == 'combo' and decisions == [False]:
            from PIL import ImageGrab
            u.SetForegroundWindow(dialog)
            time.sleep(.35)  # wait for native dialog/DWM entrance animation
            rect = h.wt.RECT()
            u.GetWindowRect(dialog, ctypes.byref(rect))
            ImageGrab.grab(bbox=(rect.left, rect.top, rect.right, rect.bottom)).save(out/f'duplicate-{lang}.png')
        if close_modal:
            u.PostMessageW(settings, h.WM_CLOSE, 0, 0)
            wait_for(lambda: not u.IsWindowVisible(settings))
            if h.own_window(proc.pid, '#32770'):
                answer(dialog, True)
            time.sleep(.3)
            u.ShowWindow(settings, h.SW_SHOW)
            activate_settings(settings)
            trigger_binding(kind)
            resumed = h.wait_window_visibility(overlay, True, 2)
            unchanged = saved_hotkeys() == before
            return title_ok and unchanged and resumed, dict(events=events, unchanged=unchanged, resumed=resumed)
        answer(dialog, decisions[0])
        if kind == 'single' and decisions[0]:
            # Wait for the first HWND to be destroyed; Windows may reuse its value.
            risk = wait_for(lambda: (d if (d := h.own_window(proc.pid, '#32770')) and
                                   ('单键' in h.text(d) or 'Single-key' in h.text(d)) else None))
            if not risk:
                return False, dict(events=events, error='single-key risk must follow duplicate warning')
            events.append(dict(title=h.text(risk), body=dialog_body(risk)))
            answer(risk, decisions[1])
        dismissed = bool(wait_for(lambda: not h.own_window(proc.pid, '#32770')))
        replace = all(decisions)
        want = dict(before)
        if replace:
            want.update(ToggleMagnifier=[0, 0], ToggleFreeze=chord)
        # Disk writes and native labels finish independently: ui_dirty_ is
        # consumed by the next event pump. Require BOTH within the original
        # three-second commit budget, rather than reading a stale EDIT once.
        commit_started = time.monotonic()
        commit_deadline = commit_started + 3.0
        persisted = bool(wait_for(lambda: saved_hotkeys() == want,
                                  max(0.0, commit_deadline-time.monotonic())))
        expected_labels = [('未设置' if lang == 'zh' else 'unbound'), key_name] if replace else [key_name, old_label]
        labels = ['', '']
        def labels_settled():
            labels[:] = [h.edit_text(h.own_control(settings, 1100)), h.edit_text(field)]
            return labels == expected_labels
        labels_ok = bool(wait_for(labels_settled, max(0.0, commit_deadline-time.monotonic())))
        labels_ready_ms = round((time.monotonic()-commit_started)*1000, 3)
        owner_label, target_label = labels
        # A working global chord plus a restored field label proves capture ended.
        if replace:
            h.press_control(settings, h.ID_START_STOP)
            trigger_binding(kind)
            resumed = bool(wait_for(lambda: '[已冻结]' in h.text(h.own_control(settings, h.ID_STATUS)) or
                                    '[Frozen]' in h.text(h.own_control(settings, h.ID_STATUS))))
        else:
            trigger_binding(kind)
            resumed = h.wait_window_visibility(overlay, True, 2)
        return all((armed, title_ok, details_ok, default_no, dismissed, persisted, labels_ok, resumed)), dict(
            armed=armed, events=events, title_ok=title_ok, details_ok=details_ok, default_no=default_no,
            dismissed=dismissed, persisted=persisted, labels=[owner_label, target_label],
            labels_ok=labels_ok, labels_ready_ms=labels_ready_ms, global_resumed=resumed)
    finally:
        h.stop_app(proc)


def load_case(exe, lang):
    configure(lang, 'combo', duplicate=True)
    proc, settings, overlay = h.open_app(exe)
    try:
        notice = '配置文件包含重复快捷键，已自动清空重复项' if lang == 'zh' else 'Duplicate hotkeys in config were cleared'
        noticed = bool(wait_for(lambda: notice in h.text(h.own_control(settings, h.ID_STATUS))))
        h.activate(settings, h.own_control(settings, h.ID_HOTKEYS_TOGGLE))
        label = h.edit_text(h.own_control(settings, 1122))
        clean = label == ('未设置' if lang == 'zh' else 'unbound')
        sample = h.wait_app_track(settings)
        no_hook = bool(sample and not sample.ll_hook)
        # Trigger a normal save to prove the repaired table is persisted.
        h.press_control(settings, h.ID_FOLLOW_CURSOR)
        persisted = bool(wait_for(lambda: saved_hotkeys().get('ToggleFreeze') == [0, 0]))
        h.send_chord(0x11, 0x12, ord('M'))
        first_works = h.wait_window_visibility(overlay, True, 2)
        return noticed and clean and no_hook and persisted and first_works, dict(
            notice=noticed, target_label=label, no_hook=no_hook, persisted=persisted, first_works=first_works)
    finally:
        h.stop_app(proc)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--exe', type=Path, default=h.EXE)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--require-live-desktop', action='store_true')
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    checks = []
    cursor = h.wt.POINT()
    u.GetCursorPos(ctypes.byref(cursor))
    try:
        for lang in ('zh', 'en'):
            cases = [('combo', [False]), ('combo', [True]),
                     ('mouse4', [False]), ('mouse4', [True]),
                     ('mouse5', [False]), ('mouse5', [True]),
                     ('right', [True]), ('middle', [True]),
                     ('single', [False]), ('single', [True, False]), ('single', [True, True])]
            for kind, decisions in cases:
                name = f'{lang} {kind} duplicate decisions={decisions}'
                try:
                    ok, detail = check_case(args.exe, args.out, lang, kind, decisions)
                except Exception as exc:
                    ok, detail = False, dict(error=repr(exc))
                h.report(checks, name, ok, json.dumps(detail, ensure_ascii=False))
            for kind in ('combo', 'single'):
                ok, detail = check_case(args.exe, args.out, lang, kind, [], same=True)
                h.report(checks, f'{lang} same-action {kind} is a no-op', ok, json.dumps(detail,ensure_ascii=False))
            ok, detail = check_case(args.exe, args.out, lang, 'combo', [], close_modal=True)
            h.report(checks, f'{lang} close settings during modal safely cancels capture', ok, json.dumps(detail,ensure_ascii=False))
            ok, detail = load_case(args.exe, lang)
            h.report(checks, f'{lang} duplicate config is repaired with persistent notice and no hook', ok,
                     json.dumps(detail,ensure_ascii=False))
    finally:
        u.SetCursorPos(cursor.x, cursor.y)
    result = dict(binary_sha256=hashlib.sha256(args.exe.read_bytes()).hexdigest(),
                  checks=checks, failures=sum(not row['passed'] for row in checks), skipped=0)
    (args.out/'hotkey-conflicts.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    print(f"hotkey conflicts: {len(checks)} checks, {result['failures']} failures, 0 skipped",flush=True)
    return bool(result['failures'])


if __name__ == '__main__':
    raise SystemExit(main())
