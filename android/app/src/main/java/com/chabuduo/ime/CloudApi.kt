package com.chabuduo.ime

import org.json.JSONArray
import org.json.JSONObject
import java.io.BufferedReader
import java.io.InputStreamReader
import java.io.OutputStreamWriter
import java.net.HttpURLConnection
import java.net.URL

class ApiException(val status: Int, val errorCode: String?) : Exception(errorCode ?: "http_$status")

/**
 * CloudBase 云函数（api）的 HTTP 客户端：只用系统自带 HttpURLConnection + org.json，零第三方依赖。
 * 协议见 cloudbase/README.md。
 */
class CloudApi {

    data class DeviceStart(
        val deviceCode: String,
        val userCode: String,
        val verifyUrl: String,
        val interval: Int,
        val expiresIn: Int
    )

    data class Account(
        val token: String,
        val uid: String,
        val provider: String,
        val name: String
    )

    data class SyncState(
        val words: Map<String, Int>,
        val settings: JSONObject?,
        val serverTime: Long
    )

    fun deviceStart(base: String): DeviceStart {
        val res = request("POST", "$base/auth/device/start", null, JSONObject())
        return DeviceStart(
            deviceCode = res.getString("deviceCode"),
            userCode = res.getString("userCode"),
            verifyUrl = res.getString("verifyUrl"),
            interval = res.optInt("interval", 3),
            expiresIn = res.optInt("expiresIn", 600)
        )
    }

    /** 返回 null 表示用户还没有在登录页完成授权 */
    fun deviceToken(base: String, deviceCode: String): Account? {
        val body = JSONObject().put("deviceCode", deviceCode)
        return try {
            val res = request("POST", "$base/auth/device/token", null, body)
            Account(
                token = res.getString("token"),
                uid = res.getString("uid"),
                provider = res.optString("provider"),
                name = res.optString("name")
            )
        } catch (e: ApiException) {
            if (e.errorCode == "authorization_pending") null else throw e
        }
    }

    fun push(base: String, token: String, deltas: Map<String, Int>, settings: JSONObject?): SyncState {
        val body = JSONObject()
        val d = JSONObject()
        deltas.forEach { (k, v) -> d.put(k, v) }
        body.put("deltas", d)
        if (settings != null) body.put("settings", settings)
        return parseSync(request("POST", "$base/sync/push", token, body))
    }

    fun pull(base: String, token: String, since: Long): SyncState {
        val url = if (since > 0) "$base/sync/pull?since=$since" else "$base/sync/pull"
        return parseSync(request("GET", url, token, null))
    }

    fun deleteAccount(base: String, token: String) {
        request("POST", "$base/account/delete", token, JSONObject())
    }

    private fun parseSync(res: JSONObject): SyncState {
        val words = HashMap<String, Int>()
        val arr = res.optJSONArray("words") ?: JSONArray()
        for (i in 0 until arr.length()) {
            val o = arr.optJSONObject(i) ?: continue
            val w = o.optString("word")
            if (w.isNotEmpty()) words[w] = o.optInt("count", 0)
        }
        return SyncState(words, res.optJSONObject("settings"), res.optLong("serverTime", 0L))
    }

    private fun request(method: String, urlStr: String, token: String?, body: JSONObject?): JSONObject {
        val conn = URL(urlStr).openConnection() as HttpURLConnection
        try {
            conn.requestMethod = method
            conn.connectTimeout = 8000
            conn.readTimeout = 8000
            conn.setRequestProperty("Accept", "application/json")
            if (token != null) conn.setRequestProperty("Authorization", "Bearer $token")
            if (body != null) {
                conn.doOutput = true
                conn.setRequestProperty("Content-Type", "application/json; charset=utf-8")
                OutputStreamWriter(conn.outputStream, Charsets.UTF_8).use { it.write(body.toString()) }
            }
            val status = conn.responseCode
            val stream = if (status in 200..299) conn.inputStream else conn.errorStream
            val text = stream?.let {
                BufferedReader(InputStreamReader(it, Charsets.UTF_8)).use { r -> r.readText() }
            } ?: ""
            val json = if (text.isNotEmpty()) {
                try {
                    JSONObject(text)
                } catch (e: Exception) {
                    JSONObject()
                }
            } else JSONObject()
            if (status !in 200..299) {
                val code = json.optString("error")
                throw ApiException(status, if (code.isEmpty()) null else code)
            }
            return json
        } finally {
            conn.disconnect()
        }
    }
}
