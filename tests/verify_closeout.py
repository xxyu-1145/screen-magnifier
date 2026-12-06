import _test_profile  # noqa: F401 -- isolate APPDATA before importing any harness

"""v1.4.0 closeout: real file failures, reload and reviewed input/focus fixes."""
import argparse
import ctypes as c
import ctypes.wintypes as w
import hashlib
import json
import os
from pathlib import Path
import subprocess
import time

import verify_v140 as h
from verify_hotkey_conflicts import HOTKEY_NAMES, wait_for
from verify_v121 import activate_settings

u, k = h.u, h.k
k.SetFileAttributesW.argtypes = [w.LPCWSTR, w.DWORD]
k.SetFileAttributesW.restype = w.BOOL
k.CreateFileW.argtypes = [w.LPCWSTR, w.DWORD, w.DWORD, w.LPVOID, w.DWORD, w.DWORD, w.HANDLE]
k.CreateFileW.restype = w.HANDLE
k.CloseHandle.argtypes = [w.HANDLE]


def config(**updates):
    h.write_config(strict=False, hold_vk=h.HOLD_VK, follow_focus=False)
    cfg = json.loads(h.CONFIG.read_text(encoding='utf-8'))
    cfg.update(output_size_px=[480, 360], factor_q16=3*65536,
               output_position_auto=False, output_position_px=[800, 200],
               selection_bounds_px=[120, 120, 280, 240], language='zh',
               hotkeys={name: [0, 0] for name in HOTKEY_NAMES})
    cfg['hotkeys'].update(ToggleMagnifier=[3, 0x85], hold_to_peek=[0, h.HOLD_VK])
    cfg.update(updates)
    h.CONFIG.write_text(json.dumps(cfg), encoding='utf-8')
    return cfg


def read_config():
    return json.loads(h.CONFIG.read_text(encoding='utf-8'))


def status(settings):
    return h.text(h.own_control(settings, h.ID_STATUS))


def focus_thread_is(settings, expected):
    sample = h.wait_focus_thread(settings, expected)
    return bool(sample and sample.focus_thread == expected and
                (sample.focus_hooks == 3 if expected else sample.focus_hooks == 0))


def rect(hwnd):
    r = w.RECT()
    if not u.GetWindowRect(hwnd, c.byref(r)):
        raise c.WinError(c.get_last_error())
    return r.left, r.top, r.right, r.bottom


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def reload_config(proc):
    pump = h.own_window(proc.pid, 'MagHostPumpWindow')
    if not pump:
        raise AssertionError('native tray command owner is missing')
    u.SendMessageW(pump, 0x0111, 1006, 0)  # TrayIcon::CmdReloadConfig


def open_product_app(exe):
    env=os.environ.copy()
    env.pop('MAG_DIAG',None)
    proc=subprocess.Popen([str(exe)],env=env,cwd=h.ROOT)
    try:
        settings=wait_for(lambda:h.own_window(proc.pid,'MagControlWindow'),10)
        overlay=wait_for(lambda:h.own_window(proc.pid,'MagOverlayWindow'),10)
        assert settings and overlay
        u.ShowWindow(settings,5);u.SetForegroundWindow(settings)
        assert wait_for(lambda:u.IsWindowVisible(settings) and h.own_control(settings,1302))
        return proc,settings,overlay
    except BaseException:
        h.stop_app(proc)
        raise


def screenshot(hwnd,path):
    from PIL import ImageGrab
    assert activate_settings(hwnd), 'settings window must be foreground before screenshot'
    time.sleep(.1)
    left,top,right,bottom=rect(hwnd)
    vx,vy=u.GetSystemMetrics(76),u.GetSystemMetrics(77)
    ImageGrab.grab(all_screens=True).crop((left-vx,top-vy,right-vx,bottom-vy)).save(path)


