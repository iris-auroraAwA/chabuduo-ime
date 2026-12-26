import Foundation

/// 登录器与输入法进程共享的设置域（与 Info.plist 的 CFBundleIdentifier 一致）。
let ChabuduoDefaults: UserDefaults = UserDefaults(suiteName: "com.chabuduo.inputmethod") ?? .standard

struct CloudConfig {
    var apiBase: String = ""
    var enabled: Bool = false
    var token: String = ""
    var uid: String = ""
    var provider: String = ""
    var name: String = ""
    var lastPullAt: Int64 = 0
    var settingsSyncedAt: Int64 = 0
    var settingsDirty: Bool = false

    static func load() -> CloudConfig {
        let d = ChabuduoDefaults
        var c = CloudConfig()
        c.apiBase = (d.string(forKey: "CloudApiBase") ?? "").trimmingCharacters(in: CharacterSet(charactersIn: " /"))
        c.enabled = d.bool(forKey: "CloudEnabled")
        c.token = d.string(forKey: "CloudToken") ?? ""
        c.uid = d.string(forKey: "CloudUid") ?? ""
        c.provider = d.string(forKey: "CloudProvider") ?? ""
        c.name = d.string(forKey: "CloudName") ?? ""
        c.lastPullAt = d.object(forKey: "CloudLastPullAt") as? Int64 ?? 0
        c.settingsSyncedAt = d.object(forKey: "CloudSettingsSyncedAt") as? Int64 ?? 0
        c.settingsDirty = d.bool(forKey: "CloudSettingsDirty")
        return c
    }

    func save() {
        let d = ChabuduoDefaults
        d.set(apiBase, forKey: "CloudApiBase")
        d.set(enabled, forKey: "CloudEnabled")
        d.set(token, forKey: "CloudToken")
        d.set(uid, forKey: "CloudUid")
        d.set(provider, forKey: "CloudProvider")
        d.set(name, forKey: "CloudName")
        d.set(lastPullAt, forKey: "CloudLastPullAt")
        d.set(settingsSyncedAt, forKey: "CloudSettingsSyncedAt")
        d.set(settingsDirty, forKey: "CloudSettingsDirty")
    }

    /// 注销：清 token 与游标、关闭开关，保留 apiBase 与本地词频
    static func clearAccount() {
        let d = ChabuduoDefaults
        for key in ["CloudEnabled", "CloudSettingsDirty", "CloudToken", "CloudUid",
                    "CloudProvider", "CloudName", "CloudLastPullAt", "CloudSettingsSyncedAt"] {
            d.removeObject(forKey: key)
        }
    }
}

struct CloudDeviceStart {
    let deviceCode: String
    let userCode: String
    let verifyUrl: String
    let interval: Int
    let expiresIn: Int
}

struct CloudSyncState {
    var words: [String: Int] = [:]
    var settings: [String: Any]?
    var serverTime: Int64 = 0
}

enum CloudError: Error, CustomStringConvertible {
    case invalidURL
    case network(String)
    case http(Int, String)
    case invalidResponse

    var description: String {
        switch self {
        case .invalidURL: return "服务器地址无效"
        case .network(let m): return "网络错误：\(m)"
        case .http(let s, let e): return "请求失败（\(s)）：\(e)"
        case .invalidResponse: return "服务器返回格式错误"
        }
    }
}

