import Cocoa
import InputMethodKit

/// 差不多输入法 macOS 输入控制器（InputMethodKit）。
/// 打拼音 -> 组合串 + 候选窗 -> 选词上屏时按档位/词频拦截改写 -> 「已为您优化」提示条
/// 点「将就原版（不推荐）」-> 还原，2 秒后再次改回；同一词连点 3 次放行（事不过三）
@objc(ChabuduoInputController)
final class ChabuduoInputController: IMKInputController {
    private let engine = ChabuduoEngine()
    private let panel = CandidatePanel()
    private var composing: String = ""
    private var candidates: [String] = []
    private var page: Int = 0
    private let pageSize: Int = 9
    private var lastRight: String?
    private var lastWrong: String?
    private var lastAnchor: NSRect = .zero
    private var undoStreak: [String: Int] = [:]
    private var hideGeneration = 0
    private var recorruptGeneration = 0

    override init!(server: IMKServer!, delegate: Any!, client inputClient: Any!) {
        super.init(server: server, delegate: delegate, client: inputClient)
        engine.load()
        CloudSync.shared.start()
        panel.onPick = { [weak self] local in
            guard let self = self else { return }
            self.pickCandidate(self.page * self.pageSize + local)
        }
        panel.onPage = { [weak self] delta in self?.changePage(delta) }
        panel.onUndo = { [weak self] in self?.undoLast() }
    }

    override func recognizedEvents(_ event: NSEvent!) -> UInt {
        return UInt(NSEvent.EventTypeMask.keyDown.rawValue)
    }

    override func activateServer(_ sender: Any!) {
        super.activateServer(sender)
        resetState()
    }

    override func deactivateServer(_ sender: Any!) {
        resetState()
        super.deactivateServer(sender)
    }

    override func inputText(_ string: Any!, client sender: Any!) {
        guard let text = string as? String, !text.isEmpty else { return }
        if let client = sender as? IMKTextInput {
            client.insertText(text, replacementRange: NSRange(location: NSNotFound, length: 0))
        }
    }

    // MARK: - Key handling

    override func handle(_ event: NSEvent!, client sender: Any!) -> Bool {
        guard let event = event, event.type == .keyDown else { return false }
        let flags = event.modifierFlags.intersection(.deviceIndependentFlagsMask)
        if flags.contains(.command) || flags.contains(.control) || flags.contains(.option) { return false }

        let keyCode = event.keyCode
        let chars = (event.charactersIgnoringModifiers ?? "").lowercased()

        // 字母 a-z
        if chars.count == 1, let scalar = chars.unicodeScalars.first, scalar.value >= 97, scalar.value <= 122 {
            cancelRecorrupt()
            composing.append(chars)
            refresh(sender)
            return true
        }

        if composing.isEmpty { return false }

        // 删除键
        if keyCode == 51 || keyCode == 117 {
            composing.removeLast()
            if composing.isEmpty {
                cancelComposition(sender)
            } else {
                refresh(sender)
            }
            return true
        }
        // 空格 / 回车：选当前页第一个候选，没候选就直接上屏原字母
        if keyCode == 49 || keyCode == 36 || keyCode == 76 {
            if !candidates.isEmpty { pickCandidate(page * pageSize) } else { commitRaw(sender) }
            return true
        }
        // Esc：取消本次输入
        if keyCode == 53 {
            cancelComposition(sender)
            return true
        }
        // 翻页：- / = / PageUp / PageDown / ← / →
        if keyCode == 27 || keyCode == 116 || keyCode == 123 {
            changePage(-1)
            return true
        }
        if keyCode == 24 || keyCode == 121 || keyCode == 124 {
            changePage(1)
            return true
        }
        // 数字键 1-9 选当前页候选
        if let scalar = chars.unicodeScalars.first, scalar.value >= 49, scalar.value <= 57 {
            let digit = Int(scalar.value - 48)
            let index = page * pageSize + digit - 1
            if digit >= 1 && index < candidates.count { pickCandidate(index) }
            return true
        }
        return false
    }

    // MARK: - Paging

    private var pageCount: Int {
        let total = candidates.count
        return total == 0 ? 1 : (total + pageSize - 1) / pageSize
    }

    private func showCurrentPage() {
        if page >= pageCount { page = pageCount - 1 }
        if page < 0 { page = 0 }
        let start = page * pageSize
        let end = min(candidates.count, start + pageSize)
        let items = start < end ? Array(candidates[start..<end]) : []
        panel.showCandidates(composing: composing, candidates: items, anchor: lastAnchor,
                             pageIndex: page, pageCount: pageCount)
    }

    private func changePage(_ delta: Int) {
        let target = page + delta
        if target < 0 || target >= pageCount { return }
        page = target
        showCurrentPage()
    }

    // MARK: - Composition

    private func refresh(_ sender: Any!) {
        candidates = engine.candidates(composing)
        page = 0
        let client = sender as? IMKTextInput
        client?.setMarkedText(composing,
                              selectionRange: NSRange(location: composing.utf16.count, length: 0),
                              replacementRange: NSRange(location: NSNotFound, length: 0))
        lastAnchor = caretRect(sender)
        showCurrentPage()
        cancelHide()
    }

