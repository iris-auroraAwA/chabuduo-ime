// 差不多输入法 · Windows 设置窗口
// 用法：chabuduo-settings.exe          打开设置窗口
//       chabuduo-settings.exe --enable 仅执行「启用输入法」后退出（安装包调用）
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <msctf.h>
#include <shellapi.h>

#include <cstdio>
#include <string>

namespace {

const wchar_t* kAppTitle = L"差不多输入法 - 设置";
const wchar_t* kRegPath = L"Software\\ChabuduoIME";

// {7B1E5A2C-4D3F-4E8A-9C61-2B8F5D103A74}
const CLSID kClsid = {0x7B1E5A2C, 0x4D3F, 0x4E8A, {0x9C, 0x61, 0x2B, 0x8F, 0x5D, 0x10, 0x3A, 0x74}};
// {9F3C2D81-6A4B-4C5D-A17E-33589B2F6014}
const GUID kProfile = {0x9F3C2D81, 0x6A4B, 0x4C5D, {0xA1, 0x7E, 0x33, 0x58, 0x9B, 0x2F, 0x60, 0x14}};

const wchar_t* kTip = L"0804:{7B1E5A2C-4D3F-4E8A-9C61-2B8F5D103A74}{9F3C2D81-6A4B-4C5D-A17E-33589B2F6014}";
const wchar_t* kProfilePath = L"Control Panel\\International\\User Profile\\zh-Hans-CN";
const wchar_t* kAssemblyRoot =
    L"Software\\Microsoft\\CTF\\SortOrder\\AssemblyItem\\0x00000804\\{34745C63-B2F0-4784-8B67-5E12C8701A31}";

// ------------------------------------------------------------ 注册表工具

DWORD ReadDword(const wchar_t* name, DWORD def) {
    DWORD v = def, sz = sizeof(v);
    if (RegGetValueW(HKEY_CURRENT_USER, kRegPath, name, RRF_RT_REG_DWORD, nullptr, &v, &sz) != ERROR_SUCCESS)
        return def;
    return v;
}

void WriteDword(const wchar_t* name, DWORD v) {
    HKEY k = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) ==
        ERROR_SUCCESS) {
        RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE*)&v, sizeof(v));
        RegCloseKey(k);
    }
}

void MarkSettingsDirty() { WriteDword(L"CloudSettingsDirty", 1); }

// ------------------------------------------------------------ 启用输入法

std::wstring ModuleDir() {
    wchar_t path[MAX_PATH] = {0};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring s(path);
    size_t p = s.find_last_of(L"\\/");
    return p == std::wstring::npos ? L"." : s.substr(0, p);
}

bool EnsureChineseLanguage() {
    HKEY k = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kProfilePath, 0, KEY_READ, &k) == ERROR_SUCCESS) {
        RegCloseKey(k);
        return true;
    }
    const wchar_t* ps =
        L"-NoProfile -ExecutionPolicy Bypass -Command \"$t=@((Get-WinUserLanguageList).LanguageTag); "
        L"if($t -notcontains 'zh-Hans-CN'){ $t += 'zh-Hans-CN'; Set-WinUserLanguageList -LanguageList $t -Force }\"";
    std::wstring cmd = L"powershell.exe ";
    cmd += ps;
    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    std::wstring mut = cmd;
    if (!CreateProcessW(nullptr, &mut[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return false;
    WaitForSingleObject(pi.hProcess, 30000);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return RegOpenKeyExW(HKEY_CURRENT_USER, kProfilePath, 0, KEY_READ, &k) == ERROR_SUCCESS;
}

bool AddInputMethodTip() {
    HKEY k = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kProfilePath, 0, nullptr, 0, KEY_READ | KEY_WRITE, nullptr, &k,
                        nullptr) != ERROR_SUCCESS)
        return false;

    std::wstring multi;
    DWORD type = 0, size = 0;
    if (RegQueryValueExW(k, L"InputMethodTips", nullptr, &type, nullptr, &size) == ERROR_SUCCESS &&
        type == REG_MULTI_SZ && size > 0) {
        multi.resize(size / sizeof(wchar_t));
        RegQueryValueExW(k, L"InputMethodTips", nullptr, &type, (BYTE*)&multi[0], &size);
    }

    std::wstring result;
    bool exists = false;
    size_t i = 0;
    while (i < multi.size() && multi[i] != L'\0') {
        size_t j = i;
        while (j < multi.size() && multi[j] != L'\0') ++j;
        std::wstring item = multi.substr(i, j - i);
        if (item == kTip) exists = true;
        result.append(item);
        result.push_back(L'\0');
        i = j + 1;
    }
    if (exists) {
        RegCloseKey(k);
        return true;
    }
    std::wstring out = kTip;
    out.push_back(L'\0');
    out.append(result);
    out.push_back(L'\0');
    LONG r = RegSetValueExW(k, L"InputMethodTips", 0, REG_MULTI_SZ, (const BYTE*)out.c_str(),
                            (DWORD)(out.size() * sizeof(wchar_t)));
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}

