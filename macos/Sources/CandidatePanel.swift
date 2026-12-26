import Cocoa

/// 自绘候选窗 / 提示条（不抢焦点、不激活 App）。
/// 候选模式：左侧灰色拼音 + 候选词（第一个琥珀色高亮）
/// 提示模式：「已为您优化：收到 → 瘦到」 + 「将就原版（不推荐）」按钮
final class CandidatePanel: NSPanel {
    enum Mode { case hidden, candidates, banner }

    var onPick: ((Int) -> Void)?
    var onPage: ((Int) -> Void)?     // 翻页：-1 上一页 / +1 下一页
    var onUndo: (() -> Void)?

    fileprivate var mode: Mode = .hidden
    fileprivate var composing: String = ""
    fileprivate var candidates: [String] = []
    fileprivate var message: String = ""
    fileprivate var buttonLabel: String?
    fileprivate var candidateRects: [NSRect] = []
    fileprivate var buttonRect: NSRect = .zero
    fileprivate var prevRect: NSRect = .zero
    fileprivate var nextRect: NSRect = .zero
    fileprivate var pageTextRect: NSRect = .zero
    fileprivate var pageLabel: String = ""
    fileprivate var pageIndex: Int = 0
    fileprivate var pageCount: Int = 1
    fileprivate var composingWidth: CGFloat = 0

    private let pad: CGFloat = 12
    private let candidateHeight: CGFloat = 42
    private let bannerHeight: CGFloat = 40

    private let fontText = NSFont(name: "PingFang SC", size: 15) ?? NSFont.systemFont(ofSize: 15)
    private let fontSmall = NSFont(name: "PingFang SC", size: 12) ?? NSFont.systemFont(ofSize: 12)
    private let fontBold = NSFont(name: "PingFang SC Semibold", size: 15) ?? NSFont.boldSystemFont(ofSize: 15)
    private let fontButton = NSFont(name: "PingFang SC Semibold", size: 12) ?? NSFont.boldSystemFont(ofSize: 12)

    init() {
        super.init(contentRect: NSRect(x: 0, y: 0, width: 10, height: 10),
                   styleMask: [.borderless, .nonactivatingPanel],
                   backing: .buffered,
                   defer: false)
        isOpaque = false
        backgroundColor = .clear
        hasShadow = true
        level = .popUpMenu
        hidesOnDeactivate = false
        isReleasedWhenClosed = false
        collectionBehavior = [.canJoinAllSpaces, .transient, .ignoresCycle]
        let view = PanelView(frame: NSRect(x: 0, y: 0, width: 10, height: 10))
        view.panel = self
        contentView = view
    }

    override var canBecomeKey: Bool { return false }
    override var canBecomeMain: Bool { return false }

    required init?(coder: NSCoder) {
        fatalError("init(coder:) has not been implemented")
    }

    func showCandidates(composing: String, candidates: [String], anchor: NSRect,
                        pageIndex: Int = 0, pageCount: Int = 1) {
        mode = .candidates
        self.composing = composing
        self.candidates = candidates
        self.pageIndex = pageIndex
        self.pageCount = max(1, pageCount)
        self.buttonLabel = nil
        layout()
        place(anchor: anchor)
    }

    func showBanner(message: String, buttonLabel: String?, anchor: NSRect) {
        mode = .banner
        self.message = message
        self.buttonLabel = buttonLabel
        layout()
        place(anchor: anchor)
    }

    func hidePanel() {
        mode = .hidden
        orderOut(nil)
    }

    // MARK: - Layout

    private func textSize(_ text: String, font: NSFont) -> NSSize {
        return (text as NSString).size(withAttributes: [.font: font])
    }

