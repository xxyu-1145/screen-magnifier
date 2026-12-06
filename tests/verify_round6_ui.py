"""Round 6: sample completed native UI messages before repairing any paint."""
import sys
sys.path.insert(0, 'tests')
import _test_profile
import argparse
import ctypes as c
import ctypes.wintypes as w
import hashlib
import json
import os
from pathlib import Path
import statistics
import time
from PIL import ImageChops
import verify_v120 as h
import verify_v131 as scroll
from verify_v121 import activate_settings
from verify_multimonitor import enum_monitors
from _settings_ui import layout_issues, text_fit_issues

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--out',type=Path,required=True)
parser.add_argument('--exe',type=Path,default=h.EXE)
parser.add_argument('--require-live-desktop',action='store_true')
args=parser.parse_args()
OUT=args.out
OUT.mkdir(exist_ok=False)
h.EXE=args.exe.resolve()
u=h.u
u.SendMessageW.argtypes=[w.HWND,w.UINT,w.WPARAM,w.LPARAM]
u.SendMessageW.restype=c.c_ssize_t
u.GetUpdateRect.argtypes=[w.HWND,c.POINTER(w.RECT),w.BOOL]
os.environ.pop('MAG_DIAG',None)
dwm=c.WinDLL('dwmapi')
dwm.DwmSetWindowAttribute.argtypes=[w.HWND,w.DWORD,c.c_void_p,w.DWORD]
checks=[]
pixels=[]
timings=[]
geometry=[]
assert not h.find_running_magnifiers(), 'existing magnifier must not be disturbed'
cursor=w.POINT()
assert u.GetCursorPos(c.byref(cursor)), 'live desktop required'

def check(name, ok, detail=''):
    checks.append(dict(name=name,passed=bool(ok),detail=detail))
    if not ok: print('FAIL '+name+' '+str(detail),flush=True)

def rect(hwnd):
    r=w.RECT()
    assert u.GetWindowRect(hwnd,c.byref(r))
    return [r.left,r.top,r.right,r.bottom]

def drawers(parent,advanced,hotkeys):
    for ident,probe,want in ((1250,1210,advanced),(1251,1100,hotkeys)):
        if bool(u.GetWindowLongPtrW(u.GetDlgItem(parent,probe),-16)&0x10000000)!=want:
            u.SendMessageW(u.GetDlgItem(parent,ident),0xF5,0,0)

def sample(parent,name):
    # WM_SIZE deliberately coalesces paint; message return is not paint end.
    # Wait for the native visible update regions, never invalidating or
    # invoking UpdateWindow/RedrawWindow to repair the actual frame.
    start=time.perf_counter()
    initial_dirty=[]
    deadline=time.monotonic()+2
    while True:
        u.SendMessageW(parent,0,0,0)  # finish a currently executing paint handler
        origin=w.POINT();client=w.RECT()
        u.ClientToScreen(parent,c.byref(origin));u.GetClientRect(parent,c.byref(client))
        dirty=[]
        for hwnd in [parent,*scroll.child_handles(parent)]:
            if not u.IsWindowVisible(hwnd):continue
            r=rect(hwnd)
            if r[2]<=origin.x or r[0]>=origin.x+client.right or r[3]<=origin.y or r[1]>=origin.y+client.bottom:continue
            update=w.RECT()
            if u.GetUpdateRect(hwnd,c.byref(update),False):dirty.append(u.GetDlgCtrlID(hwnd))
        if not initial_dirty:initial_dirty=list(dirty)
        if not dirty:break
        if time.monotonic()>=deadline:raise RuntimeError('native UI paint did not finish: '+str(dirty))
        time.sleep(.002)
    paint_wait_ms=(time.perf_counter()-start)*1000
    dwm.DwmFlush()
    foreground=bool(u.GetForegroundWindow()==parent and scroll.unobscured(parent))
    offset=scroll.positions(parent)
    actual=scroll.capture_client(parent)
    u.RedrawWindow(parent,None,None,0x1|0x80|0x100)
    dwm.DwmFlush()
    reference=scroll.capture_client(parent)
    foreground=foreground and u.GetForegroundWindow()==parent and scroll.unobscured(parent)
    diff=ImageChops.difference(actual,reference)
    histogram=diff.histogram()
    total=sum(n*(i%256) for i,n in enumerate(histogram))
    maximum=max(hi for lo,hi in diff.getextrema())
    changed=sum(v!=(0,0,0) for v in diff.get_flattened_data())
    actual.save(OUT/(name+'-actual.png'))
    reference.save(OUT/(name+'-clean.png'))
    if maximum:diff.save(OUT/(name+'-diff.png'))
    record=dict(case=name,offset=offset,reference_offset=scroll.positions(parent),
        paint_wait_ms=paint_wait_ms,initial_dirty_controls=initial_dirty,
        foreground_unobscured=foreground,mean_channel_error=total/(actual.width*actual.height*3),
        max_channel_error=maximum,changed_pixels=changed,size=actual.size)
    pixels.append(record)
    check(name+': exact completed-frame pixels',foreground and offset==scroll.positions(parent)
        and total==maximum==changed==0,record)
    return actual

