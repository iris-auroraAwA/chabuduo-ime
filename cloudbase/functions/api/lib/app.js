'use strict';

/**
 * 差不多输入法 · CloudBase 云函数核心逻辑
 *
 * 设计要点：
 *   - 设备码登录（RFC 8628 风格）：App 拿 deviceCode + verifyUrl，用户在网页里用
 *     邮箱 / QQ / 微信 完成登录并授权，App 轮询换 token。三端（Android / Windows / macOS）
 *     共用同一套流程，客户端不持有任何 AppSecret。
 *   - 同步内容只有：差不多设置（档位、越用越不懂你开关）与词频（词 + 次数）。
 *     输入内容、拼音串、候选上下文永远不会经过这里。
 *   - 全部接口为无状态 HMAC 令牌，数据落在 CloudBase 文档数据库。
 */

const crypto = require('crypto');

const TOKEN_TTL_MS = 90 * 24 * 3600 * 1000;
const DEVICE_TTL_MS = 10 * 60 * 1000;
const USER_CODE_ALPHABET = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';

function randomHex(bytes) {
  return crypto.randomBytes(bytes).toString('hex');
}

function makeUserCode() {
  const buf = crypto.randomBytes(8);
  let s = '';
  for (let i = 0; i < 8; i++) s += USER_CODE_ALPHABET[buf[i] % USER_CODE_ALPHABET.length];
  return s.slice(0, 4) + '-' + s.slice(4);
}

function normalizeUserCode(code) {
  return String(code || '').trim().toUpperCase();
}

function b64url(input) {
  return Buffer.from(input).toString('base64').replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}

function signToken(payload, secret) {
  const body = b64url(JSON.stringify(payload));
  const sig = b64url(crypto.createHmac('sha256', secret).update(body).digest());
  return body + '.' + sig;
}

function verifyToken(token, secret) {
  if (!token || typeof token !== 'string') return null;
  const idx = token.indexOf('.');
  if (idx <= 0) return null;
  const body = token.slice(0, idx);
  const sig = token.slice(idx + 1);
  const expect = b64url(crypto.createHmac('sha256', secret).update(body).digest());
  const a = Buffer.from(sig);
  const b = Buffer.from(expect);
  if (a.length !== b.length || !crypto.timingSafeEqual(a, b)) return null;
  try {
    const json = Buffer.from(body.replace(/-/g, '+').replace(/_/g, '/'), 'base64').toString('utf8');
    const payload = JSON.parse(json);
    if (!payload || !payload.uid || !payload.exp || payload.exp < Date.now()) return null;
    return payload;
  } catch (e) {
    return null;
  }
}

function hashPassword(password, salt) {
  return crypto.pbkdf2Sync(password, salt, 120000, 32, 'sha256').toString('hex');
}

