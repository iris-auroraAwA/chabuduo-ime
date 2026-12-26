#include "cloud_sync.h"

#include <chrono>

using namespace std::chrono_literals;

namespace {

int ReadLevelReg() {
    DWORD v = 1, size = sizeof(v);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\ChabuduoIME", L"Level", RRF_RT_REG_DWORD, nullptr, &v, &size) !=
        ERROR_SUCCESS)
        return 1;
    if (v < 1) v = 1;
    if (v > 3) v = 3;
    return (int)v;
}

bool ReadSmartReg() {
    DWORD v = 1, size = sizeof(v);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\ChabuduoIME", L"Smart", RRF_RT_REG_DWORD, nullptr, &v, &size) !=
        ERROR_SUCCESS)
        return true;
    return v != 0;
}

void WriteSettingsReg(int level, bool smart) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\ChabuduoIME", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS)
        return;
    DWORD lv = (DWORD)level, sm = smart ? 1 : 0;
    RegSetValueExW(key, L"Level", 0, REG_DWORD, (const BYTE*)&lv, sizeof(lv));
    RegSetValueExW(key, L"Smart", 0, REG_DWORD, (const BYTE*)&sm, sizeof(sm));
    RegCloseKey(key);
}

std::string WideKeyToUtf8(const std::wstring& w) { return chabuduo::WideToUtf8(w); }

}  // namespace

CloudSync::CloudSync() {
    chabuduo::LoadState(state_);
}

CloudSync::~CloudSync() {
    Stop();
}

void CloudSync::Start() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (running_) return;
        running_ = true;
    }
    thread_ = std::thread([this]() { ThreadMain(); });
}

void CloudSync::Stop() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (!running_) return;
        running_ = false;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

bool CloudSync::Ready() const {
    auto cfg = chabuduo::LoadConfig();
    return cfg.enabled && !cfg.token.empty() && !cfg.apiBase.empty();
}

std::wstring CloudSync::LastError() const {
    std::lock_guard<std::mutex> lk(mu_);
    return lastError_;
}

int CloudSync::UseCount(const std::wstring& word) const {
    std::lock_guard<std::mutex> lk(mu_);
    auto it = state_.freq.find(word);
    return it == state_.freq.end() ? 0 : it->second;
}

int CloudSync::OnWordUsed(const std::wstring& word) {
    int count = 0;
    {
        std::lock_guard<std::mutex> lk(mu_);
        count = ++state_.freq[word];
        ++state_.pending[word];
        SaveStateLocked();
    }
    if (Ready()) {
        std::lock_guard<std::mutex> lk(mu_);
        pushScheduled_ = true;
    }
    cv_.notify_all();
    return count;
}

void CloudSync::OnSettingsChanged() {
    auto cfg = chabuduo::LoadConfig();
    cfg.settingsDirty = true;
    chabuduo::SaveConfig(cfg);
    if (Ready()) {
        std::lock_guard<std::mutex> lk(mu_);
        pushScheduled_ = true;
    }
    cv_.notify_all();
}

void CloudSync::PushNow() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        pushScheduled_ = true;
    }
    cv_.notify_all();
}

void CloudSync::PullNow() {
    cv_.notify_all();
}

bool CloudSync::SyncOnce() {
    if (!Ready()) return false;
    bool ok = RunPush();
    if (ok) ok = RunPull();
    return ok;
}

void CloudSync::SaveStateLocked() {
    chabuduo::SaveState(state_);
}

void CloudSync::ThreadMain() {
    // 启动后 3 秒先做一次拉取，然后每 15 秒轮询一次；有待推送时 1.5 秒防抖
    auto due = std::chrono::steady_clock::now() + 3s;
    while (true) {
        std::unique_lock<std::mutex> lk(mu_);
        if (!running_) return;
        bool wantPush = pushScheduled_;
        bool wantPull = std::chrono::steady_clock::now() >= due;
        if (!wantPush && !wantPull) {
            cv_.wait_for(lk, 1500ms, [&]() {
                return !running_ || pushScheduled_ || std::chrono::steady_clock::now() >= due;
            });
            if (!running_) return;
            wantPush = pushScheduled_;
            wantPull = std::chrono::steady_clock::now() >= due;
        }
        if (!wantPush && !wantPull) continue;
        pushScheduled_ = false;
        due = std::chrono::steady_clock::now() + 15s;
        lk.unlock();

        if (!Ready()) {
            std::lock_guard<std::mutex> lk2(mu_);
            lastError_.clear();
            continue;
        }
        if (wantPush) {
            int64_t now = (int64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::system_clock::now().time_since_epoch())
                              .count();
            {
                std::lock_guard<std::mutex> lk2(mu_);
                if (now - lastPullAttempt_ >= 12000) wantPull = true;
            }
            // 推送（内含返回状态），必要时顺带拉取
            if (RunPush()) {
                if (wantPull) RunPull();
            }
        } else if (wantPull) {
            RunPull();
        }
    }
}

