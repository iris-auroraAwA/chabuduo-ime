# 差不多输入法 · 架构说明

## 1. 总览

```
┌───────────────────────────── core/ ─────────────────────────────┐
│  jieba_dict.txt ──► gen_dict.py (pypinyin + 人工精修表)           │
│                         │                                        │
│        ┌────────────────┴─────────────────┐                      │
│        ▼                                  ▼                      │
│  chabuduo.dict.tsv                 chabuduo.rules.tsv            │
│  pinyin / word / score             right / wrong / level         │
└────────┬───────────────────────────┬─────────────────────────────┘
         │ 同一份数据，三端各自内置/随包分发
   ┌─────┴──────┐              ┌─────┴──────┐              ┌─────┴──────┐
   │  Android   │              │  Windows   │              │   macOS    │
   │ Kotlin IME │              │ C++ TSF    │              │ Swift IMK  │
   └────────────┘              └────────────┘              └────────────┘
```

三端行为完全一致：

1. **候选阶段**：输入拼音字母 → 前缀查找 `dict.tsv` → 按 score 降序。每个拼音键把「主词 + 该键下多个高频词」的多个同音错词变体一起加权到前排（分数从 `最高词频 × 3 + 5000` 递减，仍高于全部正常词），所以 `shoudao → 瘦到 / 受到 / 收岛 / 收到`、`keyi → 阔以 / 颗以 / 可已 / 渴疑 / 科意 / 可以`，错词成群。
2. **上屏阶段**：选中候选词 `word` 后查 `rules.tsv`（当前档位无规则则逐级向下回退）得到 `variant`；同一个词可对应多个 L1 变体，首选变体带权 50% 命中、其余平分，让同一个词每次改得还不一样；再按概率决定是否改写：
   - 基础概率：L1 `0.40` / L2 `0.55` / L3 `0.70`
   - 「越用越不懂你」开启时：用过 1~2 次 `+0.15`，用过 ≥3 次 `+0.50`（封顶 1.0）
3. **提示与撤销**：发生改写时显示「已为您优化：word → variant」+「将就原版（不推荐）」按钮，记录 `lastRight / lastWrong`。
   - 点按钮：把刚上屏的 `wrong` 替换回 `right`，同一词 `undoStreak + 1`。
   - `undoStreak < 3`：显示「已为您恢复原版，2 秒后继续优化……」，2 秒后把 `right` 再替换回 `wrong` 并重新显示按钮。
   - `undoStreak >= 3`：放行，显示「行吧，这次算您对。」并清空状态（事不过三）。
   - 用户继续输入字母 / 选新词 / 切换焦点时，取消尚未执行的「2 秒后再改」。

## 2. 数据格式

### `chabuduo.dict.tsv`

```
pinyin<TAB>word<TAB>score
```

- `pinyin`：小写无声调、无分隔的拼音串（如 `shoudao`）。
- `word`：候选词；既包含 3 万个正常词，也包含约 6.3 万个被反向加权的「差不多」错词变体。
- `score`：整数，越大越靠前。文件按 `pinyin` 升序、`score` 降序排列。

### `chabuduo.rules.tsv`

```
right<TAB>wrong<TAB>level
```

- `level`：`1` 差不多（同音/近音）· `2` 差很多（形近）· `3` 完全不像（语义翻转）。
- 同一个 `(right, level 1)` 可有多行（即一个词对应多个「差不多」变体），第一行是首选/精修变体。三端各自读入 3 张 `right → wrong[]` 映射表，L1 带权随机取一个变体；查询时从当前档位向下回退（L3 → L2 → L1）。

### 生成器（`core/tools/gen_dict.py`）

