'use strict';

/**
 * Windows 云同步端到端联调：
 *   直接复用 CloudBase 云函数逻辑 + 内存存储起本地 HTTP 服务，
 *   驱动真实 chabuduo-login.exe 完成设备码登录、推送、拉取、设置同步、注销与删除。
 * 用法：node windows/test/e2e_test.js
 */
const fs = require('fs');
const http = require('http');
const path = require('path');
const { spawn, spawnSync } = require('child_process');
const { URL } = require('url');

const ROOT = path.resolve(__dirname, '..', '..');
const apiDir = path.join(ROOT, 'cloudbase', 'functions', 'api');
const LOGIN_EXE = path.join(ROOT, 'windows', 'build', 'chabuduo-login.exe');
const { createApp } = require(path.join(apiDir, 'lib', 'app'));
const { createMemoryStore } = require(path.join(apiDir, 'lib', 'memory_store'));

const PORT = 18787;
const BASE = `http://127.0.0.1:${PORT}`;
const API = `${BASE}/api`;
const config = {
  authSecret: 'e2e-test-secret',
  publicBase: API,
  loginBase: `${BASE}/login`,
  qq: { appId: '', appKey: '' },
  wechat: { appId: '', appSecret: '' },
};
const app = createApp({ store: createMemoryStore(), config });

function readBody(req) {
  return new Promise((resolve) => {
    const chunks = [];
    req.on('data', (c) => chunks.push(c));
    req.on('end', () => resolve(Buffer.concat(chunks).toString('utf8')));
  });
}

async function apiCall(method, route, body, token) {
  const headers = { 'content-type': 'application/json' };
  if (token) headers.authorization = `Bearer ${token}`;
  const res = await fetch(`${API}${route}`, { method, headers, body: body ? JSON.stringify(body) : undefined });
  return { status: res.status, json: await res.json() };
}

// 必须异步 spawn：mock 服务与本脚本同进程，spawnSync 会阻塞事件循环导致请求超时
function runLogin(args) {
  return new Promise((resolve) => {
    const r = spawn(LOGIN_EXE, args, { stdio: ['ignore', 'pipe', 'pipe'] });
    let out = '';
    r.stdout.on('data', (d) => (out += d.toString('utf8')));
    r.stderr.on('data', (d) => (out += d.toString('utf8')));
    r.on('close', (status) => resolve({ status, out }));
  });
}

async function main() {
  const server = http.createServer(async (req, res) => {
    const u = new URL(req.url, BASE);
    const bodyStr = await readBody(req);
    const headers = {};
    for (const [k, v] of Object.entries(req.headers)) headers[k.toLowerCase()] = v;
    const result = await app.handle({
      httpMethod: req.method,
      path: u.pathname,
      queryStringParameters: Object.fromEntries(u.searchParams.entries()),
      headers,
      body: bodyStr,
      isBase64Encoded: false,
    });
    let body = result.body || '';
    if (u.pathname.endsWith('/auth/device/start') && result.statusCode === 200) {
      const j = JSON.parse(body);
      j.verifyUrl = `${BASE}/login?code=${encodeURIComponent(j.deviceCode)}`;
      body = JSON.stringify(j);
    }
    res.writeHead(result.statusCode || 200, { 'content-type': 'application/json; charset=utf-8' });
    res.end(body);
  });
  await new Promise((resolve) => server.listen(PORT, '127.0.0.1', resolve));

  let checks = 0;
  function assert(cond, msg) {
    checks++;
    if (!cond) throw new Error('ASSERT FAILED: ' + msg);
    console.log('  ok:', msg);
  }

  try {
    // 先清理测试机上可能残留的测试账号状态
    runLogin(['logout']);

    console.log('[1] 设置服务器地址');
    let r = await runLogin(['server', API]);
    assert(r.status === 0 && r.out.includes('云服务地址已设置'), 'server 命令成功');

    console.log('[2] 注册邮箱账号，取得 token 用于授权设备码');
    const reg = await apiCall('POST', '/auth/email/register', {
      email: 'win-e2e@example.com',
      password: 'test-password-123',
    });
    assert(reg.status === 200 && !!reg.json.token, '邮箱注册成功');
    const userToken = reg.json.token;

    console.log('[3] 运行 chabuduo-login.exe login，监听授权码并自动授权');
    const login = spawn(LOGIN_EXE, ['login', '--no-browser'], { stdio: ['ignore', 'pipe', 'pipe'] });
    let loginOut = '';
    let approved = false;
    let approveStatus = 0;
    const approvedPromise = new Promise((resolve) => {
      login.stdout.on('data', async (d) => {
        loginOut += d.toString('utf8');
        const m = loginOut.match(/授权码：([A-Z0-9-]+)/);
        if (m && !approved) {
          approved = true;
          const approve = await apiCall('POST', '/auth/device/approve', { userCode: m[1] }, userToken);
          approveStatus = approve.status;
          resolve();
        }
      });
    });
    login.stderr.on('data', (d) => (loginOut += d.toString('utf8')));
    const closePromise = new Promise((resolve) => login.on('close', resolve));
    await approvedPromise;
    const loginCode = await closePromise;
    assert(approveStatus === 200, 'device/approve 成功');
    assert(loginCode === 0 && loginOut.includes('登录成功'), '设备码登录成功');

    r = await runLogin(['status']);
    assert(r.out.includes('云同步：已开启'), 'status 显示云同步已开启');
    assert(r.out.includes('邮箱'), 'status 显示邮箱登录方式');

    console.log('[5] 设置档位并同步到云端');
    r = await runLogin(['level', '2']);
    assert(r.status === 0, 'level 命令成功');
    r = await runLogin(['smart', '0']);
    assert(r.status === 0, 'smart 命令成功');
    r = await runLogin(['sync']);
    assert(r.status === 0 && !r.out.includes('同步报错'), 'sync 无报错');

    const pulled = await apiCall('GET', '/sync/pull', null, userToken);
    assert(pulled.status === 200 && pulled.json.settings && pulled.json.settings.level === 2 &&
           pulled.json.settings.smart === false, '云端已保存 level=2 / smart=false');

    console.log('[5.5] 模拟词频增量并推送（只同步词 + 次数）');
    const stateDir = path.join(process.env.LOCALAPPDATA || '.', 'ChabuduoIME');
    fs.mkdirSync(stateDir, { recursive: true });
    fs.writeFileSync(path.join(stateDir, 'state.json'),
                     JSON.stringify({ freq: { '收到': 3 }, pending: { '收到': 3 } }), 'utf8');
    r = await runLogin(['sync']);
    assert(r.status === 0 && !r.out.includes('同步报错'), '词频同步无报错');
    const pulled2 = await apiCall('GET', '/sync/pull', null, userToken);
    const w = (pulled2.json.words || []).find((x) => x.word === '收到');
    assert(w && w.count === 3, '云端词频已保存 收到=3');
    const after = JSON.parse(fs.readFileSync(path.join(stateDir, 'state.json'), 'utf8'));
    assert(Object.keys(after.pending || {}).length === 0, '推送成功后待推送增量已清空');
    fs.unlinkSync(path.join(stateDir, 'state.json'));

    console.log('[6] 从云端删除账号与数据');
    r = await runLogin(['delete']);
    assert(r.status === 0 && r.out.includes('已删除'), 'delete 命令成功');
    r = await runLogin(['status']);
    assert(r.out.includes('未登录'), 'delete 后本地登录态已清除');

    console.log(`\nALL PASSED: ${checks} checks`);
  } finally {
    server.close();
  }
}

main().catch((e) => {
  console.error(e);
  process.exit(1);
});
