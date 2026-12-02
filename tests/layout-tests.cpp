#include "../src/layout.h"
#include <cstdio>
#include <cstdlib>

// In-process Win32 integration test. Real child HWNDs and commctrl subclasses;
// only Explorer's stock measurement/layout and the foreground HKL are faked.
namespace {
HWND root,notify,band,mode,selector;
int single=54,extra=33,stock=54;
ime::Profile profile=0x04090409;
int naturalMode=-1,naturalSelector=-1;
int modeClicks, selectorClicks;
ime::Layout layout(+[]()->ime::Profile{return profile;});
constexpr int H=60;
void check(bool v,const char* what) {
    if (!v) {std::fprintf(stderr,"FAIL %s (locale=%04x, native=%d, one=%d)\n",what,LOWORD(profile),stock,single); std::exit(1);}
}
RECT bounds(HWND h,HWND parent) {
    RECT r{};GetWindowRect(h,&r); MapWindowPoints(0,parent,reinterpret_cast<POINT*>(&r),2);return r;
}
void pos(HWND h,int x,int width) {
    SetWindowPos(h,nullptr,x,0,width,H,SWP_NOZORDER|SWP_NOACTIVATE);
}
void stockChildren() {
    int mw=naturalMode<0 ? (stock>single ? extra : 0) : naturalMode;
    if (mode) pos(mode,0,mw);
    if (selector) pos(selector,mw,naturalSelector<0?single:naturalSelector);
}
LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l) {
    if (h==root && m==ime::kSettle) { layout.Settle(); return 0; }
    if (h==notify && m==ime::kRelayout && band) {
        int width=LOWORD(SendMessageW(band,ime::kMeasure,0,0));
        pos(band,240-width,width); return 0;
    }
    if (h==band && m==ime::kMeasure) return MAKELRESULT(stock,H);
    if (h==band && m==WM_SIZE) stockChildren();
    if (m==WM_LBUTTONUP) {
        if(h==mode) ++modeClicks;
        if(h==selector) ++selectorClicks;
    }
    return DefWindowProcW(h,m,w,l);
}
HWND make(LPCWSTR cls, HWND p) {
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=proc;wc.lpszClassName=cls;
    RegisterClassW(&wc);
    return CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,cls,L"",
        p ? WS_CHILD|WS_VISIBLE : WS_POPUP,p ? 0 : -25000,p ? 0 : -25000,500,H,p,nullptr,wc.hInstance,nullptr);
}
void drain() {
    MSG m{}; int count=0;
    while (PeekMessageW(&m,nullptr,0,0,PM_REMOVE)) {
        DispatchMessageW(&m);
        check(++count<1000,"layout did not converge");
    }
}
void select(ime::Profile keyboard,int requested,int modeWidth=-1,int selectorWidth=-1) {
    profile=keyboard;stock=requested;naturalMode=modeWidth;naturalSelector=selectorWidth;
    SendMessageW(notify,ime::kRelayout,0,0);drain();
}
void geometry(int outer,int modeWidth,int mainWidth) {
    RECT a=bounds(band,notify), b=bounds(mode,band), c=bounds(selector,band);
    check(a.right==240 && a.left==240-outer,"band width and right anchor");
    check(b.left==0 && b.right==modeWidth,"mode geometry");
    check(c.left==modeWidth && c.right-c.left==mainWidth,"selector geometry");
}
void click(HWND expected) {
    HWND hit=ChildWindowFromPointEx(band,{single/2,H/2},CWP_ALL);
    check(hit==expected,"native hit target");
    SendMessageW(hit,WM_LBUTTONUP,0,0);
}
}

