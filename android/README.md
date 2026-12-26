# Android 端说明

原生 Kotlin 输入法，零第三方依赖（仅 Android 框架 API），minSdk 26 / targetSdk 35。默认纯本地运行；可选云同步（默认关闭），仅用系统 `HttpURLConnection` + `org.json`。

## 目录

```
android/
├─ settings.gradle.kts / build.gradle.kts / gradle.properties
├─ app/build.gradle.kts
└─ app/src/main/
   ├─ AndroidManifest.xml           BIND_INPUT_METHOD + 可选 INTERNET（云同步）
   ├─ assets/                       chabuduo.dict.tsv / chabuduo.rules.tsv / privacy.html
   ├─ java/com/chabuduo/ime/
   │  ├─ ChabuduoInputMethodService.kt  IME 服务：组合、候选、上屏拦截、撤销、再改
   │  ├─ PinyinEngine.kt                词库加载 + 前缀查找
   │  ├─ Corruptor.kt                   规则加载 + 中招概率
   │  ├─ KeyboardView.kt                提示条 + 候选栏 + QWERTY / 九宫格键盘
   │  ├─ ImeSettings.kt                 档位 / 越用越不懂你 / 词频 / 云同步配置
   │  ├─ CloudApi.kt                    CloudBase HTTP 客户端（设备码 / push / pull / 删号）
   │  ├─ CloudSync.kt                   后台同步器（15s 轮询 + 1.5s 防抖推送）
   │  ├─ CloudLoginActivity.kt          设备码登录页（WebView + 轮询换 token）
   │  ├─ SetupActivity.kt               引导页（启用 → 切换 → 试打）+ 隐私弹窗
   │  ├─ SettingsActivity.kt            设置页（三档强度、假「关闭纠错」、清空学习、云同步卡片）
   │  ├─ PrivacyActivity.kt             应用内隐私政策
   │  └─ Ui.kt                          界面小工具
   └─ res/                              method.xml、strings、自适应图标 + 各密度 PNG
```

## 构建

环境：JDK 17、Android SDK（platforms;android-35、build-tools;35.0.0）、Gradle 8.9+。

```bash
cd android
# 可选：写入 local.properties 指定 SDK 路径
# sdk.dir=/path/to/android-sdk
gradle :app:assembleDebug        # 或 ./gradlew :app:assembleDebug
gradle :app:assembleRelease      # 配置 keystore.properties 后产出已签名包
```

- `assembleDebug` → `app/build/outputs/apk/debug/app-debug.apk`
- `assembleRelease` → 未配置签名时为 `app-release-unsigned.apk`，配置后为 `app-release.apk`

### 签名（上架必须）

```bash
keytool -genkeypair -v -keystore chabuduo-release.jks -alias chabuduo -keyalg RSA -keysize 2048 -validity 36500
cp keystore.properties.example keystore.properties   # 填写路径与密码
gradle :app:assembleRelease
```

## 安装与使用

```bash
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

1. 打开「差不多输入法」→ 同意隐私政策。
2. ① 去启用 → 在系统输入法设置中打开「差不多输入法」。
3. ② 切换输入法 → 选择「差不多输入法」。
4. ③ 在测试框输入 `shoudao`：候选栏每页 9 个、右侧带 `‹ 1/3 ›` 翻页，前排为多个错词 `瘦到 / 受到 / 收岛 / 收到 / 手道 …`；点 `›` 翻到第二页（`授道 / 瘦捣 / 瘦刀 / 守到 …`），点候选上屏后可能弹出「已为您优化：收到 → 瘦到 / 受到 / 收岛」（多变体带权随机）。
5. **九宫格（9 键）**：设置页「键盘布局」可切换「全键盘（26 键）/ 九宫格（9 键）」，九宫格键盘左下角「全键盘」键也能一键切回（反之亦然），设置页会同步显示。九宫格下按数字键输入数字串（`shoudao` → `7468326`），引擎按每位数字对应的字母组做拼音前缀匹配，候选与翻页、上屏拦截、纠错完全一致（实测 `7468326` 出 `瘦到 / 受到 / 收岛 / 收到`，`‹ 1/4 ›` 可翻页）。
5. 点「将就原版（不推荐）」：还原后约 2 秒再次被改回；同一词连点 3 次放行。

## 可选云同步（默认关闭）

在「差不多设置 → 云同步」中填写云服务地址（CloudBase 云函数 HTTP 路径）、点「登录并授权」用邮箱 / QQ / 微信完成设备码登录，再打开「开启云同步」。只同步设置与词频（词 + 次数），输入内容、拼音串、上下文永不上传；可随时关闭、注销或「删除云端账号与数据」。未登录 / 未开启时完全离线静默。

若只做纯离线版上架，移除 `INTERNET` 权限与 `CloudLoginActivity`、去掉 `SettingsActivity` 的 `buildCloudCard()` 即可（详见 `store/vivo-listing.md` 末尾）。

## 上架 vivo 应用商店

- 文案、权限说明、审核测试路径：`store/vivo-listing.md`
- 合规清单（含需自行办理的资质）：`store/vivo-compliance-checklist.md`
- 图标 512：`store/icon_512.png`
- 截图 1080×1920 ×4：`store/screenshots/`
- 隐私政策网页：`store/privacy.html`（部署到公网后填入后台）

## 已验证

- `assembleDebug` 与 `assembleRelease` 均构建成功（Gradle 8.9 / AGP 8.7.3 / Kotlin 2.0.21 / JDK 17），版本 1.1.0（versionCode 2）。
- `aapt2 dump badging` 确认：`com.chabuduo.ime`、versionCode 2、versionName 1.1.0、minSdk 26、targetSdk 35；权限仅 `INTERNET`（可选云同步）与系统要求的 `BIND_INPUT_METHOD`。
- APK 内含 `assets/chabuduo.dict.tsv`（808 KB）、`chabuduo.rules.tsv`（220 KB）、`privacy.html` 与各密度图标，DEX 含 `CloudApi` / `CloudSync` / `CloudLoginActivity`。
- 尚未在真机/模拟器上运行过（本机无 Android 设备与模拟器），首次真机验证建议按上面第 4 步走一遍。