bool AddAssemblyItem() {
    HKEY root = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kAssemblyRoot, 0, nullptr, 0, KEY_READ | KEY_WRITE, nullptr, &root,
                        nullptr) != ERROR_SUCCESS)
        return false;

    int slot = -1;
    wchar_t clsBuf[64] = {0};
    StringFromGUID2(kClsid, clsBuf, 64);
    for (int i = 0; i < 64; ++i) {
        wchar_t name[16];
        wsprintfW(name, L"%08d", i);
        HKEY child = nullptr;
        if (RegOpenKeyExW(root, name, 0, KEY_READ, &child) != ERROR_SUCCESS) {
            if (slot < 0) slot = i;
            continue;
        }
        wchar_t val[128] = {0};
        DWORD sz = sizeof(val), type = 0;
        if (RegQueryValueExW(child, L"CLSID", nullptr, &type, (BYTE*)val, &sz) == ERROR_SUCCESS &&
            type == REG_SZ && lstrcmpiW(val, clsBuf) == 0) {
            RegCloseKey(child);
            RegCloseKey(root);
            return true;
        }
        RegCloseKey(child);
    }
    if (slot < 0) {
        RegCloseKey(root);
        return false;
    }

    wchar_t name[16];
    wsprintfW(name, L"%08d", slot);
    HKEY child = nullptr;
    if (RegCreateKeyExW(root, name, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &child, nullptr) != ERROR_SUCCESS) {
        RegCloseKey(root);
        return false;
    }
    wchar_t profBuf[64] = {0};
    StringFromGUID2(kProfile, profBuf, 64);
    RegSetValueExW(child, L"CLSID", 0, REG_SZ, (const BYTE*)clsBuf, (DWORD)((wcslen(clsBuf) + 1) * sizeof(wchar_t)));
    RegSetValueExW(child, L"Profile", 0, REG_SZ, (const BYTE*)profBuf, (DWORD)((wcslen(profBuf) + 1) * sizeof(wchar_t)));
    DWORD zero = 0;
    RegSetValueExW(child, L"KeyboardLayout", 0, REG_DWORD, (const BYTE*)&zero, sizeof(zero));
    RegCloseKey(child);
    RegCloseKey(root);
    return true;
}

bool EnableViaCom() {
    bool ok = false;
    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ITfInputProcessorProfiles* profiles = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfInputProcessorProfiles, (void**)&profiles)) &&
        profiles) {
        profiles->EnableLanguageProfile(kClsid, 0x0804, kProfile, TRUE);
        profiles->Release();
        ok = true;
    }
    if (SUCCEEDED(hrCo)) CoUninitialize();
    return ok;
}

bool EnableInputMethod() {
    if (!EnsureChineseLanguage()) return false;
    AddInputMethodTip();
    AddAssemblyItem();
    EnableViaCom();
    return true;
}

// ------------------------------------------------------------ 主题（与 Android 端统一：暖纸底 + 琥珀强调 #E8912D）

