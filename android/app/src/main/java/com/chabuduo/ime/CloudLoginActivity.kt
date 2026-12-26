package com.chabuduo.ime

import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.WindowInsets
import android.webkit.WebView
import android.webkit.WebViewClient
import android.widget.LinearLayout
import android.widget.TextView
import java.util.concurrent.Executors

/**
 * 云同步登录页：走「设备码」流程。
 *   1. 向云函数申请 deviceCode + 授权页地址；
 *   2. 在本页 WebView（或外部浏览器）里用邮箱 / QQ / 微信完成登录；
 *   3. 后台轮询换 token，成功后保存并返回设置页。
 */
class CloudLoginActivity : Activity() {

    private lateinit var settings: ImeSettings
    private val main = Handler(Looper.getMainLooper())
    private val io = Executors.newSingleThreadExecutor()

    private var webView: WebView? = null
    private var statusView: TextView? = null
    private var codeView: TextView? = null

    private var deviceCode = ""
    private var verifyUrl = ""
    private var intervalMs = 3000L
    private var deadline = 0L
    private var stopped = false

    private val pollTask = object : Runnable {
        override fun run() {
            if (stopped || deviceCode.isEmpty()) return
            if (System.currentTimeMillis() > deadline) {
                status("授权码已过期，请返回重试。")
                return
            }
            io.execute {
                try {
                    val account = CloudApi().deviceToken(settings.cloudApiBase, deviceCode)
                    if (account != null) {
                        main.post { onAuthorized(account) }
                    } else {
                        main.postDelayed(this, intervalMs)
                    }
                } catch (e: Exception) {
                    main.post {
                        status("网络异常，正在重试…")
                        main.postDelayed(this, intervalMs)
                    }
                }
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        settings = ImeSettings(this)
        setContentView(buildUi())

        val base = settings.cloudApiBase
        if (base.isEmpty()) {
            status("请先在设置页填写服务器地址。")
            return
        }
        status("正在向云服务申请登录…")
        io.execute {
            try {
                val start = CloudApi().deviceStart(base)
                main.post { onStarted(start) }
            } catch (e: Exception) {
                main.post { status("无法连接云服务：" + (e.message ?: "网络错误")) }
            }
        }
    }

    override fun onDestroy() {
        stopped = true
        main.removeCallbacks(pollTask)
        io.shutdownNow()
        webView?.let {
            it.stopLoading()
            it.destroy()
        }
        webView = null
        super.onDestroy()
    }

    private fun buildUi(): android.view.View {
        val root = LinearLayout(this)
        root.orientation = LinearLayout.VERTICAL
        root.setBackgroundColor(Ui.PAPER)
        root.setOnApplyWindowInsetsListener { v, insets ->
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                val bars = insets.getInsets(WindowInsets.Type.systemBars())
                v.setPadding(0, bars.top, 0, bars.bottom)
            } else {
                @Suppress("DEPRECATION")
                v.setPadding(0, insets.systemWindowInsetTop, 0, insets.systemWindowInsetBottom)
            }
            insets
        }

        val header = LinearLayout(this)
        header.orientation = LinearLayout.VERTICAL
        header.setPadding(Ui.dp(this, 20), Ui.dp(this, 16), Ui.dp(this, 20), Ui.dp(this, 10))

        header.addView(Ui.text(this, "云同步登录", 24f, Ui.INK, true))
        val sub = Ui.text(this, "在下面用邮箱、QQ 或微信登录并授权；完成后会自动返回。只同步设置和词频，输入内容永不上传。", 13f, Ui.MUTED)
        sub.setLineSpacing(0f, 1.3f)
        sub.setPadding(0, Ui.dp(this, 6), 0, Ui.dp(this, 8))
        header.addView(sub)

        val status = Ui.text(this, "", 13f, Ui.AMBER_DARK, true)
        status.setPadding(0, Ui.dp(this, 4), 0, Ui.dp(this, 4))
        header.addView(status)
        statusView = status

        val code = Ui.text(this, "", 22f, Ui.INK, true)
        code.setPadding(0, Ui.dp(this, 2), 0, Ui.dp(this, 8))
        header.addView(code)
        codeView = code

        val row = LinearLayout(this)
        row.orientation = LinearLayout.HORIZONTAL
        row.gravity = Gravity.CENTER_VERTICAL

        val openBrowser = Ui.button(this, "在浏览器中打开", false)
        openBrowser.setOnClickListener {
            if (verifyUrl.isNotEmpty()) {
                try {
                    startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(verifyUrl)))
                } catch (_: Exception) {
                }
            }
        }
        val lpA = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        lpA.rightMargin = Ui.dp(this, 5)
        row.addView(openBrowser, lpA)

        val cancel = Ui.button(this, "取消", false)
        cancel.setOnClickListener { finish() }
        val lpB = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        lpB.leftMargin = Ui.dp(this, 5)
        row.addView(cancel, lpB)
        header.addView(row)

        root.addView(header)

        val web = WebView(this)
        web.setBackgroundColor(Ui.PAPER)
        web.settings.javaScriptEnabled = true
        web.settings.domStorageEnabled = true
        web.settings.allowFileAccess = false
        web.webViewClient = WebViewClient()
        root.addView(web, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f))
        webView = web

        return root
    }

    private fun status(text: String) {
        statusView?.text = text
    }

    private fun onStarted(start: CloudApi.DeviceStart) {
        deviceCode = start.deviceCode
        verifyUrl = start.verifyUrl
        intervalMs = (start.interval.coerceIn(2, 10)) * 1000L
        deadline = System.currentTimeMillis() + start.expiresIn * 1000L
        codeView?.text = "授权码：" + start.userCode
        status("请在下方页面完成登录并授权…")
        webView?.loadUrl(start.verifyUrl)
        main.postDelayed(pollTask, intervalMs)
    }

    private fun onAuthorized(account: CloudApi.Account) {
        if (stopped) return
        stopped = true
        main.removeCallbacks(pollTask)
        settings.cloudToken = account.token
        settings.cloudUid = account.uid
        settings.cloudProvider = account.provider
        settings.cloudName = account.name
        settings.cloudEnabled = true
        settings.settingsDirty = true
        CloudSync.get(this).resetForAccountChange()
        CloudSync.get(this).pushNow()
        setResult(RESULT_OK)
        finish()
    }
}
