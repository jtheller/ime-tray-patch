"""Inspect a real Win10 tray; optionally test registration or a user-enabled band.

The registration test requires an initially unregistered patch. Never types, clicks tray buttons, or
changes input on somebody else's window. --cycle is optional and opt-in: it
briefly focuses a disposable offscreen window on an idle desktop with per-app
input enabled. Another foreground window or user input ends that test.
"""
import argparse
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import subprocess
import time
import winreg

u = c.WinDLL("user32", use_last_error=True)
k = c.WinDLL("kernel32", use_last_error=True)
EXE = Path(__file__).resolve().parents[1] / "dist" / "ImeTrayPatch.exe"
KEY = r"Software\Classes\CLSID\{18B2E5A8-7754-461E-A411-44BD26586B50}"

def api(lib, name, ret, *args):
    f = getattr(lib, name)
    f.restype, f.argtypes = ret, args
    return f

find = api(u,"FindWindowExW",w.HWND,w.HWND,w.HWND,w.LPCWSTR,w.LPCWSTR)
prop = api(u,"GetPropW",w.HANDLE,w.HWND,w.LPCWSTR)
rect = api(u,"GetWindowRect",w.BOOL,w.HWND,c.POINTER(w.RECT))
fg = api(u,"GetForegroundWindow",w.HWND)
tid = api(u,"GetWindowThreadProcessId",w.DWORD,w.HWND,c.POINTER(w.DWORD))
hkl = api(u,"GetKeyboardLayout",w.HANDLE,w.DWORD)
hit = api(u,"ChildWindowFromPointEx",w.HWND,w.HWND,w.POINT,w.UINT)
measure=api(u,"SendMessageTimeoutW",c.c_ssize_t,w.HWND,w.UINT,w.WPARAM,w.LPARAM,
            w.UINT,w.UINT,c.POINTER(c.c_size_t))
sleep = time.sleep

def registered():
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, KEY): return True
    except FileNotFoundError: return False

