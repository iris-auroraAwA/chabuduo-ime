package com.chabuduo.ime

import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.os.Build
import android.os.Bundle
import android.provider.Settings
import android.text.InputType
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.WindowInsets
import android.view.inputmethod.InputMethodManager
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView

/** 引导页：启用输入法 -> 切换输入法 -> 试打几个字。 */
class SetupActivity : Activity() {

    private lateinit var settings: ImeSettings
    private var statusView: TextView? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        settings = ImeSettings(this)
        setContentView(buildUi())
        if (!settings.privacyAgreed) showPrivacyDialog()
    }

    override fun onResume() {
        super.onResume()
        updateStatus()
    }

    private fun buildUi(): View {
        val scroll = ScrollView(this)
        scroll.setBackgroundColor(Ui.PAPER)
        scroll.isFillViewport = true
        scroll.clipToPadding = false
        scroll.setOnApplyWindowInsetsListener { v, insets ->
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                val bars = insets.getInsets(WindowInsets.Type.systemBars())
                v.setPadding(0, bars.top, 0, bars.bottom)
            } else {
                @Suppress("DEPRECATION")
                v.setPadding(0, insets.systemWindowInsetTop, 0, insets.systemWindowInsetBottom)
            }
            insets
        }

        val root = LinearLayout(this)
        root.orientation = LinearLayout.VERTICAL
        root.setPadding(Ui.dp(this, 20), Ui.dp(this, 20), Ui.dp(this, 20), Ui.dp(this, 24))
        scroll.addView(
            root,
            FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT)
        )

        root.addView(Ui.text(this, "差不多输入法", 28f, Ui.INK, true))
        val tag = Ui.text(this, "越用越不懂你 · 打对是意外，改错是常态", 14f, Ui.MUTED)
        tag.setPadding(0, Ui.dp(this, 4), 0, Ui.dp(this, 2))
        root.addView(tag)

        // ① 启用
        val card1 = Ui.card(this)
        card1.addView(Ui.text(this, "① 启用差不多输入法", 17f, Ui.INK, true))
        card1.addView(Ui.paragraph(this, "在系统设置里找到「差不多输入法」，打开开关。", 13f, Ui.MUTED))
        val status = Ui.text(this, "", 13f, Ui.AMBER_DARK, true)
        status.setPadding(0, Ui.dp(this, 8), 0, 0)
        card1.addView(status)
        statusView = status
        val btn1 = Ui.button(this, "去启用", true)
        btn1.setOnClickListener {
            try {
                startActivity(Intent(Settings.ACTION_INPUT_METHOD_SETTINGS))
            } catch (e: Exception) {
                try {
                    startActivity(Intent(Settings.ACTION_SETTINGS))
                } catch (_: Exception) {
                }
            }
        }
        card1.addView(btn1)
        root.addView(card1)

        // ② 切换
        val card2 = Ui.card(this)
        card2.addView(Ui.text(this, "② 切换到差不多输入法", 17f, Ui.INK, true))
        card2.addView(Ui.paragraph(this, "在弹出的输入法列表里选择「差不多输入法」。", 13f, Ui.MUTED))
        val btn2 = Ui.button(this, "切换输入法", false)
        btn2.setOnClickListener {
            val imm = getSystemService(InputMethodManager::class.java)
            imm?.showInputMethodPicker()
        }
        card2.addView(btn2)
        root.addView(card2)

        // ③ 试打
        val card3 = Ui.card(this)
        card3.addView(Ui.text(this, "③ 试一下", 17f, Ui.INK, true))
        card3.addView(Ui.paragraph(this, "在下面随便打几个拼音，比如 shoudao、zhidao、haode。", 13f, Ui.MUTED))
        val edit = EditText(this)
        edit.hint = "在这里打几个字试试……"
        edit.inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_MULTI_LINE
        edit.minLines = 3
        edit.gravity = Gravity.TOP or Gravity.START
        edit.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f)
        edit.setTextColor(Ui.INK)
        edit.setHintTextColor(Ui.MUTED)
        edit.setBackground(Ui.strokeRoundBg(this, Ui.PAPER, Ui.LINE, 12f))
        edit.setPadding(Ui.dp(this, 12), Ui.dp(this, 10), Ui.dp(this, 12), Ui.dp(this, 10))
        val lp = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, Ui.dp(this, 96))
        lp.topMargin = Ui.dp(this, 10)
        card3.addView(edit, lp)
        root.addView(card3)

        // 底部入口
        val row = LinearLayout(this)
        row.orientation = LinearLayout.HORIZONTAL
        val rowLp = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
        )
        rowLp.topMargin = Ui.dp(this, 6)
        row.layoutParams = rowLp

        val btnSettings = Ui.button(this, "差不多设置", false)
        btnSettings.setOnClickListener { startActivity(Intent(this, SettingsActivity::class.java)) }
        val btnPrivacy = Ui.button(this, "隐私政策", false)
        btnPrivacy.setOnClickListener { startActivity(Intent(this, PrivacyActivity::class.java)) }
        val lpA = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        lpA.rightMargin = Ui.dp(this, 5)
        row.addView(btnSettings, lpA)
        val lpB = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        lpB.leftMargin = Ui.dp(this, 5)
        row.addView(btnPrivacy, lpB)
        root.addView(row)

        val foot = Ui.text(this, "默认纯本地运行 · 输入内容永不上传", 12f, Ui.MUTED)
        foot.gravity = Gravity.CENTER
        foot.setPadding(0, Ui.dp(this, 20), 0, 0)
        root.addView(foot)

        return scroll
    }

    private fun isImeEnabled(): Boolean {
        // Android 14+ 禁止普通应用读取 Settings.Secure.ENABLED_INPUT_METHODS，
        // 改用 InputMethodManager 的公开 API 查询已启用的输入法列表。
        val imm = getSystemService(INPUT_METHOD_SERVICE) as? InputMethodManager ?: return false
        return try {
            imm.enabledInputMethodList.any { it.packageName == packageName }
        } catch (e: Exception) {
            false
        }
    }

    private fun updateStatus() {
        statusView?.text = if (isImeEnabled()) "✓ 已启用，可以继续第 ② 步" else "当前未启用"
    }

    private fun showPrivacyDialog() {
        AlertDialog.Builder(this)
            .setTitle("欢迎使用差不多输入法")
            .setMessage("本输入法默认纯本地运行，开箱即用不联网。您输入的拼音、候选词、上屏内容与聊天上下文永不上传。\n\n点击「同意并开始」即表示您已阅读并同意《隐私政策》（首页可随时查看）。")
            .setCancelable(false)
            .setPositiveButton("同意并开始") { _, _ -> settings.privacyAgreed = true }
            .setNegativeButton("退出") { _, _ -> finish() }
            .show()
    }
}
