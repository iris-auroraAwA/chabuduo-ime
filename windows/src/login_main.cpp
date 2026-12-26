#include "cloud_client.h"
#include "cloud_sync.h"

#include <shellapi.h>
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

using namespace std::chrono_literals;

namespace {

void Print(const wchar_t* fmt, ...) {
    wchar_t buf[2048];
    va_list args;
    va_start(args, fmt);
    _vsnwprintf_s(buf, 2048, _TRUNCATE, fmt, args);
    va_end(args);
    std::string utf8 = chabuduo::WideToUtf8(buf);
    std::printf("%s\n", utf8.c_str());
    std::fflush(stdout);
}

std::string ArgUtf8(int argc, wchar_t** argv, int index) {
    return chabuduo::WideToUtf8(argv[index]);
}

int DoLogin(const std::string& serverOverride, bool openBrowser = true) {
    auto cfg = chabuduo::LoadConfig();
    if (!serverOverride.empty()) cfg.apiBase = chabuduo::Utf8ToWide(serverOverride);
    if (cfg.apiBase.empty()) {
        Print(L"请先设置云服务地址：chabuduo-login.exe server https://your-env.service.tcloudbase.com/api");
        return 2;
    }
    std::string base = chabuduo::WideToUtf8(cfg.apiBase);
    cfg.enabled = false;
    chabuduo::SaveConfig(cfg);

    chabuduo::DeviceStart start;
    std::string err;
    Print(L"正在连接云服务…");
    if (!chabuduo::CloudApi::DeviceStart(base, start, err)) {
        Print(L"无法连接云服务：%s", chabuduo::Utf8ToWide(err).c_str());
        return 1;
    }
    Print(L"授权码：%s", chabuduo::Utf8ToWide(start.userCode).c_str());
    if (openBrowser) {
        Print(L"正在打开浏览器：%s", chabuduo::Utf8ToWide(start.verifyUrl).c_str());
        ShellExecuteW(nullptr, L"open", chabuduo::Utf8ToWide(start.verifyUrl).c_str(), nullptr, nullptr,
                      SW_SHOWNORMAL);
    } else {
        Print(L"授权页：%s", chabuduo::Utf8ToWide(start.verifyUrl).c_str());
    }

    int interval = start.interval;
    if (interval < 2) interval = 2;
    if (interval > 10) interval = 10;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(start.expiresIn);
    Print(L"请在网页里用邮箱 / QQ / 微信登录并完成授权，本程序会自动获取登录态…");

    while (std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::seconds(interval));
        std::string token, uid, provider, name;
        bool pending = false;
        if (!chabuduo::CloudApi::DeviceToken(base, start.deviceCode, token, uid, provider, name, pending, err)) {
            Print(L"授权失败：%s", chabuduo::Utf8ToWide(err).c_str());
            return 1;
        }
        if (pending) continue;

        cfg = chabuduo::LoadConfig();
        cfg.token = token;
        cfg.uid = uid;
        cfg.provider = provider;
        cfg.name = name;
        cfg.enabled = true;
        cfg.settingsDirty = true;
        cfg.lastPullAt = 0;
        cfg.settingsSyncedAt = 0;
        chabuduo::SaveConfig(cfg);
        Print(L"登录成功：%s（%s）", chabuduo::Utf8ToWide(name).c_str(),
              chabuduo::Utf8ToWide(provider).c_str());
        Print(L"云同步已开启，只同步设置与词频，输入内容永不上传。");
        return 0;
    }
    Print(L"授权码已过期，请重新运行登录。");
    return 1;
}