/// CloudBase 云函数 HTTP 客户端：只用系统 URLSession，零第三方依赖。
enum CloudApi {
    static func request(method: String, url: String, token: String = "",
                        body: [String: Any]? = nil) throws -> [String: Any] {
        guard let u = URL(string: url) else { throw CloudError.invalidURL }
        var req = URLRequest(url: u)
        req.httpMethod = method
        req.timeoutInterval = 8
        req.setValue("application/json", forHTTPHeaderField: "Accept")
        if let body = body {
            req.setValue("application/json; charset=utf-8", forHTTPHeaderField: "Content-Type")
            req.httpBody = try JSONSerialization.data(withJSONObject: body, options: [])
        }
        if !token.isEmpty {
            req.setValue("Bearer \(token)", forHTTPHeaderField: "Authorization")
        }

        let semaphore = DispatchSemaphore(value: 0)
        var resultData: Data?
        var resultResponse: URLResponse?
        var resultError: Error?
        let task = URLSession.shared.dataTask(with: req) { data, response, error in
            resultData = data
            resultResponse = response
            resultError = error
            semaphore.signal()
        }
        task.resume()
        if semaphore.wait(timeout: .now() + 10) == .timedOut {
            task.cancel()
            throw CloudError.network("请求超时")
        }
        if let error = resultError { throw CloudError.network(error.localizedDescription) }
        let status = (resultResponse as? HTTPURLResponse)?.statusCode ?? 0
        let data = resultData ?? Data()
        let json = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any] ?? [:]
        if status < 200 || status >= 300 {
            throw CloudError.http(status, json["error"] as? String ?? "")
        }
        return json
    }

    static func deviceStart(base: String) throws -> CloudDeviceStart {
        let j = try request(method: "POST", url: base + "/auth/device/start", body: [:])
        guard let dc = j["deviceCode"] as? String,
              let uc = j["userCode"] as? String,
              let url = j["verifyUrl"] as? String else { throw CloudError.invalidResponse }
        return CloudDeviceStart(deviceCode: dc, userCode: uc, verifyUrl: url,
                                interval: j["interval"] as? Int ?? 3,
                                expiresIn: j["expiresIn"] as? Int ?? 600)
    }

    /// 返回 nil 表示用户尚未在网页完成授权
    static func deviceToken(base: String, deviceCode: String) throws -> CloudConfig? {
        do {
            let j = try request(method: "POST", url: base + "/auth/device/token",
                                body: ["deviceCode": deviceCode])
            guard let token = j["token"] as? String, !token.isEmpty else { throw CloudError.invalidResponse }
            var c = CloudConfig()
            c.token = token
            c.uid = j["uid"] as? String ?? ""
            c.provider = j["provider"] as? String ?? ""
            c.name = j["name"] as? String ?? ""
            return c
        } catch CloudError.http(let status, let err) {
            if status == 400 && err == "authorization_pending" { return nil }
            throw CloudError.http(status, err)
        }
    }

    static func push(base: String, token: String, deltas: [String: Int],
                     settings: [String: Any]?) throws -> CloudSyncState {
        var body: [String: Any] = ["deltas": deltas]
        if let settings = settings { body["settings"] = settings }
        let j = try request(method: "POST", url: base + "/sync/push", token: token, body: body)
        return parseSync(j)
    }

    static func pull(base: String, token: String, since: Int64) throws -> CloudSyncState {
        let url = since > 0 ? "\(base)/sync/pull?since=\(since)" : base + "/sync/pull"
        let j = try request(method: "GET", url: url, token: token)
        return parseSync(j)
    }

    static func deleteAccount(base: String, token: String) throws {
        _ = try request(method: "POST", url: base + "/account/delete", token: token, body: [:])
    }

    private static func parseSync(_ j: [String: Any]) -> CloudSyncState {
        var s = CloudSyncState()
        s.serverTime = (j["serverTime"] as? NSNumber)?.int64Value ?? 0
        if let arr = j["words"] as? [[String: Any]] {
            for item in arr {
                if let word = item["word"] as? String, !word.isEmpty {
                    s.words[word] = item["count"] as? Int ?? 0
                }
            }
        }
        s.settings = j["settings"] as? [String: Any]
        return s
    }
}

/// 本地词频与待推送增量：~/Library/Application Support/ChabuduoIME/state.json
struct LocalCloudState {
    var freq: [String: Int] = [:]
    var pending: [String: Int] = [:]

    static func fileURL() -> URL? {
        guard let support = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
        else { return nil }
        let dir = support.appendingPathComponent("ChabuduoIME", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir.appendingPathComponent("state.json")
    }

    static func load() -> LocalCloudState {
        var st = LocalCloudState()
        guard let url = fileURL(), let data = try? Data(contentsOf: url),
              let json = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any] else { return st }
        st.freq = json["freq"] as? [String: Int] ?? [:]
        st.pending = json["pending"] as? [String: Int] ?? [:]
        return st
    }

    func save() {
        guard let url = LocalCloudState.fileURL(),
              let data = try? JSONSerialization.data(withJSONObject: ["freq": freq, "pending": pending]) else { return }
        try? data.write(to: url)
    }
}

/// 后台云同步器（可选，默认关闭）：词频 1.5 秒防抖推送，15 秒增量拉取。
final class CloudSync {
    static let shared = CloudSync()
    private let lock = NSLock()
    private let queue = DispatchQueue(label: "com.chabuduo.cloud", qos: .utility)
    private var state = LocalCloudState.load()
    private var started = false
    private var pushScheduled = false
    private var lastPullAttempt: TimeInterval = 0
    private var _lastError: String = ""

    var lastError: String {
        lock.lock(); defer { lock.unlock() }
        return _lastError
    }

    private init() {}

    func start() {
        queue.sync {
            if started { return }
            started = true
        }
        // 专用常驻线程跑 15 秒定时器，启动 3 秒后先拉一次
        let thread = Thread { [weak self] in
            guard let self = self else { return }
            Timer.scheduledTimer(withTimeInterval: 15, repeats: true) { [weak self] _ in
                self?.pullIfDue()
            }
            self.queue.asyncAfter(deadline: .now() + 3) { self.pullIfDue() }
            RunLoop.current.run()
        }
        thread.start()
    }

    private func isReady() -> Bool {
        let c = CloudConfig.load()
        return c.enabled && !c.token.isEmpty && !c.apiBase.isEmpty
    }

