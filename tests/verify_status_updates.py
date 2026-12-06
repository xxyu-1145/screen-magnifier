"""Stable status must not be rewritten; changed language must still update."""
import _test_profile
import argparse
import ctypes as c
import ctypes.wintypes as w
import hashlib
import json
import os
from pathlib import Path
import time
import verify_v120 as h
from verify_v121 import activate_settings

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe',type=Path,default=h.EXE)
    parser.add_argument('--out',type=Path,required=True)
    parser.add_argument('--require-live-desktop',action='store_true')
    args=parser.parse_args()
    args.out.mkdir(exist_ok=False)
    h.EXE=args.exe.resolve()
    os.environ.pop('MAG_DIAG',None)
    u=h.u
    callback_type=c.WINFUNCTYPE(None,w.HANDLE,w.DWORD,w.HWND,w.LONG,w.LONG,w.DWORD,w.DWORD)
    u.SetWinEventHook.argtypes=[w.DWORD,w.DWORD,w.HMODULE,callback_type,w.DWORD,w.DWORD,w.DWORD]
    u.SetWinEventHook.restype=w.HANDLE
    u.UnhookWinEvent.argtypes=[w.HANDLE]
    u.PeekMessageW.argtypes=[c.POINTER(w.MSG),w.HWND,w.UINT,w.UINT,w.UINT]
    assert not h.find_running_magnifiers()
    cursor=w.POINT();assert u.GetCursorPos(c.byref(cursor))
    h.CONFIG.parent.mkdir(parents=True,exist_ok=True)
    h.CONFIG.write_text('{"language":"zh"}',encoding='utf8')
    proc=h.launch()
    events=[];checks=[]
    def pump(seconds):
        deadline=time.monotonic()+seconds
        while time.monotonic()<deadline:
            msg=w.MSG()
            while u.PeekMessageW(c.byref(msg),None,0,0,1):
                u.TranslateMessage(c.byref(msg));u.DispatchMessageW(c.byref(msg))
            time.sleep(.005)
    try:
        parent=h.windows(proc.pid,'MagControlWindow')[0][0]
        assert activate_settings(parent)
        time.sleep(1)
        @callback_type
        def callback(hook,event,hwnd,obj,child,thread,timestamp):
            if hwnd and u.GetDlgCtrlID(hwnd)==1400:
                events.append(dict(text=h.status_line(proc.pid),time=time.monotonic()))
        hook=u.SetWinEventHook(0x800C,0x800C,None,callback,proc.pid,0,0)
        assert hook
        try:
            initial=h.status_line(proc.pid)
            pump(2.2)
            stable=list(events)
            checks.append(dict(name='unchanged off-state status is not rewritten by the periodic update',
                passed=not stable and h.status_line(proc.pid)==initial,detail=stable))
            h.settings_send(h.find_child(proc.pid,201),h.BM_CLICK,0,0)
            pump(.8)
            changed=h.status_line(proc.pid)
            checks.append(dict(name='language change still updates status text and raises a native name event',
                passed=changed!=initial and len(events)>len(stable),detail=dict(text=changed,events=len(events)-len(stable))))
        finally:u.UnhookWinEvent(hook)
    finally:
        exit_code=h.stop_app(proc)
        checks.append(dict(name='isolated status test process exits cleanly',passed=exit_code==0,detail=exit_code))
        u.SetCursorPos(cursor.x,cursor.y)
        result=dict(binary_sha256=hashlib.sha256(h.EXE.read_bytes()).hexdigest(),checks=checks,events=events,
            passed=sum(x['passed'] for x in checks),failed=sum(not x['passed'] for x in checks))
        (args.out/'results.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf8')
        print(json.dumps(result,ensure_ascii=False,indent=2))
    return bool(result['failed'])

if __name__=='__main__':raise SystemExit(main())
