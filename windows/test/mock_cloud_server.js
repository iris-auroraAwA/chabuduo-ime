'use strict';

/**
 * 本地开发/联调用 HTTP 服务：直接复用 CloudBase 云函数核心逻辑 + 内存存储。
 * 用法：node windows/test/mock_cloud_server.js [port]
 * 然后在 Windows 上：chabuduo-login.exe server http://127.0.0.1:8787/api
 */
const http = require('http');
const path = require('path');
const { URL } = require('url');

const apiDir = path.resolve(__dirname, '..', '..', 'cloudbase', 'functions', 'api');
const { createApp } = require(path.join(apiDir, 'lib', 'app'));
const { createMemoryStore } = require(path.join(apiDir, 'lib', 'memory_store'));

const PORT = Number(process.argv[2] || 8787);
const BASE = `http://127.0.0.1:${PORT}`;
const config = {
  authSecret: 'local-dev-secret-for-chabuduo-test',
  publicBase: `${BASE}/api`,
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

const server = http.createServer(async (req, res) => {
  const u = new URL(req.url, BASE);
  const bodyStr = await readBody(req);
  const headers = {};
  for (const [k, v] of Object.entries(req.headers)) headers[k.toLowerCase()] = v;

  const event = {
    httpMethod: req.method,
    path: u.pathname,
    queryStringParameters: Object.fromEntries(u.searchParams.entries()),
    headers,
    body: bodyStr,
    isBase64Encoded: false,
  };

  // 本地联调：设备码 start 返回的 verifyUrl 指向本机提示页，用 /auth/device/approve 完成授权
  const result = await app.handle(event);
  let body = result.body || '';
  if (u.pathname.endsWith('/auth/device/start') && result.statusCode === 200) {
    try {
      const j = JSON.parse(body);
      j.verifyUrl = `${BASE}/login?code=${encodeURIComponent(j.deviceCode)}`;
      body = JSON.stringify(j);
    } catch (_) {}
  }
  res.writeHead(result.statusCode || 200, {
    'content-type': 'application/json; charset=utf-8',
    'access-control-allow-origin': '*',
  });
  res.end(body);
});

server.listen(PORT, '127.0.0.1', () => {
  console.log(`mock cloud server on ${BASE}/api  (login page ${BASE}/login)`);
});
