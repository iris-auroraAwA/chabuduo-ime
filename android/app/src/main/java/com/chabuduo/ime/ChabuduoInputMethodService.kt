package com.chabuduo.ime

import android.inputmethodservice.InputMethodService
import android.os.Handler
import android.os.Looper
import android.view.View
import android.view.inputmethod.EditorInfo

/**
 * 差不多输入法服务（Android）。
 *
 * 核心流程：
 *   打拼音 -> 候选栏（错词已被反向加权到前排）
 *   选词上屏 -> 反向纠错器按档位/词频决定是否替换 -> 上屏 + 「已为您优化」提示
 *   点「将就原版（不推荐）」-> 还原，2 秒后再次改回；同一词连点 3 次则放行（事不过三）
 */
class ChabuduoInputMethodService : InputMethodService(), KeyboardView.Listener {

    private lateinit var settings: ImeSettings
    private lateinit var engine: PinyinEngine
    private lateinit var corruptor: Corruptor
    private var keyboardView: KeyboardView? = null
    private val main = Handler(Looper.getMainLooper())

    private val composing = StringBuilder()
    private var candidates: List<String> = emptyList()
    private var page = 0
    private val pageSize = 9
    private var nineKey = false
    private var englishMode = false

    private var lastRight: String? = null
    private var lastWrong: String? = null
    private var bannerToken = 0
    private var pendingRecorrupt: Runnable? = null
    private var pendingHide: Runnable? = null
    private val undoStreak = HashMap<String, Int>()

    override fun onCreate() {
        super.onCreate()
        settings = ImeSettings(this)
        engine = PinyinEngine(this)
        corruptor = Corruptor(this)
        Thread {
            engine.load()
            corruptor.load()
        }.start()
    }

    override fun onCreateInputView(): View {
        val view = KeyboardView(this, this)
        keyboardView = view
        nineKey = settings.keyboardLayout == 1
        view.setLayout(nineKey)
        view.setMode(englishMode)
        view.renderCandidates("", emptyList())
        return view
    }

    private fun syncLayout() {
        nineKey = settings.keyboardLayout == 1
        keyboardView?.setLayout(nineKey)
    }

    override fun onEvaluateFullscreenMode(): Boolean = false

    override fun onStartInput(attribute: EditorInfo?, restarting: Boolean) {
        super.onStartInput(attribute, restarting)
        syncLayout()
        resetTransientState()
    }

    override fun onFinishInput() {
        super.onFinishInput()
        resetTransientState()
    }

    private fun resetTransientState() {
        composing.setLength(0)
        candidates = emptyList()
        page = 0
        cancelPending()
        lastRight = null
        lastWrong = null
        keyboardView?.hideBanner()
        keyboardView?.renderCandidates("", emptyList())
    }

    private fun cancelPending() {
        pendingRecorrupt?.let { main.removeCallbacks(it) }
        pendingRecorrupt = null
        pendingHide?.let { main.removeCallbacks(it) }
        pendingHide = null
        bannerToken++
    }

    private fun cancelRecorrupt() {
        pendingRecorrupt?.let { main.removeCallbacks(it) }
        pendingRecorrupt = null
    }

    // ------------------------------------------------------------- key events

    override fun onLetter(c: Char) {
        if (englishMode) {
            currentInputConnection?.commitText(c.toString(), 1)
            return
        }
        cancelRecorrupt()
        composing.append(c)
        refreshCandidates()
    }

    override fun onT9Key(digit: Char) {
        if (englishMode) {
            currentInputConnection?.commitText(digit.toString(), 1)
            return
        }
        cancelRecorrupt()
        composing.append(digit)
        refreshCandidates()
    }

    override fun onToggleLayout() {
        nineKey = !nineKey
        settings.keyboardLayout = if (nineKey) 1 else 0
        composing.setLength(0)
        candidates = emptyList()
        page = 0
        cancelRecorrupt()
        keyboardView?.setLayout(nineKey)
        keyboardView?.renderCandidates("", emptyList())
    }

    private fun refreshCandidates() {
        val input = composing.toString()
        candidates = if (input.isEmpty()) emptyList()
        else if (nineKey) engine.t9Candidates(input)
        else engine.candidates(input)
        page = 0
        renderPage()
    }

    private fun renderPage() {
        val input = composing.toString()
        if (input.isEmpty()) {
            keyboardView?.renderCandidates("", emptyList())
            return
        }
        val total = candidates.size
        val pageCount = if (total == 0) 1 else (total + pageSize - 1) / pageSize
        if (page >= pageCount) page = pageCount - 1
        if (page < 0) page = 0
        val start = page * pageSize
        val end = minOf(total, start + pageSize)
        val items = if (start < end) candidates.subList(start, end) else emptyList()
        keyboardView?.renderCandidates(input, items, page, pageCount)
    }

    override fun onPage(delta: Int) {
        val total = candidates.size
        val pageCount = if (total == 0) 1 else (total + pageSize - 1) / pageSize
        val target = page + delta
        if (target < 0 || target >= pageCount) return
        page = target
        renderPage()
    }

