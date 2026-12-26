# vivo 应用商店上架合规清单

> 商店规则会更新，最终以 vivo 开发者平台（dev.vivo.com.cn）当期的《应用审核规范》《开发者协议》为准。下面把「代码与素材已经准备好的」和「需要你本人/主体办理的资质」分开列清楚。
> v1.1.0 起加入**可选云同步（默认关闭）**，因此新增 `INTERNET` 权限与第三方登录相关合规项；若选择纯离线发布，见文末说明。

## 一、代码与素材：已就绪 ✅

| 项目 | 状态 | 说明 |
| --- | --- | --- |
| 原生 Android 输入法（Kotlin，无第三方依赖） | ✅ | `android/`，Gradle 8.9 + AGP 8.7.3，已构建出 debug / release APK |
| 包名 / 版本 | ✅ | `com.chabuduo.ime`，versionCode 2，versionName 1.1.0 |
| targetSdk / minSdk | ✅ | targetSdk 35、compileSdk 35、minSdk 26（Android 8.0+） |
| 权限最小化 | ✅ | 仅 `BIND_INPUT_METHOD` + `INTERNET`（仅可选云同步）；无存储、位置、通讯录、相机、麦克风、剪贴板权限 |
| 无第三方 SDK / 无广告 / 无统计推送 | ✅ | 零依赖，仅系统框架 API；云同步走系统 HttpURLConnection |
| 默认离线 + 可选云同步 | ✅ | 云同步默认关闭，未登录/未开启时不发起网络请求 |
| 首次启动隐私政策弹窗 + 应用内可查看 | ✅ | `SetupActivity` 首启弹窗；`PrivacyActivity` 离线加载 `assets/privacy.html` |
| 输入法服务声明规范 | ✅ | `BIND_INPUT_METHOD` + `android.view.InputMethod` intent-filter + `@xml/method` 元数据 |
| 应用图标（512×512） | ✅ | `android/store/icon_512.png` |
| 商店截图 4 张（1080×1920） | ✅ | `android/store/screenshots/`（已更新为「默认离线 · 云同步可选」口径） |
| 应用文案 / 权限说明 / 审核测试路径 | ✅ | `android/store/vivo-listing.md`（已含云同步口径） |
| 隐私政策正文 | ✅ | `android/store/privacy.html`（已含可选云同步、第三方登录与删除方式；需替换两处占位符并部署公网） |

## 二、需要你本人/主体办理的资质与账号 ⚠️

| 事项 | 说明 |
| --- | --- |
| vivo 开发者账号 + 实名认证 | 在 vivo 开发者平台注册，个人或企业主体完成实名认证（企业需营业执照等）。 |
| 软件著作权 / 电子版权认证 | 国内应用商店普遍要求提供《计算机软件著作权登记证书》或电子版权认证证书（中国版权保护中心 / 版权服务机构办理，通常需数周）。个人开发者是否可免、可否用其他材料替代，以 vivo 后台当前要求为准。 |
| APP 备案（工信部） | 自 2023 年起，国内分发的 App 需完成 APP 备案（通过云服务商/接入商备案系统提交，获取备案号）。上架时填写备案号，并在应用内/商店页展示。 |
| 隐私政策公网地址 | 把 `android/store/privacy.html` 里的 `【开发者/主体名称】`、`【联系邮箱】` 换成真实信息，部署到 HTTPS 页面（如对象存储静态托管、GitHub Pages 等），将 URL 填入 vivo 后台。 |
| 正式签名（release keystore） | 用你自己的 keystore 给 release 包签名后再上传（见下方「签名」）。妥善保管 keystore，后续更新必须同一签名。 |
| 主体信息一致性 | 开发者名称、软著/备案主体、隐私政策中的开发者名称、云服务与第三方登录主体建议保持一致。 |
| 云服务与域名（仅启用云同步时） | 开通腾讯云开发 CloudBase 环境、部署云函数与集合、配置 `AUTH_SECRET` / `PUBLIC_BASE` / `LOGIN_BASE`；如启用 QQ / 微信登录，还需对应开放平台应用与回调域名（微信需企业/个体工商户资质，个人主体无法启用真实微信登录）。 |
| 第三方 SDK / 服务清单（审核填写） | 若启用云同步，按实际填写用到的服务：腾讯云开发 CloudBase（云函数 / 文档数据库）、QQ 互联 / 微信开放平台（仅启用的项）。 |

