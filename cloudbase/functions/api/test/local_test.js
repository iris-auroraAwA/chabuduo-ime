'use strict';

const assert = require('assert');
const { createApp } = require('../lib/app');
const { createMemoryStore } = require('../lib/memory_store');

const config = {
  authSecret: 'unit-test-secret',
  publicBase: 'https://api.example.com/api',
  loginBase: 'https://login.example.com',
  qq: { appId: 'qq-app-id', appKey: 'qq-app-key' },
  wechat: { appId: '', appSecret: '' },
};

const fetchImpl = async (url) => {
  const respond = (obj) => ({ text: async () => JSON.stringify(obj) });
  if (url.includes('graph.qq.com/oauth2.0/token')) return respond({ access_token: 'qq-at', expires_in: 7776000 });
  if (url.includes('graph.qq.com/oauth2.0/me')) return respond({ openid: 'QQ-OPENID-1', client_id: 'qq-app-id' });
  if (url.includes('graph.qq.com/user/get_user_info')) return respond({ ret: 0, nickname: '差不多网友' });
  throw new Error('unexpected fetch: ' + url);
};

const store = createMemoryStore();
const app = createApp({ store, config, fetchImpl });

async function call(method, path, opts) {
  const o = opts || {};
  const res = await app.handle({
    httpMethod: method,
    path: '/api' + path,
    headers: o.token ? { Authorization: 'Bearer ' + o.token } : {},
    queryStringParameters: o.query || {},
    body: o.body === undefined ? '' : JSON.stringify(o.body),
    isBase64Encoded: false,
  });
  let json = null;
  try {
    json = JSON.parse(res.body);
  } catch (e) {
    json = null;
  }
  return { status: res.statusCode, headers: res.headers, json, body: res.body };
}

