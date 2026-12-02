#pragma once
#include <windows.h>
#include <commctrl.h>

namespace ime {
// Win10 classic tray messages identified by yumeyao's MIT-licensed
// win10-ime-tray-icon-fix; see NOTICE.md. No pointer crosses a process boundary.
constexpr UINT kMeasure = 0x464, kRelayout = 0x415;
// Only sent to the desk band's own child window.
constexpr UINT kSettle = WM_APP + 19;
inline constexpr wchar_t kAttached[] = L"JTWorks.ImeTrayPatch.Attached.1";
using Profile = ULONG_PTR; // Full HKL: distinct keyboards can share a LANGID.
Profile ForegroundProfile();

// All methods and callbacks run on the taskbar UI thread.
class Layout {
public:
    using Keyboard = Profile (*)();
    explicit Layout(Keyboard keyboard = ForegroundProfile) : keyboard_(keyboard) {}
    bool Attach(HWND host, HWND tray);
    void Detach();
    void Tick(HWND host, HWND tray);
    void Settle();
private:
    struct Button {
        HWND hwnd{};
        RECT stock{}; // Last position requested by Explorer, before our changes.
    };
    HWND host_{}, tray_{}, notify_{}, band_{};
    HWND hooks_[3]{}; // Cleared synchronously on WM_NCDESTROY, before HWND reuse.
    Button mode_{}, selector_{};
    Keyboard keyboard_;
    Profile measuredProfile_{}, modeProfile_{}, probedProfile_{};
    int probedWidth_{};
    bool compact_{}, patched_{}, lost_{}, settling_{}, queued_{}, writing_{};
    int slot_{};
    UINT selectorDpi_{96}, modeDpi_{96};
    bool Horizontal() const;
    bool Owns(HWND hwnd) const;
    void Later();
    void Place(Button& b, int x, int width);
    void NaturalLayout();
    void ChildPos(Button& b, WINDOWPOS& wp);
    LRESULT Measure(HWND hwnd, UINT msg, WPARAM w, LPARAM l);
    static LRESULT CALLBACK Proc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
};
}
