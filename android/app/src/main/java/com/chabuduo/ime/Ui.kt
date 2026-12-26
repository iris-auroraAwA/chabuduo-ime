package com.chabuduo.ime

import android.content.Context
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.util.TypedValue
import android.view.Gravity
import android.widget.LinearLayout
import android.widget.TextView

/** 界面小工具：统一暖纸色系、圆角卡片、按钮，避免引入任何第三方 UI 库。 */
object Ui {
    val PAPER = Color.parseColor("#F6F1E7")
    val INK = Color.parseColor("#2B2B2B")
    val MUTED = Color.parseColor("#8A7F6A")
    val AMBER = Color.parseColor("#E8912D")
    val AMBER_DARK = Color.parseColor("#B9650F")
    val CARD = Color.WHITE
    val LINE = Color.parseColor("#E4DCCB")

    fun dp(ctx: Context, v: Int): Int =
        TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v.toFloat(), ctx.resources.displayMetrics).toInt()

    fun dpF(ctx: Context, v: Float): Float =
        TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, ctx.resources.displayMetrics)

    fun roundBg(ctx: Context, color: Int, radiusDp: Float): GradientDrawable =
        GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dpF(ctx, radiusDp)
            setColor(color)
        }

    fun strokeRoundBg(ctx: Context, color: Int, strokeColor: Int, radiusDp: Float): GradientDrawable =
        GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dpF(ctx, radiusDp)
            setColor(color)
            setStroke(dp(ctx, 1), strokeColor)
        }

    fun text(ctx: Context, text: String, sizeSp: Float, color: Int, bold: Boolean = false): TextView {
        val tv = TextView(ctx)
        tv.text = text
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, sizeSp)
        tv.setTextColor(color)
        if (bold) tv.setTypeface(Typeface.DEFAULT_BOLD)
        return tv
    }

    fun paragraph(ctx: Context, text: String, sizeSp: Float, color: Int): TextView {
        val tv = text(ctx, text, sizeSp, color)
        tv.setLineSpacing(0f, 1.25f)
        tv.setPadding(0, dp(ctx, 6), 0, 0)
        return tv
    }

    fun card(ctx: Context): LinearLayout {
        val c = LinearLayout(ctx)
        c.orientation = LinearLayout.VERTICAL
        c.background = roundBg(ctx, CARD, 16f)
        c.setPadding(dp(ctx, 16), dp(ctx, 14), dp(ctx, 16), dp(ctx, 16))
        val lp = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
        )
        lp.topMargin = dp(ctx, 14)
        c.layoutParams = lp
        return c
    }

    fun button(ctx: Context, label: String, primary: Boolean): TextView {
        val tv = TextView(ctx)
        tv.text = label
        tv.gravity = Gravity.CENTER
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f)
        tv.setTypeface(Typeface.DEFAULT_BOLD)
        tv.setPadding(dp(ctx, 14), dp(ctx, 11), dp(ctx, 14), dp(ctx, 11))
        if (primary) {
            tv.setTextColor(Color.WHITE)
            tv.background = roundBg(ctx, AMBER, 12f)
        } else {
            tv.setTextColor(AMBER_DARK)
            tv.background = strokeRoundBg(ctx, Color.WHITE, AMBER, 12f)
        }
        val lp = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
        )
        lp.topMargin = dp(ctx, 12)
        tv.layoutParams = lp
        tv.isClickable = true
        return tv
    }
}