| 步骤 | 说明 |
| --- | --- |
| 词表 | jieba `dict.txt` 中取 2~4 字纯中文词按词频排序前 30,000 |
| 口语补充 | 48 个词表没有的聊天高频短语（好的、在吗、行吧、我到了……）以固定词频 6000 补入 |
| 同音字表 | 由 `pypinyin.pinyin_dict` 构建「音节 → 常用同音字」，按字权重取前 10 |
| L1 规则 | 人工精修表优先（82 条生效）；其余取前 12,000 词，优先选真实存在且不比原词更常用的同音词，否则按词哈希稳定挑一个常见同音字（替换首字） |
| L2 规则 | 前 2,500 词中命中形近字表（`已己 / 未末 / 人入 / …`）的词，替换首个命中字 |
| L3 规则 | 人工语义翻转表（76 条生效） |
| 多变体生成 | 每个词的 L1 生成最多 3 个同音错词变体（真实同音词优先 + 按位置补合成变体，严格同音校验过滤多音字误判）；精修词以人工梗为首选变体 |
| 反向加权 | 每个拼音键选「主词」（精修词优先）并把它的多个变体 + 该键下其余高频词的首个变体一起加权到前排（最多 6 个，分数递减且高于所有正常词），精修近音变体无条件加权 |

## 3. 三端实现映射

| 关注点 | Android (`android/`) | Windows (`windows/`) | macOS (`macos/`) |
| --- | --- | --- | --- |
| 输入法框架 | `InputMethodService` | TSF：`ITfTextInputProcessor` + `ITfThreadMgrEventSink` + `ITfKeyEventSink` + `ITfCompositionSink` | InputMethodKit：`IMKInputController` + `IMKServer` |
| 引擎 | `PinyinEngine.kt`（前缀二分 + 归并排序） | `engine.cpp`（`std::lower_bound` + 排序） | `Engine.swift` |
| 纠错器 | `Corruptor.kt` | `engine.cpp` `VariantFor / ShouldCorrupt` | `Engine.swift` `variant / shouldCorrupt` |
| 输入展示 | 候选栏内显示拼音（不写 marked text） | TSF composition range 内显示拼音 | `setMarkedText` 显示拼音 |
| 候选 UI | `KeyboardView.kt`：提示条 + 候选栏 + 四行键盘 | `candidate_window.cpp`：GDI 自绘弹出窗（`WS_EX_NOACTIVATE`） | `CandidatePanel.swift`：`NSPanel(.nonactivatingPanel)` 自绘 |
| 上屏 | `commitText` | `ITfRange::SetText` + `ITfComposition::EndComposition` | `setMarkedText("")` + `insertText` |
| 撤销 | `deleteSurroundingText` + `commitText` | 编辑会话内 `GetSelection` → `ShiftStart(-n)` → `SetText` | `insertText(_:replacementRange:)` 替换光标前 n 字 |
| 2 秒后再改 | `Handler.postDelayed` | 候选窗 `SetTimer` + `WM_TIMER` | `DispatchQueue.main.asyncAfter` + 代次令牌 |
| 设置存储 | `SharedPreferences` | `HKCU\Software\ChabuduoIME`（`Level` / `Smart`） | `UserDefaults(suiteName: "com.chabuduo.inputmethod")` |
| 词频存储 | `SharedPreferences`（`freq_*`） | `%LOCALAPPDATA%\ChabuduoIME\state.json` | `~/Library/Application Support/ChabuduoIME/state.json` |
| 可选云同步 | `CloudApi.kt` / `CloudSync.kt` / `CloudLoginActivity.kt` | `cloud_client.cpp` / `cloud_sync.cpp` / `login_main.cpp` | `CloudSync.swift` / `CloudLoginCLI.swift` |
| 网络权限 | `INTERNET`（可选云同步用，默认离线） | WinHTTP（仅开启后调用） | URLSession（仅开启后调用） |

## 4. 关键交互细节

### 拼音输入与候选

- 输入缓冲只接受 `a-z`；`Backspace` 删除末字母，删空则取消组合。
- `Space`：有候选选第 1 个，无候选直接上屏原字母；`Enter` 同 `Space`（无组合时交给应用处理）；`Esc` 取消；`1-9` 选对应候选。
- 候选为空（如 `zzz`）时提示「没有候选，空格直接上屏」。

### 状态清理

- 切换输入框 / 失焦 / 组合被系统终止时：清空组合串与候选、取消定时器、隐藏候选窗、释放 composition/range。
- 继续输入字母或选中新候选时：取消尚未触发的「2 秒后再改」，避免误删后续文字。

### 常见坑位

