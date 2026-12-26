#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

#include "cloud_client.h"

/**
 * Windows TSF 端后台云同步（可选，默认关闭）。
 * 与 Android CloudSync.kt 对齐：只同步设置与词频（词 + 次数），输入内容永不上传；
 * 词频变化 1.5 秒防抖推送，后台每 15 秒增量拉取；未登录 / 关闭时完全静默。
 */
class CloudSync {
public:
    CloudSync();
    ~CloudSync();

    void Start();
    void Stop();

    /** 读取词频（合并本地与云端结果，线程安全） */
    int UseCount(const std::wstring& word) const;
    /** 选词后记一次增量并安排推送，返回当前次数 */
    int OnWordUsed(const std::wstring& word);
    /** 本机设置变更时标记 dirty */
    void OnSettingsChanged();
    void PushNow();
    void PullNow();
    /** 同步执行一次推送与拉取（供登录器 sync 命令使用） */
    bool SyncOnce();
    bool Ready() const;
    std::wstring LastError() const;

private:
    void ThreadMain();
    bool RunPush();
    bool RunPull();
    void ApplyState(const chabuduo::SyncState& state, bool fromPull);
    void SaveStateLocked();
    static std::wstring FriendlyError(const std::string& err);

    mutable std::mutex mu_;
    std::condition_variable cv_;
    chabuduo::LocalState state_;
    std::wstring lastError_;
    bool running_ = false;
    bool pushScheduled_ = false;
    int64_t lastPullAttempt_ = 0;
    std::thread thread_;
};