(async () => {
  let passed = 0;
  const check = (cond, msg) => {
    assert.ok(cond, msg);
    passed++;
    console.log('  ok -', msg);
  };

  console.log('[1] health / providers');
  let r = await call('GET', '/health');
  check(r.status === 200 && r.json.ok === true, 'health 200');
  check(r.json.providers.qq === true && r.json.providers.wechat === false && r.json.providers.email === true, 'providers 标记正确');

  console.log('[2] 设备码 + 邮箱注册/登录 + 授权');
  r = await call('POST', '/auth/device/start', { body: {} });
  const d1 = r.json;
  check(r.status === 200 && !!d1.deviceCode && /^[A-Z0-9]{4}-[A-Z0-9]{4}$/.test(d1.userCode), 'device/start 返回 deviceCode 与 XXXX-XXXX userCode');
  check(d1.verifyUrl === 'https://login.example.com/login.html?code=' + encodeURIComponent(d1.userCode), 'verifyUrl 正确');
  r = await call('POST', '/auth/device/token', { body: { deviceCode: d1.deviceCode } });
  check(r.status === 400 && r.json.error === 'authorization_pending', '未授权时返回 authorization_pending');
  r = await call('POST', '/auth/email/register', { body: { email: 'Test@Example.com', password: 'secret123' } });
  check(r.status === 200 && !!r.json.token && r.json.provider === 'email' && r.json.name === 'test', '邮箱注册成功并返回 token');
  const emailToken = r.json.token;
  r = await call('POST', '/auth/email/register', { body: { email: 'test@example.com', password: 'secret123' } });
  check(r.status === 409, '重复邮箱返回 409');
  r = await call('POST', '/auth/email/login', { body: { email: 'test@example.com', password: 'wrongpass' } });
  check(r.status === 401, '错误密码返回 401');
  r = await call('POST', '/auth/email/login', { body: { email: 'test@example.com', password: 'secret123' } });
  check(r.status === 200 && !!r.json.token, '邮箱登录成功');
  r = await call('POST', '/auth/device/approve', { body: { userCode: d1.userCode.toLowerCase() }, token: emailToken });
  check(r.status === 200 && r.json.ok === true, '邮箱登录后可授权设备码（大小写不敏感）');
  r = await call('POST', '/auth/device/token', { body: { deviceCode: d1.deviceCode } });
  check(r.status === 200 && !!r.json.token && r.json.provider === 'email', '轮询拿到会话 token');
  const token = r.json.token;
  r = await call('GET', '/auth/me', { token });
  check(r.status === 200 && r.json.name === 'test' && !!r.json.uid, '/auth/me 可用');
  const emailUid = r.json.uid;
  r = await call('POST', '/auth/device/approve', { body: { userCode: d1.userCode }, token });
  check(r.status === 404, '已授权过的设备码不能再次授权');

  console.log('[3] 同步 push / pull');
  r = await call('POST', '/sync/push', { token, body: { deltas: { '收到': 3, '可以': 1 }, settings: { level: 2, smart: true } } });
  check(r.status === 200 && r.json.words.length === 2, 'push 写入两个词频');
  let w = {};
  r.json.words.forEach((x) => (w[x.word] = x.count));
  check(w['收到'] === 3 && w['可以'] === 1, '词频计数正确');
  check(r.json.settings && r.json.settings.level === 2 && r.json.settings.smart === true, '设置已保存');
  const t1 = r.json.serverTime;
  await new Promise((res) => setTimeout(res, 15));
  r = await call('POST', '/sync/push', { token, body: { deltas: { '收到': 2, 'bad word!': 1, '好的': -3 } } });
  w = {};
  r.json.words.forEach((x) => (w[x.word] = x.count));
  check(w['收到'] === 5 && w['可以'] === 1, '增量累加正确');
  check(!('bad word!' in w) && !('好的' in w), '非法词 / 非正增量被忽略');
  r = await call('GET', '/sync/pull', { token, query: { since: String(t1 + 1) } });
  check(r.status === 200 && r.json.words.length === 1 && r.json.words[0].word === '收到', 'pull since 只返回变化的词');
  r = await call('GET', '/sync/pull', { token });
  check(r.json.words.length === 2, 'pull 全量返回');
  r = await call('POST', '/sync/push', { body: { deltas: { '收到': 1 } } });
  check(r.status === 401, '未带 token 的 push 返回 401');
  r = await call('POST', '/sync/push', { token: 'abc.def', body: { deltas: { '收到': 1 } } });
  check(r.status === 401, '伪造 token 返回 401');

  console.log('[4] QQ 登录（OAuth + 设备码）');
  r = await call('POST', '/auth/device/start', { body: {} });
  const d2 = r.json;
  r = await call('GET', '/auth/oauth/qq/start', { query: { code: d2.userCode } });
  check(r.status === 302 && r.headers.location.startsWith('https://graph.qq.com/oauth2.0/authorize?'), 'qq/start 302 到 QQ 授权页');
  check(r.headers.location.includes('state=' + encodeURIComponent(d2.userCode)) && r.headers.location.includes('client_id=qq-app-id'), 'state 携带 userCode、client_id 正确');
  check(r.headers.location.includes(encodeURIComponent('https://api.example.com/api/auth/oauth/qq/callback')), 'redirect_uri 指向回调地址');
  r = await call('GET', '/auth/oauth/qq/callback', { query: { code: 'qq-auth-code', state: d2.userCode } });
  check(r.status === 200 && r.body.includes('QQ 登录成功'), 'qq/callback 返回成功页');
  r = await call('POST', '/auth/device/token', { body: { deviceCode: d2.deviceCode } });
  check(r.status === 200 && r.json.provider === 'qq' && r.json.name === '差不多网友' && !!r.json.token, 'QQ 登录后设备码换到 token');
  const qqToken = r.json.token;
  const qqUid = r.json.uid;
  r = await call('GET', '/auth/me', { token: qqToken });
  check(r.status === 200 && r.json.provider === 'qq', 'QQ 用户 /auth/me 正常');
  r = await call('POST', '/auth/device/start', { body: {} });
  const d3 = r.json;
  await call('GET', '/auth/oauth/qq/callback', { query: { code: 'qq-auth-code-2', state: d3.userCode } });
  r = await call('POST', '/auth/device/token', { body: { deviceCode: d3.deviceCode } });
  check(r.json.uid === qqUid, '同一 QQ openid 复用同一 uid');

  console.log('[5] 微信未配置 / 异常 / 注销删除');
  r = await call('GET', '/auth/oauth/wechat/start', { query: { code: 'ABCD-EFGH' } });
  check(r.status === 503 && r.json.error === 'provider_not_configured', '未配置微信时返回 503 provider_not_configured');
  r = await call('POST', '/auth/device/token', { body: { deviceCode: 'not-exist' } });
  check(r.status === 400 && r.json.error === 'invalid_device_code', '不存在的 deviceCode 返回 400');
  r = await call('POST', '/account/delete', { token });
  check(r.status === 200 && r.json.ok === true, '注销并删除云端数据');
  r = await call('GET', '/sync/pull', { token });
  check(r.status === 200 && r.json.words.length === 0 && r.json.settings === null, '删除后数据为空');
  r = await call('GET', '/auth/me', { token });
  check(r.status === 401, '删除后旧 token 失效（用户不存在）');

  console.log('\nALL PASSED: ' + passed + ' checks');
})().catch((e) => {
  console.error('TEST FAILED:', e);
  process.exit(1);
});
