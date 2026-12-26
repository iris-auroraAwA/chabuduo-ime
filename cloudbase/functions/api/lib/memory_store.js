'use strict';

/** 内存版存储：仅用于本地测试云函数逻辑，接口与 cloud_store.js 保持一致。 */
function createMemoryStore() {
  const deviceCodes = new Map();
  const users = new Map();
  const words = new Map();
  const settings = new Map();

  return {
    async createDeviceCode(dc) {
      deviceCodes.set(dc.deviceCode, Object.assign({}, dc));
    },
    async getDeviceCode(deviceCode) {
      const d = deviceCodes.get(deviceCode);
      return d ? Object.assign({}, d) : null;
    },
    async findDeviceByUserCode(userCode) {
      for (const d of deviceCodes.values()) {
        if (d.userCode === userCode && d.status === 'pending') return Object.assign({}, d);
      }
      return null;
    },
    async approveDeviceCode(userCode, uid, provider) {
      let ok = false;
      for (const d of deviceCodes.values()) {
        if (d.userCode === userCode && d.status === 'pending') {
          d.status = 'approved';
          d.uid = uid;
          d.provider = provider;
          ok = true;
        }
      }
      return ok;
    },

    async createUser(user) {
      users.set(user.uid, Object.assign({}, user));
    },
    async findUserByProvider(provider, openid) {
      for (const u of users.values()) {
        if (u.provider === provider && u.openid === openid) return Object.assign({}, u);
      }
      return null;
    },
    async findUserByEmail(email) {
      for (const u of users.values()) {
        if (u.email === email) return Object.assign({}, u);
      }
      return null;
    },
    async getUser(uid) {
      const u = users.get(uid);
      return u ? Object.assign({}, u) : null;
    },

    async getWords(uid, since) {
      const out = [];
      for (const w of words.values()) {
        if (w.uid === uid && (!since || w.updatedAt >= since)) out.push(Object.assign({}, w));
      }
      out.sort((a, b) => a.updatedAt - b.updatedAt);
      return out;
    },
    async incWord(uid, word, delta, now) {
      const key = uid + '\u0000' + word;
      const cur = words.get(key);
      if (cur) {
        cur.count += delta;
        cur.updatedAt = now;
        return cur.count;
      }
      words.set(key, { uid, word, count: delta, updatedAt: now });
      return delta;
    },

    async getSettings(uid) {
      const s = settings.get(uid);
      return s ? Object.assign({}, s) : null;
    },
    async setSettings(uid, s) {
      settings.set(uid, Object.assign({ uid }, s));
    },

    async deleteUserData(uid) {
      users.delete(uid);
      settings.delete(uid);
      for (const [key, w] of Array.from(words.entries())) {
        if (w.uid === uid) words.delete(key);
      }
    },
  };
}

module.exports = { createMemoryStore };
