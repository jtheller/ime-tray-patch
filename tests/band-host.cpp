#include "../src/layout.h"
#include <shobjidl.h>
#include <cstdio>
#include <cstdlib>
#include <string>

// Host the actual shipping COM class in a real dock site. Use a private,
// never-displayed desktop so our test Shell_TrayWnd cannot be mistaken for
// the user's taskbar. No handles from Explorer are used or modified.
namespace {
constexpr CLSID kId={0x18b2e5a8,0x7754,0x461e,{0xa4,0x11,0x44,0xbd,0x26,0x58,0x6b,0x50}};
using FactoryFn=HRESULT (WINAPI*)(REFCLSID,REFIID,void**);
using CanUnload=HRESULT (WINAPI*)();
void check(bool ok,const char* msg) {
    if (!ok) {std::fprintf(stderr,"FAIL COM host: %s\n",msg);std::exit(1);}
}
class Site : public IOleWindow {
public:
    HWND parent{};
    ULONG refs=1;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** p) override {
        *p=nullptr;
        if(id!=IID_IOleWindow && id!=IID_IUnknown) return E_NOINTERFACE;
        *p=static_cast<IOleWindow*>(this); AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override {return --refs;}
    HRESULT STDMETHODCALLTYPE GetWindow(HWND* out) override {*out=parent;return S_OK;}
    HRESULT STDMETHODCALLTYPE ContextSensitiveHelp(BOOL) override {return E_NOTIMPL;}
};
HWND make(const wchar_t* cls,HWND parent,int width=300) {
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=DefWindowProcW;wc.lpszClassName=cls;
    RegisterClassW(&wc);
    return CreateWindowW(cls,L"",parent ? WS_CHILD|WS_VISIBLE : WS_POPUP,0,0,width,40,parent,nullptr,wc.hInstance,nullptr);
}
}
int wmain(int argc,wchar_t** argv) {
    bool runLocales=argc==5 && !lstrcmpW(argv[1],L"--locale-tests");
    check(argc==2 || runLocales,"pass a DLL, --registered, or --locale-tests <test.exe> <package.exe> <band.dll>");
    wchar_t name[64]{};swprintf_s(name,L"JTWorks-IME-Test-%lu",GetCurrentProcessId());
    HDESK original=GetThreadDesktop(GetCurrentThreadId());
    HDESK desk=CreateDesktopW(name,nullptr,nullptr,0,GENERIC_ALL,nullptr);
    if(runLocales) {
        // The CLR can create an STA window before Main, so start the managed
        // process on the private desktop rather than moving its thread later.
        check(desk!=nullptr,"create private desktop for WinForms");
        std::wstring cmd;
        for(int i=2;i<argc;++i) {if(i>2) cmd+=L' ';cmd+=L'"';cmd+=argv[i];cmd+=L'"';}
        STARTUPINFOW si{};si.cb=sizeof(si);si.lpDesktop=name;
        si.dwFlags=STARTF_USESTDHANDLES;si.hStdInput=GetStdHandle(STD_INPUT_HANDLE);
        si.hStdOutput=GetStdHandle(STD_OUTPUT_HANDLE);si.hStdError=GetStdHandle(STD_ERROR_HANDLE);
        PROCESS_INFORMATION pi{};
        check(CreateProcessW(argv[2],cmd.data(),nullptr,nullptr,TRUE,0,nullptr,nullptr,&si,&pi),"start locale tests");
        CloseHandle(pi.hThread);
        DWORD result=1;
        if(WaitForSingleObject(pi.hProcess,120000)==WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess,&result);
        else {TerminateProcess(pi.hProcess,1);std::fprintf(stderr,"Locale tests timed out.\n");}
        CloseHandle(pi.hProcess);CloseDesktop(desk);return static_cast<int>(result);
    }
    check(desk && SetThreadDesktop(desk),"private desktop");
    check(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)),"initialize STA");
    HWND root=make(L"Shell_TrayWnd",nullptr),notify=make(L"TrayNotifyWnd",root);
    HWND indicator=make(L"TrayInputIndicatorWClass",notify),mode=make(L"IMEModeButton",indicator,22);
    HWND selector=make(L"InputIndicatorButton",indicator,36);
    check(root&&notify&&indicator&&mode&&selector,"create dock site");
    Site site;site.parent=make(L"JTWorks.TestRebar",root);
    IDeskBand2* band=nullptr; HMODULE dll=nullptr; CanUnload canUnload=nullptr;
    if (!lstrcmpW(argv[1],L"--registered")) {
        check(SUCCEEDED(CoCreateInstance(kId,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&band))),"activate registered component");
    } else {
        dll=LoadLibraryW(argv[1]);check(dll,"load shipping DLL");
        auto get=reinterpret_cast<FactoryFn>(GetProcAddress(dll,"DllGetClassObject"));
        canUnload=reinterpret_cast<CanUnload>(GetProcAddress(dll,"DllCanUnloadNow"));check(get&&canUnload,"DLL exports");
        IClassFactory* f=nullptr;check(SUCCEEDED(get(kId,IID_PPV_ARGS(&f))),"class factory");
        check(SUCCEEDED(f->CreateInstance(nullptr,IID_PPV_ARGS(&band))),"create desk band");f->Release();
        check(canUnload()==S_FALSE,"module pinned");
    }
    IObjectWithSite* object=nullptr;
    check(SUCCEEDED(band->QueryInterface(IID_PPV_ARGS(&object))),"site interface");
    check(SUCCEEDED(object->SetSite(&site)),"set site");
    DESKBANDINFO info{};info.dwMask=DBIM_MINSIZE|DBIM_ACTUAL|DBIM_MODEFLAGS|DBIM_TITLE;
    check(SUCCEEDED(band->GetBandInfo(1,DBIF_VIEWMODE_NORMAL,&info)) && info.ptActual.x==0
        && !info.ptMinSize.x && (info.dwModeFlags&DBIMF_NOGRIPPER),"no visible toolbar item");
    check(SUCCEEDED(band->ShowDW(TRUE)) && GetPropW(indicator,ime::kAttached),"show attaches");
    check(SUCCEEDED(band->ShowDW(FALSE)) && !GetPropW(indicator,ime::kAttached),"hide detaches");
    check(SUCCEEDED(band->ShowDW(TRUE)) && GetPropW(indicator,ime::kAttached),"show again");
    check(SUCCEEDED(band->CloseDW(0)) && !GetPropW(indicator,ime::kAttached),"close detaches");
    object->SetSite(nullptr);object->Release();band->Release();
    check(site.refs==1,"site released");
    if (dll) {check(canUnload()==S_OK,"no remaining callbacks");FreeLibrary(dll);}
    DestroyWindow(root); CoUninitialize();
    SetThreadDesktop(original);CloseDesktop(desk);
    std::puts("PASS: shipping x64 COM desk band, zero-width site, enable/disable/re-enable, close and release (private desktop).");
}
