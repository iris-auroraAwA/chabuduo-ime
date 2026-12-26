package com.chabuduo.ime

import android.app.Activity
import android.os.Build
import android.os.Bundle
import android.view.Gravity
import android.view.WindowInsets
import android.webkit.WebView
import android.widget.LinearLayout
import android.widget.TextView

/** 应用内隐私政策页：读取本地 assets/privacy.html，不联网、不执行脚本。 */
class PrivacyActivity : Activity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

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

        val bar = LinearLayout(this)
        bar.orientation = LinearLayout.HORIZONTAL
        bar.gravity = Gravity.CENTER_VERTICAL
        bar.setPadding(Ui.dp(this, 14), Ui.dp(this, 12), Ui.dp(this, 14), Ui.dp(this, 12))

        val back = Ui.text(this, "‹ 返回", 16f, Ui.AMBER_DARK, true)
        back.setPadding(0, Ui.dp(this, 2), Ui.dp(this, 16), Ui.dp(this, 2))
        back.setOnClickListener { finish() }
        bar.addView(back)
        bar.addView(Ui.text(this, "隐私政策", 18f, Ui.INK, true))
        root.addView(bar)

        val web = WebView(this)
        web.setBackgroundColor(Ui.PAPER)
        web.settings.javaScriptEnabled = false
        web.settings.allowFileAccess = true
        web.settings.allowContentAccess = false
        web.loadUrl("file:///android_asset/privacy.html")
        root.addView(web, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f))

        setContentView(root)
    }
}
