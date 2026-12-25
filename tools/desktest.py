"""desktest.py <run folder>: the real window on a desktop of its own that is never shown: the menu bar, the open menu, full screen and back"""
import ctypes as C, ctypes.wintypes as W, subprocess, sys, os, time
from PIL import Image
u=C.WinDLL('user32',use_last_error=True); k=C.WinDLL('kernel32',use_last_error=True); g=C.WinDLL('gdi32')
for f in ('CreateDesktopW','GetWindowDC','GetMenu','GetSubMenu','WindowFromDC'): getattr(u,f).restype=C.c_void_p
for f in ('CreateCompatibleDC','CreateCompatibleBitmap','SelectObject'): getattr(g,f).restype=C.c_void_p
run=os.path.abspath(sys.argv[1]); root=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
desk=u.CreateDesktopW('hmbtn_test',None,None,0,0x10000000,None); assert desk
assert u.SetThreadDesktop(C.c_void_p(desk))
class SI(C.Structure): _fields_=[('cb',W.DWORD),('r',W.LPWSTR),('desk',W.LPWSTR),('t',W.LPWSTR)]+[(n,W.DWORD) for n in 'x y xs ys xc yc fa flags'.split()]+[('show',W.WORD),('r2',W.WORD),('r3',C.c_void_p),('i',W.HANDLE),('o',W.HANDLE),('e',W.HANDLE)]
class PI(C.Structure): _fields_=[('p',W.HANDLE),('t',W.HANDLE),('pid',W.DWORD),('tid',W.DWORD)]
for a in list(os.environ):
    if a.startswith('HMBTN_'): del os.environ[a]
os.environ.update(SDL_AUDIODRIVER='dummy',HMBTN_WEATHER='1',HMBTN_DISC=root+'/disc/Harvest Moon - Back to Nature (USA).bin',HMBTN_INPUT=sys.argv[2])
si=SI(); si.cb=C.sizeof(SI); si.desk='hmbtn_test'; pi=PI()
assert k.CreateProcessW(root+'\\hmbtn.exe',None,None,None,False,0,None,run,C.byref(si),C.byref(pi)),C.get_last_error()
def windows(cls=None):
    out=[]
    @C.WINFUNCTYPE(C.c_bool,C.c_void_p,C.c_void_p)
    def cb(h,l):
        n=C.create_unicode_buffer(64); u.GetClassNameW(C.c_void_p(h),n,64)
        p=W.DWORD(); u.GetWindowThreadProcessId(C.c_void_p(h),C.byref(p))
        if u.IsWindowVisible(C.c_void_p(h)) and p.value==pi.pid: out.append((h,n.value))
        return True
    u.EnumDesktopWindows(C.c_void_p(desk),cb,None); return out
def shot(h,name):
    r=W.RECT(); u.GetWindowRect(C.c_void_p(h),C.byref(r)); w,hh=r.right-r.left,r.bottom-r.top; c=W.RECT(); u.GetClientRect(C.c_void_p(h),C.byref(c))
    dc=C.c_void_p(u.GetWindowDC(C.c_void_p(h))); m=C.c_void_p(g.CreateCompatibleDC(dc)); b=C.c_void_p(g.CreateCompatibleBitmap(dc,w,hh)); g.SelectObject(m,b)
    u.PrintWindow(C.c_void_p(h),m,2); hd=(C.c_byte*40)(); C.memmove(hd,C.byref((C.c_int32*4)(40,w,-hh,1|32<<16)),16); d=C.create_string_buffer(w*hh*4)
    g.GetDIBits(m,b,0,hh,d,hd,0); Image.frombuffer('RGBX',(w,hh),d.raw,'raw','BGRX',0,1).convert('RGB').save(run+'/'+name)
    print(name,'window',w,hh,'client',c.right,c.bottom,'menu',bool(u.GetMenu(C.c_void_p(h))))
try:
    time.sleep(float(sys.argv[3])); w=[h for h,c in windows() if c=='SDL_app'][0]; H=C.c_void_p(w)
    shot(w,'win.png')
    r=W.RECT(); u.GetMenuItemRect(H,C.c_void_p(u.GetMenu(H)),0,C.byref(r)); at=((r.top+r.bottom)//2)<<16|(r.left+r.right)//2
    print('bar',r.left,r.top,r.right,r.bottom); u.PostMessageW(H,0xA1,5,at); u.PostMessageW(H,0xA2,5,at); time.sleep(1.5)     # a click on Video
    pop=[h for h,c in windows() if c=='#32768']; print('open menus',len(pop))
    if pop: shot(pop[0],'menu.png')
    u.PostMessageW(H,0x100,0x1B,0); time.sleep(.3); u.PostMessageW(H,0x100,0x1B,0); time.sleep(.7)
    def altenter():
        u.PostMessageW(H,0x104,0x12,0x20380001); u.PostMessageW(H,0x104,0x0D,0x201C0001); u.PostMessageW(H,0x105,0x0D,0xE01C0001-(1<<32)); u.PostMessageW(H,0x101,0x12,0xC0380001-(1<<32)); time.sleep(1.5)
    altenter(); shot(w,'full.png'); altenter(); shot(w,'back.png')
finally:
    k.TerminateProcess(pi.p,0)
