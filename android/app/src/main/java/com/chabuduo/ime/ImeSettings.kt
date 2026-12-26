package com.chabuduo.ime

import android.content.Context

/** 差不多输入法的本地配置与「越用越不懂你」词频记忆，全部存在本机 SharedPreferences 里。 */
class ImeSettings(context: Context) {
    private val prefs = context.applicationContext
        .getSharedPreferences("chabuduo_ime", Context.MODE_PRIVATE)

    /** 1 差不多 / 2 差很多 / 3 完全不像 */
    var level: Int
        get() = prefs.getInt(KEY_LEVEL, 1)
        set(value) = prefs.edit().putInt(KEY_LEVEL, value.coerceIn(1, 3)).apply()

    /** 越用越不懂你：你越常用的词，越容易被改 */
    var smartLearning: Boolean
        get() = prefs.getBoolean(KEY_SMART, true)
        set(value) = prefs.edit().putBoolean(KEY_SMART, value).apply()

    /** 键盘布局：0 全键盘(26键) / 1 九宫格(9键) */
    var keyboardLayout: Int
        get() = prefs.getInt(KEY_LAYOUT, 0)
        set(value) = prefs.edit().putInt(KEY_LAYOUT, value).apply()

    var privacyAgreed: Boolean
        get() = prefs.getBoolean(KEY_PRIVACY, false)
        set(value) = prefs.edit().putBoolean(KEY_PRIVACY, value).apply()

    // ------------------------------------------------------------ 云同步（可选，默认关闭）

    var cloudEnabled: Boolean
        get() = prefs.getBoolean(KEY_CLOUD_ENABLED, false)
        set(value) = prefs.edit().putBoolean(KEY_CLOUD_ENABLED, value).apply()

    var cloudApiBase: String
        get() = prefs.getString(KEY_CLOUD_API, "") ?: ""
        set(value) = prefs.edit().putString(KEY_CLOUD_API, value.trim().trimEnd('/')).apply()

    var cloudToken: String
        get() = prefs.getString(KEY_CLOUD_TOKEN, "") ?: ""
        set(value) = prefs.edit().putString(KEY_CLOUD_TOKEN, value).apply()

    var cloudUid: String
        get() = prefs.getString(KEY_CLOUD_UID, "") ?: ""
        set(value) = prefs.edit().putString(KEY_CLOUD_UID, value).apply()

    var cloudProvider: String
        get() = prefs.getString(KEY_CLOUD_PROVIDER, "") ?: ""
        set(value) = prefs.edit().putString(KEY_CLOUD_PROVIDER, value).apply()

    var cloudName: String
        get() = prefs.getString(KEY_CLOUD_NAME, "") ?: ""
        set(value) = prefs.edit().putString(KEY_CLOUD_NAME, value).apply()

    /** 上次成功同步的本机时间（毫秒） */
    var lastSyncAt: Long
        get() = prefs.getLong(KEY_LAST_SYNC, 0L)
        set(value) = prefs.edit().putLong(KEY_LAST_SYNC, value).apply()

    /** 上次拉取成功时的服务器时间（毫秒），用于增量 since */
    var lastPullAt: Long
        get() = prefs.getLong(KEY_LAST_PULL, 0L)
        set(value) = prefs.edit().putLong(KEY_LAST_PULL, value).apply()

    /** 本地设置是否有尚未推送的修改 */
    var settingsDirty: Boolean
        get() = prefs.getBoolean(KEY_SETTINGS_DIRTY, false)
        set(value) = prefs.edit().putBoolean(KEY_SETTINGS_DIRTY, value).apply()

    /** 已应用到本地的服务器设置版本（服务器 updatedAt 毫秒） */
    var settingsSyncedAt: Long
        get() = prefs.getLong(KEY_SETTINGS_SYNCED_AT, 0L)
        set(value) = prefs.edit().putLong(KEY_SETTINGS_SYNCED_AT, value).apply()

    /** 尚未推送的词频增量（JSON：{词: 增量}） */
    var pendingJson: String
        get() = prefs.getString(KEY_PENDING, "{}") ?: "{}"
        set(value) = prefs.edit().putString(KEY_PENDING, value).apply()

    // ------------------------------------------------------------ 词频

    fun useCount(word: String): Int = prefs.getInt("freq_$word", 0)

    fun setUseCount(word: String, count: Int) {
        prefs.edit().putInt("freq_$word", count.coerceAtLeast(0)).apply()
    }

    fun recordUse(word: String) {
        prefs.edit().putInt("freq_$word", useCount(word) + 1).apply()
    }

    fun learnedWordCount(): Int = prefs.all.keys.count { it.startsWith("freq_") }

    fun resetLearning() {
        val editor = prefs.edit()
        prefs.all.keys.filter { it.startsWith("freq_") }.forEach { editor.remove(it) }
        editor.apply()
    }

    fun clearCloudAccount() {
        prefs.edit()
            .remove(KEY_CLOUD_TOKEN)
            .remove(KEY_CLOUD_UID)
            .remove(KEY_CLOUD_PROVIDER)
            .remove(KEY_CLOUD_NAME)
            .remove(KEY_LAST_SYNC)
            .remove(KEY_LAST_PULL)
            .remove(KEY_SETTINGS_SYNCED_AT)
            .remove(KEY_SETTINGS_DIRTY)
            .putString(KEY_PENDING, "{}")
            .apply()
    }

    companion object {
        private const val KEY_LEVEL = "level"
        private const val KEY_SMART = "smart_learning"
        private const val KEY_LAYOUT = "keyboard_layout"
        private const val KEY_PRIVACY = "privacy_agreed"
        private const val KEY_CLOUD_ENABLED = "cloud_enabled"
        private const val KEY_CLOUD_API = "cloud_api_base"
        private const val KEY_CLOUD_TOKEN = "cloud_token"
        private const val KEY_CLOUD_UID = "cloud_uid"
        private const val KEY_CLOUD_PROVIDER = "cloud_provider"
        private const val KEY_CLOUD_NAME = "cloud_name"
        private const val KEY_LAST_SYNC = "cloud_last_sync_at"
        private const val KEY_LAST_PULL = "cloud_last_pull_at"
        private const val KEY_SETTINGS_DIRTY = "cloud_settings_dirty"
        private const val KEY_SETTINGS_SYNCED_AT = "cloud_settings_synced_at"
        private const val KEY_PENDING = "cloud_pending_deltas"
    }
}
