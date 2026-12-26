#define _WIN32_WINNT 0x0A00

#include <windows.h>
#include <msctf.h>
#include <olectl.h>

#include <string>

#include "text_service.h"

HINSTANCE g_hInstance = nullptr;
LONG g_objectCount = 0;

// {7B1E5A2C-4D3F-4E8A-9C61-2B8F5D103A74}
const CLSID CLSID_ChabuduoTextService = {
    0x7B1E5A2C, 0x4D3F, 0x4E8A, {0x9C, 0x61, 0x2B, 0x8F, 0x5D, 0x10, 0x3A, 0x74}};

// {9F3C2D81-6A4B-4C5D-A17E-33589B2F6014}
const GUID GUID_ChabuduoProfile = {
    0x9F3C2D81, 0x6A4B, 0x4C5D, {0xA1, 0x7E, 0x33, 0x58, 0x9B, 0x2F, 0x60, 0x14}};

namespace {

const wchar_t kDesc[] = L"差不多输入法";
const LANGID kLangId = 0x0804;  // 中文(简体, 中国)

class CClassFactory : public IClassFactory {
public:
    CClassFactory() { InterlockedIncrement(&g_objectCount); }
    ~CClassFactory() { InterlockedDecrement(&g_objectCount); }

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_INVALIDARG;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IClassFactory)) {
            *ppv = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return (ULONG)InterlockedIncrement(&ref_); }
    STDMETHODIMP_(ULONG) Release() override {
        LONG c = InterlockedDecrement(&ref_);
        if (c == 0) delete this;
        return (ULONG)c;
    }
    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID riid, void** ppv) override {
        if (outer) return CLASS_E_NOAGGREGATION;
        if (!ppv) return E_INVALIDARG;
        CTextService* service = new CTextService();
        HRESULT hr = service->QueryInterface(riid, ppv);
        service->Release();
        return hr;
    }
    STDMETHODIMP LockServer(BOOL lock) override {
        if (lock) InterlockedIncrement(&g_objectCount);
        else InterlockedDecrement(&g_objectCount);
        return S_OK;
    }

private:
    LONG ref_ = 1;
};

bool SetRegString(HKEY root, const std::wstring& subKey, const wchar_t* valueName, const std::wstring& data) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, subKey.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS) {
        return false;
    }
    LONG result = RegSetValueExW(key, valueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(data.c_str()),
                                 (DWORD)((data.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

std::wstring ModulePath() {
    wchar_t path[MAX_PATH] = {0};
    GetModuleFileNameW(g_hInstance, path, MAX_PATH);
    return std::wstring(path);
}

std::wstring ModuleDir(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : path.substr(0, slash);
}

}  // namespace

// ------------------------------------------------------------ COM entry points

extern "C" HRESULT STDAPICALLTYPE DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppv) {
    if (!ppv) return E_INVALIDARG;
    *ppv = nullptr;
    if (!IsEqualCLSID(rclsid, CLSID_ChabuduoTextService)) return CLASS_E_CLASSNOTAVAILABLE;
    CClassFactory* factory = new CClassFactory();
    HRESULT hr = factory->QueryInterface(riid, ppv);
    factory->Release();
    return hr;
}

extern "C" HRESULT STDAPICALLTYPE DllCanUnloadNow() {
    return g_objectCount == 0 ? S_OK : S_FALSE;
}

extern "C" HRESULT STDAPICALLTYPE DllRegisterServer() {
    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    std::wstring dllPath = ModulePath();
    std::wstring dir = ModuleDir(dllPath);
    std::wstring iconPath = dir + L"\\icon.ico";

    wchar_t clsidStr[64] = {0};
    StringFromGUID2(CLSID_ChabuduoTextService, clsidStr, 64);
    std::wstring clsidKey = std::wstring(L"CLSID\\") + clsidStr;
    SetRegString(HKEY_CLASSES_ROOT, clsidKey, nullptr, kDesc);
    SetRegString(HKEY_CLASSES_ROOT, clsidKey + L"\\InprocServer32", nullptr, dllPath);
    SetRegString(HKEY_CLASSES_ROOT, clsidKey + L"\\InprocServer32", L"ThreadingModel", L"Apartment");

    // 先注册键盘类别（Win10/11 要求类别先于 profile 存在）
    ITfCategoryMgr* category = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER, IID_ITfCategoryMgr,
                                  reinterpret_cast<void**>(&category));
    if (SUCCEEDED(hr) && category) {
        category->RegisterCategory(CLSID_ChabuduoTextService, GUID_TFCAT_TIP_KEYBOARD,
                                   CLSID_ChabuduoTextService);
        category->Release();
    }

    // 现代注册方式（Win8+ 首选）：ITfInputProcessorProfileMgr::RegisterProfile
    ITfInputProcessorProfiles* profiles = nullptr;
    hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                          IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles));
    if (SUCCEEDED(hr) && profiles) {
        ITfInputProcessorProfileMgr* manager = nullptr;
        if (SUCCEEDED(profiles->QueryInterface(IID_ITfInputProcessorProfileMgr,
                                               reinterpret_cast<void**>(&manager))) &&
            manager) {
            manager->RegisterProfile(CLSID_ChabuduoTextService, kLangId, GUID_ChabuduoProfile, kDesc,
                                     (ULONG)wcslen(kDesc), iconPath.c_str(), (ULONG)iconPath.size(), 0,
                                     nullptr, 0, TRUE, 0);
            manager->Release();
        }
        // 兼容旧接口
        profiles->Register(CLSID_ChabuduoTextService);
        profiles->AddLanguageProfile(CLSID_ChabuduoTextService, kLangId, GUID_ChabuduoProfile, kDesc,
                                     (ULONG)wcslen(kDesc), iconPath.c_str(), (ULONG)iconPath.size(), 0);
        profiles->EnableLanguageProfile(CLSID_ChabuduoTextService, kLangId, GUID_ChabuduoProfile, TRUE);
        profiles->Release();
    }

    if (SUCCEEDED(hrCo)) CoUninitialize();
    return S_OK;
}

extern "C" HRESULT STDAPICALLTYPE DllUnregisterServer() {
    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    ITfInputProcessorProfiles* profiles = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles))) &&
        profiles) {
        ITfInputProcessorProfileMgr* manager = nullptr;
        if (SUCCEEDED(profiles->QueryInterface(IID_ITfInputProcessorProfileMgr,
                                               reinterpret_cast<void**>(&manager))) &&
            manager) {
            manager->UnregisterProfile(CLSID_ChabuduoTextService, kLangId, GUID_ChabuduoProfile, 0);
            manager->Release();
        }
        profiles->RemoveLanguageProfile(CLSID_ChabuduoTextService, kLangId, GUID_ChabuduoProfile);
        profiles->Unregister(CLSID_ChabuduoTextService);
        profiles->Release();
    }

    ITfCategoryMgr* category = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER, IID_ITfCategoryMgr,
                                   reinterpret_cast<void**>(&category))) &&
        category) {
        category->UnregisterCategory(CLSID_ChabuduoTextService, GUID_TFCAT_TIP_KEYBOARD,
                                     CLSID_ChabuduoTextService);
        category->Release();
    }

    wchar_t clsidStr[64] = {0};
    StringFromGUID2(CLSID_ChabuduoTextService, clsidStr, 64);
    RegDeleteTreeW(HKEY_CLASSES_ROOT, (std::wstring(L"CLSID\\") + clsidStr).c_str());

    if (SUCCEEDED(hrCo)) CoUninitialize();
    return S_OK;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_hInstance = hModule;
        DisableThreadLibraryCalls(hModule);
    }
    return TRUE;
}
