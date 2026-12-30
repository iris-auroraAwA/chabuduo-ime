# 差不多输入法 · CloudBase 云端（可选模块）

云同步是**可选功能，默认关闭**：不登录、不开启时，三端输入法和以前一样纯本地运行。
开启后只同步两样东西：**差不多设置（档位 / 越用越不懂你开关）** 与 **词频（词 + 次数）**。
输入内容、拼音串、候选上下文永远不会离开设备。

## 它是怎么工作的

```
App（Android / Windows / macOS）
  │ 1. POST /auth/device/start        → deviceCode + userCode + verifyUrl
  │ 2. 打开 verifyUrl（H5 登录页）
  │       ├─ 邮箱 + 密码 注册/登录（个人开发者今天就能用）
  │       ├─ QQ 登录（QQ 互联 · 网站应用 OAuth，个人可申请，以审核为准）
  │       └─ 微信登录（微信开放平台 · 网站应用扫码，需企业/个体户资质）
  │ 3. 登录页把 deviceCode 绑定到账号
  │ 4. App 轮询 POST /auth/device/token → 拿到会话 token（HMAC，90 天）
  │ 5. POST /sync/push（词频增量 + 设置） / GET /sync/pull?since=（每 10~15 秒轮询，准实时）
  └─ POST /account/delete：注销并删除云端全部数据
```

客户端不保存任何 AppSecret；QQ/微信的 secret 只存在云函数环境变量里。

## 目录

```
cloudbase/
├─ functions/api/          云函数（Node.js 16/18）
│  ├─ index.js             入口：@cloudbase/node-sdk + 环境变量
│  ├─ lib/app.js           路由与业务逻辑（纯函数，可本地测试）
│  ├─ lib/cloud_store.js   CloudBase 文档数据库适配器
│  ├─ lib/memory_store.js  内存存储（仅测试）
│  └─ test/local_test.js   `node test/local_test.js` → 34 项检查
└─ web/
   ├─ login.html           登录页（设备码授权 + 邮箱/QQ/微信；含动效层）
   ├─ cd-motion.js         登录页动效运行时（预打包，约 170 KB；可删除，页面自动降级）
   └─ config.example.js    复制为 config.js 并填 apiBase
```

## 部署步骤（个人开发者版）

### 1. 开通云开发环境

1. 注册/登录腾讯云，进入「云开发 CloudBase」控制台，新建一个按量计费环境（有免费额度），记下**环境 ID**。
2. 打开「数据库」，新建 4 个集合：`cd_device_codes`、`cd_users`、`cd_user_words`、`cd_user_settings`。
   集合权限全部设为 **「所有用户不可读写」**（只有云函数能访问，客户端不直接连库，最安全）。

### 2. 部署云函数 `api`

1. 在「云函数」里新建函数：名称 `api`，运行时 Node.js 16 或 18，超时 15 秒，内存 256MB。
2. 把 `functions/api/` 目录整体上传（或命令行部署：`cd functions/api && npm install && tcb fn deploy api --force`，需要先 `tcb login` 并在 `cloudbaserc.json` 里填环境 ID）。
3. 配置**环境变量**：

| 变量 | 必填 | 说明 |
| --- | --- | --- |
| `AUTH_SECRET` | ✅ | 随机长字符串（如 64 位十六进制），用于签发/校验会话 token |
| `PUBLIC_BASE` | ✅ | 云函数 HTTP 访问服务地址，如 `https://<环境ID>.service.tcloudbase.com/api`（不带末尾斜杠） |
| `LOGIN_BASE` | ✅ | 静态网站托管域名，如 `https://<环境ID>.tcloudbaseapp.com`（不带末尾斜杠） |
| `QQ_APP_ID` / `QQ_APP_KEY` | 可选 | QQ 互联「网站应用」的 APP ID / APP Key |
| `WECHAT_APP_ID` / `WECHAT_APP_SECRET` | 可选 | 微信开放平台「网站应用」的 AppID / AppSecret（需企业或个体工商户资质） |

### 3. 开启 HTTP 访问服务

在 CloudBase 控制台「HTTP 访问服务」里新增一条路径：路径 `/api` → 关联云函数 `api`。
完成后访问 `https://<环境ID>.service.tcloudbase.com/api/health` 应返回 `{"ok":true,...}`，这个地址就是 `PUBLIC_BASE`。