def snapshot():
    root = find(None,None,"Shell_TrayWnd",None)
    n = find(root,None,"TrayNotifyWnd",None) if root else None
    b = find(n,None,"TrayInputIndicatorWClass",None) if n else None
    assert b, "No classic input indicator"
    m, s = (find(b,None,name,None) for name in ("IMEModeButton","InputIndicatorButton"))
    assert m and s
    def bounds(h):
        r=w.RECT(); assert rect(h,c.byref(r))
        return r.left,r.top,r.right-r.left,r.bottom-r.top
    x,y,bw,bh=bounds(b)
    sx,_,sw,_=bounds(s); mx,_,mw,_=bounds(m)
    hx=hit(b,w.POINT(bw//2,bh//2),0)
    desired=c.c_size_t()
    measured=(desired.value&0xffff) if measure(b,0x464,0,0,2,150,c.byref(desired)) else None
    return dict(lang=hex(hkl(tid(fg(),None))&0xffff),left=x,width=bw,mode=(mx-x,mw),
                selector=(sx-x,sw),measured=measured,hit="mode" if hx==m else "selector" if hx==s else "other",
                attached=bool(prop(b,"JTWorks.ImeTrayPatch.Attached.1")))

def run(arg):
    cmd=subprocess.run([str(EXE),arg],capture_output=True,encoding="utf-8",errors="replace",timeout=15)
    if cmd.returncode: raise RuntimeError(arg+": "+cmd.stderr.strip())
    return cmd.stdout.strip()

def until(f,limit=3):
    end=time.monotonic()+limit
    while time.monotonic()<end:
        if f(): return
        sleep(.03)
    raise AssertionError("Timed out waiting for native tray state: "+str(snapshot()))

class LastInput(c.Structure):
    _fields_=[("size",w.UINT),("tick",w.DWORD)]
def last_input():
    v=LastInput(c.sizeof(LastInput),0)
    assert u.GetLastInputInfo(c.byref(v))
    return v.tick

def cycle():
    tick=api(k,"GetTickCount",w.DWORD); original_tick=last_input()
    if ((tick()-original_tick)&0xffffffff)<10000:
        print("SKIP profile cycle: desktop in use"); return
    p=subprocess.run(["powershell","-NoProfile","-Command",
                      "(Get-WinLanguageBarOption).IsLegacySwitchingMode"],
                     capture_output=True,timeout=5)
    if p.stdout.strip()!=b"True":
        print("SKIP profile cycle: per-window input not active"); return
    layouts=api(u,"GetKeyboardLayoutList",c.c_int,c.c_int,c.POINTER(w.HANDLE))
    arr=(w.HANDLE*32)(); available={v&0xffff:v for v in arr[:layouts(32,arr)]}
    sequence=[0x409,0x804,0x411,0x409]
    if not all(i in available for i in sequence):
        print("SKIP profile cycle: requires en-US, zh-CN and ja-JP"); return
    activate=api(u,"ActivateKeyboardLayout",w.HANDLE,w.HANDLE,w.UINT)
    focus=api(u,"SetForegroundWindow",w.BOOL,w.HWND)
    create=api(u,"CreateWindowExW",w.HWND,w.DWORD,w.LPCWSTR,w.LPCWSTR,w.DWORD,
               c.c_int,c.c_int,c.c_int,c.c_int,w.HWND,w.HMENU,w.HINSTANCE,w.LPVOID)
    destroy=api(u,"DestroyWindow",w.BOOL,w.HWND)
    show=api(u,"ShowWindow",w.BOOL,w.HWND,c.c_int)
    peek=api(u,"PeekMessageW",w.BOOL,c.POINTER(w.MSG),w.HWND,w.UINT,w.UINT,w.UINT)
    dispatch=api(u,"DispatchMessageW",c.c_ssize_t,c.POINTER(w.MSG))
    orig_fg=fg()
    test=create(0x80,"Static","IME layout test",0x80000000,-25000,-25000,8,8,None,None,None,None)
    assert test
    try:
        if last_input()!=original_tick:
            print("SKIP profile cycle: desktop in use"); return
        show(test,4) # SW_SHOWNOACTIVATE; only focus explicitly if idle.
        if not focus(test) or fg()!=test:
            print("SKIP profile cycle: foreground permission unavailable"); return
        anchor=None
        for lang in sequence:
            if fg()!=test or last_input()!=original_tick:
                print("STOP profile cycle: user resumed input"); return
            assert activate(available[lang],0) # only this disposable thread
            expected="selector" if lang==0x409 else "mode"
            def ready():
                msg=w.MSG()
                while peek(c.byref(msg),None,0,0,1): dispatch(c.byref(msg))
                if fg()!=test: raise RuntimeError("Test lost focus")
                s=snapshot()
                return s["lang"]==hex(lang) and s["hit"]==expected and (
                    s["mode"][1] if expected=="selector" else s["selector"][1])==0
            until(ready)
            s=snapshot();print("live switch",s)
            if anchor is None: anchor=s["left"],s["width"]
            assert anchor==(s["left"],s["width"]),"tray moved between input languages"
    finally:
        if fg()==test and orig_fg: focus(orig_fg)
        destroy(test)

def main():
    a=argparse.ArgumentParser()
    group=a.add_mutually_exclusive_group()
    group.add_argument("--temporary-register",metavar="BAND-HOST-EXE",type=Path)
    group.add_argument("--cycle",action="store_true");args=a.parse_args()
    api(u,"SetThreadDpiAwarenessContext",w.HANDLE,w.HANDLE)(-4)
    before=snapshot();print("before",before,flush=True)
    if args.cycle:
        if not before["attached"]: raise RuntimeError("Enable the desk band in the taskbar menu first.")
        cycle();return
    if not args.temporary_register: return
    host=args.temporary_register.resolve(strict=True)
    assert host.name=="band-host.exe"
    if registered() or before["attached"]: raise RuntimeError("Refusing to disturb existing installation")
    try:
        run("--install");assert registered()
        subprocess.run([str(host),"--registered"],check=True,timeout=10)
        assert not snapshot()["attached"], "registration unexpectedly opted the real shell in"
        print("PASS: installed EXE payload activated through per-user COM; desktop opt-in untouched.",flush=True)
    finally:
        if registered(): run("--uninstall")
        until(lambda:not snapshot()["attached"]);assert not registered()
        print("restored",snapshot(),flush=True)

if __name__=="__main__": main()
