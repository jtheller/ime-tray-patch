#include <windows.h>
#include <shobjidl.h>
#include <new>
#include "layout.h"

namespace {
constexpr CLSID kId = {0x18b2e5a8,0x7754,0x461e,{0xa4,0x11,0x44,0xbd,0x26,0x58,0x6b,0x50}};
LONG objects;
const UINT_PTR kTimer=1;

class Band final : public IDeskBand2, public IObjectWithSite, public IPersistStream {
    LONG refs_=1;
    IUnknown* site_{};
    HWND host_{};
    bool shown_{};
    ime::Layout layout_;

    void Stop() {
        shown_=false;
        if (host_) KillTimer(host_,kTimer);
        layout_.Detach();
    }
    void Clear() {
        Stop();
        if (host_) DestroyWindow(host_);
        host_=nullptr;
        IUnknown* old=site_; site_=nullptr;
        if (old) old->Release();
    }
    HWND TrayForSite() const {
        HWND root=GetAncestor(host_,GA_ROOT);
        wchar_t cls[64]{};
        return GetClassNameW(root,cls,64) && !lstrcmpW(cls,L"Shell_TrayWnd") ? root : nullptr;
    }
    static LRESULT CALLBACK HostProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR ptr) {
        auto& self=*reinterpret_cast<Band*>(ptr);
        if (m==WM_NCDESTROY) {
            self.Stop();
            self.host_=nullptr;
            RemoveWindowSubclass(h,HostProc,id);
        } else if (m==ime::kSettle) {
            if (self.shown_) self.layout_.Settle();
            return 0;
        } else if (m==WM_TIMER && w==kTimer) {
            if (self.shown_) self.layout_.Tick(h,self.TrayForSite());
            return 0;
        }
        return DefSubclassProc(h,m,w,l);
    }
public:
    Band() { InterlockedIncrement(&objects); }
    ~Band() { Clear(); InterlockedDecrement(&objects); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,void** out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (riid==IID_IUnknown || riid==IID_IOleWindow || riid==IID_IDockingWindow ||
            riid==IID_IDeskBand || riid==IID_IDeskBand2) *out=static_cast<IDeskBand2*>(this);
        else if (riid==IID_IObjectWithSite) *out=static_cast<IObjectWithSite*>(this);
        else if (riid==IID_IPersist || riid==IID_IPersistStream) *out=static_cast<IPersistStream*>(this);
        else return E_NOINTERFACE;
        AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG count=InterlockedDecrement(&refs_); if (!count) delete this; return count;
    }
    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* site) override {
        Clear();
        if (!site) return S_OK;
        IOleWindow* win=nullptr;
        HRESULT hr=site->QueryInterface(IID_PPV_ARGS(&win));
        if (FAILED(hr)) return hr;
        HWND parent=nullptr;
        hr=win->GetWindow(&parent); win->Release();
        if (FAILED(hr) || !parent) return E_FAIL;
        // The host can be reparented while the shell is docking it. Look up the
        // primary tray from the live site in ShowDW(), not during COM activation.
        if (GetWindowThreadProcessId(parent,nullptr)!=GetCurrentThreadId()) return E_FAIL;
        host_=CreateWindowExW(WS_EX_NOACTIVATE,L"Static",L"",WS_CHILD|WS_CLIPSIBLINGS,
                              0,0,0,1,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
        if (!host_) return E_FAIL;
        if (!SetWindowSubclass(host_,HostProc,1,reinterpret_cast<DWORD_PTR>(this))) {
            Clear(); return E_FAIL;
        }
        site_=site; site_->AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSite(REFIID iid,void** obj) override {
        if (!obj) return E_POINTER;
        *obj=nullptr; return site_ ? site_->QueryInterface(iid,obj) : E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE GetWindow(HWND* h) override {
        if (!h) return E_POINTER;
        *h=host_; return host_ ? S_OK : E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE ContextSensitiveHelp(BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE ShowDW(BOOL show) override {
        if (!host_) return S_FALSE;
        if (show) {
            shown_=true;
            ShowWindow(host_,SW_SHOWNOACTIVATE);
            layout_.Tick(host_,TrayForSite());
            SetTimer(host_,kTimer,750,nullptr);
        } else { Stop(); ShowWindow(host_,SW_HIDE); }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CloseDW(DWORD) override { Clear(); return S_OK; }
    HRESULT STDMETHODCALLTYPE ResizeBorderDW(LPCRECT,IUnknown*,BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetBandInfo(DWORD,DWORD,DESKBANDINFO* info) override {
        if (!info) return E_POINTER;
        DWORD mask=info->dwMask;
        if (mask&DBIM_MINSIZE) info->ptMinSize={0,1};
        if (mask&DBIM_MAXSIZE) info->ptMaxSize={0,-1};
        if (mask&DBIM_INTEGRAL) info->ptIntegral={1,1};
        if (mask&DBIM_ACTUAL) info->ptActual={0,1};
        if (mask&DBIM_TITLE) info->wszTitle[0]=0;
        if (mask&DBIM_MODEFLAGS) info->dwModeFlags=DBIMF_NOGRIPPER|DBIMF_NOMARGINS;
        info->dwMask &= ~(DBIM_TITLE|DBIM_BKCOLOR);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CanRenderComposited(BOOL* v) override {
        if (!v) return E_POINTER; *v=TRUE; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetCompositionState(BOOL) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCompositionState(BOOL* v) override { return CanRenderComposited(v); }
    HRESULT STDMETHODCALLTYPE GetClassID(CLSID* id) override {
        if (!id) return E_POINTER; *id=kId; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE IsDirty() override { return S_FALSE; }
    HRESULT STDMETHODCALLTYPE Load(IStream*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE Save(IStream*,BOOL) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetSizeMax(ULARGE_INTEGER* size) override {
        if (!size) return E_POINTER; size->QuadPart=0; return S_OK;
    }
};

class Factory final : public IClassFactory {
    LONG refs_=1;
public:
    Factory() { InterlockedIncrement(&objects); }
    ~Factory() { InterlockedDecrement(&objects); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** obj) override {
        if (!obj) return E_POINTER;
        *obj=nullptr;
        if (iid!=IID_IUnknown && iid!=IID_IClassFactory) return E_NOINTERFACE;
        *obj=static_cast<IClassFactory*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG count=InterlockedDecrement(&refs_); if (!count) delete this; return count;
    }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer,REFIID iid,void** obj) override {
        if (!obj) return E_POINTER;
        *obj=nullptr; if (outer) return CLASS_E_NOAGGREGATION;
        auto* band=new(std::nothrow) Band;
        if (!band) return E_OUTOFMEMORY;
        HRESULT hr=band->QueryInterface(iid,obj); band->Release(); return hr;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL lock) override {
        if (lock) InterlockedIncrement(&objects); else InterlockedDecrement(&objects);
        return S_OK;
    }
};
}

STDAPI DllGetClassObject(REFCLSID id,REFIID iid,void** obj) {
    if (!obj) return E_POINTER;
    *obj=nullptr;
    if (id!=kId) return CLASS_E_CLASSNOTAVAILABLE;
    auto* factory=new(std::nothrow) Factory;
    if (!factory) return E_OUTOFMEMORY;
    HRESULT hr=factory->QueryInterface(iid,obj); factory->Release(); return hr;
}
STDAPI DllCanUnloadNow() { return InterlockedCompareExchange(&objects,0,0)==0 ? S_OK : S_FALSE; }
