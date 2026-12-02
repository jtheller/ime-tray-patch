#include "layout.h"
#include <initializer_list>

namespace ime {
namespace {
int Width(const RECT& r) { return r.right - r.left; }
int Height(const RECT& r) { return r.bottom - r.top; }
bool Bounds(HWND child, HWND parent, RECT& r) {
    if (!GetWindowRect(child, &r)) return false;
    MapWindowPoints(HWND_DESKTOP, parent, reinterpret_cast<POINT*>(&r), 2);
    return true;
}
bool StandardSplitIme(LANGID primary) {
    return primary == LANG_CHINESE || primary == LANG_JAPANESE || primary == LANG_KOREAN;
}
bool VisibleStyle(HWND h) {
    return (GetWindowLongPtrW(h, GWL_STYLE) & WS_VISIBLE) != 0;
}
UINT Dpi(HWND h) {
    UINT d = GetDpiForWindow(h);
    return d ? d : 96;
}
}

Profile ForegroundProfile() {
    GUITHREADINFO info{sizeof(info)};
    HWND focus = GetGUIThreadInfo(0, &info) ? info.hwndFocus : nullptr;
    DWORD thread = GetWindowThreadProcessId(focus ? focus : GetForegroundWindow(), nullptr);
    return thread ? reinterpret_cast<Profile>(GetKeyboardLayout(thread)) : 0;
}

bool Layout::Horizontal() const {
    RECT r{};
    return GetClientRect(tray_, &r) && Width(r) > Height(r);
}

bool Layout::Owns(HWND h) const {
    return h && (h==hooks_[0] || h==hooks_[1] || h==hooks_[2]);
}

bool Layout::Attach(HWND host, HWND tray) {
    if (band_ || !tray || GetWindowThreadProcessId(tray, nullptr) != GetCurrentThreadId())
        return false;
    HWND notify = FindWindowExW(tray, nullptr, L"TrayNotifyWnd", nullptr);
    HWND band = notify ? FindWindowExW(notify, nullptr, L"TrayInputIndicatorWClass", nullptr) : nullptr;
    if (!band || GetPropW(band, kAttached)) return false;
    HWND mode = FindWindowExW(band, nullptr, L"IMEModeButton", nullptr);
    HWND selector = FindWindowExW(band, nullptr, L"InputIndicatorButton", nullptr);
    if (!mode || !selector) return false;
    RECT m{}, s{};
    if (!Bounds(mode, band, m) || !Bounds(selector, band, s)) return false;
    host_=host; tray_=tray; notify_=notify; band_=band;
    mode_={mode,m}; selector_={selector,s};
    selectorDpi_=Dpi(selector); modeDpi_=Dpi(mode);
    modeProfile_=keyboard_(); probedProfile_=0; probedWidth_=0;
    int installed=0;
    for (HWND h : {band, mode, selector}) {
        if (GetWindowThreadProcessId(h, nullptr) != GetCurrentThreadId() ||
            !SetWindowSubclass(h, Proc, reinterpret_cast<UINT_PTR>(this),
                               reinterpret_cast<DWORD_PTR>(this))) {
            Detach();
            return false;
        }
        hooks_[installed++]=h;
    }
    if (!SetPropW(band, kAttached, reinterpret_cast<HANDLE>(1))) {
        Detach();
        return false;
    }
    measuredProfile_=modeProfile_;
    PostMessageW(notify_, kRelayout, 0, 0);
    return true;
}

void Layout::Later() {
    if (!queued_ && host_) queued_ = PostMessageW(host_, kSettle, 0, 0) != FALSE;
}

void Layout::Tick(HWND host, HWND tray) {
    if (lost_ || (band_ && tray!=tray_)) Detach();
    if (!band_) { Attach(host, tray); return; }
    // Recovery for a profile change for which the shell didn't request a size
    // (e.g. switching between two layouts whose original widths are equal).
    Profile profile=keyboard_();
    if (profile != measuredProfile_) {
        measuredProfile_=profile;
        PostMessageW(notify_, kRelayout, 0, 0);
    }
}

LRESULT Layout::Measure(HWND h, UINT msg, WPARAM w, LPARAM l) {
    LRESULT stock = DefSubclassProc(h, msg, w, l);
    if (lost_) return stock;
    measuredProfile_=keyboard_();
    LANGID primary=PRIMARYLANGID(LOWORD(measuredProfile_));
    UINT dpi = Dpi(band_);
    // The selector is the same HWND Explorer uses for ENG. Keep its native
    // width and DPI even while we give it an empty rectangle in the IME layout.
    int one = MulDiv(Width(selector_.stock), dpi, selectorDpi_);
    int native = LOWORD(stock);
    bool eligible = primary && primary!=LANG_ENGLISH && native>one && one>0 &&
                    Horizontal() && VisibleStyle(mode_.hwnd) && VisibleStyle(selector_.hwnd);
    // A long layout label on an ordinary keyboard is not an IME mode button.
    // For other profiles require a positive native mode rect accounting for
    // the extra width, sampled for THIS keyboard (not the previous app's).
    int mode=MulDiv(Width(mode_.stock),dpi,modeDpi_);
    bool fresh = modeProfile_==measuredProfile_;
    bool hasMode = mode>0 && Height(mode_.stock)>0;
    bool hasPair = fresh && hasMode && native==one+mode;
    // Keep the first measurement compact for the standard CJK profiles:
    // the shell asks for their new width before resizing the mode button.
    // Once Explorer has laid out the new profile, a zero-sized mode button
    // rules it out even for a CJK language with an ordinary keyboard.
    bool use = eligible && ((StandardSplitIme(primary) && (!fresh || hasMode)) || hasPair);
    if (eligible && (!use || !fresh) &&
        (probedProfile_!=measuredProfile_ || probedWidth_!=native)) {
        probedProfile_=measuredProfile_; probedWidth_=native;
        Later(); // Equal outer widths need not cause a native WM_SIZE.
    } else if (!eligible) {
        probedProfile_=0; probedWidth_=0;
    }
    if (compact_ != use || (use && slot_ != one)) {
        compact_=use; slot_=one;
        Later(); // ENG and compact IME can have the same outer width: no WM_SIZE.
    }
    return use ? MAKELRESULT(one, HIWORD(stock)) : stock;
}

void Layout::ChildPos(Button& b, WINDOWPOS& wp) {
    if (writing_) return;
    if (((wp.flags & SWP_SHOWWINDOW) && !VisibleStyle(b.hwnd)) ||
        ((wp.flags & SWP_HIDEWINDOW) && VisibleStyle(b.hwnd)))
        PostMessageW(notify_,kRelayout,0,0);
    int previousWidth=Width(b.stock);
    int width = (wp.flags & SWP_NOSIZE) ? Width(b.stock) : wp.cx;
    int height = (wp.flags & SWP_NOSIZE) ? Height(b.stock) : wp.cy;
    int x = (wp.flags & SWP_NOMOVE) ? b.stock.left : wp.x;
    int y = (wp.flags & SWP_NOMOVE) ? b.stock.top : wp.y;
    b.stock = {x, y, x+width, y+height};
    if (&b == &selector_ && !(wp.flags & SWP_NOSIZE)) {
        UINT dpi=Dpi(b.hwnd);
        bool changed=(previousWidth!=width || selectorDpi_!=dpi);
        selectorDpi_=dpi;
        if (changed) PostMessageW(notify_,kRelayout,0,0);
    }
    if (&b == &mode_ && !(wp.flags & SWP_NOSIZE)) {
        Profile profile=keyboard_();
        UINT dpi=Dpi(b.hwnd);
        bool changed=width!=previousWidth || dpi!=modeDpi_ || profile!=modeProfile_;
        modeProfile_=profile; modeDpi_=dpi;
        if (changed) PostMessageW(notify_,kRelayout,0,0);
    }
    if (!compact_) return;
    // Do not change WS_VISIBLE, keyboard focus, hit handlers or any IME state.
    // The selector gets no pixels and no hit target. The native mode button
    // owns the entire slot, including the padding on both sides of its glyph.
    wp.flags &= ~(SWP_NOSIZE | SWP_NOMOVE);
    wp.y=y; wp.cy=height;
    wp.x = (&b == &mode_) ? 0 : slot_;
    wp.cx = (&b == &mode_) ? slot_ : 0;
    patched_=true;
}

void Layout::Place(Button& b, int x, int width) {
    RECT now{};
    if (!Bounds(b.hwnd, band_, now)) return;
    if (now.left==x && Width(now)==width && now.top==b.stock.top && Height(now)==Height(b.stock))
        return;
    writing_=true;
    SetWindowPos(b.hwnd, nullptr, x, b.stock.top, width, Height(b.stock),
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    writing_=false;
}

void Layout::NaturalLayout() {
    RECT r{};
    if (GetClientRect(band_, &r))
        SendMessageW(band_, WM_SIZE, SIZE_RESTORED, MAKELPARAM(Width(r), Height(r)));
}

void Layout::Settle() {
    queued_=false;
    if (!band_ || lost_ || settling_) return;
    settling_=true;
    if (!compact_ && patched_) {
        Place(mode_,mode_.stock.left,Width(mode_.stock));
        Place(selector_,selector_.stock.left,Width(selector_.stock));
        patched_=false;
    }
    NaturalLayout();
    if (compact_ && !lost_) {
        Place(mode_,0,slot_);
        Place(selector_,slot_,0);
        patched_=true;
    }
    settling_=false;
}

LRESULT CALLBACK Layout::Proc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR sub, DWORD_PTR data) {
    auto& self = *reinterpret_cast<Layout*>(data);
    if (msg == WM_NCDESTROY) {
        if (h==self.band_) RemovePropW(h, kAttached);
        RemoveWindowSubclass(h, Proc, sub);
        for (HWND& hook : self.hooks_) if (hook==h) hook=nullptr;
        self.lost_=true;
    } else if (!self.lost_) {
        if (h==self.band_ && msg==kMeasure) return self.Measure(h,msg,w,l);
        if (h!=self.band_ && msg==WM_WINDOWPOSCHANGING && l) {
            self.ChildPos(h==self.mode_.hwnd ? self.mode_ : self.selector_,
                          *reinterpret_cast<WINDOWPOS*>(l));
        }
    }
    return DefSubclassProc(h,msg,w,l);
}

void Layout::Detach() {
    HWND notify=notify_;
    bool bandOwned=Owns(band_), modeOwned=Owns(mode_.hwnd), selectorOwned=Owns(selector_.hwnd);
    bool refresh = bandOwned && GetParent(band_)==notify;
    compact_=false;
    if (bandOwned) RemovePropW(band_, kAttached);
    for (HWND& h : hooks_) {
        if (h) RemoveWindowSubclass(h,Proc,reinterpret_cast<UINT_PTR>(this));
        h=nullptr;
    }
    if (patched_ && bandOwned) {
        if (modeOwned) Place(mode_,mode_.stock.left,Width(mode_.stock));
        if (selectorOwned) Place(selector_,selector_.stock.left,Width(selector_.stock));
        NaturalLayout();
    }
    host_=tray_=notify_=band_=nullptr; mode_={}; selector_={};
    lost_=patched_=queued_=settling_=writing_=false; slot_=0;
    if (refresh) PostMessageW(notify, kRelayout, 0, 0);
}
}