int DoStatus() {
    auto cfg = chabuduo::LoadConfig();
    Print(L"云服务地址：%s", cfg.apiBase.empty() ? L"（未设置）" : cfg.apiBase.c_str());
    if (cfg.token.empty()) {
        Print(L"登录状态：未登录");
    } else {
        const wchar_t* prov = L"账号";
        if (cfg.provider == "qq") prov = L"QQ";
        else if (cfg.provider == "wechat") prov = L"微信";
        else if (cfg.provider == "email") prov = L"邮箱";
        Print(L"登录状态：%s · %s", prov,
              cfg.name.empty() ? chabuduo::Utf8ToWide(cfg.uid).c_str() : chabuduo::Utf8ToWide(cfg.name).c_str());
        Print(L"云同步：%s", cfg.enabled ? L"已开启" : L"已关闭");
    }
    chabuduo::LocalState st;
    chabuduo::LoadState(st);
    Print(L"本地词频词条：%d，待推送增量词条：%d", (int)st.freq.size(), (int)st.pending.size());
    return 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    std::string cmd = argc > 1 ? ArgUtf8(argc, argv, 1) : "login";
    std::string extra = argc > 2 ? ArgUtf8(argc, argv, 2) : "";

    if (cmd == "login") {
        std::string server;
        bool openBrowser = true;
        for (int i = 2; i < argc; ++i) {
            std::string a = ArgUtf8(argc, argv, i);
            if (a == "--no-browser") openBrowser = false;
            else if (a == "--server" && i + 1 < argc) server = ArgUtf8(argc, argv, ++i);
            else if (a.rfind("--server=", 0) == 0) server = a.substr(9);
            else server = a;
        }
        return DoLogin(server, openBrowser);
    }
    if (cmd == "server") {
        if (extra.empty()) {
            Print(L"用法：chabuduo-login.exe server https://your-env.service.tcloudbase.com/api");
            return 2;
        }
        auto cfg = chabuduo::LoadConfig();
        cfg.apiBase = chabuduo::Utf8ToWide(extra);
        while (!cfg.apiBase.empty() && cfg.apiBase.back() == L'/') cfg.apiBase.pop_back();
        chabuduo::SaveConfig(cfg);
        Print(L"云服务地址已设置为：%s", cfg.apiBase.c_str());
        return 0;
    }
    if (cmd == "status") return DoStatus();
    if (cmd == "on" || cmd == "off") {
        auto cfg = chabuduo::LoadConfig();
        if (cmd == "on" && cfg.token.empty()) {
            Print(L"尚未登录，请先运行 chabuduo-login.exe login");
            return 2;
        }
        cfg.enabled = (cmd == "on");
        chabuduo::SaveConfig(cfg);
        Print(L"云同步已%s", cfg.enabled ? L"开启" : L"关闭");
        return 0;
    }
    if (cmd == "logout") {
        chabuduo::ClearCloudAccount();
        Print(L"已注销并关闭云同步，本地设置与词频已保留。");
        return 0;
    }
    if (cmd == "delete") {
        auto cfg = chabuduo::LoadConfig();
        if (cfg.token.empty() || cfg.apiBase.empty()) {
            Print(L"当前未登录云端账号。");
            return 2;
        }
        std::string err;
        if (!chabuduo::CloudApi::DeleteAccount(chabuduo::WideToUtf8(cfg.apiBase), cfg.token, err)) {
            Print(L"删除失败：%s", chabuduo::Utf8ToWide(err).c_str());
            return 1;
        }
        chabuduo::ClearCloudAccount();
        Print(L"云端账号与数据已删除，本地记录已保留。");
        return 0;
    }
    if (cmd == "level") {
        int lv = std::atoi(extra.c_str());
        if (lv < 1 || lv > 3) { Print(L"用法：chabuduo-login.exe level 1|2|3"); return 2; }
        HKEY key = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\ChabuduoIME", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                            nullptr) == ERROR_SUCCESS) {
            DWORD v = (DWORD)lv;
            RegSetValueExW(key, L"Level", 0, REG_DWORD, (const BYTE*)&v, sizeof(v));
            RegCloseKey(key);
        }
        auto cfg = chabuduo::LoadConfig();
        cfg.settingsDirty = true;
        chabuduo::SaveConfig(cfg);
        Print(L"强度已设为 %d，待同步。", lv);
        return 0;
    }
    if (cmd == "smart") {
        if (extra != "0" && extra != "1") { Print(L"用法：chabuduo-login.exe smart 0|1"); return 2; }
        HKEY key = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\ChabuduoIME", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                            nullptr) == ERROR_SUCCESS) {
            DWORD v = (DWORD)(extra == "1" ? 1 : 0);
            RegSetValueExW(key, L"Smart", 0, REG_DWORD, (const BYTE*)&v, sizeof(v));
            RegCloseKey(key);
        }
        auto cfg = chabuduo::LoadConfig();
        cfg.settingsDirty = true;
        chabuduo::SaveConfig(cfg);
        Print(L"越用越不懂你已%s，待同步。", extra == "1" ? L"开启" : L"关闭");
        return 0;
    }
    if (cmd == "sync") {
        CloudSync sync;
        bool ok = sync.SyncOnce();
        auto err = sync.LastError();
        if (!ok || !err.empty()) {
            Print(L"同步报错：%s", err.empty() ? L"未登录或云服务未配置" : err.c_str());
            return 1;
        }
        Print(L"同步完成，运行 status 查看详情。");
        return 0;
    }
    if (cmd == "--help" || cmd == "help" || cmd == "-h") {
        Print(L"差不多输入法 · 云同步登录器");
        Print(L"  login [URL]        设备码登录（打开浏览器授权）");
        Print(L"  server <URL>       设置云服务地址");
        Print(L"  status             显示登录与同步状态");
        Print(L"  on / off           开启 / 关闭云同步");
        Print(L"  level <1|2|3>      设置强度档位");
        Print(L"  smart <0|1>        设置「越用越不懂你」");
        Print(L"  sync               立即执行一次同步");
        Print(L"  logout             注销（保留本地数据）");
        Print(L"  delete             删除云端账号与数据");
        return 0;
    }
    Print(L"未知命令：%s（运行 help 查看用法）", chabuduo::Utf8ToWide(cmd).c_str());
    return 2;
}
