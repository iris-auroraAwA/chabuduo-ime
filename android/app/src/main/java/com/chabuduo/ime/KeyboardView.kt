package com.chabuduo.ime

import android.content.Context
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.StateListDrawable
import android.text.SpannableString
import android.text.style.AbsoluteSizeSpan
import android.util.StateSet
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.widget.HorizontalScrollView
import android.widget.LinearLayout
import android.widget.TextView

/**
 * 差不多输入法的键盘界面（纯代码构建，无 XML 布局、无第三方依赖）：
 *   优化提示条（已为您优化 + 将就原版按钮） / 候选栏 / 四行键盘
 */
class KeyboardView(context: Context, private val listener: Listener) : LinearLayout(context) {

    interface Listener {
        fun onLetter(c: Char)
        fun onT9Key(digit: Char)
        fun onBackspace()
        fun onSpace()
        fun onEnter()
        fun onPunct(p: String)
        fun onPickCandidate(index: Int)
        fun onPage(delta: Int)
        fun onToggleMode()
        fun onToggleLayout()
        fun onUndo()
    }

    enum class BannerAction { NONE, UNDO }

    private val candidateRow = LinearLayout(context)
    private val candidateScroll = HorizontalScrollView(context)
    private val pager = LinearLayout(context)
    private val prevPage = TextView(context)
    private val nextPage = TextView(context)
    private val pageLabel = TextView(context)
    private val banner = LinearLayout(context)
    private val bannerText = TextView(context)
    private val bannerAction = TextView(context)
    private var bannerActionMode = BannerAction.NONE
    private var modeKey: TextView? = null
    private val keysBox = LinearLayout(context)
    private var nineKey = false

    init {
        orientation = VERTICAL
        setBackgroundColor(COLOR_BG)
        setPadding(0, dp(6), 0, dp(8))
        buildBanner()
        buildCandidateBar()
        keysBox.orientation = VERTICAL
        addView(keysBox)
        setLayout(false)
    }

    /** 切换 26 键全键盘 / 九宫格（9 键），设置页和键盘左下快捷键共用 */
    fun setLayout(nine: Boolean) {
        if (nine == nineKey && keysBox.childCount > 0) return
        nineKey = nine
        keysBox.removeAllViews()
        modeKey = null
        if (nine) buildNineKeys() else buildKeys()
        setMode(lastEnglish)
    }

    private var lastEnglish = false

    fun isNineKey(): Boolean = nineKey

    // ------------------------------------------------------------------ banner

    private fun buildBanner() {
        banner.orientation = HORIZONTAL
        banner.gravity = Gravity.CENTER_VERTICAL
        banner.setBackgroundColor(Color.parseColor("#FFF3DC"))
        banner.setPadding(dp(12), dp(7), dp(8), dp(7))
        banner.visibility = View.GONE

        bannerText.setTextColor(Color.parseColor("#7A4E0B"))
        bannerText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
        bannerText.layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)

        bannerAction.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
        bannerAction.setTextColor(Color.WHITE)
        bannerAction.setPadding(dp(10), dp(5), dp(10), dp(5))
        bannerAction.background = roundBg(Color.parseColor("#E8912D"), 14f)
        bannerAction.setOnClickListener {
            if (bannerActionMode == BannerAction.UNDO) listener.onUndo()
        }

