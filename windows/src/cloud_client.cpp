#include "cloud_client.h"

#include <winhttp.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace chabuduo {

static const wchar_t* kRegPath = L"Software\\ChabuduoIME";

// ---------------------------------------------------------------- 编码

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &out[0], len, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], len);
    return out;
}

// ---------------------------------------------------------------- JSON

const JsonValue* JsonValue::Get(const std::string& key) const {
    if (type != Object) return nullptr;
    auto it = obj.find(key);
    return it == obj.end() ? nullptr : &it->second;
}

std::string JsonValue::Str(const std::string& key, const std::string& def) const {
    const JsonValue* v = Get(key);
    return (v && v->type == String) ? v->str : def;
}

int JsonValue::Int(const std::string& key, int def) const {
    const JsonValue* v = Get(key);
    return (v && v->type == Number) ? (int)v->num : def;
}

int64_t JsonValue::Int64(const std::string& key, int64_t def) const {
    const JsonValue* v = Get(key);
    return (v && v->type == Number) ? (int64_t)v->num : def;
}

bool JsonValue::Bool(const std::string& key, bool def) const {
    const JsonValue* v = Get(key);
    return (v && v->type == Boolean) ? v->b : def;
}

std::string JsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += (char)c;
                }
        }
    }
    return out;
}

namespace {

class JsonParser {
public:
    explicit JsonParser(const std::string& s) : s_(s) {}

    bool Parse(JsonValue& out) {
        SkipWs();
        if (!ParseValue(out)) return false;
        SkipWs();
        return pos_ == s_.size();
    }

private:
    void SkipWs() {
        while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\r' || s_[pos_] == '\n'))
            ++pos_;
    }

    bool ParseValue(JsonValue& v) {
        SkipWs();
        if (pos_ >= s_.size()) return false;
        char c = s_[pos_];
        if (c == '{') return ParseObject(v);
        if (c == '[') return ParseArray(v);
        if (c == '"') {
            v.type = JsonValue::String;
            return ParseString(v.str);
        }
        if (c == 't' && s_.compare(pos_, 4, "true") == 0) {
            v.type = JsonValue::Boolean; v.b = true; pos_ += 4; return true;
        }
        if (c == 'f' && s_.compare(pos_, 5, "false") == 0) {
            v.type = JsonValue::Boolean; v.b = false; pos_ += 5; return true;
        }
        if (c == 'n' && s_.compare(pos_, 4, "null") == 0) {
            v.type = JsonValue::Null; pos_ += 4; return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) return ParseNumber(v);
        return false;
    }

    bool ParseString(std::string& out) {
        if (pos_ >= s_.size() || s_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) return false;
                char e = s_[pos_++];
                switch (e) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        if (pos_ + 4 > s_.size()) return false;
                        unsigned code = 0;
                        for (int i = 0; i < 4; ++i) {
                            char h = s_[pos_++];
                            code <<= 4;
                            if (h >= '0' && h <= '9') code |= (unsigned)(h - '0');
                            else if (h >= 'a' && h <= 'f') code |= (unsigned)(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') code |= (unsigned)(h - 'A' + 10);
                            else return false;
                        }
                        if (code <= 0x7F) {
                            out += (char)code;
                        } else if (code <= 0x7FF) {
                            out += (char)(0xC0 | (code >> 6));
                            out += (char)(0x80 | (code & 0x3F));
                        } else {
                            out += (char)(0xE0 | (code >> 12));
                            out += (char)(0x80 | ((code >> 6) & 0x3F));
                            out += (char)(0x80 | (code & 0x3F));
                        }
                        break;
                    }
                    default: return false;
                }
            } else {
                out += c;
            }
        }
        return false;
    }

    bool ParseNumber(JsonValue& v) {
        size_t start = pos_;
        if (s_[pos_] == '-') ++pos_;
        if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') return false;
        while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        if (pos_ < s_.size() && s_[pos_] == '.') {
            ++pos_;
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
        }
        v.type = JsonValue::Number;
        v.num = std::strtod(s_.substr(start, pos_ - start).c_str(), nullptr);
        return true;
    }

    bool ParseArray(JsonValue& v) {
        v.type = JsonValue::Array;
        ++pos_;
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == ']') { ++pos_; return true; }
        while (true) {
            JsonValue item;
            if (!ParseValue(item)) return false;
            v.arr.push_back(std::move(item));
            SkipWs();
            if (pos_ >= s_.size()) return false;
            if (s_[pos_] == ']') { ++pos_; return true; }
            if (s_[pos_] != ',') return false;
            ++pos_;
        }
    }

    bool ParseObject(JsonValue& v) {
        v.type = JsonValue::Object;
        ++pos_;
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == '}') { ++pos_; return true; }
        while (true) {
            SkipWs();
            std::string key;
            if (!ParseString(key)) return false;
            SkipWs();
            if (pos_ >= s_.size() || s_[pos_] != ':') return false;
            ++pos_;
            JsonValue val;
            if (!ParseValue(val)) return false;
            v.obj[key] = std::move(val);
            SkipWs();
            if (pos_ >= s_.size()) return false;
            if (s_[pos_] == '}') { ++pos_; return true; }
            if (s_[pos_] != ',') return false;
            ++pos_;
        }
    }

    const std::string& s_;
    size_t pos_ = 0;
};

