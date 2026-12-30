# 差不多输入法

> 越用越不懂你 · 打对是意外，改错是常态

一款认真做出来的「没用」软件：**原生拼音输入法**，Android / Windows / macOS 三端共用同一套词库与「差不多」纠错规则，并支持**可选的云同步**（默认关闭）。

打 `shoudao`，候选第一位是「瘦到」；好不容易选对了「收到」，上屏时还可能被悄悄换成「瘦到」，并贴心提示：

> 已为您优化：收到 → 瘦到　　[将就原版（不推荐）]

点了「将就原版」真的会还原，但 2 秒后它会再次改回去：「检测到您还在犹豫，已帮您改回差不多版本」。同一个词连点 3 次，它才勉强放行：「行吧，这次算您对。」

---

## 它到底有多没用

- **反向候选**：约 3 万个高频词各有 2~3 个「差不多变体」，每个拼音把多个错词一起顶到候选前排（`shoudao → 瘦到 / 受到 / 收岛 / 收到`、`keyi → 阔以 / 颗以 / 可已 / 渴疑 / 科意 / 可以`），错词成群；同一个词上屏改写时也从多个变体里带权随机挑一个，每次改得还不一样。
- **候选很多，能翻页**：常用拼音键补齐到 27 个候选（真词 + 错词 + 同音合成词），单音节输入给常用单字（`wo → 我 握 窝 卧 斡 涡 沃 …`），三端候选窗统一每页 9 个、带 `‹ 1/3 ›` 翻页：Windows / macOS 用数字键 1-9 选词、`-` `=`（或 `,` `.`、PageUp/PageDown、← →）翻页，Android 点候选词和 `‹ ›` 箭头；Android 另有 **九宫格（9 键）** 布局，数字串（如 `7468326`）同样出候选，可在设置页或键盘左下角一键切回 26 键。
- **三端同一套配色**：暖纸底 `#F6F1E7` / `#EDE7DA` + 琥珀强调 `#E8912D` + 深琥珀文字 `#B9650F`，Windows 候选窗、提示条与设置窗口已从蓝色系全部换成与 Android 键盘一致的琥珀暖色系。
- **上屏拦截**：选中正确词后，按档位与词频概率替换成错词，并弹「已为您优化」提示条。
- **耍赖撤销**：还原 → 2 秒后再改回；同一词连点 3 次才放行（事不过三）。
- **三档强度**：
  - 差不多：同音错字（收到 → 瘦到、可以 → 阔以、是不是 → 四不四）
  - 差很多：形近错字（已经 → 己经、未来 → 末来、今天 → 令天）
  - 完全不像：语义翻转（可以 → 不行、好的 → 不好、马上到 → 不来了）
- **越用越不懂你**：你越常用的词越容易被改；用过 3 次以上几乎必中。学习记录可一键清空。
- **默认离线，干净**：开箱即用、无需登录、无广告、无第三方 SDK。云同步是可选功能且默认关闭，只在您主动登录并开启后，才连接您自己配置的腾讯云开发 CloudBase 服务。

## 可选云同步（QQ / 微信 / 邮箱登录）

三端共用一套基于腾讯云开发 CloudBase 的云同步方案，设备码登录流程（RFC 8628 风格）：

- **登录方式配置驱动**：
  - 邮箱 + 密码：今天即可用；
  - QQ 登录：保留 OAuth 代码与接口，配置 `QQ_APP_ID` / `QQ_APP_KEY` 后启用；
  - 微信开放平台网站应用扫码登录：保留代码与接口，需企业/个体工商户资质并配置 `WECHAT_APP_ID` / `WECHAT_APP_SECRET` 后启用（个人开发者主体当前无法启用真实微信登录）。
- **同步范围（严格遵守最小必要）**：只同步「差不多设置（档位 / 越用越不懂你开关）」与「词频（词 + 次数）」。
- **永不上传**：输入内容、拼音串、候选上下文、剪贴板、通讯录、位置等，任何情况下都不会离开设备。
- **隐私边界**：云同步默认关闭；不登录 / 未开启 / 未配置服务器时完全离线静默。可随时关闭、注销，或在设置页一键「删除云端账号与数据」。
- **准实时策略**：客户端 15 秒增量拉取 + 变更后 1.5 秒防抖推送，不用 WebSocket，降低个人开发者运维成本。

详细部署、接口表与资质说明见 [`cloudbase/README.md`](cloudbase/README.md)。

### H5 登录授权页（动效版）

`cloudbase/web/login.html` 在保持原有设备码授权 / 邮箱 / QQ / 微信登录逻辑不变的前提下，加入了一层动效与体验增强（动效运行时 `cloudbase/web/cd-motion.js` 约 170 KB，与页面同目录上传；缺失时自动降级为无动画，不影响登录）：

