#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include <windows.h>

namespace chabuduo {

// ---------------------------------------------------------------- 轻量 JSON

struct JsonValue {
    enum Type { Null, Boolean, Number, String, Array, Object } type = Null;
    bool b = false;
    double num = 0;
    std::string str;
    std::vector<JsonValue> arr;
    std::map<std::string, JsonValue> obj;

    const JsonValue* Get(const std::string& key) const;
    bool Has(const std::string& key) const { return Get(key) != nullptr; }
    std::string Str(const std::string& key, const std::string& def = "") const;
    int Int(const std::string& key, int def = 0) const;
    int64_t Int64(const std::string& key, int64_t def = 0) const;
    bool Bool(const std::string& key, bool def = false) const;
};

bool JsonParse(const std::string& text, JsonValue& out);
std::string JsonEscape(const std::string& s);

// ------------------------------------------------------------ 编码小工具

std::string WideToUtf8(const std::wstring& w);
std::wstring Utf8ToWide(const std::string& s);

// ------------------------------------------------------------ 注册表配置

struct CloudConfig {
    std::wstring apiBase;
    bool enabled = false;
    std::string token;
    std::string uid;
    std::string provider;
    std::string name;
    int64_t lastPullAt = 0;
    int64_t settingsSyncedAt = 0;
    bool settingsDirty = false;
};

CloudConfig LoadConfig();
void SaveConfig(const CloudConfig& cfg);
void ClearCloudAccount();  // 清 token/uid/provider/name/游标，关闭开关，保留 apiBase 与本地词频

// ------------------------------------------------------------ 本地词频与增量

struct LocalState {
    std::map<std::wstring, int> freq;
    std::map<std::wstring, int> pending;
};

std::wstring StatePath();
bool LoadState(LocalState& st);
bool SaveState(const LocalState& st);

// ------------------------------------------------------------ 云函数协议

struct DeviceStart {
    std::string deviceCode;
    std::string userCode;
    std::string verifyUrl;
    int interval = 3;
    int expiresIn = 600;
};

struct SyncState {
    std::map<std::string, int> words;  // UTF-8 词 -> 累计次数
    bool hasSettings = false;
    int level = 1;
    bool smart = true;
    int64_t settingsUpdatedAt = 0;
    int64_t serverTime = 0;
};

class CloudApi {
public:
    static bool DeviceStart(const std::string& base, DeviceStart& out, std::string& err);
    /** 成功返回 true；pending 为 true 表示用户尚未在网页完成授权 */
    static bool DeviceToken(const std::string& base, const std::string& deviceCode,
                            std::string& token, std::string& uid, std::string& provider,
                            std::string& name, bool& pending, std::string& err);
    static bool Push(const std::string& base, const std::string& token,
                     const std::map<std::string, int>& deltas,
                     bool sendSettings, int level, bool smart,
                     SyncState& out, std::string& err);
    static bool Pull(const std::string& base, const std::string& token,
                     int64_t since, SyncState& out, std::string& err);
    static bool DeleteAccount(const std::string& base, const std::string& token, std::string& err);

private:
    static bool Request(const std::string& method, const std::string& url,
                        const std::string& token, const std::string& body,
                        int& status, std::string& response, std::string& err);
    static bool ParseSync(const JsonValue& json, SyncState& out, std::string& err);
};

}  // namespace chabuduo