    private func commitRaw(_ sender: Any!) {
        let raw = composing
        composing = ""
        candidates = []
        page = 0
        cancelHide()
        cancelRecorrupt()
        panel.hidePanel()
        let client = sender as? IMKTextInput
        client?.setMarkedText("", selectionRange: NSRange(location: 0, length: 0),
                              replacementRange: NSRange(location: NSNotFound, length: 0))
        if !raw.isEmpty {
            client?.insertText(raw, replacementRange: NSRange(location: NSNotFound, length: 0))
        }
        lastRight = nil
        lastWrong = nil
    }

    private func cancelComposition(_ sender: Any!) {
        composing = ""
        candidates = []
        page = 0
        cancelHide()
        cancelRecorrupt()
        panel.hidePanel()
        let client = sender as? IMKTextInput
        client?.setMarkedText("", selectionRange: NSRange(location: 0, length: 0),
                              replacementRange: NSRange(location: NSNotFound, length: 0))
    }

    private func caretRect(_ sender: Any!) -> NSRect {
        if let client = sender as? IMKTextInput {
            let selected = client.selectedRange()
            var actual = NSRange()
            let rect = client.firstRect(forCharacterRange: NSRange(location: selected.location, length: 0),
                                        actualRange: &actual)
            if rect.height > 0 {
                return rect
            }
        }
        let mouse = NSEvent.mouseLocation
        return NSRect(x: mouse.x, y: mouse.y, width: 1, height: 18)
    }

    // MARK: - Commit with corruption

    private func pickCandidate(_ index: Int) {
        guard index >= 0, index < candidates.count else { return }
        let word = candidates[index]
        composing = ""
        candidates = []
        page = 0
        cancelHide()
        cancelRecorrupt()
        panel.hidePanel()

        let defaults = ChabuduoDefaults
        let storedLevel = defaults.object(forKey: "Level") as? Int ?? 1
        let level = min(max(storedLevel, 1), 3)
        let smart = defaults.object(forKey: "Smart") as? Bool ?? true
        let useCount = CloudSync.shared.onWordUsed(word)
        let variant = engine.variant(for: word, level: level)
        let corrupt = (variant != nil) && engine.shouldCorrupt(level: level, smartLearning: smart, useCount: useCount)

        let finalText = corrupt ? variant! : word
        let client = client() as? IMKTextInput
        client?.setMarkedText("", selectionRange: NSRange(location: 0, length: 0),
                              replacementRange: NSRange(location: NSNotFound, length: 0))
        client?.insertText(finalText, replacementRange: NSRange(location: NSNotFound, length: 0))

        if corrupt, let variant = variant {
            lastRight = word
            lastWrong = variant
            panel.showBanner(message: "已为您优化：\(word) → \(variant)",
                             buttonLabel: "将就原版（不推荐）",
                             anchor: lastAnchor)
            scheduleHide(6.0)
        } else {
            lastRight = nil
            lastWrong = nil
        }
    }

    // MARK: - Undo / re-corrupt

    private func undoLast() {
        guard let right = lastRight, let wrong = lastWrong, let client = client() as? IMKTextInput else { return }
        cancelHide()
        cancelRecorrupt()

        let selected = client.selectedRange()
        let length = (wrong as NSString).length
        let range = NSRange(location: max(0, selected.location - length), length: min(length, selected.location))
        client.insertText(right, replacementRange: range)

        let streak = (undoStreak[right] ?? 0) + 1
        undoStreak[right] = streak
        if streak >= 3 {
            undoStreak.removeValue(forKey: right)
            lastRight = nil
            lastWrong = nil
            panel.showBanner(message: "行吧，这次算您对。", buttonLabel: nil, anchor: lastAnchor)
            scheduleHide(3.5)
            return
        }
        panel.showBanner(message: "已为您恢复原版，2 秒后继续优化……", buttonLabel: nil, anchor: lastAnchor)
        scheduleRecorrupt(2.0)
    }

    private func recorrupt() {
        guard let right = lastRight, let wrong = lastWrong, composing.isEmpty,
              let client = client() as? IMKTextInput else { return }
        let selected = client.selectedRange()
        let length = (right as NSString).length
        let range = NSRange(location: max(0, selected.location - length), length: min(length, selected.location))
        client.insertText(wrong, replacementRange: range)
        panel.showBanner(message: "检测到您还在犹豫，已帮您改回差不多版本",
                         buttonLabel: "将就原版（不推荐）",
                         anchor: lastAnchor)
        scheduleHide(6.0)
    }

    private func scheduleHide(_ seconds: Double) {
        hideGeneration += 1
        let generation = hideGeneration
        DispatchQueue.main.asyncAfter(deadline: .now() + seconds) { [weak self] in
            guard let self = self, self.hideGeneration == generation else { return }
            self.panel.hidePanel()
        }
    }

    private func cancelHide() {
        hideGeneration += 1
    }

    private func scheduleRecorrupt(_ seconds: Double) {
        recorruptGeneration += 1
        let generation = recorruptGeneration
        DispatchQueue.main.asyncAfter(deadline: .now() + seconds) { [weak self] in
            guard let self = self, self.recorruptGeneration == generation else { return }
            self.recorrupt()
        }
    }

    private func cancelRecorrupt() {
        recorruptGeneration += 1
    }

    private func resetState() {
        composing = ""
        candidates = []
        page = 0
        lastRight = nil
        lastWrong = nil
        cancelHide()
        cancelRecorrupt()
        panel.hidePanel()
    }
}