        banner.addView(bannerText)
        banner.addView(bannerAction)
        addView(banner)
    }

    fun showBanner(message: String, actionLabel: String?, action: BannerAction) {
        bannerText.text = message
        bannerActionMode = action
        if (actionLabel != null) {
            bannerAction.text = actionLabel
            bannerAction.visibility = View.VISIBLE
        } else {
            bannerAction.visibility = View.GONE
        }
        banner.visibility = View.VISIBLE
    }

    fun hideBanner() {
        banner.visibility = View.GONE
        bannerActionMode = BannerAction.NONE
    }

    // ------------------------------------------------------------ candidate bar

    private fun buildCandidateBar() {
        val bar = LinearLayout(context)
        bar.orientation = HORIZONTAL
        bar.gravity = Gravity.CENTER_VERTICAL
        bar.setBackgroundColor(Color.WHITE)
        bar.setPadding(dp(10), 0, dp(10), 0)
        bar.layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(44))

        candidateRow.orientation = HORIZONTAL
        candidateRow.gravity = Gravity.CENTER_VERTICAL
        candidateScroll.addView(candidateRow)
        candidateScroll.isHorizontalScrollBarEnabled = false
        candidateScroll.layoutParams =
            LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f)

        // 翻页控件：‹ 1/3 ›
        pager.orientation = HORIZONTAL
        pager.gravity = Gravity.CENTER_VERTICAL
        pager.visibility = View.GONE
        for (v in arrayOf(prevPage, nextPage)) {
            v.text = if (v === prevPage) "‹" else "›"
            v.setTextSize(TypedValue.COMPLEX_UNIT_SP, 22f)
            v.setTextColor(Color.parseColor("#444444"))
            v.gravity = Gravity.CENTER
            v.layoutParams = LinearLayout.LayoutParams(dp(30), LinearLayout.LayoutParams.MATCH_PARENT)
        }
        prevPage.setOnClickListener { listener.onPage(-1) }
        nextPage.setOnClickListener { listener.onPage(1) }
        pageLabel.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
        pageLabel.setTextColor(Color.parseColor("#666666"))
        pageLabel.gravity = Gravity.CENTER
        pageLabel.setPadding(dp(2), 0, dp(2), 0)
        pager.addView(prevPage)
        pager.addView(pageLabel)
        pager.addView(nextPage)

        bar.addView(candidateScroll)
        bar.addView(pager)
        addView(bar)
    }

    fun renderCandidates(
        composing: String,
        candidates: List<String>,
        pageIndex: Int = 0,
        pageCount: Int = 1
    ) {
        candidateRow.removeAllViews()
        if (composing.isEmpty()) {
            val hint = if (nineKey) "点数字打拼音，比如 7468326（shoudao）" else "打个拼音试试，比如 shoudao"
            candidateRow.addView(label(hint, Color.parseColor("#9A917F"), 14f, false))
        } else {
            val pinyinView = label(composing, Color.parseColor("#9A917F"), 15f, false)
            pinyinView.setPadding(dp(2), 0, dp(12), 0)
            candidateRow.addView(pinyinView)
            if (candidates.isEmpty()) {
                candidateRow.addView(label("没有候选，空格直接上屏", Color.parseColor("#9A917F"), 14f, false))
            } else {
                candidates.forEachIndexed { index, word ->
                    val first = index == 0
                    val tv = label(
                        word,
                        if (first) Color.parseColor("#C26A12") else Color.parseColor("#2B2B2B"),
                        if (first) 19f else 18f,
                        first
                    )
                    tv.setPadding(dp(10), dp(4), dp(10), dp(4))
                    tv.setOnClickListener { listener.onPickCandidate(index) }
                    candidateRow.addView(tv)
                }
            }
        }

        if (pageCount > 1) {
            pager.visibility = View.VISIBLE
            pageLabel.text = "${pageIndex + 1}/$pageCount"
            prevPage.isEnabled = pageIndex > 0
            nextPage.isEnabled = pageIndex + 1 < pageCount
            prevPage.alpha = if (pageIndex > 0) 1f else 0.3f
            nextPage.alpha = if (pageIndex + 1 < pageCount) 1f else 0.3f
        } else {
            pager.visibility = View.GONE
        }
        candidateScroll.post { candidateScroll.scrollTo(0, 0) }
    }

    private fun label(text: String, color: Int, sizeSp: Float, bold: Boolean): TextView {
        val tv = TextView(context)
        tv.text = text
        tv.setTextColor(color)
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, sizeSp)
        if (bold) tv.setTypeface(Typeface.DEFAULT_BOLD)
        tv.gravity = Gravity.CENTER_VERTICAL
        return tv
    }

    // -------------------------------------------------------------------- keys

    private fun buildNineKeys() {
        val row1 = addRow(topDp = 8, sideDp = 6)
        addT9Key(row1, '2', "ABC")
        addT9Key(row1, '3', "DEF")
        addT9Key(row1, '4', "GHI")
        addKey(row1, "⌫", 1f) { listener.onBackspace() }

        val row2 = addRow(topDp = 6, sideDp = 6)
        addT9Key(row2, '5', "JKL")
        addT9Key(row2, '6', "MNO")
        addT9Key(row2, '7', "PQRS")
        modeKey = addKey(row2, "英", 1f) { listener.onToggleMode() }

        val row3 = addRow(topDp = 6, sideDp = 6)
        addT9Key(row3, '8', "TUV")
        addT9Key(row3, '9', "WXYZ")
        addKey(row3, "，", 1f) { listener.onPunct("，") }
        addKey(row3, "。", 1f) { listener.onPunct("。") }

        val row4 = addRow(topDp = 6, sideDp = 6)
        addKey(row4, "全键盘", 1.7f) { listener.onToggleLayout() }
        addKey(row4, "空格", 3.2f) { listener.onSpace() }
        addKey(row4, "换行", 1.7f) { listener.onEnter() }
    }

    private fun addT9Key(row: LinearLayout, digit: Char, letters: String) {
        val span = SpannableString("$digit\n$letters")
        span.setSpan(AbsoluteSizeSpan(20, true), 0, 1, 0)
        span.setSpan(AbsoluteSizeSpan(11, true), 2, span.length, 0)
        val tv = addKey(row, span, 1f) { listener.onT9Key(digit) }
        tv.setLineSpacing(0f, 0.92f)
        tv.setTextColor(Color.parseColor("#2B2B2B"))
    }

    private fun buildKeys() {
        val row1 = addRow(topDp = 8, sideDp = 6)
        for (c in "qwertyuiop") {
            addKey(row1, c.toString(), 1f) { listener.onLetter(c) }
        }

        val row2 = addRow(topDp = 6, sideDp = 22)
        for (c in "asdfghjkl") {
            addKey(row2, c.toString(), 1f) { listener.onLetter(c) }
        }

        val row3 = addRow(topDp = 6, sideDp = 6)
        val mode = addKey(row3, "英", 1.4f) { listener.onToggleMode() }
        modeKey = mode
        for (c in "zxcvbnm") {
            addKey(row3, c.toString(), 1f) { listener.onLetter(c) }
        }
        addKey(row3, "⌫", 1.4f) { listener.onBackspace() }

        val row4 = addRow(topDp = 6, sideDp = 6)
        addKey(row4, "，", 1.2f) { listener.onPunct("，") }
        addKey(row4, "空格", 4.6f) { listener.onSpace() }
        addKey(row4, "。", 1.2f) { listener.onPunct("。") }
        addKey(row4, "换行", 1.6f) { listener.onEnter() }
    }

    private fun addRow(topDp: Int, sideDp: Int): LinearLayout {
        val row = LinearLayout(context)
        row.orientation = HORIZONTAL
        val lp = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(48))
        lp.topMargin = dp(topDp)
        row.layoutParams = lp
        row.setPadding(dp(sideDp), 0, dp(sideDp), 0)
        keysBox.addView(row)
        return row
    }

    private fun addKey(row: LinearLayout, label: CharSequence, weight: Float, onClick: () -> Unit): TextView {
        val tv = TextView(context)
        tv.text = label
        tv.gravity = Gravity.CENTER
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, if (label.length == 1) 21f else 16f)
        tv.setTextColor(Color.parseColor("#2B2B2B"))
        tv.background = keyDrawable()
        val lp = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, weight)
        lp.setMargins(dp(3), 0, dp(3), 0)
        tv.layoutParams = lp
        tv.setOnClickListener { onClick() }
        row.addView(tv)
        return tv
    }

    fun setMode(english: Boolean) {
        lastEnglish = english
        modeKey?.text = if (english) "中" else "英"
    }

    // ------------------------------------------------------------------- draw

    private fun keyDrawable(): StateListDrawable {
        val normal = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dpF(9f)
            setColor(Color.WHITE)
            setStroke(dp(1), Color.parseColor("#E0D8C8"))
        }
        val pressed = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dpF(9f)
            setColor(Color.parseColor("#DDD3BF"))
        }
        return StateListDrawable().apply {
            addState(intArrayOf(android.R.attr.state_pressed), pressed)
            addState(StateSet.WILD_CARD, normal)
        }
    }

    private fun roundBg(color: Int, radiusDp: Float): GradientDrawable =
        GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dpF(radiusDp)
            setColor(color)
        }

    private fun dp(v: Int): Int =
        TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v.toFloat(), resources.displayMetrics).toInt()

    private fun dpF(v: Float): Float =
        TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, resources.displayMetrics)

    companion object {
        private val COLOR_BG = Color.parseColor("#EDE7DA")
    }
}
