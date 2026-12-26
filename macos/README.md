# macOS 端说明（InputMethodKit）

Swift 实现的 macOS 输入法，无 Xcode 工程文件，用 `swiftc` + 脚本直接组装 `.app`。可选云同步（默认关闭），通过系统 `URLSession` 与自建 CloudBase 云服务通信，零第三方依赖。

## 目录

```
macos/
├─ Sources/
│  ├─ main.swift                    启动 IMKServer 并运行事件循环
│  ├─ Engine.swift                  词库/规则加载、前缀查找、纠错概率
│  ├─ CandidatePanel.swift          自绘候选窗 / 提示条（NSPanel，不抢焦点）
│  ├─ CloudSync.swift               配置、URLSession 客户端、后台同步器
│  ├─ CloudLoginCLI.swift           登录器 chabuduo-login（设备码流程）
│  └─ ChabuduoInputController.swift IMKInputController：按键、组合、上屏、撤销、再改
├─ Resources/
│  ├─ Info.plist                    已校验：bundle id / 输入模式 / 控制器类 / 版本 1.1.0
│  ├─ icon_1024.png / icon_512.png
│  └─ menu_icon.pdf                 菜单栏小图标（16×16 矢量）
├─ build.sh                         编译 + 打包 .app + zip + 登录器
├─ install.sh                       安装到 ~/Library/Input Methods/
└─ uninstall.sh
```

## 构建（需在 macOS 上执行）

```bash
cd macos
chmod +x build.sh install.sh uninstall.sh
./build.sh
```

脚本会：

1. `xcrun swiftc -O -module-name ChabuduoIM ... Sources/*.swift` 生成输入法可执行文件（含 `CloudSync.swift`）；
2. `xcrun swiftc -O -module-name ChabuduoLoginCLI Sources/CloudSync.swift Sources/CloudLoginCLI.swift` 生成登录器 `build/chabuduo-login`；
3. 复制 `Info.plist`、词库、规则、菜单图标到 `ChabuduoIM.app/Contents/`；
4. 用 `sips` + `iconutil` 由 `icon_1024.png` 生成 `Chabuduo.icns`；
5. ad-hoc 签名（`codesign --force --deep --sign -`）；
6. `ditto` 打成 `build/ChabuduoIM-1.1.0-macOS.zip`。

产物：`build/ChabuduoIM.app`、`build/chabuduo-login` 与 `build/ChabuduoIM-1.1.0-macOS.zip`（可直接作为「下载安装」分发；如需公证，请用 Apple Developer ID 重新签名并 `notarytool` 提交）。

## 安装

```bash
./install.sh
```

或手动：把 `ChabuduoIM.app` 复制到 `~/Library/Input Methods/`，双击启动一次，然后到「系统设置 → 键盘 → 输入源 → 编辑 → + → 简体中文 → 差不多输入法」添加。若列表中没有，注销并重新登录。

卸载：`./uninstall.sh`，再在输入源列表里移除残留项。

## 使用

- 切换到「差不多输入法」后直接打拼音：`shoudao`，候选窗每页 9 个并带 `‹ 1/3 ›` 翻页标记，例如 `shoudao | 1瘦到 2受到 3收岛 4收到 5手道 … ‹ 1/3 ›`（第一个琥珀色高亮）。
- `空格` / `回车` 选当前页第一个；`1-9` 选当前页对应候选；`-` `=`、PageUp/PageDown、`←` `→` 翻页（也可点候选窗右侧 `‹ ›`）；`Backspace` 删字母；`Esc` 取消；也可以鼠标点击候选词。
- 被改写时弹出提示条：「已为您优化：收到 → 瘦到　[将就原版（不推荐）]」；点击还原，2 秒后再次改回；同一词连点 3 次放行。
- 密码框等安全输入场景由系统接管，本输入法不会介入。

## 设置（共享 UserDefaults 域 `com.chabuduo.inputmethod`）

```bash
# 三档强度：1 差不多 / 2 差很多 / 3 完全不像（默认 1）
defaults write com.chabuduo.inputmethod Level -int 2
# 关闭「越用越不懂你」（默认 true）
defaults write com.chabuduo.inputmethod Smart -bool false
```

> 输入法与登录器共用 `com.chabuduo.inputmethod` 设置域，修改后会被同步读取；词频记忆保存在 `~/Library/Application Support/ChabuduoIME/state.json`。

## 可选云同步（默认关闭）

云同步完全自愿；只同步「设置（档位 / 越用越不懂你开关）」与「词频（词 + 次数）」。输入内容、拼音串、聊天上下文永不上传。未登录 / 关闭 / 未填写服务器地址时，后台同步完全静默。

登录器 `build/chabuduo-login`（或 `ChabuduoIM.app/Contents/MacOS/chabuduo-login`）：

```bash
./build/chabuduo-login server https://your-env.service.tcloudbase.com/api
./build/chabuduo-login login            # 设备码流程，打开浏览器用邮箱 / QQ / 微信授权
./build/chabuduo-login status           # 查看登录与同步状态
./build/chabuduo-login level 2          # 设置档位（会标记待同步）
./build/chabuduo-login smart 1          # 设置「越用越不懂你」
./build/chabuduo-login on / off         # 开启 / 关闭云同步
./build/chabuduo-login sync             # 立即执行一次推送与拉取
./build/chabuduo-login logout           # 注销（保留本地词频与设置）
./build/chabuduo-login delete           # 删除云端账号与数据
```

策略与 Android / Windows 端一致：词频变化 1.5 秒防抖推送，后台每 15 秒增量拉取；运行中的输入法会在下一次轮询自动感知登录器写入的新登录态。

## 关键实现说明

- `Info.plist` 的 `InputMethodServerControllerClass` 为 `ChabuduoInputController`，对应 Swift 类的 `@objc(ChabuduoInputController)` 运行时名称。
- 输入连接名 `ChabuduoIM_Connection`，输入源 ID `com.chabuduo.inputmethod`，输入模式 `com.chabuduo.inputmethod.zh`。
- 候选窗是 `.borderless + .nonactivatingPanel` 的 `NSPanel`，`canBecomeKey = false`，鼠标点击不会抢走当前 App 的焦点。
- 上屏用 `setMarkedText("")` 清掉组合串后 `insertText(_:replacementRange:)` 写入最终文本；撤销与再改都用 `insertText(_:replacementRange:)` 替换光标前 n 个 UTF-16 单元。
- 登录器与输入法进程通过 `UserDefaults(suiteName: "com.chabuduo.inputmethod")` 共享配置；`CloudSync.swift` 会被同时编译进两个可执行文件。

## 验证状态

- `Info.plist` 已用 Python `plistlib` 校验可解析、字段完整（版本 1.1.0）；`menu_icon.pdf` 已生成。
- **Swift 代码尚未编译验证**：当前制作环境为 Windows，没有 macOS / Xcode 工具链。请在 Mac 上执行 `./build.sh`；若遇编译报错，多数是小签名差异（如 `IMKInputController` 初始化器、`IMKTextInput` 方法标签），按 Xcode 提示微调即可。
- 云同步协议与 Android / Windows 端一致，已在本地 mock 云服务上完成 Windows 客户端 15 项端到端联调，可作为协议正确性参考。
