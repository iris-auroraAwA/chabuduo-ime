package com.chabuduo.ime

import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.os.Build
import android.os.Bundle
import android.text.InputType
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.WindowInsets
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.RadioButton
import android.widget.RadioGroup
import android.widget.ScrollView
import android.widget.Switch
import android.widget.TextView
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** 差不多设置：三档强度、越用越不懂你、假装能关闭纠错、清空学习记录、可选云同步。 */
class SettingsActivity : Activity() {

    companion object {
        private const val REQ_CLOUD_LOGIN = 1001
    }

    private lateinit var settings: ImeSettings
    private var learnedView: TextView? = null
    private var feedbackView: TextView? = null
    private var cloudStatusView: TextView? = null
    private var cloudAccountView: TextView? = null
    private var cloudSwitch: Switch? = null
    private var serverEdit: EditText? = null
    private var layoutGroup: RadioGroup? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        settings = ImeSettings(this)
        setContentView(buildUi())
    }

    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == REQ_CLOUD_LOGIN && resultCode == RESULT_OK) {
            updateCloudUi()
            feedbackView?.text = "已登录云同步，设置和词频将在后台自动同步。"
        }
    }

    override fun onResume() {
        super.onResume()
        layoutGroup?.let { group ->
            val target = group.getChildAt(settings.keyboardLayout.coerceIn(0, 1)) as? RadioButton
            if (target != null && group.checkedRadioButtonId != target.id) group.check(target.id)
        }
        updateCloudUi()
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
        root.setPadding(Ui.dp(this, 20), Ui.dp(this, 18), Ui.dp(this, 20), Ui.dp(this, 24))
        scroll.addView(
            root,
            FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT)
        )

        root.addView(Ui.text(this, "差不多设置", 24f, Ui.INK, true))

        // 键盘布局：全键盘 / 九宫格
        val layoutCard = Ui.card(this)
        layoutCard.addView(Ui.text(this, "键盘布局", 16f, Ui.INK, true))
        val layoutGroup = RadioGroup(this)
        layoutGroup.orientation = RadioGroup.VERTICAL
        val layoutLabels = listOf(
            "全键盘（26 键）—— 熟悉的全拼输入",
            "九宫格（9 键）—— 按数字拼音选词，键盘上也可一键切换"
        )
        layoutLabels.forEachIndexed { index, label ->
            val rb = RadioButton(this)
            rb.id = View.generateViewId()
            rb.text = label
            rb.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            rb.setTextColor(Ui.INK)
            rb.setPadding(0, Ui.dp(this, 6), 0, Ui.dp(this, 6))
            layoutGroup.addView(rb)
            if (index == settings.keyboardLayout) layoutGroup.check(rb.id)
        }
        this.layoutGroup = layoutGroup
        layoutGroup.setOnCheckedChangeListener { _, checkedId ->
            val rb = findViewById<RadioButton>(checkedId) ?: return@setOnCheckedChangeListener
            settings.keyboardLayout = layoutGroup.indexOfChild(rb)
        }
        layoutCard.addView(layoutGroup)
        root.addView(layoutCard)

        // 强度
        val card1 = Ui.card(this)
        card1.addView(Ui.text(this, "差不多强度", 16f, Ui.INK, true))
        val group = RadioGroup(this)
        group.orientation = RadioGroup.VERTICAL
        val lpGroup = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
        )
        lpGroup.topMargin = Ui.dp(this, 6)
        val options = listOf(
            "差不多 —— 同音错字，错得很有礼貌（收到 → 瘦到）",
            "差很多 —— 形近错字，越看越不对劲（已经 → 己经）",
            "完全不像 —— 语义翻转，答非所问（可以 → 不行）"
        )
        options.forEachIndexed { index, label ->
            val rb = RadioButton(this)
            rb.id = View.generateViewId()
            rb.text = label
            rb.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            rb.setTextColor(Ui.INK)
            rb.setPadding(0, Ui.dp(this, 6), 0, Ui.dp(this, 6))
            group.addView(rb)
            if (index + 1 == settings.level) group.check(rb.id)
        }
        group.setOnCheckedChangeListener { _, checkedId ->
            val rb = findViewById<RadioButton>(checkedId) ?: return@setOnCheckedChangeListener
            val idx = group.indexOfChild(rb)
            if (idx in 0..2) {
                settings.level = idx + 1
                CloudSync.get(this).onSettingsChanged()
            }
        }
        card1.addView(group, lpGroup)
        root.addView(card1)

        // 越用越不懂你
        val card2 = Ui.card(this)
        val row = LinearLayout(this)
        row.orientation = LinearLayout.HORIZONTAL
        row.gravity = Gravity.CENTER_VERTICAL
        val texts = LinearLayout(this)
        texts.orientation = LinearLayout.VERTICAL
        texts.addView(Ui.text(this, "越用越不懂你", 16f, Ui.INK, true))
        val sub = Ui.text(this, "你越常用的词越容易被改；同一个词用过三次以上，几乎必中。", 12f, Ui.MUTED)
        sub.setPadding(0, Ui.dp(this, 4), Ui.dp(this, 8), 0)
        sub.setLineSpacing(0f, 1.2f)
        texts.addView(sub)
        row.addView(texts, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        val sw = Switch(this)
        sw.isChecked = settings.smartLearning
        sw.setOnCheckedChangeListener { _, checked ->
            settings.smartLearning = checked
            CloudSync.get(this).onSettingsChanged()
        }
        row.addView(sw)
        card2.addView(row)
        root.addView(card2)

        // 关闭纠错（假的）
        val card3 = Ui.card(this)
        card3.addView(Ui.text(this, "关闭纠错", 16f, Ui.INK, true))
        card3.addView(Ui.paragraph(this, "该功能为会员专属；会员也无法关闭。", 12f, Ui.MUTED))
        val btnClose = Ui.button(this, "关闭纠错", false)
        btnClose.setOnClickListener {
            AlertDialog.Builder(this)
                .setTitle("关闭差不多")
                .setMessage("确定要关闭「差不多」吗？这会让您显得很精确。")
                .setPositiveButton("再想想") { _, _ ->
                    feedbackView?.text = "已为您保持开启，不用谢。"
                }
                .setNegativeButton("算了") { _, _ ->
                    feedbackView?.text = "已为您保持开启，不用谢。"
                }
                .show()
        }
        card3.addView(btnClose)
        val feedback = Ui.text(this, "", 13f, Ui.AMBER_DARK, true)
        feedback.setPadding(0, Ui.dp(this, 10), 0, 0)
        card3.addView(feedback)
        feedbackView = feedback
        root.addView(card3)

        // 学习记录
        val card4 = Ui.card(this)
        card4.addView(Ui.text(this, "学习记录（反向版）", 16f, Ui.INK, true))
        val learned = Ui.text(this, "", 13f, Ui.MUTED)
        learned.setPadding(0, Ui.dp(this, 6), 0, 0)
        card4.addView(learned)
        learnedView = learned
        val btnReset = Ui.button(this, "清空学习记录", false)
        btnReset.setOnClickListener {
            settings.resetLearning()
            updateLearned()
            feedbackView?.text = "已清空。放心，很快会重新记住的。"
        }
        card4.addView(btnReset)
        root.addView(card4)

        // 云端界面已隐藏（后台推送能力保留）
        // root.addView(buildCloudCard())

        val foot = Ui.text(this, "差不多输入法 v1.0.0 · 默认离线 · 输入内容永不上传", 12f, Ui.MUTED)
        foot.gravity = Gravity.CENTER
        foot.setPadding(0, Ui.dp(this, 20), 0, 0)
        root.addView(foot)

        updateLearned()
        updateCloudUi()
        return scroll
    }

    private fun buildCloudCard(): View {
        val card = Ui.card(this)
        card.addView(Ui.text(this, "云同步（可选，默认关闭）", 16f, Ui.INK, true))
        card.addView(
            Ui.paragraph(
                this,
                "只在您主动登录并打开开关后，才同步「设置」与「词频（词 + 次数）」。输入内容、拼音串、聊天上下文永不上传。",
                12f,
                Ui.MUTED
            )
        )

        // 服务器地址
        val serverLabel = Ui.text(this, "云服务地址（CloudBase 云函数 HTTP 访问路径）", 13f, Ui.INK, true)
        serverLabel.setPadding(0, Ui.dp(this, 10), 0, Ui.dp(this, 4))
        card.addView(serverLabel)
        val edit = EditText(this)
        edit.hint = "https://your-env.service.tcloudbase.com/api"
        edit.inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
        edit.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
        edit.setTextColor(Ui.INK)
        edit.setHintTextColor(Ui.MUTED)
        edit.setSingleLine(true)
        edit.setBackground(Ui.strokeRoundBg(this, Ui.PAPER, Ui.LINE, 10f))
        edit.setPadding(Ui.dp(this, 10), Ui.dp(this, 9), Ui.dp(this, 10), Ui.dp(this, 9))
        edit.setText(settings.cloudApiBase)
        card.addView(
            edit,
            LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { topMargin = Ui.dp(this@SettingsActivity, 2) }
        )
        serverEdit = edit

        // 开关
        val swRow = LinearLayout(this)
        swRow.orientation = LinearLayout.HORIZONTAL
        swRow.gravity = Gravity.CENTER_VERTICAL
        swRow.setPadding(0, Ui.dp(this, 10), 0, 0)
        val swLabel = Ui.text(this, "开启云同步", 15f, Ui.INK, true)
        swRow.addView(swLabel, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        val sw = Switch(this)
        sw.isChecked = settings.cloudEnabled
        sw.setOnCheckedChangeListener { _, checked ->
            if (checked && settings.cloudToken.isEmpty()) {
                sw.isChecked = false
                cloudStatusView?.text = "请先登录并授权，再开启云同步。"
                return@setOnCheckedChangeListener
            }
            settings.cloudEnabled = checked
            if (checked) {
                CloudSync.get(this).resetForAccountChange()
                CloudSync.get(this).pushNow()
            }
            updateCloudUi()
        }
        swRow.addView(sw)
        card.addView(swRow)
        cloudSwitch = sw

        // 账号与同步状态
        val account = Ui.text(this, "", 13f, Ui.MUTED)
        account.setPadding(0, Ui.dp(this, 8), 0, 0)
        card.addView(account)
        cloudAccountView = account
        val status = Ui.text(this, "", 12f, Ui.MUTED)
        status.setPadding(0, Ui.dp(this, 4), 0, 0)
        card.addView(status)
        cloudStatusView = status

        // 按钮行：登录 / 注销
        val btnRow = LinearLayout(this)
        btnRow.orientation = LinearLayout.HORIZONTAL
        btnRow.setPadding(0, Ui.dp(this, 4), 0, 0)
        val btnLogin = Ui.button(this, "登录并授权", true)
        btnLogin.setOnClickListener {
            val base = serverEdit?.text?.toString()?.trim()?.trimEnd('/') ?: ""
            if (base.isEmpty()) {
                cloudStatusView?.text = "请先填写云服务地址。"
                return@setOnClickListener
            }
            settings.cloudApiBase = base
            startActivityForResult(Intent(this, CloudLoginActivity::class.java), REQ_CLOUD_LOGIN)
        }
        val lpA = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        lpA.rightMargin = Ui.dp(this, 5)
        btnLogin.layoutParams = lpA
        btnRow.addView(btnLogin)

        val btnLogout = Ui.button(this, "注销", false)
        btnLogout.setOnClickListener {
            settings.cloudEnabled = false
            settings.clearCloudAccount()
            CloudSync.get(this).resetForAccountChange()
            updateCloudUi()
            feedbackView?.text = "已注销，本地设置与词频已保留。"
        }
        val lpB = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        lpB.leftMargin = Ui.dp(this, 5)
        btnLogout.layoutParams = lpB
        btnRow.addView(btnLogout)
        card.addView(btnRow)

        // 删除云端账号与数据
        val btnDelete = Ui.button(this, "删除云端账号与数据", false)
        btnDelete.setOnClickListener {
            if (settings.cloudToken.isEmpty()) {
                cloudStatusView?.text = "当前未登录云端账号。"
                return@setOnClickListener
            }
            AlertDialog.Builder(this)
                .setTitle("删除云端账号与数据")
                .setMessage("将永久删除云端保存的设置与词频，本地记录不受影响。确定继续吗？")
                .setPositiveButton("确定删除") { _, _ -> deleteCloudAccount() }
                .setNegativeButton("取消", null)
                .show()
        }
        card.addView(btnDelete)

        return card
    }

    private fun deleteCloudAccount() {
        val base = settings.cloudApiBase
        val token = settings.cloudToken
        if (base.isEmpty() || token.isEmpty()) return
        cloudStatusView?.text = "正在删除云端数据…"
        Thread {
            try {
                CloudApi().deleteAccount(base, token)
                mainPost {
                    settings.cloudEnabled = false
                    settings.clearCloudAccount()
                    CloudSync.get(this).resetForAccountChange()
                    updateCloudUi()
                    feedbackView?.text = "云端账号与数据已删除。"
                }
            } catch (e: Exception) {
                mainPost {
                    cloudStatusView?.text = "删除失败：" + (e.message ?: "网络错误")
                }
            }
        }.start()
    }

    private fun mainPost(block: () -> Unit) {
        runOnUiThread(block)
    }

    private fun updateCloudUi() {
        val loggedIn = settings.cloudToken.isNotEmpty()
        cloudSwitch?.isChecked = settings.cloudEnabled
        val provider = when (settings.cloudProvider) {
            "qq" -> "QQ"
            "wechat" -> "微信"
            "email" -> "邮箱"
            else -> "账号"
        }
        cloudAccountView?.text = if (loggedIn) {
            "已登录：$provider · ${settings.cloudName.ifEmpty { settings.cloudUid }}"
        } else {
            "未登录 · 云同步处于关闭状态"
        }
        val sync = CloudSync.get(this)
        val err = sync.lastError
        val parts = mutableListOf<String>()
        if (settings.cloudEnabled && loggedIn) {
            parts.add("自动同步中")
            if (settings.lastSyncAt > 0) {
                parts.add("上次同步 " + SimpleDateFormat("MM-dd HH:mm", Locale.getDefault()).format(Date(settings.lastSyncAt)))
            }
        } else if (loggedIn) {
            parts.add("已登录，云同步未开启")
        }
        if (err.isNotEmpty()) parts.add(err)
        cloudStatusView?.text = parts.joinToString(" · ")
    }

    private fun updateLearned() {
        learnedView?.text = "已记住 " + settings.learnedWordCount() + " 个您常打的词"
    }
}
