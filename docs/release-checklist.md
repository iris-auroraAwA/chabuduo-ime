# 发布检查清单

## 通用

- [ ] `core/dict/chabuduo.dict.tsv`、`chabuduo.rules.tsv` 为最新生成结果，且已同步到三端资源目录
- [ ] 三端资源文件一致：`android/app/src/main/assets/`、`windows/build/`（由 `build.sh` 复制）、`macos/build/ChabuduoIM.app/Contents/Resources/`（由 `build.sh` 复制）
- [ ] 版本号统一为 1.2.0（Android `versionName` / `versionCode=3`；Windows NSIS `APP_VERSION`；macOS `Info.plist` `CFBundleShortVersionString`/`CFBundleVersion=3`）

## 可选云同步（若启用）

- [ ] 已开通腾讯云开发 CloudBase 环境，创建 4 个集合（`cd_device_codes` / `cd_users` / `cd_user_words` / `cd_user_settings`），权限设为「仅云函数可读写」
- [ ] 已部署云函数 `api`（Node.js 18.15），配置环境变量 `AUTH_SECRET`、`PUBLIC_BASE`、`LOGIN_BASE`
- [ ] 已部署 H5 登录页 `cloudbase/web/login.html` 与动效运行时 `cloudbase/web/cd-motion.js`（同目录上传），且 `verifyUrl` 可公网 HTTPS 访问
- [ ] 如启用 QQ 登录：已申请 QQ 互联网站应用，配置 `QQ_APP_ID` / `QQ_APP_KEY` 与回调域名
- [ ] 如启用微信登录：已具备企业/个体工商户资质，申请微信开放平台网站应用，配置 `WECHAT_APP_ID` / `WECHAT_APP_SECRET`
- [ ] 云函数本地测试通过：`cd cloudbase/functions/api && node test/local_test.js`（34 项）
- [ ] Windows 客户端联调通过：`cd windows && node test/e2e_test.js`（15 项）
- [ ] 三端服务器地址指向同一 `PUBLIC_BASE`；未登录 / 未开启时确认完全离线、不发起网络请求
- [ ] 隐私政策已写明可选云同步、第三方登录、同步字段（设置 + 词频）、删除方式与服务提供方
- [ ] 如**不部署云服务**： Android 移除 `INTERNET` 权限与云同步卡片、Windows 不分发登录器，文案恢复「不联网 / 0 权限」口径

## Android / vivo 应用商店

- [ ] 隐私政策 `android/store/privacy.html` 已替换开发者名称与邮箱，并部署到公网 HTTPS
- [ ] APP 备案号已取得；软著/电子版权认证等资质已准备（以 vivo 后台要求为准）
- [ ] 用自有 keystore 签名 release 包：`gradle :app:assembleRelease` → `app-release.apk`
- [ ] `aapt2 dump badging` 复核：包名、版本 1.2.0、targetSdk 35、仅 `INTERNET` + `BIND_INPUT_METHOD`（若纯离线版应无任何 `uses-permission`）
- [ ] 真机验证：首启隐私弹窗 → 启用 → 切换 → `shoudao` → 空格上屏 → 「已为您优化」→ 将就原版 → 2 秒后再改 → 连点 3 次放行
- [ ] 真机验证设置页：三档切换生效、关闭「越用越不懂你」后中招率下降、清空学习记录
- [ ] 真机验证云同步卡片：填地址 → 登录授权 → 开启同步 → 注销 → 删除云端账号
- [ ] 真机截图（1080×1920）核对或替换 `android/store/screenshots/`（已更新为「默认离线 · 云同步可选」口径）
- [ ] vivo 后台填写：名称、简介、详细描述、分类、标签、图标 512、截图、隐私政策 URL、备案号、权限说明（含 `INTERNET` 用途）、审核测试说明、第三方服务清单

## Windows

- [ ] `cd windows && bash build.sh` 通过（DLL + 登录器 + 引擎测试 + TSF 冒烟测试 + NSIS 安装包）
- [ ] 在干净的 Windows 10/11 x64 上安装：UAC 提权 → 复制文件 → `Sysnative\regsvr32` 注册成功
- [ ] `Win + 空格` 能看到「差不多输入法」；没有则按 README 在语言选项里添加
- [ ] 记事本 / 浏览器 / Office 各测：`shoudao` 候选、空格上屏、提示条按钮可点、2 秒后再改、3 次放行
- [ ] 开始菜单「云同步登录」或 `chabuduo-login.exe login` 可用；`status` / `sync` / `logout` / `delete` 正常
- [ ] 卸载后输入法列表无残留、注册表 `HKCR\CLSID\{7B1E5A2C-…}` 已删除
- [ ] 可选：正式分发前用代码签名证书给 DLL、登录器与安装包签名，减少 SmartScreen 提示

## macOS

- [ ] 在 Mac 上 `cd macos && ./build.sh` 编译通过（首次可能需要按 Xcode 提示修正 Swift 签名）
- [ ] `./install.sh` 后输入源列表出现「差不多输入法」（否则注销重登）
- [ ] 文本编辑 / Safari 地址栏 / 备忘录各测：`shoudao` 候选、空格上屏、提示条按钮可点、2 秒后再改、3 次放行
- [ ] `defaults write com.chabuduo.inputmethod Level -int 3` 或 `build/chabuduo-login level 3` 后切换输入法，确认「完全不像」生效
- [ ] `build/chabuduo-login login` / `status` / `sync` / `logout` / `delete` 正常
- [ ] 密码框等安全输入场景不被介入
- [ ] 可选：用 Developer ID 签名 + 公证后分发 zip / dmg

## 发布物料

- [ ] 三端安装包归档到 `dist/`（Android 已签名 APK、Windows 安装包与登录器、macOS zip 与登录器）
- [ ] 在仓库打 tag（如 `v1.2.0`），记录词库统计（`core/dict/stats.json`）