function escapeHtml(s) {
  return String(s == null ? '' : s)
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;')
    .replace(/'/g, '&#39;');
}

function parseQuery(qs) {
  const out = {};
  String(qs || '')
    .replace(/^\?/, '')
    .split('&')
    .forEach((pair) => {
      if (!pair) return;
      const i = pair.indexOf('=');
      const k = decodeURIComponent((i < 0 ? pair : pair.slice(0, i)).replace(/\+/g, ' '));
      const v = i < 0 ? '' : decodeURIComponent(pair.slice(i + 1).replace(/\+/g, ' '));
      if (k) out[k] = v;
    });
  return out;
}

function normalizeHeaders(headers) {
  const out = {};
  Object.keys(headers || {}).forEach((k) => {
    out[String(k).toLowerCase()] = headers[k];
  });
  return out;
}

function normalizeEvent(event) {
  const ev = event || {};
  const method = String(ev.httpMethod || ev.method || 'GET').toUpperCase();
  const rawPath = String(ev.path || '/');
  const markers = ['/auth/', '/sync/', '/account/', '/health'];
  let route = rawPath;
  if (rawPath.endsWith('/health')) {
    route = '/health';
  } else {
    for (const marker of markers) {
      const idx = rawPath.indexOf(marker);
      if (idx >= 0) {
        route = rawPath.slice(idx);
        break;
      }
    }
  }
  const query = ev.queryStringParameters && Object.keys(ev.queryStringParameters).length
    ? ev.queryStringParameters
    : parseQuery(ev.queryString || (rawPath.includes('?') ? rawPath.slice(rawPath.indexOf('?') + 1) : ''));
  let body = ev.body;
  if (typeof body === 'string') {
    if (ev.isBase64Encoded) body = Buffer.from(body, 'base64').toString('utf8');
    try {
      body = body ? JSON.parse(body) : {};
    } catch (e) {
      body = {};
    }
  }
  if (!body || typeof body !== 'object' || Array.isArray(body)) body = {};
  return { method, route, query, body, headers: normalizeHeaders(ev.headers) };
}

const CORS_HEADERS = {
  'access-control-allow-origin': '*',
  'access-control-allow-headers': 'content-type, authorization',
  'access-control-allow-methods': 'GET, POST, OPTIONS',
  'access-control-max-age': '600',
};

function json(statusCode, obj) {
  return {
    statusCode,
    headers: Object.assign({ 'content-type': 'application/json; charset=utf-8' }, CORS_HEADERS),
    body: JSON.stringify(obj),
  };
}

function html(statusCode, body) {
  return {
    statusCode,
    headers: Object.assign({ 'content-type': 'text/html; charset=utf-8' }, CORS_HEADERS),
    body,
  };
}

function redirect(location) {
  return { statusCode: 302, headers: Object.assign({ location }, CORS_HEADERS), body: '' };
}

function resultPage(ok, title, message) {
  return `<!DOCTYPE html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>${escapeHtml(title)}</title>
<style>
body{margin:0;padding:40px 20px;background:#F6F1E7;color:#2B2B2B;font-family:-apple-system,BlinkMacSystemFont,"PingFang SC","Microsoft YaHei",sans-serif;display:flex;justify-content:center;}
.card{max-width:460px;width:100%;background:#fff;border:1px solid #E4DCCB;border-radius:18px;padding:32px 28px;text-align:center;}
.badge{width:64px;height:64px;border-radius:50%;margin:0 auto 18px;display:flex;align-items:center;justify-content:center;font-size:32px;color:#fff;background:${ok ? '#E8912D' : '#C0392B'};}
h1{font-size:20px;margin:0 0 10px;}p{font-size:14px;line-height:1.7;color:#6B6456;margin:0;}
</style></head>
<body><div class="card"><div class="badge">${ok ? '✓' : '!'}</div><h1>${escapeHtml(title)}</h1><p>${escapeHtml(message)}</p></div></body></html>`;
}

function createApp({ store, config, fetchImpl }) {
  const secret = config.authSecret;
  const fetchFn = fetchImpl || (typeof fetch === 'function' ? fetch : null);

  function providerFlags() {
    return {
      email: true,
      qq: !!(config.qq && config.qq.appId && config.qq.appKey),
      wechat: !!(config.wechat && config.wechat.appId && config.wechat.appSecret),
    };
  }

  function issueToken(user) {
    const now = Date.now();
    return signToken(
      {
        uid: user.uid,
        provider: user.provider,
        name: user.nickname || user.email || '',
        iat: now,
        exp: now + TOKEN_TTL_MS,
      },
      secret
    );
  }

  function authUser(req) {
    const header = req.headers['authorization'] || '';
    const m = /^Bearer\s+(.+)$/i.exec(String(header));
    if (!m) return null;
    return verifyToken(m[1].trim(), secret);
  }

  function userView(user) {
    return { uid: user.uid, provider: user.provider, name: user.nickname || user.email || '' };
  }

  async function fetchJson(url) {
    if (!fetchFn) throw new Error('当前运行环境不支持 fetch');
    const res = await fetchFn(url);
    const text = await res.text();
    let data = null;
    try {
      data = JSON.parse(text);
    } catch (e) {
      const m = /callback\(\s*(\{[\s\S]*\})\s*\);?/.exec(text);
      if (m) {
        try {
          data = JSON.parse(m[1]);
        } catch (e2) {
          data = null;
        }
      }
    }
    if (!data) throw new Error('上游返回无法解析');
    return data;
  }

  async function upsertOAuthUser(provider, openid, unionid, nickname) {
    let user = await store.findUserByProvider(provider, openid);
    if (!user) {
      user = {
        uid: 'u' + randomHex(10),
        provider,
        openid,
        unionid: unionid || '',
        email: '',
        nickname: nickname || '',
        createdAt: Date.now(),
      };
      await store.createUser(user);
    }
    return user;
  }

  async function approveDevice(userCode, user) {
    if (!userCode) return false;
    return store.approveDeviceCode(userCode, user.uid, user.provider);
  }

  async function syncState(uid, sinceMs) {
    const words = await store.getWords(uid, sinceMs || 0);
    const settings = await store.getSettings(uid);
    return {
      words: words.map((w) => ({ word: w.word, count: w.count, updatedAt: w.updatedAt })),
      settings: settings
        ? { level: settings.level, smart: !!settings.smart, updatedAt: settings.updatedAt }
        : null,
      serverTime: Date.now(),
    };
  }

  // ------------------------------------------------------------------ routes

  async function route(req) {
    const { method, route: r, query, body } = req;

    if (method === 'GET' && r === '/health') {
      return json(200, { ok: true, service: 'chabuduo-ime-cloud', time: Date.now(), providers: providerFlags() });
    }

    if (method === 'GET' && r === '/auth/providers') {
      return json(200, providerFlags());
    }

    // ---------- 设备码登录 ----------

    if (method === 'POST' && r === '/auth/device/start') {
      const now = Date.now();
      const deviceCode = randomHex(16);
      const userCode = makeUserCode();
      await store.createDeviceCode({
        deviceCode,
        userCode,
        status: 'pending',
        uid: '',
        provider: '',
        createdAt: now,
        expiresAt: now + DEVICE_TTL_MS,
      });
      const verifyUrl = `${config.loginBase}/login.html?code=${encodeURIComponent(userCode)}`;
      return json(200, { deviceCode, userCode, verifyUrl, interval: 3, expiresIn: Math.floor(DEVICE_TTL_MS / 1000) });
    }

    if (method === 'POST' && r === '/auth/device/token') {
      const deviceCode = String(body.deviceCode || '');
      const dc = deviceCode ? await store.getDeviceCode(deviceCode) : null;
      if (!dc) return json(400, { error: 'invalid_device_code' });
      if (dc.expiresAt && dc.expiresAt < Date.now()) return json(410, { error: 'expired' });
      if (dc.status !== 'approved' || !dc.uid) return json(400, { error: 'authorization_pending' });
      const user = await store.getUser(dc.uid);
      if (!user) return json(410, { error: 'expired' });
      const settings = await store.getSettings(dc.uid);
      return json(
        200,
        Object.assign(
          { token: issueToken(user) },
          userView(user),
          {
            settings: settings
              ? { level: settings.level, smart: !!settings.smart, updatedAt: settings.updatedAt }
              : null,
          }
        )
      );
    }

    if (method === 'POST' && r === '/auth/device/approve') {
      const me = authUser(req);
      if (!me) return json(401, { error: 'unauthorized' });
      const userCode = normalizeUserCode(body.userCode || '');
      const dc = await store.findDeviceByUserCode(userCode);
      if (!dc) return json(404, { error: 'invalid_code' });
      if (dc.expiresAt && dc.expiresAt < Date.now()) return json(410, { error: 'expired' });
      await store.approveDeviceCode(userCode, me.uid, me.provider);
      return json(200, { ok: true });
    }

    // ---------- 邮箱 + 密码 ----------

    if (method === 'POST' && r === '/auth/email/register') {
      const email = String(body.email || '').trim().toLowerCase();
      const password = String(body.password || '');
      if (!/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(email) || email.length > 120) {
        return json(400, { error: 'invalid_email' });
      }
      if (password.length < 6 || password.length > 72) {
        return json(400, { error: 'invalid_password' });
      }
      const exists = await store.findUserByEmail(email);
      if (exists) return json(409, { error: 'email_taken' });
      const salt = randomHex(16);
      const user = {
        uid: 'u' + randomHex(10),
        provider: 'email',
        openid: '',
        unionid: '',
        email,
        nickname: email.split('@')[0].slice(0, 24),
        salt,
        passwordHash: hashPassword(password, salt),
        createdAt: Date.now(),
      };
      await store.createUser(user);
      return json(200, Object.assign({ token: issueToken(user) }, userView(user), { settings: null }));
    }

    if (method === 'POST' && r === '/auth/email/login') {
      const email = String(body.email || '').trim().toLowerCase();
      const password = String(body.password || '');
      const user = await store.findUserByEmail(email);
      if (!user || !user.salt || !user.passwordHash) return json(401, { error: 'invalid_credentials' });
      const hash = hashPassword(password, user.salt);
      const a = Buffer.from(hash);
      const b = Buffer.from(user.passwordHash);
      if (a.length !== b.length || !crypto.timingSafeEqual(a, b)) {
        return json(401, { error: 'invalid_credentials' });
      }
      const settings = await store.getSettings(user.uid);
      return json(
        200,
        Object.assign(
          { token: issueToken(user) },
          userView(user),
          {
            settings: settings
              ? { level: settings.level, smart: !!settings.smart, updatedAt: settings.updatedAt }
              : null,
          }
        )
      );
    }

    if (method === 'GET' && r === '/auth/me') {
      const me = authUser(req);
      if (!me) return json(401, { error: 'unauthorized' });
      const user = await store.getUser(me.uid);
      if (!user) return json(401, { error: 'unauthorized' });
      return json(200, userView(user));
    }

    // ---------- QQ 互联（网站应用 OAuth） ----------

    if (method === 'GET' && r === '/auth/oauth/qq/start') {
      const cfg = config.qq || {};
      if (!cfg.appId || !cfg.appKey) {
        return json(503, { error: 'provider_not_configured', message: 'QQ 登录尚未配置（缺少 QQ_APP_ID / QQ_APP_KEY）' });
      }
      const userCode = normalizeUserCode(query.code || '');
      const redirectUri = `${config.publicBase}/auth/oauth/qq/callback`;
      const url =
        'https://graph.qq.com/oauth2.0/authorize?response_type=code' +
        '&client_id=' + encodeURIComponent(cfg.appId) +
        '&redirect_uri=' + encodeURIComponent(redirectUri) +
        '&state=' + encodeURIComponent(userCode) +
        '&scope=get_user_info';
      return redirect(url);
    }

    if (method === 'GET' && r === '/auth/oauth/qq/callback') {
      const cfg = config.qq || {};
      const code = query.code || '';
      const userCode = normalizeUserCode(query.state || '');
      try {
        if (!cfg.appId || !cfg.appKey) throw new Error('QQ 登录尚未配置');
        if (!code) throw new Error('缺少授权码 code');
        const redirectUri = `${config.publicBase}/auth/oauth/qq/callback`;
        const tokenRes = await fetchJson(
          'https://graph.qq.com/oauth2.0/token?grant_type=authorization_code' +
            '&client_id=' + encodeURIComponent(cfg.appId) +
            '&client_secret=' + encodeURIComponent(cfg.appKey) +
            '&code=' + encodeURIComponent(code) +
            '&redirect_uri=' + encodeURIComponent(redirectUri) +
            '&fmt=json'
        );
        const accessToken = tokenRes.access_token;
        if (!accessToken) throw new Error('QQ 换取 access_token 失败');
        const me = await fetchJson(
          'https://graph.qq.com/oauth2.0/me?access_token=' + encodeURIComponent(accessToken) + '&fmt=json'
        );
        const openid = me.openid;
        if (!openid) throw new Error('QQ 获取 openid 失败');
        let nickname = 'QQ 用户';
        try {
          const info = await fetchJson(
            'https://graph.qq.com/user/get_user_info?access_token=' + encodeURIComponent(accessToken) +
              '&oauth_consumer_key=' + encodeURIComponent(cfg.appId) +
              '&openid=' + encodeURIComponent(openid)
          );
          if (info && info.nickname) nickname = String(info.nickname).slice(0, 32);
        } catch (e) {
          // 昵称拿不到不影响登录
        }
        const user = await upsertOAuthUser('qq', openid, me.unionid || '', nickname);
        const approved = await approveDevice(userCode, user);
        return html(
          200,
          resultPage(
            true,
            'QQ 登录成功',
            approved
              ? `已登录：${nickname}。请返回「差不多输入法」，App 会自动完成登录。`
              : `已登录：${nickname}。但本次登录请求已过期，请回到 App 重新发起登录。`
          )
        );
      } catch (e) {
        return html(200, resultPage(false, 'QQ 登录未完成', String((e && e.message) || e)));
      }
    }

    // ---------- 微信开放平台（网站应用扫码登录，需企业/个体工商户资质） ----------

    if (method === 'GET' && r === '/auth/oauth/wechat/start') {
      const cfg = config.wechat || {};
      if (!cfg.appId || !cfg.appSecret) {
        return json(503, {
          error: 'provider_not_configured',
          message: '微信登录尚未配置（需要企业/个体工商户资质开通微信开放平台网站应用，并填写 WECHAT_APP_ID / WECHAT_APP_SECRET）',
        });
      }
      const userCode = normalizeUserCode(query.code || '');
      const redirectUri = `${config.publicBase}/auth/oauth/wechat/callback`;
      const url =
        'https://open.weixin.qq.com/connect/qrconnect?appid=' + encodeURIComponent(cfg.appId) +
        '&redirect_uri=' + encodeURIComponent(redirectUri) +
        '&response_type=code&scope=snsapi_login' +
        '&state=' + encodeURIComponent(userCode) +
        '#wechat_redirect';
      return redirect(url);
    }

    if (method === 'GET' && r === '/auth/oauth/wechat/callback') {
      const cfg = config.wechat || {};
      const code = query.code || '';
      const userCode = normalizeUserCode(query.state || '');
      try {
        if (!cfg.appId || !cfg.appSecret) throw new Error('微信登录尚未配置');
        if (!code) throw new Error('缺少授权码 code');
        const tokenRes = await fetchJson(
          'https://api.weixin.qq.com/sns/oauth2/access_token?appid=' + encodeURIComponent(cfg.appId) +
            '&secret=' + encodeURIComponent(cfg.appSecret) +
            '&code=' + encodeURIComponent(code) +
            '&grant_type=authorization_code'
        );
        const accessToken = tokenRes.access_token;
        const openid = tokenRes.openid;
        if (!accessToken || !openid) throw new Error('微信换取 access_token 失败：' + (tokenRes.errmsg || '未知错误'));
        let nickname = '微信用户';
        try {
          const info = await fetchJson(
            'https://api.weixin.qq.com/sns/userinfo?access_token=' + encodeURIComponent(accessToken) +
              '&openid=' + encodeURIComponent(openid)
          );
          if (info && info.nickname) nickname = String(info.nickname).slice(0, 32);
        } catch (e) {
          // 昵称拿不到不影响登录
        }
        const user = await upsertOAuthUser('wechat', openid, tokenRes.unionid || '', nickname);
        const approved = await approveDevice(userCode, user);
        return html(
          200,
          resultPage(
            true,
            '微信登录成功',
            approved
              ? `已登录：${nickname}。请返回「差不多输入法」，App 会自动完成登录。`
              : `已登录：${nickname}。但本次登录请求已过期，请回到 App 重新发起登录。`
          )
        );
      } catch (e) {
        return html(200, resultPage(false, '微信登录未完成', String((e && e.message) || e)));
      }
    }

    // ---------- 同步 ----------

    if (method === 'POST' && r === '/sync/push') {
      const me = authUser(req);
      if (!me) return json(401, { error: 'unauthorized' });
      const now = Date.now();
      const deltas = body.deltas && typeof body.deltas === 'object' && !Array.isArray(body.deltas) ? body.deltas : {};
      let applied = 0;
      for (const word of Object.keys(deltas)) {
        if (applied >= 200) break;
        const delta = Number(deltas[word]);
        if (typeof word !== 'string' || word.length < 1 || word.length > 8) continue;
        if (!Number.isFinite(delta) || delta <= 0 || delta > 1000) continue;
        await store.incWord(me.uid, word, Math.floor(delta), now);
        applied++;
      }
      const s = body.settings;
      if (s && typeof s === 'object') {
        const level = Number(s.level);
        const smart = s.smart;
        if (Number.isFinite(level) && level >= 1 && level <= 3 && typeof smart === 'boolean') {
          await store.setSettings(me.uid, { level: Math.floor(level), smart, updatedAt: now });
        }
      }
      return json(200, await syncState(me.uid, 0));
    }

    if (method === 'GET' && r === '/sync/pull') {
      const me = authUser(req);
      if (!me) return json(401, { error: 'unauthorized' });
      const since = Number(query.since || 0);
      return json(200, await syncState(me.uid, Number.isFinite(since) && since > 0 ? since : 0));
    }

    if (method === 'POST' && r === '/account/delete') {
      const me = authUser(req);
      if (!me) return json(401, { error: 'unauthorized' });
      await store.deleteUserData(me.uid);
      return json(200, { ok: true });
    }

    return json(404, { error: 'not_found', path: r });
  }

  async function handle(rawEvent) {
    const req = normalizeEvent(rawEvent);
    if (req.method === 'OPTIONS') {
      return { statusCode: 204, headers: CORS_HEADERS, body: '' };
    }
    try {
      return await route(req);
    } catch (err) {
      return json(500, { error: 'server_error', message: String((err && err.message) || err) });
    }
  }

  return { handle };
}

module.exports = { createApp };
