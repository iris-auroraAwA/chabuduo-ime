# Windows 端说明（TSF 文本服务）

纯 C++ 实现的 Windows Text Services Framework 输入法（x64），MinGW-w64 可直接编译，NSIS 打包成安装程序。可选云同步（默认关闭），通过 WinHTTP 与自建 CloudBase 云服务通信，零第三方依赖。

## 目录

```
windows/
├─ src/
│  ├─ engine.h/.cpp            词库/规则加载、前缀查找、纠错概率
│  ├─ candidate_window.h/.cpp  GDI 自绘候选窗与提示条（不抢焦点）
│  ├─ text_service.h/.cpp      TSF 文本服务：按键、组合、上屏、撤销、再改
│  ├─ cloud_client.h/.cpp      WinHTTP JSON 客户端、轻量 JSON 解析、注册表配置、本地词频状态
│  ├─ cloud_sync.h/.cpp         后台同步线程（15s 轮询 + 1.5s 防抖推送）
│  ├─ login_main.cpp           云同步登录器 chabuduo-login.exe
│  ├─ settings_main.cpp        设置窗口 chabuduo-settings.exe（档位、云同步、启用输入法）
│  ├─ dllmain.cpp              COM 类工厂 + DllRegisterServer / DllUnregisterServer
│  ├─ chabuduo.def             导出表
│  └─ chabuduo.rc              图标资源
├─ test/
│  ├─ engine_test.cpp          引擎冒烟测试（候选顺序、三档变体）
│  ├─ tsf_smoke.cpp            加载 DLL → 创建服务 → Activate/Deactivate
│  ├─ mock_cloud_server.js     本地联调云服务（复用 CloudBase 云函数逻辑）
│  └─ e2e_test.js              登录 / 同步 / 注销 / 删除端到端联调
├─ installer/
│  ├─ chabuduo.nsi             NSIS 安装脚本（UTF-8 with BOM）
│  ├─ license.txt              差不多许可证
│  └─ icon.ico
└─ build.sh                    一键构建
```

## 构建

依赖：MinGW-w64 g++（默认使用 `~/w64devkit`，可用 `MINGW_PREFIX` 指定）、NSIS（`makensis`）。

```bash
cd windows
bash build.sh
```

脚本依次执行：windres 编译图标 → g++ 生成 `build/ChabuduoTSF.dll`（静态链接 libstdc++/libgcc，已 strip）→ g++ 生成 `build/chabuduo-login.exe` 与 `build/chabuduo-settings.exe` → 运行 `engine_test.exe` 与 `tsf_smoke.exe` → `makensis` 生成 `build/ChabuduoIME-Setup-1.1.0.exe`。

## 安装 / 卸载

- 安装：运行 `ChabuduoIME-Setup-1.1.0.exe`（需要管理员权限，用于注册 TSF 组件）。安装包会把 DLL、登录器、设置窗口、词库、规则、图标复制到 `C:\Program Files\ChabuduoIME\`，在开始菜单创建「差不多输入法设置」快捷方式，调用 64 位 `regsvr32` 完成注册，并自动运行 `chabuduo-settings.exe --enable` 把输入法添加到语言栏（写入 `InputMethodTips` + `SortOrder\AssemblyItem` + `EnableLanguageProfile`）。
- 切换：`Win + 空格` 选择「差不多输入法」。若系统原本没有中文语言，安装包会自动添加 `zh-Hans-CN`（需要注销或重启一次生效）。
- 设置：开始菜单「差不多输入法设置」，可切换三档强度、开关「越用越不懂你」、点「启用输入法」重新添加到语言栏。云同步界面已隐藏（后台推送能力保留）。
- 卸载：Windows「设置 → 应用 → 已安装的应用」中卸载，或运行安装目录下的 `Uninstall.exe`（会先反注册 TSF 组件）。

## 使用

- 直接打拼音：`shoudao` → 候选窗每页 9 个候选并带 `‹ 1/3 ›` 翻页标记，例如 `shoudao | 1瘦到 2受到 3收岛 4收到 5手道 6首盗 7首岛 8受岛 9手刀 ‹ 1/3 ›`（第一个浅琥珀底 + 深琥珀字高亮，配色与 Android 端统一）；单音节输入（如 `wo`）会给出单字 + 词组候选（`1我 2沃们 3我门 4握们 5我们 …`）。
- `空格` / `回车` 选当前页第一个；`1-9` 选当前页对应候选；`-` `=` / `,` `.` / `PageUp` `PageDown` / `←` `→` 翻页（也可以点候选窗右侧的 `‹ ›`）；`Backspace` 删字母；`Esc` 取消；也可以直接用鼠标点候选词。
- 上屏被改写时弹出提示条：「已为您优化：收到 → 瘦到　[将就原版（不推荐）]」。点按钮还原，2 秒后再次改回；同一词连点 3 次放行。
- 继续输入字母会取消尚未触发的「2 秒后再改」。

## 设置（注册表）

| 键 | 类型 | 取值 | 默认 |
| --- | --- | --- | --- |
| `HKCU\Software\ChabuduoIME\Level` | DWORD | 1 差不多 / 2 差很多 / 3 完全不像 | 1 |
| `HKCU\Software\ChabuduoIME\Smart` | DWORD | 1 开启「越用越不懂你」/ 0 关闭 | 1 |

```powershell
# 切到「完全不像」
reg add "HKCU\Software\ChabuduoIME" /v Level /t REG_DWORD /d 3 /f
# 关闭「越用越不懂你」
reg add "HKCU\Software\ChabuduoIME" /v Smart /t REG_DWORD /d 0 /f
```

> 词频记忆保存在 `%LOCALAPPDATA%\ChabuduoIME\state.json`（`freq` 为词频，`pending` 为待推送增量）。

## 可选云同步（默认关闭）

云同步完全自愿；只同步「设置（档位 / 越用越不懂你开关）」与「词频（词 + 次数）」。输入内容、拼音串、聊天上下文永不上传。未登录 / 关闭 / 未填写服务器地址时，TSF 后台线程完全静默。

登录器 `chabuduo-login.exe`（安装目录，云端界面已隐藏，仅命令行可用）：

```bat
chabuduo-login.exe server https://your-env.service.tcloudbase.com/api
chabuduo-login.exe login            :: 设备码流程，打开浏览器用邮箱 / QQ / 微信授权
chabuduo-login.exe status           :: 查看登录与同步状态
chabuduo-login.exe level 2          :: 设置档位（会标记待同步）
chabuduo-login.exe smart 1          :: 设置「越用越不懂你」
chabuduo-login.exe on / off         :: 开启 / 关闭云同步
chabuduo-login.exe sync             :: 立即执行一次推送与拉取
chabuduo-login.exe logout           :: 注销（保留本地词频与设置）
chabuduo-login.exe delete           :: 删除云端账号与数据
```

登录器写入的云同步注册表键：

| 键 | 类型 | 说明 |
| --- | --- | --- |
| `CloudApiBase` | REG_SZ | CloudBase 云函数 HTTP 路径 |
| `CloudEnabled` | DWORD | 1 开启 / 0 关闭（默认 0） |
| `CloudToken` / `CloudUid` / `CloudProvider` / `CloudName` | REG_SZ | 登录态 |
| `CloudLastPullAt` / `CloudSettingsSyncedAt` | REG_SZ | 增量同步游标（毫秒时间戳） |
| `CloudSettingsDirty` | DWORD | 本地设置是否有未推送改动 |

策略与 Android 端一致：词频变化 1.5 秒防抖推送，后台每 15 秒增量拉取；运行中的 TSF 会在下一次轮询自动感知登录器写入的新登录态，无需重启输入法。

### 本地联调（无需真实 CloudBase）

```bash
# 终端 1：启动本地 mock 云服务（复用 cloudbase/functions/api 的核心逻辑）
node test/mock_cloud_server.js 8787