int main() {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    root=make(L"JTWorks.ImeLayoutTest",nullptr);notify=make(L"TrayNotifyWnd",root);
    band=make(L"TrayInputIndicatorWClass",notify);mode=make(L"IMEModeButton",band);
    selector=make(L"InputIndicatorButton",band); check(root&&notify&&band&&mode&&selector,"test windows");
    stockChildren();
    check(layout.Attach(root,root),"attach classic tree");drain();
    select(0x0409,single);geometry(single,0,single);click(selector);
    for(int i=0;i<12;++i) {
        select(0x0804,single+extra);geometry(single,single,0);click(mode);
        select(0x0411,single+extra);geometry(single,single,0);click(mode);
        select(0x0409,single);geometry(single,0,single);click(selector);
    }
    check(modeClicks==24&&selectorClicks==13,"clicks reach original buttons");
    select(0x0412,single+extra);geometry(single,single,0);click(mode); // Korean A/가
    select(0x0c04,single+extra);geometry(single,single,0); // Traditional Chinese, Hong Kong
    select(0x00010404,single+extra,0,single+extra);geometry(single+extra,0,single+extra);click(selector);
    select(0x00020404,single+extra,0,single);stockChildren();drain();
    geometry(single+extra,0,single);click(selector); // CJK keyboard with stock padding but no mode
    select(0x040c,single);geometry(single,0,single);click(selector); // standard French
    select(0xf1230439,single+extra);geometry(single,single,0);click(mode); // independent mode on a third-party layout
    profile=0x00010439; // Same locale, different HKL: stale geometry is not evidence.
    check(LOWORD(SendMessageW(band,ime::kMeasure,0,0))==stock,"no evidence borrowed from another HKL");
    select(profile,single+extra,0,single+extra);geometry(single+extra,0,single+extra);click(selector);
    select(0x0407,single+extra,0,single);stockChildren();drain(); // padding, not a mode
    geometry(single+extra,0,single);click(selector);
    select(0x042a,single+extra,7,single);stockChildren();drain();
    geometry(single+extra,7,single); // ambiguous geometry: leave selector alone
    select(0x0409,single); // start the next case with a fresh stock layout
    select(0,single+extra);geometry(single+extra,extra,single); // unknown
    select(0x0409,single+extra);geometry(single+extra,extra,single); // English is never compacted
    select(0x0804,0);check(LOWORD(SendMessageW(band,ime::kMeasure,0,0))==0,"hidden band");
    select(0x0804,single);geometry(single,0,single); // no mode offered by shell
    select(0x0411,single+extra);geometry(single,single,0);
    single=36;extra=22;stock=single+extra;
    stockChildren();drain();geometry(single,single,0); // refreshed native metrics
    SetWindowPos(root,nullptr,-25000,-25000,60,500,SWP_NOZORDER|SWP_NOACTIVATE);
    select(0x0411,single+extra);geometry(single+extra,extra,single); // vertical: leave native
    SetWindowPos(root,nullptr,-25000,-25000,500,H,SWP_NOZORDER|SWP_NOACTIVATE);
    select(0x0411,single+extra);geometry(single,single,0);
    layout.Detach();drain();geometry(single+extra,extra,single);
    check(!GetPropW(band,ime::kAttached),"marker removed");
    check(layout.Attach(root,root),"reattach");drain();
    DestroyWindow(mode);mode=nullptr;
    layout.Tick(root,root);drain();check(!GetPropW(band,ime::kAttached),"missing control: no patch");
    mode=make(L"IMEModeButton",band);stockChildren();layout.Tick(root,root);drain();
    geometry(single,single,0);
    // Mirrored band coordinates on an RTL taskbar. Hit testing still reaches
    // the mode button for Korean and the original selector for ordinary Arabic.
    SetWindowLongPtrW(band,GWL_EXSTYLE,GetWindowLongPtrW(band,GWL_EXSTYLE)|WS_EX_LAYOUTRTL);
    select(0x0401,single);geometry(single,0,single);click(selector);
    select(0x0412,single+extra);geometry(single,single,0);click(mode);
    layout.Detach();drain();DestroyWindow(root);
    std::puts("PASS: EN/ZH/JA/KO, generic split IME, plain/wide keyboards, fresh HKL evidence, RTL hit testing, DPI, recreation and rollback.");
}