def save_failure(exe, out, checks, mode):
    config()
    proc, settings, overlay = open_product_app(exe)
    handle = None
    try:
        h.press_control(settings, 1302)
        assert wait_for(lambda: 'selection_slots' in read_config())
        time.sleep(.25)
        original = h.CONFIG.read_bytes()
        if mode == 'readonly':
            assert k.SetFileAttributesW(str(h.CONFIG), 1)
        elif mode == 'locked':
            handle = k.CreateFileW(str(h.CONFIG), 0x80000000, 1, None, 3, 0x80, None)
            assert handle not in (None, c.c_void_p(-1).value), c.get_last_error()
        else:
            raise ValueError(mode)
        h.press_control(settings, 1302)
        zh = bool(wait_for(lambda: '配置保存失败：' in status(settings), 2.5))
        failure_text = status(settings)
        screenshot(settings,out/(mode+'-save-failure-zh.png'))
        h.report(checks, mode+' target preserved after failed replace',
                 h.CONFIG.is_file() and h.CONFIG.read_bytes() == original)
        h.report(checks, mode+' save failure visible before flush (zh)', zh, failure_text)
        h.press_control(settings, 201)
        en = bool(wait_for(lambda: 'Failed to save config: ' in status(settings), 2.5))
        screenshot(settings,out/(mode+'-save-failure-en.png'))
        h.report(checks, mode+' save failure retranslates live (en)', en, status(settings))
        h.report(checks, mode+' failed language save preserves old bytes',
                 h.CONFIG.read_bytes() == original)
        if handle:
            k.CloseHandle(handle)
            handle = None
        assert k.SetFileAttributesW(str(h.CONFIG), 0x80)
        h.press_control(settings, 1302)
        saved = bool(wait_for(lambda: read_config().get('language') == 'en'))
        cleared = bool(wait_for(lambda: 'Failed to save config:' not in status(settings) and
                               '配置保存失败' not in status(settings), 2))
        h.report(checks, mode+' subsequent successful save clears failure', zh and en and saved and cleared,
                 status(settings))
    finally:
        if handle:
            k.CloseHandle(handle)
        k.SetFileAttributesW(str(h.CONFIG), 0x80)
        h.stop_app(proc)


def unicode_save_failure(exe,out,checks):
    original_path,original_appdata=h.CONFIG,os.environ['APPDATA']
    try:
        os.environ['APPDATA']=str(_test_profile.APPDATA/'配置-é')
        h.CONFIG=Path(os.environ['APPDATA'])/'Magnifier'/'config.json'
        unicode_out=out/'unicode'
        unicode_out.mkdir(exist_ok=True)
        first=len(checks)
        save_failure(exe,unicode_out,checks,'locked')
        for item in checks[first:]:item['name']='UTF-8 path: '+item['name']
    finally:
        h.CONFIG=original_path
        os.environ['APPDATA']=original_appdata