    private func layout() {
        candidateRects = []
        buttonRect = .zero
        prevRect = .zero
        nextRect = .zero
        pageTextRect = .zero
        pageLabel = ""
        if mode == .candidates {
            let height = candidateHeight
            var x = pad
            composingWidth = textSize(composing, font: fontSmall).width
            x += composingWidth + 14
            if candidates.isEmpty {
                x += textSize("没有候选，空格直接上屏", font: fontSmall).width
                setContentSize(NSSize(width: x + pad, height: height))
                return
            }
            for (index, word) in candidates.enumerated() {
                let width = textSize(word, font: index == 0 ? fontBold : fontText).width + 22
                candidateRects.append(NSRect(x: x, y: 4, width: width, height: height - 8))
                x += width + 4
            }
            if pageCount > 1 {
                pageLabel = "\(pageIndex + 1)/\(pageCount)"
                let labelWidth = textSize(pageLabel, font: fontSmall).width
                let arrowWidth: CGFloat = 24
                x += 2
                prevRect = NSRect(x: x, y: 6, width: arrowWidth, height: height - 12)
                x += arrowWidth
                pageTextRect = NSRect(x: x, y: 6, width: labelWidth, height: height - 12)
                x += labelWidth
                nextRect = NSRect(x: x, y: 6, width: arrowWidth, height: height - 12)
                x += arrowWidth
            }
            setContentSize(NSSize(width: x + pad, height: height))
        } else if mode == .banner {
            let height = bannerHeight
            let textWidth = textSize(message, font: fontText).width
            var buttonWidth: CGFloat = 0
            if let label = buttonLabel {
                buttonWidth = textSize(label, font: fontButton).width + 22
            }
            var width = pad + textWidth + (buttonLabel != nil ? 12 + buttonWidth : 0) + pad
            width = max(width, 220)
            setContentSize(NSSize(width: width, height: height))
            if buttonLabel != nil {
                buttonRect = NSRect(x: width - pad - buttonWidth, y: 7, width: buttonWidth, height: height - 14)
            }
        }
    }

    private func place(anchor: NSRect) {
        let screen = NSScreen.main ?? NSScreen.screens.first
        let visible = screen?.visibleFrame ?? NSRect(x: 0, y: 0, width: 1440, height: 900)
        var x = anchor.minX
        var y = anchor.minY - frame.height - 8
        if y < visible.minY + 8 { y = anchor.maxY + 8 }
        if x + frame.width > visible.maxX - 8 { x = visible.maxX - 8 - frame.width }
        if x < visible.minX + 8 { x = visible.minX + 8 }
        setFrameOrigin(NSPoint(x: x, y: y))
        orderFrontRegardless()
        contentView?.needsDisplay = true
    }

    // MARK: - Drawing

