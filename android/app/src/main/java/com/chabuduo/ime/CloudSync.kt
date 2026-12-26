package com.chabuduo.ime

import android.content.Context
import org.json.JSONObject
import java.util.concurrent.Executors
import java.util.concurrent.ScheduledExecutorService
import java.util.concurrent.TimeUnit

/**
 * 云同步（可选，默认关闭）。
 *
 * 只同步两样东西：「差不多设置」（档位 / 越用越不懂你开关）与词频（词 + 次数）。
 * 输入内容、拼音串、上下文永远不会离开设备。
 *
 * 策略：词频变化后 1.5 秒防抖推送；后台每 15 秒轮询一次增量（准实时）；
 * 没网 / 未登录 / 关闭时完全静默，不影响本地输入。
 */
class CloudSync private constructor(context: Context) {

    private val settings = ImeSettings(context)
    private val api = CloudApi()
    private val executor: ScheduledExecutorService = Executors.newSingleThreadScheduledExecutor { r ->
        Thread(r, "chabuduo-cloud").apply { isDaemon = true }
    }
    private val lock = Any()
    private val pending = HashMap<String, Int>()

    @Volatile
    private var pushScheduled = false

    @Volatile
    private var lastPushAttempt = 0L

    @Volatile
    private var lastPullAttempt = 0L

    @Volatile
    var lastError: String = ""
        private set

    init {
        loadPending()
        executor.scheduleWithFixedDelay({ pullIfDue() }, 15, 15, TimeUnit.SECONDS)
    }

    private fun isReady(): Boolean =
        settings.cloudEnabled && settings.cloudToken.isNotEmpty() && settings.cloudApiBase.isNotEmpty()

    // ------------------------------------------------------------------ 对外接口

    /** 用户提交了一个候选词（无论是否被改写），记一次增量 */
    fun onWordUsed(word: String) {
        if (!isReady()) return
        synchronized(lock) {
            pending[word] = (pending[word] ?: 0) + 1
            savePendingLocked()
        }
        schedulePush()
    }

    /** 设置页改了档位或开关 */
    fun onSettingsChanged() {
        settings.settingsDirty = true
        if (!isReady()) return
        schedulePush()
    }

    fun pushNow() {
        executor.execute { runPush() }
    }

    fun pullNow() {
        executor.execute { runPull() }
    }

    fun pullIfDue() {
        if (!isReady()) return
        val now = System.currentTimeMillis()
        if (now - lastPullAttempt < 12000) return
        executor.execute { runPull() }
    }

    /** 登录 / 切换账号 / 退出时清掉同步游标与待推送增量 */
    fun resetForAccountChange() {
        synchronized(lock) {
            pending.clear()
            savePendingLocked()
        }
        settings.lastPullAt = 0
        settings.settingsSyncedAt = 0
        settings.lastSyncAt = 0
        lastError = ""
    }

    // ------------------------------------------------------------------ 推送

    private fun schedulePush() {
        if (pushScheduled) return
        pushScheduled = true
        executor.schedule({
            pushScheduled = false
            runPush()
        }, 1500, TimeUnit.MILLISECONDS)
    }

    private fun runPush() {
        if (!isReady()) return
        lastPushAttempt = System.currentTimeMillis()
        val base = settings.cloudApiBase
        val token = settings.cloudToken
        val snapshot: Map<String, Int>
        synchronized(lock) { snapshot = HashMap(pending) }
        val dirty = settings.settingsDirty
        val level = settings.level
        val smart = settings.smartLearning
        if (snapshot.isEmpty() && !dirty) {
            runPull()
            return
        }
        try {
            val settingsObj = if (dirty) JSONObject().put("level", level).put("smart", smart) else null
            val state = api.push(base, token, snapshot, settingsObj)
            synchronized(lock) {
                for ((word, delta) in snapshot) {
                    val cur = pending[word] ?: 0
                    if (cur <= delta) pending.remove(word) else pending[word] = cur - delta
                }
                savePendingLocked()
            }
            if (dirty && settings.level == level && settings.smartLearning == smart) {
                settings.settingsDirty = false
            }
            applyState(state, fromPull = false)
            lastError = ""
        } catch (e: Exception) {
            lastError = friendlyError(e)
        }
    }

    // ------------------------------------------------------------------ 拉取

    private fun runPull() {
        if (!isReady()) return
        lastPullAttempt = System.currentTimeMillis()
        try {
            val state = api.pull(settings.cloudApiBase, settings.cloudToken, settings.lastPullAt)
            applyState(state, fromPull = true)
            lastError = ""
        } catch (e: Exception) {
            lastError = friendlyError(e)
        }
    }

    private fun applyState(state: CloudApi.SyncState, fromPull: Boolean) {
        synchronized(lock) {
            for ((word, count) in state.words) {
                settings.setUseCount(word, count + (pending[word] ?: 0))
            }
            settings.lastSyncAt = System.currentTimeMillis()
            if (fromPull) {
                settings.lastPullAt = if (state.serverTime > 0) state.serverTime else System.currentTimeMillis()
            }
        }
        val s = state.settings
        if (s != null) {
            val serverAt = s.optLong("updatedAt", 0L)
            if (!settings.settingsDirty && serverAt > settings.settingsSyncedAt) {
                val lv = s.optInt("level", settings.level).coerceIn(1, 3)
                val sm = s.optBoolean("smart", settings.smartLearning)
                if (lv != settings.level) settings.level = lv
                if (sm != settings.smartLearning) settings.smartLearning = sm
                settings.settingsSyncedAt = serverAt
            }
        }
    }

    // ------------------------------------------------------------------ 待推送增量的本地持久化

    private fun loadPending() {
        synchronized(lock) {
            pending.clear()
            try {
                val o = JSONObject(settings.pendingJson)
                val keys = o.keys()
                while (keys.hasNext()) {
                    val k = keys.next()
                    val v = o.optInt(k, 0)
                    if (v > 0) pending[k] = v
                }
            } catch (_: Exception) {
            }
        }
    }

    private fun savePendingLocked() {
        val o = JSONObject()
        pending.forEach { (k, v) -> o.put(k, v) }
        settings.pendingJson = o.toString()
    }

    private fun friendlyError(e: Exception): String {
        if (e is ApiException) {
            return when (e.errorCode) {
                "unauthorized" -> "登录已失效，请重新登录"
                else -> "同步失败（${e.errorCode ?: e.status}）"
            }
        }
        return "网络不可用，稍后自动重试"
    }

    companion object {
        @Volatile
        private var instance: CloudSync? = null

        fun get(context: Context): CloudSync =
            instance ?: synchronized(this) {
                instance ?: CloudSync(context.applicationContext).also { instance = it }
            }
    }
}