// ---------------------------------------------------------------- 注册表读写

std::wstring RegString(const wchar_t* name, const std::wstring& def = L"") {
    wchar_t buf[2048] = {0};
    DWORD size = sizeof(buf);
    DWORD type = 0;
    LONG r = RegGetValueW(HKEY_CURRENT_USER, kRegPath, name, RRF_RT_REG_SZ, &type, buf, &size);
    if (r != ERROR_SUCCESS) return def;
    std::wstring s(buf, size / sizeof(wchar_t));
    size_t nul = s.find(L'\0');
    if (nul != std::wstring::npos) s.resize(nul);
    return s;
}

int RegDword(const wchar_t* name, int def) {
    DWORD value = 0, size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, kRegPath, name, RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS)
        return def;
    return (int)value;
}

void SetRegString(const wchar_t* name, const std::wstring& value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS)
        return;
    RegSetValueExW(key, name, 0, REG_SZ, (const BYTE*)value.c_str(),
                   (DWORD)((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
}

void SetRegDword(const wchar_t* name, DWORD value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS)
        return;
    RegSetValueExW(key, name, 0, REG_DWORD, (const BYTE*)&value, sizeof(value));
    RegCloseKey(key);
}

void DeleteRegValue(const wchar_t* name) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegPath, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
    RegDeleteValueW(key, name);
    RegCloseKey(key);
}

int64_t ParseInt64(const std::wstring& s) {
    return std::wcstoll(s.c_str(), nullptr, 10);
}

std::wstring FormatInt64(int64_t v) {
    return std::to_wstring(v);
}

}  // namespace

bool JsonParse(const std::string& text, JsonValue& out) {
    JsonParser p(text);
    return p.Parse(out);
}

// ---------------------------------------------------------------- 配置

CloudConfig LoadConfig() {
    CloudConfig c;
    c.apiBase = RegString(L"CloudApiBase");
    while (!c.apiBase.empty() && (c.apiBase.back() == L'/' || c.apiBase.back() == L' '))
        c.apiBase.pop_back();
    c.enabled = RegDword(L"CloudEnabled", 0) != 0;
    c.token = WideToUtf8(RegString(L"CloudToken"));
    c.uid = WideToUtf8(RegString(L"CloudUid"));
    c.provider = WideToUtf8(RegString(L"CloudProvider"));
    c.name = WideToUtf8(RegString(L"CloudName"));
    c.lastPullAt = ParseInt64(RegString(L"CloudLastPullAt"));
    c.settingsSyncedAt = ParseInt64(RegString(L"CloudSettingsSyncedAt"));
    c.settingsDirty = RegDword(L"CloudSettingsDirty", 0) != 0;
    return c;
}

void SaveConfig(const CloudConfig& c) {
    SetRegString(L"CloudApiBase", c.apiBase);
    SetRegDword(L"CloudEnabled", c.enabled ? 1 : 0);
    SetRegString(L"CloudToken", Utf8ToWide(c.token));
    SetRegString(L"CloudUid", Utf8ToWide(c.uid));
    SetRegString(L"CloudProvider", Utf8ToWide(c.provider));
    SetRegString(L"CloudName", Utf8ToWide(c.name));
    SetRegString(L"CloudLastPullAt", FormatInt64(c.lastPullAt));
    SetRegString(L"CloudSettingsSyncedAt", FormatInt64(c.settingsSyncedAt));
    SetRegDword(L"CloudSettingsDirty", c.settingsDirty ? 1 : 0);
}

void ClearCloudAccount() {
    SetRegDword(L"CloudEnabled", 0);
    SetRegDword(L"CloudSettingsDirty", 0);
    DeleteRegValue(L"CloudToken");
    DeleteRegValue(L"CloudUid");
    DeleteRegValue(L"CloudProvider");
    DeleteRegValue(L"CloudName");
    DeleteRegValue(L"CloudLastPullAt");
    DeleteRegValue(L"CloudSettingsSyncedAt");
}

// ---------------------------------------------------------------- 本地状态

