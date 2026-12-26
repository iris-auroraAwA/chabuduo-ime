#include <windows.h>

#include <cstdio>
#include <string>

#include "engine.h"

static std::string ToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &out[0], len, nullptr, nullptr);
    return out;
}

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    std::wstring dir = argc > 1 ? argv[1] : L".";
    ChabuduoEngine engine;
    bool ok = engine.Load(dir);
    printf("load=%d\n", ok ? 1 : 0);
    if (!ok) return 1;

    const wchar_t* tests[] = {L"shoudao", L"zhidao", L"haode", L"xianzai", L"keyi", L"zaijian", L"shibushi", L"jintian"};
    for (auto t : tests) {
        auto list = engine.Candidates(t);
        std::wstring line;
        for (size_t i = 0; i < list.size() && i < 5; ++i) {
            line += list[i];
            line += L"  ";
        }
        printf("%s -> %s\n", ToUtf8(t).c_str(), ToUtf8(line).c_str());
    }
    const wchar_t* words[] = {L"收到", L"已经", L"可以", L"好的"};
    for (auto w : words) {
        printf("variant %s: lv1=%s  lv2=%s  lv3=%s\n", ToUtf8(w).c_str(), ToUtf8(engine.VariantFor(w, 1)).c_str(),
               ToUtf8(engine.VariantFor(w, 2)).c_str(), ToUtf8(engine.VariantFor(w, 3)).c_str());
    }
    return 0;
}