| 动效 | 用到的库 | 说明 |
| --- | --- | --- |
| 品牌区 Liquid Glass 状态胶囊 | `liquid-glass-react` | 磨砂玻璃胶囊显示「等待授权 / 已授权」，跟随指针产生弹性位移 |
| 首屏级联入场、标签切换、按钮反馈 | `motion` | 卡片依次上浮（`stagger` + `spring` 曲线）、Logo 悬停/按压手势、密码框显隐、按钮水波纹、错误提示横向抖动 |
| 词库统计数字滚动 | `number-flow` | 「词库条目 371,928 / 拼音键 25,086 / 纠错规则 72,046」数字滚轮动画（值取自 `core/dict/stats.json`） |
| 统一缓动曲线 | `bezier-easing` | `enter`（0.16,1,0.3,1）/ `spring`（0.34,1.42,0.64,1）/ `soft` / `snap` 四组曲线，JS 与 CSS 变量共用同一套节奏 |
| 卡片指针聚光、滑行高光、授权码逐字入场 | 自研（CSS + motion） | 受 `magicui` / `react-bits` 的 spotlight、shine、text stagger 思路启发，按页面原生写法实现 |

设计注意：登录页是独立静态页，不引入 React 构建链；动效库统一用 esbuild 预打包成一个 IIFE 文件，底层用 Preact 兼容层渲染，页面其余部分仍是原生 JS，接口调用与错误文案与原版完全一致。支持 `prefers-reduced-motion` 与移动端（390px 无横向溢出，小屏自动隐藏玻璃胶囊）。

## 三端功能对照

| 能力 | Android | Windows (TSF) | macOS (InputMethodKit) |
| --- | --- | --- | --- |
| 拼音候选（反向加权） | ✅ | ✅ | ✅ |
| 上屏拦截 + 「已为您优化」提示 | ✅ 键盘内提示条 | ✅ 自绘提示条 | ✅ 自绘悬浮条 |
| 「将就原版」点击还原 + 2 秒后再改 | ✅ | ✅ | ✅ |
| 连点 3 次放行 | ✅ | ✅ | ✅ |
| 三档强度 | ✅ 设置页 | ✅ 注册表 / 登录器 | ✅ `defaults` / 登录器 |
| 越用越不懂你 | ✅ 可开关 | ✅ 可开关 | ✅ 可开关 |
| 内置屏幕键盘 | ✅ QWERTY | 系统键盘 | 系统键盘 |
| 引导页 / 设置页 | ✅ | 安装包 + 登录器 | `install.sh` + 登录器 |
| 可选云同步（默认关闭） | ✅ 设置页卡片 | ✅ `chabuduo-login.exe` | ✅ `chabuduo-login` |
| 构建产物 | APK（已构建验证） | DLL + 安装包 + 登录器（已构建验证） | 源码 + 一键脚本（需在 Mac 上编译） |

## 仓库结构

```
chabuduo-ime/
├─ core/                      三端共用核心
│  ├─ data/jieba_dict.txt     词频原料（jieba dict.txt）
│  ├─ tools/gen_dict.py       生成词库 + 三档规则
│  ├─ tools/gen_icons.py      生成三端图标
│  ├─ tools/gen_menu_pdf.py   macOS 菜单栏图标
│  ├─ tools/gen_store_shots.py 商店截图 HTML
│  └─ dict/                   生成产物：chabuduo.dict.tsv / chabuduo.rules.tsv / stats.json
├─ cloudbase/                 可选云同步后端（腾讯云开发 CloudBase）
│  ├─ functions/api/          云函数：设备码/邮箱/QQ/微信登录、push/pull、删号、34 项本地测试
│  ├─ web/                    H5 登录授权页
│  ├─ cloudbaserc.json        部署示例配置
│  └─ README.md               部署、接口与资质说明
├─ android/                   原生 Android 输入法（Kotlin，零第三方依赖）
│  ├─ app/                    源码（IME 服务、引擎、纠错器、键盘视图、云同步、引导/设置/隐私页）
│  ├─ store/                  vivo 上架文案、合规清单、隐私政策、图标、截图
│  └─ keystore.properties.example
├─ windows/                   Windows TSF 文本服务（C++ / MinGW-w64）
│  ├─ src/                    dllmain、engine、candidate_window、text_service、cloud_client、cloud_sync、login_main
│  ├─ test/                   引擎测试 + TSF 冒烟测试 + mock 云服务 + 端到端联调
│  ├─ installer/              NSIS 安装包脚本、许可证、图标
│  └─ build.sh                一键构建（DLL + 登录器 + 测试 + 安装包）
├─ macos/                     macOS InputMethodKit 输入法（Swift）
│  ├─ Sources/                main / Engine / CandidatePanel / CloudSync / CloudLoginCLI / ChabuduoInputController
│  ├─ Resources/              Info.plist、图标、菜单栏 PDF
│  └─ build.sh / install.sh / uninstall.sh
├─ docs/                      架构说明、发布检查清单
└─ dist/                      构建产物（APK / Windows 安装包 + 登录器）
```

## 构建产物与验证状态