std::wstring StatePath() {
    wchar_t buf[MAX_PATH] = {0};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    std::wstring dir = (n > 0 && n < MAX_PATH) ? std::wstring(buf) : L".";
    dir += L"\\ChabuduoIME";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\state.json";
}

static std::string MapToJson(const std::map<std::wstring, int>& m) {
    std::string out = "{";
    bool first = true;
    for (const auto& kv : m) {
        if (!first) out += ',';
        first = false;
        out += '"' + JsonEscape(WideToUtf8(kv.first)) + "\":" + std::to_string(kv.second);
    }
    out += '}';
    return out;
}

static void JsonToMap(const JsonValue* v, std::map<std::wstring, int>& m) {
    if (!v || v->type != JsonValue::Object) return;
    for (const auto& kv : v->obj) {
        if (kv.second.type == JsonValue::Number && kv.second.num > 0)
            m[Utf8ToWide(kv.first)] = (int)kv.second.num;
    }
}

bool LoadState(LocalState& st) {
    st.freq.clear();
    st.pending.clear();
    std::ifstream in{std::filesystem::path(StatePath()), std::ios::binary};
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    JsonValue root;
    if (!JsonParse(ss.str(), root) || root.type != JsonValue::Object) return false;
    JsonToMap(root.Get("freq"), st.freq);
    JsonToMap(root.Get("pending"), st.pending);
    return true;
}

bool SaveState(const LocalState& st) {
    std::string json = "{\"freq\":" + MapToJson(st.freq) + ",\"pending\":" + MapToJson(st.pending) + "}";
    std::ofstream out{std::filesystem::path(StatePath()), std::ios::binary | std::ios::trunc};
    if (!out) return false;
    out.write(json.data(), (std::streamsize)json.size());
    return out.good();
}

// ---------------------------------------------------------------- WinHTTP

bool CloudApi::Request(const std::string& method, const std::string& url,
                       const std::string& token, const std::string& body,
                       int& status, std::string& response, std::string& err) {
    status = 0;
    response.clear();

    URL_COMPONENTS uc = {};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {0}, path[2048] = {0};
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 2048;
    std::wstring wurl = Utf8ToWide(url);
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) {
        err = "invalid server url";
        return false;
    }
    std::wstring wpath(path, uc.dwUrlPathLength);
    if (wpath.empty()) wpath = L"/";
    if (uc.lpszExtraInfo && uc.dwExtraInfoLength > 0)
        wpath += std::wstring(uc.lpszExtraInfo, uc.dwExtraInfoLength);

    HINTERNET session = WinHttpOpen(L"ChabuduoIME/1.1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) { err = "WinHttpOpen failed"; return false; }
    HINTERNET connect = WinHttpConnect(session, host, uc.nPort, 0);
    if (!connect) { err = "cannot resolve server"; WinHttpCloseHandle(session); return false; }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(connect, Utf8ToWide(method).c_str(), wpath.c_str(),
                                       nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!req) {
        err = "WinHttpOpenRequest failed";
        WinHttpCloseHandle(connect); WinHttpCloseHandle(session);
        return false;
    }

    DWORD timeout = 8000;
    WinHttpSetOption(req, WINHTTP_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    WinHttpSetOption(req, WINHTTP_OPTION_SEND_TIMEOUT, &timeout, sizeof(timeout));
    WinHttpSetOption(req, WINHTTP_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));

    std::wstring headers = L"Accept: application/json\r\n";
    if (!body.empty()) headers += L"Content-Type: application/json; charset=utf-8\r\n";
    if (!token.empty()) headers += L"Authorization: Bearer " + Utf8ToWide(token) + L"\r\n";

    const void* bodyPtr = body.empty() ? WINHTTP_NO_REQUEST_DATA : (const void*)body.data();
    DWORD bodyLen = (DWORD)body.size();
    BOOL ok = WinHttpSendRequest(req, headers.c_str(), (DWORD)-1,
                                 const_cast<void*>(bodyPtr), bodyLen, bodyLen, 0);
    if (!ok) {
        err = "WinHttpSendRequest failed (" + std::to_string(GetLastError()) + ")";
    } else {
        ok = WinHttpReceiveResponse(req, nullptr);
        if (!ok) err = "WinHttpReceiveResponse failed (" + std::to_string(GetLastError()) + ")";
    }
    if (!ok) {
        WinHttpCloseHandle(req); WinHttpCloseHandle(connect); WinHttpCloseHandle(session);
        return false;
    }

    DWORD code = 0, codeSize = sizeof(code);
    WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &code, &codeSize, WINHTTP_NO_HEADER_INDEX);
    status = (int)code;

    do {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req, &avail)) break;
        if (avail == 0) break;
        std::string chunk(avail, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(req, &chunk[0], avail, &read)) break;
        response.append(chunk.data(), read);
    } while (true);

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return true;
}