## 三、签名与打包

```bash
# 1) 生成自己的签名密钥（只需一次；密码和文件请妥善保存）
keytool -genkeypair -v -keystore chabuduo-release.jks -alias chabuduo \
  -keyalg RSA -keysize 2048 -validity 36500

# 2) 复制 android/keystore.properties.example 为 android/keystore.properties 并填写
#    storeFile=../chabuduo-release.jks
#    storePassword=...
#    keyAlias=chabuduo
#    keyPassword=...

# 3) 构建已签名的 release 包
cd android
./gradlew :app:assembleRelease        # 或 gradle :app:assembleRelease
# 产物：app/build/outputs/apk/release/app-release.apk
```

未配置 `keystore.properties` 时，`assembleRelease` 产出的是**未签名包**（`app-release-unsigned.apk`），仅供本地验证，不能直接上架。

## 四、输入法类应用审核关注点（自查）

- **输入内容隐私**：默认离线；即使开启云同步，也只同步“设置”与“词频（词 + 次数）”，输入内容、拼音串、候选上下文永不上传；隐私政策已明确说明。✅
- **权限最小化**：仅 `BIND_INPUT_METHOD` 与可选云同步所需的 `INTERNET`，不读取剪贴板、通讯录、存储。✅
- **联网行为可解释**：`INTERNET` 权限用途在权限说明与隐私政策中一致说明；未登录/未开启时无网络请求。✅
- **可卸载、可停用**：标准 Android 应用，可在系统设置中随时停用输入法或卸载。✅
- **无诱导、无广告、无付费**：免费、无广告、无内购。✅
- **审核可复现**：按 `vivo-listing.md` 的「审核测试说明」可在 1 分钟内体验全部核心功能；云同步不选/不登录即可，无需测试账号。✅
- **未成年人保护**：无广告、无付费、不主动收集未成年人个人信息；详见隐私政策。✅

## 五、上架前逐项打勾

- [ ] 替换隐私政策中的开发者名称与邮箱，并部署到公网 HTTPS
- [ ] 办理 APP 备案并拿到备案号
- [ ] 准备软著/电子版权认证等资质
- [ ] 用自己的 keystore 签名 release APK
- [ ] 真机走一遍「启用 → 切换 → 输入 shoudao → 空格上屏 → 将就原版 → 2 秒后再被改」流程
- [ ] 真机走一遍设置页云同步卡片（填写地址 / 登录 / 开关 / 注销 / 删除云端数据）
- [ ] 用真机截图替换/核对 `android/store/screenshots/`（1080×1920，与「默认离线 · 云同步可选」口径一致）
- [ ] 在 vivo 后台填写：名称、简介、详细描述、分类、标签、隐私政策 URL、备案号、权限说明（含 INTERNET）、审核测试说明、第三方服务清单（若启用云同步）
- [ ] 提交审核，留意后台驳回意见（常见：截图与真机不一致、隐私政策主体不一致、资质主体不一致、INTERNET 权限用途说明不清）

## 六、若选择纯离线发布（不部署云服务）

- 移除 `AndroidManifest.xml` 中的 `INTERNET` 权限与 `CloudLoginActivity`；
- 移除 `SettingsActivity.kt` 中的云同步卡片；
- 使用“不联网 / 0 权限”口径的隐私政策与文案；
- 重新打包后，`aapt2 dump badging` 应显示不含 `INTERNET` 权限；此时无需填写第三方服务清单。
