#include <windows.h>
#include <msctf.h>

#include <cstdio>

typedef HRESULT(STDAPICALLTYPE* PFN_DllGetClassObject)(REFCLSID, REFIID, void**);

// {7B1E5A2C-4D3F-4E8A-9C61-2B8F5D103A74}
const CLSID CLSID_ChabuduoTest = {0x7B1E5A2C, 0x4D3F, 0x4E8A, {0x9C, 0x61, 0x2B, 0x8F, 0x5D, 0x10, 0x3A, 0x74}};

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        printf("usage: tsf_smoke <path-to-ChabuduoTSF.dll>\n");
        return 2;
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    HMODULE mod = LoadLibraryW(argv[1]);
    printf("LoadLibrary=%p err=%lu\n", (void*)mod, GetLastError());
    if (!mod) return 1;

    auto getClassObject = (PFN_DllGetClassObject)GetProcAddress(mod, "DllGetClassObject");
    IClassFactory* factory = nullptr;
    HRESULT hr = getClassObject(CLSID_ChabuduoTest, IID_IClassFactory, (void**)&factory);
    printf("DllGetClassObject hr=0x%08lx factory=%p\n", hr, (void*)factory);

    ITfTextInputProcessor* service = nullptr;
    if (factory) {
        hr = factory->CreateInstance(nullptr, IID_ITfTextInputProcessor, (void**)&service);
        printf("CreateInstance hr=0x%08lx service=%p\n", hr, (void*)service);
    }

    ITfThreadMgr* threadMgr = nullptr;
    hr = CoCreateInstance(CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER, IID_ITfThreadMgr, (void**)&threadMgr);
    printf("CoCreateInstance(TF_ThreadMgr) hr=0x%08lx\n", hr);

    TfClientId tid = 0;
    if (threadMgr) {
        hr = threadMgr->Activate(&tid);
        printf("ThreadMgr::Activate hr=0x%08lx tid=%u\n", hr, tid);
    }
    if (service && threadMgr) {
        hr = service->Activate(threadMgr, tid);
        printf("Service::Activate hr=0x%08lx\n", hr);
        Sleep(200);
        hr = service->Deactivate();
        printf("Service::Deactivate hr=0x%08lx\n", hr);
    }

    if (threadMgr) {
        threadMgr->Deactivate();
        threadMgr->Release();
    }
    if (service) service->Release();
    if (factory) factory->Release();
    FreeLibrary(mod);
    CoUninitialize();
    printf("smoke test finished\n");
    return 0;
}