def config_reload(exe, out, checks, during_peek=False):
    cfg = config()
    proc, settings, overlay = h.open_app(exe)
    try:
        if during_peek:
            u.keybd_event(h.HOLD_VK, 0, 0, 0)
            assert h.wait_window_visibility(overlay, True)
        else:
            h.press_control(settings, h.ID_START_STOP)
            assert h.wait_window_visibility(overlay, True)
        time.sleep(.3)
        cfg.update(factor_q16=2*65536, output_size_px=[440, 320],
                   output_position_px=[700, 160], keep_aspect_ratio=False,
                   presets=[2*65536, 3*65536, 5*65536, 7*65536],
                   selection_bounds_px=[200, 160, 420, 320], selection_slot=2,
                   language='en', ui_theme='fluent_dark', follow_focus=True,
                   strict_compat_mode=True, scale_filter='point', target_fps=30,
                   show_border=False, show_cursor=False, scale_cursor=False,
                   show_crosshair=True, color_filter='invert', window_opacity_pct=80,
                   exclude_self_from_capture=False, overlay_wheel_zoom='disabled')
        cfg['hotkeys'].update(ToggleMagnifier=[3, 0x86])
        h.CONFIG.write_text(json.dumps(cfg, indent=2), encoding='utf-8')
        edited_hash = sha(h.CONFIG)
        reload_config(proc)
        time.sleep(.75)
        prefix = 'reload during Peek: ' if during_peek else 'reload: '
        h.report(checks, prefix+'does not rewrite hand-edited file', sha(h.CONFIG) == edited_hash)
        h.report(checks, prefix+'factor controller and output size apply',
                 h.edit_text(h.own_control(settings, 1012)) == '2.00x' and
                 tuple(rect(overlay)[i+2]-rect(overlay)[i] for i in (0, 1)) == (440, 320),
                 f'label={h.edit_text(h.own_control(settings,1012))!r}, rect={rect(overlay)}')
        h.report(checks, prefix+'manual position applies', rect(overlay)[:2] == (700, 160), str(rect(overlay)))
        h.report(checks, prefix+'all translated native labels update',
                 h.text(h.own_control(settings,1302)) == 'Save settings',
                 h.text(h.own_control(settings,1302)))
        dark = c.c_int()
        dwm = c.WinDLL('dwmapi')
        dwm.DwmGetWindowAttribute.argtypes = [w.HWND, w.DWORD, w.LPVOID, w.DWORD]
        hr = dwm.DwmGetWindowAttribute(settings, 20, c.byref(dark), c.sizeof(dark))
        h.report(checks, prefix+'theme immediately applies to native titlebar',
                 hr == 0 and dark.value == 1, f'hr={hr}, dark={dark.value}')
        sample = h.wait_app_track(settings)
        if during_peek:
            h.report(checks, prefix+'ends temporary lens safely', not u.IsWindowVisible(overlay))
            u.keybd_event(h.HOLD_VK, 0, 2, 0)
            h.send_chord(0x11, 0x12, 0x86)
        running = h.wait_focus_thread(settings, 1)
        h.report(checks, prefix+'focus worker starts and strict mode disables hooks',
                 bool(running and running.focus_thread == 1 and running.focus_hooks == 3 and not running.ll_hook),
                 str(running))
        h.send_chord(0x11, 0x12, 0x85)
        time.sleep(.25)
        was_visible = bool(u.IsWindowVisible(overlay))
        h.report(checks, prefix+'old hotkey no longer operates', bool(u.IsWindowVisible(overlay)))
        h.send_chord(0x11, 0x12, 0x86)
        h.report(checks, prefix+'new hotkey works immediately',
                 was_visible and h.wait_window_visibility(overlay, False))
        h.report(checks, prefix+'focus worker stops when Off', focus_thread_is(settings, 0))
        h.report(checks, prefix+'hotkey operations do not overwrite edited file', sha(h.CONFIG)==edited_hash)
        # A real later save must retain the new controller values, never old ones.
        h.press_control(settings, 1302)
        expected = {key: cfg[key] for key in ('factor_q16','output_size_px','output_position_px',
                    'keep_aspect_ratio','presets','selection_bounds_px','selection_slot')}
        ok = bool(wait_for(lambda: all(read_config().get(key)==value for key,value in expected.items())))
        h.report(checks, prefix+'later save retains loaded controller and slot state', ok,
                 json.dumps({key:read_config().get(key) for key in expected}))
        cfg = read_config()
        h.press_control(settings, h.ID_START_STOP)
        assert h.wait_window_visibility(overlay, True)
        cfg.update(follow_focus=False, follow_cursor=False, output_position_auto=True)
        h.CONFIG.write_text(json.dumps(cfg), encoding='utf-8')
        next_hash = sha(h.CONFIG)
        reload_config(proc)
        h.report(checks, prefix+'reload disabled focus stops worker', focus_thread_is(settings, 0))
        info = h.app_track(settings)
        h.report(checks, prefix+'reload restores fixed sampling and preserves bytes',
                 bool(info and info.source=='fixed' and info.focus_thread==0 and info.focus_hooks==0) and
                 sha(h.CONFIG)==next_hash, str(info))
        work = w.RECT()
        assert u.SystemParametersInfoW(0x30, 0, c.byref(work), 0)
        expected_pos = ((work.left+work.right-440)//2,(work.top+work.bottom-320)//2)
        h.report(checks, prefix+'automatic position centers on primary work area',
                 rect(overlay)[:2]==expected_pos, f'{rect(overlay)}, expected={expected_pos}')
    finally:
        u.keybd_event(h.HOLD_VK, 0, 2, 0)
        h.stop_app(proc)


def continuous_focus(exe, out, checks):
    """Observe actual floating geometry, not the 2Hz diagnostics, during input."""
    config(follow_focus=True, follow_cursor_floating=True, output_size_px=[240,180])
    proc, settings, overlay = h.open_app(exe)
    child=None
    try:
        h.press_control(settings,h.ID_START_STOP)
        client_path=out/'continuous-focus-client.json'
        child=subprocess.Popen([os.sys.executable,'tests/verify_v140.py','--focus-client',str(client_path)])
        assert wait_for(client_path.is_file,5)
        client=json.loads(client_path.read_text(encoding='utf8'))
        root,edit=client['root'],client['edit']
        h.activate(root,edit)
        content=('0123456789'*5+'\r\n')*3
        text_buffer=c.create_unicode_buffer(content)
        u.SendMessageW(edit,0x000C,0,c.addressof(text_buffer))
        assert h.edit_text(edit)==content,repr(h.edit_text(edit))
        u.SendMessageW(edit,h.EM_SETSEL,0,0)
        u.NotifyWinEvent(0x800B,edit,-8,0)
        start_caret=h.caret_center(root)
        ok,_=h.wait_track(settings,'focus',start_caret)
        assert ok and start_caret
        u.GetDpiForWindow.argtypes=[w.HWND]
        dpi=u.GetDpiForWindow(overlay)
        offset=((24*dpi+48)//96,)*2
        expected_start=(start_caret[0]+offset[0],start_caret[1]+offset[1])
        assert wait_for(lambda:rect(overlay)[:2]==expected_start), (
            start_caret,expected_start,rect(overlay),h.app_track(settings))
        start_rect=rect(overlay)
        started=time.perf_counter();last_send=started;last_position=start_rect[:2]
        last_move=started;sent=[];moves=[];gaps=[];unmatched=[]
        while time.perf_counter()-started<2.8:
            index=len(sent)%130
            u.SendMessageW(edit,h.EM_SETSEL,index,index)
            point=h.caret_center(root)
            u.NotifyWinEvent(0x800B,edit,-8,0)
            now=time.perf_counter()
            sent.append({'t':now-started,'point':point,'interval_ms':(now-last_send)*1000})
            last_send=now
            position=rect(overlay)[:2]
            if position!=last_position:
                candidates=[v for v in sent if v['point'] and
                    position==(v['point'][0]+offset[0],v['point'][1]+offset[1])]
                if candidates:
                    age=now-started-candidates[-1]['t']
                    gaps.append(now-last_move);last_move=now
                    moves.append({'t':now-started,'age_ms':age*1000,'position':position})
                else:
                    unmatched.append({'t':now-started,'position':position})
                last_position=position
            time.sleep(.015)
        gaps.append(time.perf_counter()-last_move)
        metrics={'events':len(sent),'duration_s':time.perf_counter()-started,
                 'distinct_caret_positions':len(set(tuple(v['point']) for v in sent if v['point'])),
                 'max_event_interval_ms':max(v['interval_ms'] for v in sent),
                 'advances_during_input':len(moves),'max_geometry_gap_ms':max(gaps)*1000,
                 'max_target_age_ms':max((v['age_ms'] for v in moves),default=10000),
                 'offset':offset,'sent':sent,'moves':moves,'unmatched':unmatched}
        (out/'continuous-focus.json').write_text(json.dumps(metrics,indent=2),encoding='utf8')
        h.report(checks,'R-03 continuous caret events use <=30ms intervals',
                 len(sent)>=90 and metrics['max_event_interval_ms']<=30 and
                 metrics['distinct_caret_positions']>=80,
                 json.dumps({key:value for key,value in metrics.items() if key not in ('sent','moves','unmatched')}))
        h.report(checks,'R-03 source continues advancing while events are still flowing',
                 len(moves)>=15 and metrics['max_geometry_gap_ms']<=250 and
                 metrics['max_target_age_ms']<=180 and not unmatched,
                 f'advances={len(moves)}, max_gap_ms={metrics["max_geometry_gap_ms"]:.3f}, unmatched={unmatched[:3]}')
    finally:
        if child:
            child.terminate();child.wait(timeout=5)
        h.stop_app(proc)


def repeated_fallback(exe,out,checks,action):
    chord=[7,0x85]
    assert u.RegisterHotKey(None,0x7E01,7|h.MOD_NOREPEAT,chord[1]),c.get_last_error()
    proc=None
    keys=(0x11,0x12,0x10,chord[1])
    try:
        cfg=config()
        cfg['hotkeys']={name:[0,0] for name in HOTKEY_NAMES}
        cfg['hotkeys'][action]=chord
        h.CONFIG.write_text(json.dumps(cfg),encoding='utf8')
        proc,settings,overlay=h.open_app(exe)
        assert wait_for(lambda: (sample:=h.app_track(settings)) and sample.ll_hook)
        freeze=action=='ToggleFreeze'
        if freeze:
            h.press_control(settings,h.ID_START_STOP)
            assert h.wait_window_visibility(overlay,True)
            time.sleep(.4)
        def active():
            return '[已冻结]' in status(settings) if freeze else bool(u.IsWindowVisible(overlay))
        for key in keys:
            u.keybd_event(key,0,0,0)
        assert wait_for(active)
        observations=[]
        for _ in range(18):
            u.keybd_event(chord[1],0,0,0)
            time.sleep(.035)
            observations.append(active())
        h.report(checks,'R-04 '+action+' suppresses 18 fallback repeat keydowns',
                 all(observations),json.dumps(observations))
        u.keybd_event(chord[1],0,2,0)
        time.sleep(.06)
        u.keybd_event(chord[1],0,0,0)
        toggled=bool(wait_for(lambda:not active()))
        h.report(checks,'R-04 '+action+' fires again only after release and repress',toggled)
    finally:
        for key in reversed(keys):
            u.keybd_event(key,0,2,0)
        if proc:
            h.stop_app(proc)
        u.UnregisterHotKey(None,0x7E01)


def mouse_observer(path):
    """Independent Win32 recipient records actual delivered mouse messages."""
    root=u.CreateWindowExW(0,'STATIC','Mouse message observer',h.WS_OVERLAPPEDWINDOW,
                           100,100,600,400,None,None,k.GetModuleHandleW(None),None)
    if not root:
        return 2
    proc_t=c.WINFUNCTYPE(c.c_ssize_t,w.HWND,w.UINT,w.WPARAM,w.LPARAM)
    u.SetWindowLongPtrW.argtypes=[w.HWND,c.c_int,c.c_void_p]
    u.SetWindowLongPtrW.restype=c.c_void_p
    u.CallWindowProcW.argtypes=[c.c_void_p,w.HWND,w.UINT,w.WPARAM,w.LPARAM]
    u.CallWindowProcW.restype=c.c_ssize_t
    events=[]
    def write():
        tmp=path.with_suffix('.tmp')
        tmp.write_text(json.dumps({'root':int(root),'events':events}),encoding='utf8')
        os.replace(tmp,path)
    @proc_t
    def callback(hwnd,message,wp,lp):
        if message==0x0084:  # STATIC's default HTTRANSPARENT is not an input recipient.
            return 1        # HTCLIENT: this observer must really receive unbound clicks.
        if message==0x8001:
            events.clear();write();return 0
        if message in (0x201,0x202,0x204,0x205,0x207,0x208,0x20B,0x20C):
            events.append([message,int(wp)>>16]);write();return 1 if message in (0x20B,0x20C) else 0
        return u.CallWindowProcW(previous,hwnd,message,wp,lp)
    previous=u.SetWindowLongPtrW(root,-4,c.cast(callback,c.c_void_p))
    if not previous:
        return 3
    u.SetWindowPos(root,h.HWND_TOPMOST,0,0,0,0,h.SWP_NOMOVE|h.SWP_NOSIZE)
    u.ShowWindow(root,5);u.UpdateWindow(root);write()
    msg=w.MSG()
    while u.GetMessageW(c.byref(msg),None,0,0)>0:
        u.TranslateMessage(c.byref(msg));u.DispatchMessageW(c.byref(msg))
    return 0


def paired_mouse(exe,out,checks,vk):
    cfg=config()
    cfg['hotkeys']={name:[0,0] for name in HOTKEY_NAMES}
    cfg['hotkeys']['ToggleMagnifier']=[0,vk]
    h.CONFIG.write_text(json.dumps(cfg),encoding='utf8')
    proc,settings,overlay=h.open_app(exe)
    child=None
    flags={2:(8,16,0),5:(0x80,0x100,1),6:(0x80,0x100,2)}
    down,up,data=flags[vk]
    try:
        path=out/f'mouse-observer-{vk}.json'
        child=subprocess.Popen([os.sys.executable,__file__,'--observer',str(path)])
        assert wait_for(path.is_file,5)
        root=json.loads(path.read_text(encoding='utf8'))['root']
        h.activate(root,root)
        u.SetCursorPos(250,220)
        u.SendMessageW(root,0x8001,0,0)
        u.mouse_event(down,0,0,data,0);time.sleep(.2)
        u.mouse_event(up,0,0,data,0);time.sleep(.2)
        events=json.loads(path.read_text(encoding='utf8'))['events']
        h.report(checks,f'R-05 ordinary mouse VK {vk} consumes both DOWN and UP',
                 not events and bool(u.IsWindowVisible(overlay)),
                 f'observer_events={events}, action_visible={bool(u.IsWindowVisible(overlay))}')
        u.SendMessageW(root,0x8001,0,0)
        u.mouse_event(2,0,0,0,0);time.sleep(.05);u.mouse_event(4,0,0,0,0)
        assert wait_for(lambda:len(json.loads(path.read_text(encoding='utf8'))['events'])>=2)
        unbound=json.loads(path.read_text(encoding='utf8'))['events']
        h.report(checks,f'R-05 unbound left mouse still passes beside VK {vk}',
                 unbound==[[0x201,0],[0x202,0]],str(unbound))
    finally:
        u.mouse_event(up,0,0,data,0)
        if child:
            child.terminate();child.wait(timeout=5)
        h.stop_app(proc)


def edge_toggle(exe,out,checks):
    cfg=config(edge_dwell_ms=150)
    cfg['hotkeys']['TogglePassThrough']=[3,0x86]
    h.CONFIG.write_text(json.dumps(cfg),encoding='utf8')
    proc,settings,overlay=h.open_app(exe)
    try:
        h.press_control(settings,h.ID_START_STOP)
        assert h.wait_window_visibility(overlay,True)
        for route in ('hotkey','button'):
            h.press_control(settings,1200)
            left,top,right,bottom=rect(overlay)
            u.SetCursorPos(left+1,(top+bottom)//2)
            armed=bool(wait_for(lambda:'边缘唤回' in status(settings),3))
            h.report(checks,'EdgeArmed entered before '+route,armed,status(settings)[:80])
            if route=='hotkey':
                h.send_chord(0x11,0x12,0x86)
            else:
                h.press_control(settings,1200)
            interactive=bool(wait_for(lambda:'可操作' in status(settings) and '边缘唤回' not in status(settings)))
            h.report(checks,'EdgeArmed '+route+' toggle returns to Interactive',interactive,status(settings)[:80])
            u.SetCursorPos(100,100)
    finally:
        h.stop_app(proc)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--exe', type=Path, default=h.EXE)
    parser.add_argument('--out', type=Path)
    parser.add_argument('--require-live-desktop', action='store_true')
    parser.add_argument('--only', choices=('r01','reload','reviewed'))
    parser.add_argument('--observer',type=Path)
    args = parser.parse_args()
    if args.observer:
        return mouse_observer(args.observer)
    if not args.out:
        parser.error('--out is required outside observer mode')
    args.out.mkdir(parents=True, exist_ok=True)
    checks=[]
    jobs=[]
    if args.only in (None,'r01'):
        for mode in ('readonly','locked'):
            jobs.append((mode+' R-01', lambda mode=mode: save_failure(args.exe,args.out,checks,mode)))
        jobs.append(('unicode R-01',lambda:unicode_save_failure(args.exe,args.out,checks)))
    if args.only in (None,'reload'):
        for peek in (False,True):
            jobs.append(('reload peek='+str(peek),lambda peek=peek: config_reload(args.exe,args.out,checks,peek)))
    if args.only in (None,'reviewed'):
        jobs.append(('continuous focus',lambda:continuous_focus(args.exe,args.out,checks)))
        for action in ('ToggleMagnifier','ToggleFreeze'):
            jobs.append((action+' repeats',lambda action=action:repeated_fallback(args.exe,args.out,checks,action)))
        for vk in (2,5,6):
            jobs.append(('paired mouse '+str(vk),lambda vk=vk:paired_mouse(args.exe,args.out,checks,vk)))
        jobs.append(('EdgeArmed toggle',lambda:edge_toggle(args.exe,args.out,checks)))
    for name, job in jobs:
        try:
            job()
        except Exception as exc:
            h.report(checks,name,False,repr(exc))
    result={'binary_sha256':sha(args.exe),'test_profile':str(_test_profile.APPDATA),'checks':checks}
    (args.out/'closeout.json').write_text(json.dumps(result,indent=2,ensure_ascii=False),encoding='utf-8')
    passed=sum(item['passed'] for item in checks)
    print(f'{passed}/{len(checks)} closeout checks passed',flush=True)
    return 0 if checks and passed==len(checks) else 1


if __name__=='__main__':
    raise SystemExit(main())