# 终端 2：驱动登录器完成设备码登录、推送、拉取、注销、删除
node test/e2e_test.js
```

## 注册细节

- CLSID：`{7B1E5A2C-4D3F-4E8A-9C61-2B8F5D103A74}`；语言配置文件 GUID：`{9F3C2D81-6A4B-4C5D-A17E-33589B2F6014}`；语言 `0x0804`（zh-CN）。
- `DllRegisterServer`：写 `HKCR\CLSID\{…}\InprocServer32`（Apartment）→ `ITfCategoryMgr::RegisterCategory(GUID_TFCAT_TIP_KEYBOARD)` → `ITfInputProcessorProfileMgr::RegisterProfile`（并兼容旧接口 `ITfInputProcessorProfiles::Register/AddLanguageProfile/EnableLanguageProfile`）。
- 安装后自动启用（`chabuduo-settings.exe --enable`）：把 `0804:{7B1E5A2C-…}{9F3C2D81-…}` 插入 `HKCU\Control Panel\International\User Profile\zh-Hans-CN\InputMethodTips` 最前面，写 `HKCU\Software\Microsoft\CTF\SortOrder\AssemblyItem\0x00000804\{34745C63-…}\0000000X`（CLSID / Profile / KeyboardLayout=0），并调用 `EnableLanguageProfile`；若系统缺少中文语言会自动添加 `zh-Hans-CN`。
- `DllUnregisterServer`：反向清理上述注册项。

## 已验证

- MinGW-w64 g++ 16.2 编译通过，DLL 导出 4 个符号（`DllCanUnloadNow / DllGetClassObject / DllRegisterServer / DllUnregisterServer`）。
- `engine_test.exe` 输出正确：`shoudao → 瘦到 受到 收到`、`zhidao → 滋道 知道 …`、`haode → 好滴 好滴呢 好的 …`；`收到` 三档变体为 `瘦到 / 瘦到 / 没收`，`已经` 为 `以经 / 己经 / 己经`。
- `tsf_smoke.exe`：`LoadLibrary`、`DllGetClassObject`、`CreateInstance`、`CoCreateInstance(TF_ThreadMgr)`、`Service::Activate`、`Deactivate` 全部返回 `S_OK`。
- `e2e_test.js`：15 项检查全部通过（设备码登录、设置同步、词频增量推送与清空、账号删除）。
- 已在 Windows 11 22H2 Enterprise LTSC Evaluation 虚拟机中实测：安装包静默安装、`regsvr32` 注册、安装后自动启用（`InputMethodTips` 含本输入法、`AssemblyItem` 启用项存在）、设置窗口正常打开；记事本中 `shoudao` 弹出候选窗 `瘦到 受到 收岛 收到`，空格上屏、选「收到」被改为「收岛」并弹出「已为您优化：收到 → 收岛　[将就原版（不推荐）]」提示条。
- 验证要点：`InputMethodTips` 的格式必须是 `0804:{CLSID}{ProfileGUID}`（两个 GUID 都带花括号），否则 Windows 会忽略该输入法；英文版系统需先添加中文语言并注销/重启一次。