bool CloudApi::ParseSync(const JsonValue& json, SyncState& out, std::string& err) {
    out = SyncState();
    out.serverTime = json.Int64("serverTime", 0);
    const JsonValue* arr = json.Get("words");
    if (arr && arr->type == JsonValue::Array) {
        for (const auto& item : arr->arr) {
            std::string w = item.Str("word");
            if (!w.empty()) out.words[w] = item.Int("count", 0);
        }
    }
    const JsonValue* s = json.Get("settings");
    if (s && s->type == JsonValue::Object) {
        out.hasSettings = true;
        out.level = s->Int("level", 1);
        out.smart = s->Bool("smart", true);
        out.settingsUpdatedAt = s->Int64("updatedAt", 0);
    }
    return true;
}

bool CloudApi::DeviceStart(const std::string& base, chabuduo::DeviceStart& out, std::string& err) {
    int status = 0;
    std::string resp;
    if (!Request("POST", base + "/auth/device/start", "", "{}", status, resp, err)) return false;
    JsonValue j;
    if (status < 200 || status >= 300 || !JsonParse(resp, j)) {
        err = "device start failed (" + std::to_string(status) + ")";
        return false;
    }
    out.deviceCode = j.Str("deviceCode");
    out.userCode = j.Str("userCode");
    out.verifyUrl = j.Str("verifyUrl");
    out.interval = j.Int("interval", 3);
    out.expiresIn = j.Int("expiresIn", 600);
    if (out.deviceCode.empty() || out.verifyUrl.empty()) {
        err = "invalid device start response";
        return false;
    }
    return true;
}

bool CloudApi::DeviceToken(const std::string& base, const std::string& deviceCode,
                           std::string& token, std::string& uid, std::string& provider,
                           std::string& name, bool& pending, std::string& err) {
    pending = false;
    int status = 0;
    std::string resp;
    std::string body = "{\"deviceCode\":\"" + JsonEscape(deviceCode) + "\"}";
    if (!Request("POST", base + "/auth/device/token", "", body, status, resp, err)) return false;
    JsonValue j;
    if (!JsonParse(resp, j)) { err = "invalid token response"; return false; }
    if (status == 400 && j.Str("error") == "authorization_pending") {
        pending = true;
        return true;
    }
    if (status < 200 || status >= 300) {
        err = j.Str("error", "device token failed (" + std::to_string(status) + ")");
        return false;
    }
    token = j.Str("token");
    uid = j.Str("uid");
    provider = j.Str("provider");
    name = j.Str("name");
    if (token.empty()) { err = "empty token"; return false; }
    return true;
}

bool CloudApi::Push(const std::string& base, const std::string& token,
                    const std::map<std::string, int>& deltas,
                    bool sendSettings, int level, bool smart,
                    SyncState& out, std::string& err) {
    std::string d = "{";
    bool first = true;
    for (const auto& kv : deltas) {
        if (!first) d += ',';
        first = false;
        d += '"' + JsonEscape(kv.first) + "\":" + std::to_string(kv.second);
    }
    d += '}';
    std::string body = "{\"deltas\":" + d;
    if (sendSettings) {
        body += ",\"settings\":{\"level\":" + std::to_string(level) +
                ",\"smart\":" + (smart ? "true" : "false") + "}";
    }
    body += '}';

    int status = 0;
    std::string resp;
    if (!Request("POST", base + "/sync/push", token, body, status, resp, err)) return false;
    JsonValue j;
    if (status < 200 || status >= 300 || !JsonParse(resp, j)) {
        err = "sync push failed (" + std::to_string(status) + ")";
        return false;
    }
    return ParseSync(j, out, err);
}

bool CloudApi::Pull(const std::string& base, const std::string& token,
                    int64_t since, SyncState& out, std::string& err) {
    std::string url = base + "/sync/pull";
    if (since > 0) url += "?since=" + std::to_string(since);
    int status = 0;
    std::string resp;
    if (!Request("GET", url, token, "", status, resp, err)) return false;
    JsonValue j;
    if (status < 200 || status >= 300 || !JsonParse(resp, j)) {
        err = "sync pull failed (" + std::to_string(status) + ")";
        return false;
    }
    return ParseSync(j, out, err);
}

bool CloudApi::DeleteAccount(const std::string& base, const std::string& token, std::string& err) {
    int status = 0;
    std::string resp;
    if (!Request("POST", base + "/account/delete", token, "{}", status, resp, err)) return false;
    if (status < 200 || status >= 300) {
        err = "delete account failed (" + std::to_string(status) + ")";
        return false;
    }
    return true;
}

}  // namespace chabuduo