### 4. 上传登录页

1. 复制 `web/config.example.js` 为 `web/config.js`，把 `apiBase` 填成上一步的 `PUBLIC_BASE`。
2. 在「静态网站托管」里上传 `web/login.html`、`web/cd-motion.js` 与 `web/config.js`（放在根目录；`cd-motion.js` 是登录页动效运行时，缺失时页面自动降级为无动画但登录流程不受影响）。
3. 记下静态托管默认域名（如 `https://<环境ID>.tcloudbaseapp.com`），它就是 `LOGIN_BASE`，填回云函数环境变量。

### 5. 配置 QQ 登录（可选，个人开发者可申请）

1. 到 [QQ 互联](https://connect.qq.com) 注册开发者并创建「网站应用」（个人主体可申请，以当期审核要求为准；网站应用需要已 ICP 备案的域名）。
2. 回调地址填：`https://<你的 API 域名>/api/auth/oauth/qq/callback`。
3. 审核通过后把 APP ID / APP Key 填入云函数环境变量 `QQ_APP_ID` / `QQ_APP_KEY`。

> 注意：QQ 互联要求回调域名已完成 ICP 备案，CloudBase 默认域名能否通过审核以 QQ 互联为准；被拒时给 HTTP 访问服务绑定一个已备案的自定义域名，并把 `PUBLIC_BASE` 改成该域名。

### 6. 配置微信登录（需企业 / 个体工商户资质）

1. 到 [微信开放平台](https://open.weixin.qq.com) 完成开发者资质认证（个人主体办不了，以官网为准），创建「网站应用」。
2. 授权回调域填：`<你的 API 域名>`（不带路径）。
3. 把 AppID / AppSecret 填入 `WECHAT_APP_ID` / `WECHAT_APP_SECRET`。
4. 未配置时登录页的「微信登录」按钮会自动置灰并提示需要资质，不影响邮箱与 QQ 登录。

### 7. 验证

```bash
curl https://<环境ID>.service.tcloudbase.com/api/health
# {"ok":true,"service":"chabuduo-ime-cloud","time":...,"providers":{"email":true,"qq":true,"wechat":false}}
```

## 接口一览

| 方法 | 路径 | 鉴权 | 说明 |
| --- | --- | --- | --- |
| GET | `/health` | 无 | 健康检查 + 各登录方式是否已配置 |
| GET | `/auth/providers` | 无 | `{email, qq, wechat}` |
| POST | `/auth/device/start` | 无 | 返回 `deviceCode / userCode / verifyUrl / interval / expiresIn` |
| POST | `/auth/device/token` | 无 | 轮询：`authorization_pending` → `token / uid / provider / name / settings` |
| POST | `/auth/device/approve` | Bearer | 登录页用网页会话把 userCode 绑定到账号 |
| POST | `/auth/email/register` / `/auth/email/login` | 无 | 邮箱 + 密码（PBKDF2-SHA256 12 万次） |
| GET | `/auth/me` | Bearer | 当前账号信息 |
| GET | `/auth/oauth/qq/start` / `/callback` | 无 | QQ 互联 OAuth（302 → 回调页） |
| GET | `/auth/oauth/wechat/start` / `/callback` | 无 | 微信开放平台扫码 OAuth |
| POST | `/sync/push` | Bearer | `{deltas:{词:增量}, settings?:{level,smart}}` → 全量词频 + 设置 + `serverTime` |
| GET | `/sync/pull?since=毫秒` | Bearer | 增量拉取（since 缺省为全量） |
| POST | `/account/delete` | Bearer | 注销并删除云端全部数据 |

## 本地测试

```bash
cd functions/api
node test/local_test.js     # 无需安装依赖，使用内存存储 + mock OAuth
```

## 关于「实时」

当前客户端采用 **10~15 秒轮询 + 变更后立即推送** 的准实时方案：词频是低频数据，这个延迟足够；好处是只靠 HTTP 访问服务 + 云函数，个人开发者零运维。若以后要毫秒级推送，可在 CloudBase 云托管里跑一个 WebSocket 服务，把 `sync/push` 的变更广播给同账号的其他设备，客户端协议不用改。