| 产物 | 路径 | 验证情况 |
| --- | --- | --- |
| Android Debug APK | `dist/android/chabuduo-ime-1.2.0-debug.apk` | JDK 17 + Android SDK 35 + Gradle 8.9 实际构建；`aapt2` 校验包名/版本 1.2.0/仅 `INTERNET` 与 `BIND_INPUT_METHOD` |
| Android Release 未签名 APK | `dist/android/chabuduo-ime-1.2.0-release-unsigned.apk` | 已构建；需用你自己的 keystore 签名后上架 |
| Windows 安装包 | `dist/windows/ChabuduoIME-Setup-1.2.0.exe` | MinGW-w64 g++ 16.2 + NSIS 3 实际编译，含 TSF DLL 与登录器 |
| Windows 登录器 | `dist/windows/chabuduo-login.exe` | 已编译；本地 mock 云服务端到端联调 15 项检查全通过 |
| Windows TSF DLL | `windows/build/ChabuduoTSF.dll` | 引擎测试通过、TSF 冒烟测试全部 S_OK |
| CloudBase 云函数 | `cloudbase/functions/api/` | `test/local_test.js` 34 项检查全通过 |
| macOS App 源码 | `macos/` | 代码、Info.plist（plistlib 校验，版本 1.2.0）、构建脚本齐全；**本机为 Windows，无法编译验证**，需在 Mac 上执行 `./build.sh` |

## 快速开始

### Android

```bash
cd android
./gradlew :app:assembleDebug          # 或使用本机 gradle 8.9+
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

手机上：打开「差不多输入法」→ 同意隐私政策 → ① 去启用 → ② 切换输入法 → ③ 在测试框里打 `shoudao`。
云同步界面已隐藏，后台推送能力保留（配置仍保存在本地设置里，可通过 `CloudSync` 继续工作）。

### Windows（Windows 10/11 x64）

运行 `dist/windows/ChabuduoIME-Setup-1.2.0.exe`（需要管理员权限注册 TSF），安装后按 `Win + 空格` 切换到「差不多输入法」；若列表里没有，到「设置 → 时间和语言 → 语言和区域 → 中文(简体，中国) → 语言选项 → 键盘」添加。
云同步界面已隐藏，后台推送能力保留；如需手动配置，可运行安装目录下 `chabuduo-login.exe login`。

自己构建：

```bash
cd windows
bash build.sh     # 需要 MinGW-w64（默认 ~/w64devkit）与 NSIS makensis
```

### macOS

```bash
cd macos
./build.sh        # 需在 macOS 上执行（Xcode 命令行工具）
./install.sh      # 安装到 ~/Library/Input Methods/
```

然后到「系统设置 → 键盘 → 输入源 → 编辑 → + → 简体中文 → 差不多输入法」添加（没出现就注销重登一次）。
云同步：`build/chabuduo-login login`。

### 部署云同步（可选）

```bash
# 1) 开通腾讯云开发 CloudBase 环境，按 cloudbase/README.md 创建集合与部署云函数
# 2) 配置环境变量 AUTH_SECRET / PUBLIC_BASE / LOGIN_BASE（以及可选的 QQ / 微信凭据）
# 3) 部署 H5 登录页 cloudbase/web/login.html + cloudbase/web/cd-motion.js 到 PUBLIC_BASE 对应的静态托管
# 4) 三端设置服务器地址为云函数 HTTP 访问路径，登录授权即可
```

不部署云服务时，三端依然完整可用（纯本地、无需登录）。

## 词库与规则

由 `core/tools/gen_dict.py` 从 jieba 词频表（33 万词中取前 3 万）+ pypinyin 生成，三端直接读取同一份 TSV：

| 文件 | 格式 | 规模 |
| --- | --- | --- |
| `chabuduo.dict.tsv` | `pinyin \t word \t score` | 91,461 条 / 24,712 个拼音键 / 63,234 个「差不多」错词变体被加权到前排 |
| `chabuduo.rules.tsv` | `right \t wrong \t level` | L1 差不多 71,671 条（23,968 词，平均 2.99 个变体/词）· L2 差很多 858 条 · L3 完全不像 76 条 |

重新生成：`cd core/tools && python gen_dict.py`（需要 `pypinyin`）。人工精修表（`CURATED_L1` / `XIJIN_PAIRS` / `CURATED_L3`）都在脚本里，想加梗直接改表即可。

## 文档

- [架构说明](docs/architecture.md)：数据格式、引擎算法、拦截/撤销状态机、三端实现映射、云同步架构
- [发布检查清单](docs/release-checklist.md)：三端发布前逐项核对
- [CloudBase 部署说明](cloudbase/README.md)：云函数接口、登录方式配置、个人/企业主体资质
- [Android 说明](android/README.md) · [Windows 说明](windows/README.md) · [macOS 说明](macos/README.md)

## 声明

本项目是玩梗向趣味工具，请勿用于正式文书；重要内容请核对后再发送。Windows 端「差不多许可证」见 `windows/installer/license.txt`。

---

## License

[MITNC-1.1](LICENSE) © 2026 iris-auroraAwA