    fileprivate func drawContents(in bounds: NSRect) {
        let isBanner = (mode == .banner)
        let background = isBanner
            ? NSColor(calibratedRed: 1.0, green: 0.953, blue: 0.863, alpha: 1)
            : NSColor.white
        let borderColor = isBanner
            ? NSColor(calibratedRed: 0.91, green: 0.57, blue: 0.18, alpha: 1)
            : NSColor(calibratedRed: 0.88, green: 0.85, blue: 0.78, alpha: 1)

        let outline = NSBezierPath(roundedRect: bounds.insetBy(dx: 0.5, dy: 0.5), xRadius: 6, yRadius: 6)
        background.setFill()
        outline.fill()
        borderColor.setStroke()
        outline.lineWidth = 1
        outline.stroke()

        let height = bounds.height
        let mutedColor = NSColor(calibratedRed: 0.6, green: 0.57, blue: 0.5, alpha: 1)
        let inkColor = NSColor(calibratedRed: 0.17, green: 0.17, blue: 0.17, alpha: 1)
        // 与 Android 端 Ui.AMBER_DARK(#B9650F) 对齐
        let amberDark = NSColor(calibratedRed: 0.725, green: 0.396, blue: 0.059, alpha: 1)
        let bannerInk = NSColor(calibratedRed: 0.48, green: 0.31, blue: 0.04, alpha: 1)

        if mode == .candidates {
            let pinyinRect = NSRect(x: pad, y: (height - 16) / 2, width: composingWidth + 4, height: 16)
            (composing as NSString).draw(in: pinyinRect, withAttributes: [.font: fontSmall, .foregroundColor: mutedColor])

            if candidates.isEmpty {
                let hint = "没有候选，空格直接上屏" as NSString
                let hintSize = hint.size(withAttributes: [.font: fontSmall])
                hint.draw(at: NSPoint(x: pad + composingWidth + 14, y: (height - hintSize.height) / 2),
                          withAttributes: [.font: fontSmall, .foregroundColor: mutedColor])
                return
            }

            for (index, rect) in candidateRects.enumerated() where index < candidates.count {
                if index == 0 {
                    let highlight = NSBezierPath(roundedRect: rect, xRadius: 6, yRadius: 6)
                    NSColor(calibratedRed: 1.0, green: 0.94, blue: 0.84, alpha: 1).setFill()
                    highlight.fill()
                    NSColor(calibratedRed: 0.96, green: 0.78, blue: 0.55, alpha: 1).setStroke()
                    highlight.lineWidth = 1
                    highlight.stroke()
                }
                let font = index == 0 ? fontBold : fontText
                let color = index == 0 ? amberDark : inkColor
                let word = candidates[index] as NSString
                let size = word.size(withAttributes: [.font: font])
                word.draw(at: NSPoint(x: rect.midX - size.width / 2, y: rect.midY - size.height / 2),
                          withAttributes: [.font: font, .foregroundColor: color])
            }

            if pageCount > 1 {
                let label = pageLabel as NSString
                let attrs: [NSAttributedString.Key: Any] = [.font: fontSmall, .foregroundColor: mutedColor]
                let size = label.size(withAttributes: attrs)
                label.draw(at: NSPoint(x: pageTextRect.midX - size.width / 2,
                                       y: pageTextRect.midY - size.height / 2),
                           withAttributes: attrs)
                drawChevron(in: prevRect, left: true, enabled: pageIndex > 0, color: mutedColor)
                drawChevron(in: nextRect, left: false, enabled: pageIndex + 1 < pageCount, color: mutedColor)
            }
        } else if mode == .banner {
            let messageText = message as NSString
            let messageSize = messageText.size(withAttributes: [.font: fontText])
            let rightEdge = (buttonLabel != nil ? buttonRect.minX - 10 : bounds.maxX - pad)
            let drawRect = NSRect(x: pad, y: (height - messageSize.height) / 2,
                                  width: max(0, rightEdge - pad), height: messageSize.height)
            messageText.draw(in: drawRect, withAttributes: [.font: fontText, .foregroundColor: bannerInk])

            if let label = buttonLabel {
                let buttonPath = NSBezierPath(roundedRect: buttonRect, xRadius: 11, yRadius: 11)
                NSColor(calibratedRed: 0.91, green: 0.57, blue: 0.18, alpha: 1).setFill()
                buttonPath.fill()
                let text = label as NSString
                let size = text.size(withAttributes: [.font: fontButton])
                text.draw(at: NSPoint(x: buttonRect.midX - size.width / 2, y: buttonRect.midY - size.height / 2),
                          withAttributes: [.font: fontButton, .foregroundColor: NSColor.white])
            }
        }
    }

    private func drawChevron(in rect: NSRect, left: Bool, enabled: Bool, color: NSColor) {
        let path = NSBezierPath()
        let cx = rect.midX
        let cy = rect.midY
        let dx: CGFloat = 3
        let dy: CGFloat = 5
        if left {
            path.move(to: NSPoint(x: cx + dx, y: cy - dy))
            path.line(to: NSPoint(x: cx - dx, y: cy))
            path.line(to: NSPoint(x: cx + dx, y: cy + dy))
        } else {
            path.move(to: NSPoint(x: cx - dx, y: cy - dy))
            path.line(to: NSPoint(x: cx + dx, y: cy))
            path.line(to: NSPoint(x: cx - dx, y: cy + dy))
        }
        (enabled ? color : NSColor(calibratedWhite: 0.8, alpha: 1)).setStroke()
        path.lineWidth = 1.2
        path.stroke()
    }

    fileprivate func handleClick(_ point: NSPoint) {
        if mode == .banner {
            if buttonLabel != nil && buttonRect.contains(point) {
                onUndo?()
            }
            return
        }
        if mode == .candidates {
            if pageCount > 1 {
                if prevRect.contains(point) {
                    if pageIndex > 0 { onPage?(-1) }
                    return
                }
                if nextRect.contains(point) {
                    if pageIndex + 1 < pageCount { onPage?(1) }
                    return
                }
            }
            for (index, rect) in candidateRects.enumerated() where rect.contains(point) {
                onPick?(index)
                return
            }
        }
    }
}

final class PanelView: NSView {
    weak var panel: CandidatePanel?

    override var isFlipped: Bool { return true }

    override func draw(_ dirtyRect: NSRect) {
        panel?.drawContents(in: bounds)
    }

    override func mouseDown(with event: NSEvent) {
        let point = convert(event.locationInWindow, from: nil)
        panel?.handleClick(point)
    }

    override func acceptsFirstMouse(for event: NSEvent?) -> Bool {
        return true
    }
}