bool CloudSync::RunPush() {
    auto cfg = chabuduo::LoadConfig();
    if (!cfg.enabled || cfg.token.empty() || cfg.apiBase.empty()) return false;

    std::map<std::string, int> snapshot;
    {
        std::lock_guard<std::mutex> lk(mu_);
        for (const auto& kv : state_.pending) snapshot[WideKeyToUtf8(kv.first)] = kv.second;
    }
    const bool dirty = cfg.settingsDirty;
    const int level = ReadLevelReg();
    const bool smart = ReadSmartReg();
    if (snapshot.empty() && !dirty) return true;

    chabuduo::SyncState state;
    std::string err;
    bool ok = chabuduo::CloudApi::Push(chabuduo::WideToUtf8(cfg.apiBase), cfg.token, snapshot, dirty, level, smart,
                                       state, err);
    if (!ok) {
        std::lock_guard<std::mutex> lk(mu_);
        lastError_ = FriendlyError(err);
        return false;
    }
    {
        std::lock_guard<std::mutex> lk(mu_);
        for (const auto& kv : snapshot) {
            std::wstring w = chabuduo::Utf8ToWide(kv.first);
            auto it = state_.pending.find(w);
            if (it == state_.pending.end()) continue;
            if (it->second <= kv.second) state_.pending.erase(it);
            else it->second -= kv.second;
        }
        SaveStateLocked();
    }
    cfg = chabuduo::LoadConfig();
    if (dirty && cfg.settingsDirty && ReadLevelReg() == level && ReadSmartReg() == smart) {
        cfg.settingsDirty = false;
        chabuduo::SaveConfig(cfg);
    }
    ApplyState(state, false);
    {
        std::lock_guard<std::mutex> lk(mu_);
        lastError_.clear();
    }
    return true;
}

bool CloudSync::RunPull() {
    auto cfg = chabuduo::LoadConfig();
    if (!cfg.enabled || cfg.token.empty() || cfg.apiBase.empty()) return false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        lastPullAttempt_ = (int64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::system_clock::now().time_since_epoch())
                               .count();
    }

    chabuduo::SyncState state;
    std::string err;
    if (!chabuduo::CloudApi::Pull(chabuduo::WideToUtf8(cfg.apiBase), cfg.token, cfg.lastPullAt, state, err)) {
        std::lock_guard<std::mutex> lk(mu_);
        lastError_ = FriendlyError(err);
        return false;
    }
    ApplyState(state, true);
    cfg = chabuduo::LoadConfig();
    cfg.lastPullAt = state.serverTime > 0
                         ? state.serverTime
                         : (int64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::system_clock::now().time_since_epoch())
                               .count();
    chabuduo::SaveConfig(cfg);
    {
        std::lock_guard<std::mutex> lk(mu_);
        lastError_.clear();
    }
    return true;
}

void CloudSync::ApplyState(const chabuduo::SyncState& state, bool fromPull) {
    (void)fromPull;
    {
        std::lock_guard<std::mutex> lk(mu_);
        for (const auto& kv : state.words) {
            std::wstring w = chabuduo::Utf8ToWide(kv.first);
            int pendingDelta = 0;
            auto pit = state_.pending.find(w);
            if (pit != state_.pending.end()) pendingDelta = pit->second;
            state_.freq[w] = kv.second + pendingDelta;
        }
        SaveStateLocked();
    }
    auto cfg = chabuduo::LoadConfig();
    if (state.hasSettings && !cfg.settingsDirty && state.settingsUpdatedAt > cfg.settingsSyncedAt) {
        int lv = state.level;
        if (lv < 1) lv = 1;
        if (lv > 3) lv = 3;
        if (lv != ReadLevelReg() || state.smart != ReadSmartReg()) WriteSettingsReg(lv, state.smart);
        cfg.settingsSyncedAt = state.settingsUpdatedAt;
        chabuduo::SaveConfig(cfg);
    }
}

std::wstring CloudSync::FriendlyError(const std::string& err) {
    if (err.find("unauthorized") != std::string::npos) return L"登录已失效，请重新登录";
    if (err.find("network") != std::string::npos || err.find("WinHttp") != std::string::npos)
        return L"网络不可用，稍后自动重试（" + chabuduo::Utf8ToWide(err) + L"）";
    return chabuduo::Utf8ToWide(err);
}
