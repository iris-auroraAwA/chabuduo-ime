import AppKit
import Foundation

/// 差不多输入法 · macOS 云同步登录器（设备码流程）。
/// 用法见 macos/README.md，与 Windows 端 chabuduo-login.exe 命令一致。
@main
struct CloudLoginCLI {
    static func main() {
        let args = Array(CommandLine.arguments.dropFirst())
        let cmd = args.first ?? "login"
        let rest = Array(args.dropFirst())

        switch cmd {
        case "login":
            var server: String? = nil
            var openBrowser = true
            var i = 0
            while i < rest.count {
                let a = rest[i]
                if a == "--no-browser" { openBrowser = false }
                else if a == "--server", i + 1 < rest.count { i += 1; server = rest[i] }
                else if a.hasPrefix("--server=") { server = String(a.dropFirst("--server=".count)) }
                else { server = a }
                i += 1
            }
            exit(doLogin(serverOverride: server, openBrowser: openBrowser))
        case "server":
            guard let url = rest.first, !url.isEmpty else {
                print("用法：chabuduo-login server https://your-env.service.tcloudbase.com/api")
                exit(2)
            }
            var c = CloudConfig.load()
            c.apiBase = url.trimmingCharacters(in: CharacterSet(charactersIn: " /"))
            c.save()
            print("云服务地址已设置为：\(c.apiBase)")
        case "status":
            doStatus()
        case "on", "off":
            var c = CloudConfig.load()
            if cmd == "on" && c.token.isEmpty {
                print("尚未登录，请先运行 chabuduo-login login")
                exit(2)
            }
            c.enabled = (cmd == "on")
            c.save()
            print("云同步已\(c.enabled ? "开启" : "关闭")")
        case "logout":
            CloudConfig.clearAccount()
            print("已注销并关闭云同步，本地设置与词频已保留。")
        case "delete":
            let c = CloudConfig.load()
            if c.token.isEmpty || c.apiBase.isEmpty {
                print("当前未登录云端账号。")
                exit(2)
            }
            do {
                try CloudApi.deleteAccount(base: c.apiBase, token: c.token)
                CloudConfig.clearAccount()
                print("云端账号与数据已删除，本地记录已保留。")
            } catch {
                print("删除失败：\(error)")
                exit(1)
            }
        case "level":
            guard let v = rest.first.flatMap({ Int($0) }), (1...3).contains(v) else {
                print("用法：chabuduo-login level 1|2|3")
                exit(2)
            }
            ChabuduoDefaults.set(v, forKey: "Level")
            var c = CloudConfig.load()
            c.settingsDirty = true
            c.save()
            CloudSync.shared.onSettingsChanged()
            print("强度已设为 \(v)，待同步。")
        case "smart":
            guard let v = rest.first, v == "0" || v == "1" else {
                print("用法：chabuduo-login smart 0|1")
                exit(2)
            }
            ChabuduoDefaults.set(v == "1", forKey: "Smart")
            var c = CloudConfig.load()
            c.settingsDirty = true
            c.save()
            CloudSync.shared.onSettingsChanged()
            print("越用越不懂你已\(v == "1" ? "开启" : "关闭")，待同步。")
        case "sync":
            if !CloudSync.shared.syncOnce() {
                let err = CloudSync.shared.lastError
                print("同步报错：\(err.isEmpty ? "未登录或云服务未配置" : err)")
                exit(1)
            }
            print("同步完成，运行 status 查看详情。")
        case "help", "-h", "--help":
            print("差不多输入法 · 云同步登录器")
            print("  login [URL]        设备码登录（打开浏览器授权）")
            print("  server <URL>       设置云服务地址")
            print("  status             显示登录与同步状态")
            print("  on / off           开启 / 关闭云同步")
            print("  level <1|2|3>      设置强度档位")
            print("  smart <0|1>        设置「越用越不懂你」")
            print("  sync               立即执行一次同步")
            print("  logout             注销（保留本地数据）")
            print("  delete             删除云端账号与数据")
        default:
            print("未知命令：\(cmd)（运行 help 查看用法）")
            exit(2)
        }
    }

    static func doLogin(serverOverride: String?, openBrowser: Bool) -> Int {
        var c = CloudConfig.load()
        if let server = serverOverride, !server.isEmpty {
            c.apiBase = server.trimmingCharacters(in: CharacterSet(charactersIn: " /"))
        }
        guard !c.apiBase.isEmpty else {
            print("请先设置云服务地址：chabuduo-login server https://your-env.service.tcloudbase.com/api")
            return 2
        }
        c.enabled = false
        c.save()

        let start: CloudDeviceStart
        do {
            print("正在连接云服务…")
            start = try CloudApi.deviceStart(base: c.apiBase)
        } catch {
            print("无法连接云服务：\(error)")
            return 1
        }
        print("授权码：\(start.userCode)")
        if openBrowser {
            print("正在打开浏览器：\(start.verifyUrl)")
            if let url = URL(string: start.verifyUrl) {
                NSWorkspace.shared.open(url)
            }
        } else {
            print("授权页：\(start.verifyUrl)")
        }

        let interval = min(max(start.interval, 2), 10)
        let deadline = Date().addingTimeInterval(TimeInterval(start.expiresIn))
        print("请在网页里用邮箱 / QQ / 微信登录并完成授权，本程序会自动获取登录态…")

        while Date() < deadline {
            Thread.sleep(forTimeInterval: TimeInterval(interval))
            do {
                guard let account = try CloudApi.deviceToken(base: c.apiBase, deviceCode: start.deviceCode) else {
                    continue
                }
                var cur = CloudConfig.load()
                cur.token = account.token
                cur.uid = account.uid
                cur.provider = account.provider
                cur.name = account.name
                cur.enabled = true
                cur.settingsDirty = true
                cur.lastPullAt = 0
                cur.settingsSyncedAt = 0
                cur.save()
                print("登录成功：\(account.name)（\(account.provider)）")
                print("云同步已开启，只同步设置与词频，输入内容永不上传。")
                return 0
            } catch {
                print("授权失败：\(error)")
                return 1
            }
        }
        print("授权码已过期，请重新运行登录。")
        return 1
    }

    static func doStatus() {
        let c = CloudConfig.load()
        print("云服务地址：\(c.apiBase.isEmpty ? "（未设置）" : c.apiBase)")
        if c.token.isEmpty {
            print("登录状态：未登录")
        } else {
            let prov = c.provider == "qq" ? "QQ" : (c.provider == "wechat" ? "微信" : (c.provider == "email" ? "邮箱" : "账号"))
            let display = c.name.isEmpty ? c.uid : c.name
            print("登录状态：\(prov) · \(display)")
            print("云同步：\(c.enabled ? "已开启" : "已关闭")")
        }
        let st = LocalCloudState.load()
        print("本地词频词条：\(st.freq.count)，待推送增量词条：\(st.pending.count)")
    }
}
