'use strict';

const cloud = require('@cloudbase/node-sdk');
const { createApp } = require('./lib/app');
const { createCloudStore } = require('./lib/cloud_store');

const app = cloud.init({ env: cloud.SYMBOL_CURRENT_ENV });
const store = createCloudStore(app.database());

function readConfig() {
  const trim = (s) => String(s || '').replace(/\/+$/, '');
  return {
    authSecret: process.env.AUTH_SECRET || '',
    publicBase: trim(process.env.PUBLIC_BASE),
    loginBase: trim(process.env.LOGIN_BASE),
    qq: {
      appId: process.env.QQ_APP_ID || '',
      appKey: process.env.QQ_APP_KEY || '',
    },
    wechat: {
      appId: process.env.WECHAT_APP_ID || '',
      appSecret: process.env.WECHAT_APP_SECRET || '',
    },
  };
}

exports.main = async (event) => {
  const config = readConfig();
  if (!config.authSecret) {
    return {
      statusCode: 500,
      headers: { 'content-type': 'application/json; charset=utf-8' },
      body: JSON.stringify({ error: 'server_not_configured', message: '云函数缺少环境变量 AUTH_SECRET' }),
    };
  }
  if (!config.publicBase || !config.loginBase) {
    return {
      statusCode: 500,
      headers: { 'content-type': 'application/json; charset=utf-8' },
      body: JSON.stringify({ error: 'server_not_configured', message: '云函数缺少环境变量 PUBLIC_BASE / LOGIN_BASE' }),
    };
  }
  const handler = createApp({ store, config });
  return handler.handle(event);
};