def layout(parent,prefix,handles):
    issues=layout_issues(parent)+text_fit_issues(parent)
    check(prefix+': layout and glyphs',not issues,issues)
    check(prefix+': HWND and IDs preserved',
          {hwnd:v[0] for hwnd,v in scroll.child_handles(parent).items()}==handles)
    check(prefix+': WS_EX_COMPOSITED remains disabled',not (u.GetWindowLongPtrW(parent,-20)&0x2000000))
    for axis,bit in ((0,0x100000),(1,0x200000)):
        if u.GetWindowLongPtrW(parent,-16)&bit:
            info=scroll.scroll_info(parent,axis)
            check(prefix+f': scrollbar {axis} range',info.nPage>0 and info.nMax>=info.nPage
                  and 0<=info.nPos<=info.nMax-info.nPage+1)
    ids=(1301,1300,1305,1306,1302,1303)
    rs=[rect(u.GetDlgItem(parent,i)) for i in ids]
    anchor=rect(u.GetDlgItem(parent,1250))
    check(prefix+': footer left four right two alignment',
        rs[0][0]==anchor[0] and rs[-1][2]==anchor[2]
        and len({(r[1],r[3]) for r in rs})==1
        and all(a[2]<b[0] for a,b in zip(rs,rs[1:])),rs)
    status=rect(u.GetDlgItem(parent,1235))
    opacity=rect(u.GetDlgItem(parent,1043))
    check(prefix+': pass-through status right column',status[2]==opacity[2],[status,opacity])
    geometry.append(dict(case=prefix,footer=rs,anchor=anchor,status=status,opacity=opacity))

class MINMAXINFO(c.Structure):
    _fields_=[(n,w.POINT) for n in ('reserved','maxsize','maxpos','mintrack','maxtrack')]

