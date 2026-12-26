'use strict';

/**
 * CloudBase 文档数据库适配器（@cloudbase/node-sdk）。
 * 集合（建议在控制台把权限设为「所有用户不可读写」，只允许云函数访问）：
 *   cd_device_codes  cd_users  cd_user_words  cd_user_settings
 */
function createCloudStore(db) {
  const _ = db.command;
  const deviceCol = () => db.collection('cd_device_codes');
  const usersCol = () => db.collection('cd_users');
  const wordsCol = () => db.collection('cd_user_words');
  const settingsCol = () => db.collection('cd_user_settings');

  function first(res) {
    const data = res && res.data;
    if (!data) return null;
    return Array.isArray(data) ? data[0] || null : data;
  }

  function wordId(uid, word) {
    return uid + '_' + Buffer.from(word, 'utf8').toString('hex');
  }

  return {
    async createDeviceCode(dc) {
      await deviceCol()
        .doc(dc.deviceCode)
        .set({
          userCode: dc.userCode,
          status: dc.status,
          uid: dc.uid || '',
          provider: dc.provider || '',
          createdAt: dc.createdAt,
          expiresAt: dc.expiresAt,
        });
    },

    async getDeviceCode(deviceCode) {
      try {
        return first(await deviceCol().doc(deviceCode).get());
      } catch (e) {
        return null;
      }
    },

    async findDeviceByUserCode(userCode) {
      const res = await deviceCol().where({ userCode, status: 'pending' }).limit(1).get();
      return first(res);
    },

    async approveDeviceCode(userCode, uid, provider) {
      const res = await deviceCol()
        .where({ userCode, status: 'pending' })
        .update({ status: 'approved', uid, provider });
      return !!(res && res.updated > 0);
    },

    async createUser(user) {
      await usersCol().doc(user.uid).set(user);
    },

    async findUserByProvider(provider, openid) {
      const res = await usersCol().where({ provider, openid }).limit(1).get();
      return first(res);
    },

    async findUserByEmail(email) {
      const res = await usersCol().where({ email }).limit(1).get();
      return first(res);
    },

    async getUser(uid) {
      try {
        return first(await usersCol().doc(uid).get());
      } catch (e) {
        return null;
      }
    },

    async getWords(uid, since) {
      const where = since ? { uid, updatedAt: _.gte(since) } : { uid };
      const out = [];
      const pageSize = 1000;
      for (let skip = 0; skip < 20000; skip += pageSize) {
        const res = await wordsCol().where(where).orderBy('updatedAt', 'asc').skip(skip).limit(pageSize).get();
        const rows = (res && res.data) || [];
        for (const row of rows) out.push(row);
        if (rows.length < pageSize) break;
      }
      return out;
    },

    async incWord(uid, word, delta, now) {
      const id = wordId(uid, word);
      let existing = null;
      try {
        existing = first(await wordsCol().doc(id).get());
      } catch (e) {
        existing = null;
      }
      if (!existing) {
        await wordsCol().doc(id).set({ uid, word, count: delta, updatedAt: now });
        return delta;
      }
      const next = (existing.count || 0) + delta;
      await wordsCol().doc(id).update({ count: _.inc(delta), updatedAt: now });
      return next;
    },

    async getSettings(uid) {
      try {
        return first(await settingsCol().doc(uid).get());
      } catch (e) {
        return null;
      }
    },

    async setSettings(uid, s) {
      await settingsCol().doc(uid).set({ uid, level: s.level, smart: !!s.smart, updatedAt: s.updatedAt });
    },

    async deleteUserData(uid) {
      await wordsCol().where({ uid }).remove();
      try {
        await settingsCol().doc(uid).remove();
      } catch (e) {
        // 不存在时忽略
      }
      try {
        await usersCol().doc(uid).remove();
      } catch (e) {
        // 不存在时忽略
      }
    },
  };
}

module.exports = { createCloudStore };