const COLORREF kWhite = RGB(255, 255, 255);
const COLORREF kSide = RGB(246, 241, 231);      // #F6F1E7（Ui.PAPER）
const COLORREF kInk = RGB(43, 43, 43);          // #2B2B2B（Ui.INK）
const COLORREF kMuted = RGB(138, 127, 106);     // #8A7F6A（Ui.MUTED）
const COLORREF kAmber = RGB(232, 145, 45);      // #E8912D（Ui.AMBER）
const COLORREF kAmberHover = RGB(209, 125, 26);
const COLORREF kAmberDark = RGB(185, 101, 15);  // #B9650F（Ui.AMBER_DARK）
const COLORREF kAmberSoft = RGB(255, 240, 214); // #FFF0D6
const COLORREF kAmberBorder = RGB(242, 195, 125);
const COLORREF kBorder = RGB(228, 220, 203);    // #E4DCCB（Ui.LINE）
const COLORREF kHover = RGB(247, 242, 232);
const COLORREF kLine = RGB(238, 231, 217);
const COLORREF kControlBorder = RGB(196, 186, 170);

struct Ui {
    int page = 0;
    int level = 1;
    bool smart = true;
    int hover = -1;
} g_ui;

int g_dpi = 96;
HFONT g_fTitle = nullptr, g_fSection = nullptr, g_fBody = nullptr, g_fBodyB = nullptr, g_fSmall = nullptr,
      g_fBtn = nullptr, g_fIcon = nullptr, g_fApp = nullptr;

RECT g_rNav[2], g_rOpt[3], g_rSmart, g_rEnable, g_rLang, g_rOk, g_rCancel, g_rClose;

int S(int v) { return MulDiv(v, g_dpi, 96); }

void RunLogin(const wchar_t* arg, bool hidden) {
    std::wstring exe = ModuleDir() + L"\\chabuduo-login.exe";
    std::wstring cmd = L"\"" + exe + L"\" " + arg;
    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    DWORD flags = hidden ? CREATE_NO_WINDOW : 0;
    std::wstring mut = cmd;
    if (CreateProcessW(nullptr, &mut[0], nullptr, nullptr, FALSE, flags, nullptr, nullptr, &si, &pi)) {
        if (hidden) WaitForSingleObject(pi.hProcess, 15000);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
}

// ------------------------------------------------------------ GDI 小工具

void FillRound(HDC dc, const RECT& r, int rad, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, rad, rad);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

void Txt(HDC dc, const wchar_t* s, RECT r, HFONT f, COLORREF c, UINT flags) {
    HGDIOBJ of = SelectObject(dc, f);
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s, -1, &r, flags | DT_NOPREFIX);
    SelectObject(dc, of);
}

int Tw(HDC dc, const wchar_t* s, HFONT f) {
    HGDIOBJ of = SelectObject(dc, f);
    SIZE sz = {};
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
    SelectObject(dc, of);
    return sz.cx;
}

void Radio(HDC dc, int cx, int cy, bool on) {
    int r = S(8);
    HBRUSH b = CreateSolidBrush(on ? kAmber : kWhite);
    HPEN p = CreatePen(PS_SOLID, 1, on ? kAmber : kControlBorder);
    HGDIOBJ ob = SelectObject(dc, b);
    HGDIOBJ op = SelectObject(dc, p);
    Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(p);
    if (on) {
        int d = S(3);
        HBRUSH w = CreateSolidBrush(kWhite);
        HGDIOBJ ow = SelectObject(dc, w);
        Ellipse(dc, cx - d, cy - d, cx + d, cy + d);
        SelectObject(dc, ow);
        DeleteObject(w);
    }
}