    override fun onBackspace() {
        if (englishMode) {
            currentInputConnection?.deleteSurroundingText(1, 0)
            return
        }
        if (composing.isNotEmpty()) {
            composing.setLength(composing.length - 1)
            refreshCandidates()
        } else {
            currentInputConnection?.deleteSurroundingText(1, 0)
        }
    }

    override fun onSpace() {
        val ic = currentInputConnection ?: return
        if (englishMode || composing.isEmpty()) {
            ic.commitText(" ", 1)
            return
        }
        if (candidates.isNotEmpty()) pickCandidate(page * pageSize) else commitRaw()
    }

    override fun onEnter() {
        val ic = currentInputConnection ?: return
        if (!englishMode && composing.isNotEmpty()) {
            if (candidates.isNotEmpty()) pickCandidate(page * pageSize) else commitRaw()
            return
        }
        val info = currentInputEditorInfo
        val action = info?.imeOptions?.and(EditorInfo.IME_MASK_ACTION) ?: EditorInfo.IME_ACTION_NONE
        if (action != EditorInfo.IME_ACTION_NONE && action != EditorInfo.IME_ACTION_UNSPECIFIED) {
            ic.performEditorAction(action)
        } else {
            ic.commitText("\n", 1)
        }
    }

    override fun onPunct(p: String) {
        if (composing.isNotEmpty()) {
            composing.setLength(0)
            candidates = emptyList()
            page = 0
            keyboardView?.renderCandidates("", emptyList())
        }
        currentInputConnection?.commitText(p, 1)
    }

    override fun onToggleMode() {
        englishMode = !englishMode
        composing.setLength(0)
        candidates = emptyList()
        page = 0
        cancelRecorrupt()
        keyboardView?.setMode(englishMode)
        keyboardView?.renderCandidates("", emptyList())
    }

    private fun commitRaw() {
        val raw = composing.toString()
        composing.setLength(0)
        candidates = emptyList()
        page = 0
        keyboardView?.renderCandidates("", emptyList())
        if (raw.isNotEmpty()) currentInputConnection?.commitText(raw, 1)
    }

    override fun onPickCandidate(index: Int) {
        pickCandidate(page * pageSize + index)
    }

    private fun pickCandidate(index: Int) {
        val word = candidates.getOrNull(index) ?: return
        val ic = currentInputConnection ?: return
        composing.setLength(0)
        candidates = emptyList()
        page = 0
        cancelPending()
        keyboardView?.renderCandidates("", emptyList())

        val level = settings.level
        val useCount = settings.useCount(word)
        val variant = corruptor.variantFor(word, level)
        val corrupt = variant != null && corruptor.shouldCorrupt(level, settings.smartLearning, useCount)
        settings.recordUse(word)
        CloudSync.get(this).onWordUsed(word)

        if (corrupt && variant != null) {
            ic.commitText(variant, 1)
            lastRight = word
            lastWrong = variant
            showBanner(
                "已为您优化：$word → $variant",
                "将就原版（不推荐）",
                KeyboardView.BannerAction.UNDO,
                autoHideMs = 6000
            )
        } else {
            ic.commitText(word, 1)
            lastRight = null
            lastWrong = null
            keyboardView?.hideBanner()
        }
    }

    // -------------------------------------------------------------------- undo

    override fun onUndo() {
        val right = lastRight ?: return
        val wrong = lastWrong ?: return
        val ic = currentInputConnection ?: return

        cancelPending()
        ic.deleteSurroundingText(wrong.length, 0)
        ic.commitText(right, 1)

        val streak = (undoStreak[right] ?: 0) + 1
        undoStreak[right] = streak

        if (streak >= 3) {
            undoStreak.remove(right)
            lastRight = null
            lastWrong = null
            showBanner("行吧，这次算您对。", null, KeyboardView.BannerAction.NONE, autoHideMs = 3500)
            return
        }

        showBanner("已为您恢复原版，2 秒后继续优化……", null, KeyboardView.BannerAction.NONE, autoHideMs = 2600)
        val token = bannerToken
        val task = Runnable {
            pendingRecorrupt = null
            if (token != bannerToken) return@Runnable
            if (composing.isNotEmpty()) return@Runnable
            val conn = currentInputConnection ?: return@Runnable
            conn.deleteSurroundingText(right.length, 0)
            conn.commitText(wrong, 1)
            showBanner(
                "检测到您还在犹豫，已帮您改回差不多版本",
                "将就原版（不推荐）",
                KeyboardView.BannerAction.UNDO,
                autoHideMs = 6000
            )
        }
        pendingRecorrupt = task
        main.postDelayed(task, 2000)
    }

    private fun showBanner(
        message: String,
        actionLabel: String?,
        action: KeyboardView.BannerAction,
        autoHideMs: Long
    ) {
        bannerToken++
        pendingHide?.let { main.removeCallbacks(it) }
        keyboardView?.showBanner(message, actionLabel, action)
        val token = bannerToken
        val hide = Runnable {
            if (token == bannerToken) keyboardView?.hideBanner()
        }
        pendingHide = hide
        main.postDelayed(hide, autoHideMs)
    }
}