- **Windows**：安装包是 32 位进程，注册 64 位 TSF DLL 必须通过 `%WINDIR%\Sysnative\regsvr32.exe`（安装/卸载脚本已处理）；注册需要管理员权限（写 HKLM）。
- **macOS**：Swift 类用 `@objc(ChabuduoInputController)` 暴露给 Info.plist 的 `InputMethodServerControllerClass`；候选面板为 `.nonactivatingPanel` 且 `canBecomeKey = false`，点击不会抢走输入焦点。
- **Android**：输入法服务由系统绑定，`android:permission="android.permission.BIND_INPUT_METHOD"` 是系统绑定权限；可选云同步另声明 `INTERNET`，但默认关闭、未登录时不发起任何网络请求。

## 5. 可选云同步架构（三端共用 CloudBase）

```
┌─────────────────────────── 三端客户端 ───────────────────────────┐
│  Android CloudApi/CloudSync    Windows cloud_client/cloud_sync   │
│  macOS CloudSync.swift         （各自 15s 轮询 + 1.5s 防抖推送） │
└───────────────────────────────┬───────────────────────────────────┘
                                │ HTTPS JSON（Bearer HMAC token）
                                ▼
┌──────────────────────── cloudbase/functions/api ─────────────────┐
│  app.js         路由：设备码 / 邮箱 / QQ OAuth / 微信 OAuth /     │
│                      sync push/pull / account delete             │
│  cloud_store.js CloudBase 文档数据库（4 集合）                    │
│  memory_store.js 本地测试内存实现（34 项测试）                    │
└───────────────────────────────────────────────────────────────────┘
```

**设备码登录流程（RFC 8628 风格）**：

1. 客户端 `POST /auth/device/start` 获取 `deviceCode`、`userCode`、`verifyUrl`；
2. 客户端打开 H5 授权页（`cloudbase/web/login.html`），用户在网页里用邮箱 / QQ / 微信登录，随后 `POST /auth/device/approve` 授权该 `userCode`；
3. 客户端后台轮询 `POST /auth/device/token`，未授权时返回 `400 authorization_pending`，授权后换取 90 天 HMAC-SHA256 无状态 token；
4. 客户端以 `Authorization: Bearer <token>` 调用 `sync/push`、`sync/pull`、`account/delete`。

**同步内容与冲突处理**：

- 只同步两项：设置（`level` / `smart` + `updatedAt`）与词频（`word` + `count` + `updatedAt`）。输入内容、拼音串、上下文永不进入协议。
- 词频增量：客户端保留 `pending`（未推送增量），成功后按推送快照扣减；拉取时 `serverCount + pending[word]` 合并，避免覆盖本地尚未上传的增量。
- 设置冲突：本地 `settingsDirty` 时以本地为准并推送；否则仅当云端 `updatedAt > settingsSyncedAt` 时应用云端设置。
- 增量拉取：用 `lastPullAt`（服务器毫秒时间戳）作 `since`，只取 `updatedAt >= since` 的记录。
- 准实时：15 秒轮询 + 1.5 秒防抖推送；登录 / 切换账号 / 注销时重置游标与 `pending`。

**隐私与资质边界**：

- 云同步默认关闭；个人开发者可用邮箱 + 密码，QQ OAuth 需配置开放平台凭据，微信开放平台网站应用需企业/个体工商户资质（个人主体无法启用真实微信登录）。
- 详见 `cloudbase/README.md`。

## 6. 想让它更「没用」时可以调的地方

| 想改什么 | 改哪里 |
| --- | --- |
| 加梗 / 改精修词 | `core/tools/gen_dict.py` 的 `CURATED_L1`、`XIJIN_PAIRS`、`CURATED_L3`，重跑生成器并同步三端资源 |
| 调中招概率 | 三端 `shouldCorrupt` / `ShouldCorrupt` 的 base 与加成值 |
| 改事不过三次数 | Android `onUndo` 的 `streak >= 3`；Windows `UndoLast`；macOS `undoLast` |
| 改 2 秒延迟 | Android `postDelayed(..., 2000)`；Windows `kTimerRecorrupt` 的 `2000`；macOS `scheduleRecorrupt(2.0)` |