void Checkbox(HDC dc, RECT box, bool on) {
    FillRound(dc, box, S(4), on ? kAmber : kWhite, on ? kAmber : kControlBorder);
    if (on) {
        HPEN pen = CreatePen(PS_SOLID, S(2), kWhite);
        HGDIOBJ op = SelectObject(dc, pen);
        int l = box.left + S(4), t = box.top + S(5);
        MoveToEx(dc, l, (box.top + box.bottom) / 2, nullptr);
        LineTo(dc, l + S(3), (box.top + box.bottom) / 2 + S(3));
        LineTo(dc, box.right - S(4), box.top + S(4));
        SelectObject(dc, op);
        DeleteObject(pen);
    }
}

void Button(HDC dc, const RECT& r, const wchar_t* text, bool primary, bool hover) {
    if (primary) {
        FillRound(dc, r, S(6), hover ? kAmberHover : kAmber, hover ? kAmberHover : kAmber);
        Txt(dc, text, r, g_fBtn, kWhite, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else {
        FillRound(dc, r, S(6), hover ? kHover : kWhite, hover ? kAmberBorder : kBorder);
        Txt(dc, text, r, g_fBtn, kInk, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

// ------------------------------------------------------------ 布局与绘制

const wchar_t* kLevelName[3] = {L"差不多", L"差很多", L"完全不像"};
const wchar_t* kLevelDesc[3] = {L"同音错字，错得很有礼貌", L"形近错字，越看越不对劲", L"语义翻转，答非所问"};
const wchar_t* kNavName[2] = {L"基本设置", L"关于"};

void LayoutUi() {
    for (int i = 0; i < 2; ++i) {
        int top = S(78) + i * S(44);
        g_rNav[i] = {S(8), top, S(140), top + S(40)};
    }
    for (int i = 0; i < 3; ++i) {
        int top = S(120) + i * S(46);
        g_rOpt[i] = {S(164), top, S(536), top + S(42)};
    }
    g_rSmart = {S(164), S(300), S(536), S(344)};
    g_rEnable = {S(172), S(210), S(372), S(246)};
    g_rLang = {S(384), S(210), S(502), S(246)};
    g_rOk = {S(448), S(376), S(532), S(406)};
    g_rCancel = {S(356), S(376), S(440), S(406)};
    g_rClose = {S(516), S(10), S(552), S(46)};
}

void PaintUi(HDC dc, const RECT& rc) {
    HBRUSH wb = CreateSolidBrush(kWhite);
    FillRect(dc, &rc, wb);
    DeleteObject(wb);

    // 左侧栏
    RECT side = {0, 0, S(148), rc.bottom};
    HBRUSH sb = CreateSolidBrush(kSide);
    FillRect(dc, &side, sb);
    DeleteObject(sb);
    HPEN linePen = CreatePen(PS_SOLID, 1, kBorder);
    HGDIOBJ op = SelectObject(dc, linePen);
    MoveToEx(dc, S(148), 0, nullptr);
    LineTo(dc, S(148), rc.bottom);
    SelectObject(dc, op);
    DeleteObject(linePen);

    // 侧栏顶部：图标 + 名称
    RECT logo = {S(20), S(22), S(46), S(48)};
    FillRound(dc, logo, S(8), kAmber, kAmber);
    RECT lr = logo;
    Txt(dc, L"≈", lr, g_fApp, kWhite, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    RECT nr = {S(54), S(22), S(146), S(48)};
    Txt(dc, L"差不多输入法", nr, g_fApp, kInk, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    for (int i = 0; i < 2; ++i) {
        RECT r = g_rNav[i];
        bool sel = g_ui.page == i;
        bool hov = g_ui.hover == 8 + i;
        if (sel) FillRound(dc, r, S(6), kAmberSoft, kAmberSoft);
        else if (hov) FillRound(dc, r, S(6), kHover, kHover);
        RECT ntr = {r.left + S(22), r.top, r.right, r.bottom};
        Txt(dc, kNavName[i], ntr, sel ? g_fBodyB : g_fBody, sel ? kAmberDark : kInk,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (sel) {
            RECT bar = {r.left, r.top + S(10), r.left + S(3), r.bottom - S(10)};
            HBRUSH bb = CreateSolidBrush(kAmber);
            FillRect(dc, &bar, bb);
            DeleteObject(bb);
        }
        // 文字左移一点
    }

    if (g_ui.page == 0) {
        RECT tr = {S(172), S(24), S(540), S(52)};
        Txt(dc, L"基本设置", tr, g_fTitle, kInk, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT sr = {S(172), S(54), S(540), S(74)};
        Txt(dc, L"打对是意外，改错是常态", sr, g_fSmall, kMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        RECT s1 = {S(172), S(92), S(540), S(114)};
        Txt(dc, L"纠错强度", s1, g_fSection, kInk, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        for (int i = 0; i < 3; ++i) {
            bool sel = g_ui.level == i + 1;
            bool hov = g_ui.hover == i;
            RECT r = g_rOpt[i];
            if (sel) FillRound(dc, r, S(8), kAmberSoft, kAmberBorder);
            else if (hov) FillRound(dc, r, S(8), kHover, kHover);
            int cy = (r.top + r.bottom) / 2;
            Radio(dc, r.left + S(20), cy, sel);
            RECT nameR = {r.left + S(42), r.top, r.right, r.bottom};
            Txt(dc, kLevelName[i], nameR, g_fBodyB, sel ? kAmberDark : kInk,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            int nw = Tw(dc, kLevelName[i], g_fBodyB);
            RECT descR = {r.left + S(42) + nw + S(12), r.top, r.right, r.bottom};
            Txt(dc, kLevelDesc[i], descR, g_fSmall, kMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }

        HPEN dl = CreatePen(PS_SOLID, 1, kLine);
        HGDIOBJ o2 = SelectObject(dc, dl);
        MoveToEx(dc, S(172), S(272), nullptr);
        LineTo(dc, S(536), S(272));
        SelectObject(dc, o2);
        DeleteObject(dl);

        RECT s2 = {S(172), S(284), S(540), S(304)};
        Txt(dc, L"学习", s2, g_fSection, kInk, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        {
            bool hov = g_ui.hover == 3;
            RECT r = g_rSmart;
            if (hov) FillRound(dc, r, S(8), kHover, kHover);
            int cy = (r.top + r.bottom) / 2;
            RECT box = {r.left + S(12), cy - S(9), r.left + S(30), cy + S(9)};
            Checkbox(dc, box, g_ui.smart);
            RECT nameR = {box.right + S(12), r.top, r.right, r.bottom};
            Txt(dc, L"越用越不懂你", nameR, g_fBodyB, kInk, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            int nw = Tw(dc, L"越用越不懂你", g_fBodyB);
            RECT descR = {box.right + S(12) + nw + S(12), r.top, r.right, r.bottom};
            Txt(dc, L"用得越多，改得越起劲", descR, g_fSmall, kMuted,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    } else {
        RECT tr = {S(172), S(24), S(540), S(52)};
        Txt(dc, L"关于", tr, g_fTitle, kInk, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        RECT icon = {S(172), S(78), S(228), S(134)};
        FillRound(dc, icon, S(14), kAmber, kAmber);
        RECT ir = icon;
        Txt(dc, L"≈", ir, g_fIcon, kWhite, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        RECT nr = {S(244), S(80), S(540), S(110)};
        Txt(dc, L"差不多输入法", nr, g_fTitle, kInk, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT vr = {S(244), S(110), S(540), S(130)};
        Txt(dc, L"版本 1.1.0", vr, g_fSmall, kMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        RECT dr = {S(172), S(152), S(536), S(196)};
        Txt(dc, L"打对是意外，改错是常态。\n默认离线运行，输入内容永不上传。", dr, g_fBody, kInk,
            DT_LEFT | DT_TOP | DT_WORDBREAK);

        Button(dc, g_rEnable, L"启用输入法（添加到语言栏）", true, g_ui.hover == 4);
        Button(dc, g_rLang, L"打开语言设置", false, g_ui.hover == 5);

        RECT hr = {S(172), S(256), S(536), S(276)};
        Txt(dc, L"添加到语言栏后，按 Win + 空格 切换。", hr, g_fSmall, kMuted,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    // 底部分隔线 + 确定/取消
    HPEN bl = CreatePen(PS_SOLID, 1, kLine);
    HGDIOBJ o3 = SelectObject(dc, bl);
    MoveToEx(dc, S(148), S(360), nullptr);
    LineTo(dc, rc.right, S(360));
    SelectObject(dc, o3);
    DeleteObject(bl);

    Button(dc, g_rOk, L"确定", true, g_ui.hover == 6);
    Button(dc, g_rCancel, L"取消", false, g_ui.hover == 7);

    // 自绘关闭按钮（右上角，替代系统标题栏）
    {
        bool hov = g_ui.hover == 10;
        if (hov) FillRound(dc, g_rClose, S(6), kHover, kHover);
        int cx = (g_rClose.left + g_rClose.right) / 2;
        int cy = (g_rClose.top + g_rClose.bottom) / 2;
        int d = S(5);
        int pw = S(1);
        if (pw < 1) pw = 1;
        HPEN pen = CreatePen(PS_SOLID, pw, hov ? kInk : kMuted);
        HGDIOBJ oc = SelectObject(dc, pen);
        MoveToEx(dc, cx - d, cy - d, nullptr);
        LineTo(dc, cx + d, cy + d);
        MoveToEx(dc, cx + d, cy - d, nullptr);
        LineTo(dc, cx - d, cy + d);
        SelectObject(dc, oc);
        DeleteObject(pen);
    }
}

int HitTest(POINT pt) {
    if (PtInRect(&g_rClose, pt)) return 10;
    for (int i = 0; i < 2; ++i)
        if (PtInRect(&g_rNav[i], pt)) return 8 + i;
    if (g_ui.page == 0) {
        for (int i = 0; i < 3; ++i)
            if (PtInRect(&g_rOpt[i], pt)) return i;
        if (PtInRect(&g_rSmart, pt)) return 3;
    } else {
        if (PtInRect(&g_rEnable, pt)) return 4;
        if (PtInRect(&g_rLang, pt)) return 5;
    }
    if (PtInRect(&g_rOk, pt)) return 6;
    if (PtInRect(&g_rCancel, pt)) return 7;
    return -1;
}

void SwitchPage(HWND hwnd, int page) {
    g_ui.page = page;
    g_ui.hover = -1;
    InvalidateRect(hwnd, nullptr, FALSE);
}

// 圆角窗口：优先 Win11 DWM 原生圆角（带抗锯齿），同时用 SetWindowRgn 裁剪保证兼容
void ApplyRoundedCorners(HWND hwnd) {
    BOOL comp = FALSE;
    if (SUCCEEDED(DwmIsCompositionEnabled(&comp)) && comp) {
        int pref = (int)DWMWCP_ROUND;
        DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &pref, sizeof(pref));
    }
    RECT rc;
    GetWindowRect(hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, S(16), S(16));
    SetWindowRgn(hwnd, rgn, TRUE);
}

// ------------------------------------------------------------ 窗口过程

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            HDC dc = GetDC(hwnd);
            g_dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
            if (dc) ReleaseDC(hwnd, dc);
            if (g_dpi <= 0) g_dpi = 96;

            auto mk = [](int px, int weight) {
                return CreateFontW(-S(px), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                   DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
            };
            g_fTitle = mk(17, FW_SEMIBOLD);
            g_fSection = mk(14, FW_SEMIBOLD);
            g_fBody = mk(14, FW_NORMAL);
            g_fBodyB = mk(14, FW_SEMIBOLD);
            g_fSmall = mk(12, FW_NORMAL);
            g_fBtn = mk(13, FW_SEMIBOLD);
            g_fIcon = mk(30, FW_BOLD);
            g_fApp = mk(13, FW_SEMIBOLD);

            LayoutUi();

            int lv = (int)ReadDword(L"Level", 1);
            if (lv < 1) lv = 1;
            if (lv > 3) lv = 3;
            g_ui.level = lv;
            g_ui.smart = ReadDword(L"Smart", 1) != 0;
            g_ui.page = 0;
            g_ui.hover = -1;

            ApplyRoundedCorners(hwnd);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            HDC mem = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
            HGDIOBJ ob = SelectObject(mem, bmp);
            PaintUi(mem, rc);
            BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, ob);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT tme = {sizeof(tme)};
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            TrackMouseEvent(&tme);
            POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            int h = HitTest(pt);
            SetCursor(LoadCursorW(nullptr, h >= 0 ? IDC_HAND : IDC_ARROW));
            if (h != g_ui.hover) {
                g_ui.hover = h;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_ui.hover != -1) {
                g_ui.hover = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_NCMOUSEMOVE:
            // 鼠标移到可拖动标题区时清掉按钮悬停态
            if (g_ui.hover != -1) {
                g_ui.hover = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_NCHITTEST: {
            // 无边框窗口：顶部 56px 作标题栏可拖动，关闭按钮区域正常响应点击
            POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(hwnd, &pt);
            if (PtInRect(&g_rClose, pt)) return HTCLIENT;
            if (pt.y < S(56)) return HTCAPTION;
            return HTCLIENT;
        }
        case WM_LBUTTONDOWN: {
            POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            int hit = HitTest(pt);
            if (hit >= 0 && hit <= 2) {
                g_ui.level = hit + 1;
                WriteDword(L"Level", (DWORD)g_ui.level);
                MarkSettingsDirty();
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (hit == 3) {
                g_ui.smart = !g_ui.smart;
                WriteDword(L"Smart", g_ui.smart ? 1 : 0);
                MarkSettingsDirty();
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (hit == 4) {
                bool ok = EnableInputMethod();
                MessageBoxW(hwnd,
                            ok ? L"已把「差不多输入法」添加到语言栏。\n\n按 Win + 空格 切换到它；若刚添加了中文语言，请注销或重启后生效。"
                               : L"启用失败：系统里没有中文(简体)语言，且自动添加也失败了。\n请到「设置 → 时间和语言」手动添加中文后重试。",
                            kAppTitle, ok ? MB_ICONINFORMATION : MB_ICONWARNING);
            } else if (hit == 5) {
                ShellExecuteW(nullptr, L"open", L"ms-settings:regionlanguage", nullptr, nullptr, SW_SHOWNORMAL);
            } else if (hit == 6 || hit == 7 || hit == 10) {
                DestroyWindow(hwnd);
            } else if (hit == 8) {
                SwitchPage(hwnd, 0);
            } else if (hit == 9) {
                SwitchPage(hwnd, 1);
            }
            return 0;
        }
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (g_fTitle) DeleteObject(g_fTitle);
            if (g_fSection) DeleteObject(g_fSection);
            if (g_fBody) DeleteObject(g_fBody);
            if (g_fBodyB) DeleteObject(g_fBodyB);
            if (g_fSmall) DeleteObject(g_fSmall);
            if (g_fBtn) DeleteObject(g_fBtn);
            if (g_fIcon) DeleteObject(g_fIcon);
            if (g_fApp) DeleteObject(g_fApp);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR cmdLine, int show) {
    if (cmdLine && wcsstr(cmdLine, L"--enable")) {
        return EnableInputMethod() ? 0 : 1;
    }

    WNDCLASSEXW wc = {sizeof(wc)};
    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"ChabuduoSettings";
    wc.hIcon = LoadIconW(inst, L"IDI_APPLICATION");
    RegisterClassExW(&wc);

    // 无边框自绘标题栏：WS_POPUP + 自定义关闭按钮
    const int w = 560, h = 420;
    RECT wa = {0, 0, 1024, 768};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.left + ((wa.right - wa.left) - w) / 2;
    int y = wa.top + ((wa.bottom - wa.top) - h) / 2;
    HWND hwnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, kAppTitle, WS_POPUP, x, y, w, h, nullptr,
                                nullptr, inst, nullptr);
    if (!hwnd) return 1;
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