    func useCount(_ word: String) -> Int {
        lock.lock(); defer { lock.unlock() }
        return state.freq[word] ?? 0
    }

    @discardableResult
    func onWordUsed(_ word: String) -> Int {
        var count = 0
        lock.lock()
        count = (state.freq[word] ?? 0) + 1
        state.freq[word] = count
        state.pending[word] = (state.pending[word] ?? 0) + 1
        state.save()
        lock.unlock()
        schedulePush()
        return count
    }

    func onSettingsChanged() {
        var c = CloudConfig.load()
        c.settingsDirty = true
        c.save()
        schedulePush()
    }

    func pushNow() {
        lock.lock(); pushScheduled = true; lock.unlock()
        queue.async { self.runPush() }
    }

    func pullIfDue() {
        guard isReady() else { return }
        let now = Date().timeIntervalSince1970
        if now - lastPullAttempt < 12 { return }
        queue.async { self.runPull() }
    }

    /// 同步执行一次推送与拉取（供登录器 sync 命令使用）
    @discardableResult
    func syncOnce() -> Bool {
        guard isReady() else { return false }
        let okPush = runPush()
        return okPush && runPull()
    }

    private func schedulePush() {
        guard isReady() else { return }
        lock.lock()
        if pushScheduled { lock.unlock(); return }
        pushScheduled = true
        lock.unlock()
        queue.asyncAfter(deadline: .now() + 1.5) { [weak self] in
            guard let self = self else { return }
            self.lock.lock()
            self.pushScheduled = false
            self.lock.unlock()
            self.runPush()
        }
    }

    @discardableResult
    private func runPush() -> Bool {
        guard isReady() else { return false }
        let c = CloudConfig.load()
        lock.lock()
        let snapshot = state.pending
        lock.unlock()
        let dirty = c.settingsDirty
        let level = min(max(ChabuduoDefaults.object(forKey: "Level") as? Int ?? 1, 1), 3)
        let smart = ChabuduoDefaults.object(forKey: "Smart") as? Bool ?? true
        let settings: [String: Any]? = dirty ? ["level": level, "smart": smart] : nil
        if snapshot.isEmpty && settings == nil {
            setError("")
            return true
        }
        do {
            let s = try CloudApi.push(base: c.apiBase, token: c.token, deltas: snapshot, settings: settings)
            lock.lock()
            for (word, delta) in snapshot {
                let cur = state.pending[word] ?? 0
                if cur <= delta { state.pending.removeValue(forKey: word) }
                else { state.pending[word] = cur - delta }
            }
            state.save()
            lock.unlock()
            var c2 = CloudConfig.load()
            if dirty && c2.settingsDirty &&
               (ChabuduoDefaults.object(forKey: "Level") as? Int ?? 1) == level &&
               (ChabuduoDefaults.object(forKey: "Smart") as? Bool ?? true) == smart {
                c2.settingsDirty = false
                c2.save()
            }
            applyState(s, fromPull: false)
            setError("")
            return true
        } catch {
            setError(friendlyError(String(describing: error)))
            return false
        }
    }

    @discardableResult
    private func runPull() -> Bool {
        guard isReady() else { return false }
        let c = CloudConfig.load()
        lastPullAttempt = Date().timeIntervalSince1970
        do {
            let s = try CloudApi.pull(base: c.apiBase, token: c.token, since: c.lastPullAt)
            applyState(s, fromPull: true)
            var c2 = CloudConfig.load()
            c2.lastPullAt = s.serverTime > 0 ? s.serverTime : Int64(Date().timeIntervalSince1970 * 1000)
            c2.save()
            setError("")
            return true
        } catch {
            setError(friendlyError(String(describing: error)))
            return false
        }
    }

    private func applyState(_ s: CloudSyncState, fromPull: Bool) {
        lock.lock()
        for (word, count) in s.words {
            state.freq[word] = count + (state.pending[word] ?? 0)
        }
        state.save()
        lock.unlock()
        if let settings = s.settings {
            let c = CloudConfig.load()
            let serverAt = (settings["updatedAt"] as? NSNumber)?.int64Value ?? 0
            if !c.settingsDirty && serverAt > c.settingsSyncedAt {
                if let lv = settings["level"] as? Int {
                    ChabuduoDefaults.set(min(max(lv, 1), 3), forKey: "Level")
                }
                if let sm = settings["smart"] as? Bool {
                    ChabuduoDefaults.set(sm, forKey: "Smart")
                }
                var c2 = CloudConfig.load()
                c2.settingsSyncedAt = serverAt
                c2.save()
            }
        }
    }

    private func setError(_ err: String) {
        lock.lock(); _lastError = err; lock.unlock()
    }

    private func friendlyError(_ err: String) -> String {
        if err.contains("unauthorized") { return "登录已失效，请重新登录" }
        if err.contains("network") || err.contains("超时") { return "网络不可用，稍后自动重试" }
        return err
    }
}