monitors=enum_monitors()
try:
    for lang in ('zh','en'):
        for theme in ('swiss','fluent_dark','fluent_light'):
            h.CONFIG.parent.mkdir(parents=True,exist_ok=True)
            h.CONFIG.write_text(json.dumps(dict(language=lang,ui_theme=theme)),encoding='utf8')
            p=h.launch()
            try:
                parent=h.windows(p.pid,'MagControlWindow')[0][0]
                corner=c.c_int(1)
                dwm.DwmSetWindowAttribute(parent,33,c.byref(corner),c.sizeof(corner))
                handles={hwnd:v[0] for hwnd,v in scroll.child_handles(parent).items()}
                for monitor in sorted(monitors,key=lambda m:not m['primary']):
                    drawers(parent,False,False)
                    l,t,r,b=monitor['work']
                    u.SetWindowPos(parent,w.HWND(-1),l+30,t+20,0,0,0x1|0x10)
                    assert activate_settings(parent), 'foreground assertion failed'
                    dpi=u.GetDpiForWindow(parent)
                    px=lambda v:(v*dpi+48)//96
                    u.SetCursorPos(r-8,b-8)
                    prefix=f'{lang}-{theme}-{dpi}dpi'
                    check(prefix+': actual monitor DPI',dpi==monitor['dpi'])
                    for cycle in range(2):
                        for step,(adv,hk) in enumerate(((True,False),(True,True),(False,True),
                                                      (False,False),(False,True),(True,True),
                                                      (True,False),(False,False))):
                            start=time.perf_counter()
                            drawers(parent,adv,hk)
                            timings.append(dict(case=prefix,kind='drawer',ms=(time.perf_counter()-start)*1000))
                            name=f'{prefix}-cycle{cycle}-drawer{step}'
                            sample(parent,name)
                            layout(parent,name,handles)
                    for expanded in (False,True):
                        drawers(parent,expanded,expanded)
                        minmax=MINMAXINFO()
                        u.SendMessageW(parent,0x24,0,c.addressof(minmax))
                        minimum=(minmax.mintrack.x,minmax.mintrack.y)
                        check(prefix+': minimum tracking constraints',minimum[0]>=px(420) and minimum[1]>=px(340),minimum)
                        dims=[(min(px(780),r-l-60),min(px(920),b-t-60)),
                              (min(px(780),r-l-60),min(px(600),b-t-60)),
                              (minimum[0],minimum[1]),
                              (min(px(710),r-l-60),min(px(740),b-t-60)),
                              (min(px(820),r-l-60),min(px(980),b-t-60))]
                        # Send rapid resize messages; observe only after the burst.
                        for group in range(2):
                            for width,height in dims:
                                start=time.perf_counter()
                                u.SetWindowPos(parent,None,l+30,t+20,width,height,0x14)
                                timings.append(dict(case=prefix,kind='resize',expanded=expanded,
                                    ms=(time.perf_counter()-start)*1000))
                            name=f'{prefix}-resize-{expanded}-burst{group}'
                            sample(parent,name)
                            layout(parent,name,handles)
                        # Explicit boundary captures include the minimum canvas.
                        for i,(width,height) in enumerate(dims[1:4]):
                            u.SetWindowPos(parent,None,l+30,t+20,width,height,0x14)
                            name=f'{prefix}-resize-{expanded}-boundary{i}'
                            sample(parent,name)
                            layout(parent,name,handles)
                    check(prefix+': all native hotkey controls retained',all(u.GetDlgItem(parent,i) for i in range(1100,1125)))
                    print('DONE '+prefix,flush=True)
            finally:
                check(lang+'/'+theme+': process exits cleanly',h.stop_app(p)==0)
finally:
    u.SetCursorPos(cursor.x,cursor.y)
    result=dict(binary_sha256=hashlib.sha256(h.EXE.read_bytes()).hexdigest(),
        monitors=monitors,checks=checks,pixel_cases=pixels,timings=timings,geometry=geometry,
        passed=sum(x['passed'] for x in checks),failed=sum(not x['passed'] for x in checks),
        validation_boundaries=['Completed-message frames are sampled; sub-frame transient pixels are not high-speed-video certified.',
            'Actual monitor DPIs only; no synthetic DPI substitution.'])
    (OUT/'results.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf8')
    for kind in ('drawer','resize'):
        values=[x['ms'] for x in timings if x['kind']==kind]
        if values:print(f'{kind}: n={len(values)}, mean={statistics.mean(values):.3f}ms, max={max(values):.3f}ms',flush=True)
    print(f"{result['passed']}/{len(checks)} checks; {len(pixels)} exact pixel cases; failed={result['failed']}",flush=True)
raise SystemExit(bool(result['failed']))
