#include "candidate_window.h"

#include <windowsx.h>

#include <algorithm>

namespace {

constexpr wchar_t kClassName[] = L"ChabuduoCandidateWindow";

// 与 Android 端同一套暖纸琥珀色（Ui.kt / KeyboardView.kt）
const COLORREF kInk = RGB(43, 43, 43);          // #2B2B2B
const COLORREF kMuted = RGB(138, 127, 106);     // #8A7F6A
const COLORREF kAmber = RGB(232, 145, 45);      // #E8912D
const COLORREF kAmberDark = RGB(185, 101, 15);  // #B9650F（首选文字与安卓一致）
const COLORREF kAmberSoft = RGB(255, 240, 214); // #FFF0D6
const COLORREF kAmberBorder = RGB(242, 195, 125);
const COLORREF kBannerBg = RGB(255, 243, 220);  // #FFF3DC
const COLORREF kBannerInk = RGB(122, 78, 11);   // #7A4E0B
const COLORREF kBorder = RGB(224, 216, 200);    // #E0D8C8

}  // namespace

bool CandidateWindow::Create(HINSTANCE hInstance) {
    hInstance_ = hInstance;
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &CandidateWindow::WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kClassName, L"差不多输入法", WS_POPUP,
        0, 0, 10, 10, nullptr, nullptr, hInstance, this);
    if (!hwnd_) return false;

    HDC dc = GetDC(hwnd_);
    if (dc) {
        dpi_ = GetDeviceCaps(dc, LOGPIXELSX);
        ReleaseDC(hwnd_, dc);
    }
    if (dpi_ <= 0) dpi_ = 96;
    EnsureFonts();
    return true;
}

void CandidateWindow::Destroy() {
    KillAllTimers();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (fontText_) { DeleteObject(fontText_); fontText_ = nullptr; }
    if (fontSmall_) { DeleteObject(fontSmall_); fontSmall_ = nullptr; }
    if (fontBold_) { DeleteObject(fontBold_); fontBold_ = nullptr; }
    if (fontButton_) { DeleteObject(fontButton_); fontButton_ = nullptr; }
    UnregisterClassW(kClassName, hInstance_);
}

void CandidateWindow::EnsureFonts() {
    if (fontText_) return;
    auto make = [this](int pt, int weight) {
        return CreateFontW(
            -MulDiv(pt, dpi_, 72), 0, 0, 0, weight, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
    };
    fontText_ = make(12, FW_NORMAL);
    fontSmall_ = make(10, FW_NORMAL);
    fontBold_ = make(12, FW_BOLD);
    fontButton_ = make(10, FW_BOLD);
}

void CandidateWindow::StartTimer(UINT_PTR id, UINT ms) {
    if (hwnd_) SetTimer(hwnd_, id, ms, nullptr);
}

void CandidateWindow::KillTimer(UINT_PTR id) {
    if (hwnd_) ::KillTimer(hwnd_, id);
}

void CandidateWindow::KillAllTimers() {
    if (hwnd_) {
        ::KillTimer(hwnd_, kTimerHide);
        ::KillTimer(hwnd_, kTimerRecorrupt);
    }
}

void CandidateWindow::ShowCandidates(const std::wstring& composing, const std::vector<std::wstring>& candidates,
                                     POINT anchor, int pageIndex, int pageCount, int firstIndex) {
    if (!hwnd_) return;
    mode_ = Mode::Candidates;
    composing_ = composing;
    candidates_ = candidates;
    pageIndex_ = pageIndex;
    pageCount_ = pageCount < 1 ? 1 : pageCount;
    firstIndex_ = firstIndex;
    hasButton_ = false;
    Present(anchor);
}

void CandidateWindow::ShowBanner(const std::wstring& message, const std::wstring& buttonLabel, POINT anchor) {
    if (!hwnd_) return;
    mode_ = Mode::Banner;
    message_ = message;
    buttonLabel_ = buttonLabel;
    hasButton_ = !buttonLabel.empty();
    Present(anchor);
}

void CandidateWindow::Hide() {
    if (!hwnd_) return;
    mode_ = Mode::Hidden;
    ShowWindow(hwnd_, SW_HIDE);
}

void CandidateWindow::Layout() {
    EnsureFonts();
    HDC dc = GetDC(hwnd_);
    if (!dc) return;
    HGDIOBJ oldFont = SelectObject(dc, fontText_);
    candidateRects_.clear();
    composingWidth_ = 0;
    buttonRect_ = {};

    const int pad = Scale(12);
    const int gap = Scale(14);
    SIZE sz = {};

    if (mode_ == Mode::Candidates) {
        const int h = Scale(42);
        int x = pad;
        SelectObject(dc, fontSmall_);
        GetTextExtentPoint32W(dc, composing_.c_str(), (int)composing_.size(), &sz);
        composingWidth_ = sz.cx;
        x += composingWidth_ + gap;

        if (candidates_.empty()) {
            const wchar_t* hint = L"没有候选，空格直接上屏";
            SelectObject(dc, fontSmall_);
            GetTextExtentPoint32W(dc, hint, (int)wcslen(hint), &sz);
            x += sz.cx;
            width_ = x + pad;
            height_ = h;
            SelectObject(dc, oldFont);
            ReleaseDC(hwnd_, dc);
            return;
        }

        for (size_t i = 0; i < candidates_.size(); ++i) {
            SelectObject(dc, i == 0 ? fontBold_ : fontText_);
            GetTextExtentPoint32W(dc, candidates_[i].c_str(), (int)candidates_[i].size(), &sz);
            int w = Scale(18) + sz.cx + Scale(20);
            RECT r = {x, Scale(4), x + w, h - Scale(4)};
            candidateRects_.push_back(r);
            x += w + Scale(4);
        }

        // 翻页控件：‹ 1/3 ›
        hasPager_ = false;
        pageLabel_.clear();
        prevRect_ = {};
        nextRect_ = {};
        if (pageCount_ > 1) {
            hasPager_ = true;
            wchar_t pbuf[32] = {0};
            wsprintfW(pbuf, L"%d/%d", pageIndex_ + 1, pageCount_);
            pageLabel_ = pbuf;
            SelectObject(dc, fontSmall_);
            GetTextExtentPoint32W(dc, pageLabel_.c_str(), (int)pageLabel_.size(), &sz);
            int arrowW = Scale(24);
            x += Scale(2);
            prevRect_ = {x, Scale(6), x + arrowW, h - Scale(6)};
            x += arrowW;
            RECT pr = {x, Scale(6), x + sz.cx, h - Scale(6)};
            x += sz.cx;
            nextRect_ = {x, Scale(6), x + arrowW, h - Scale(6)};
            x += arrowW;
            pageTextRect_ = pr;
        }
        width_ = x + pad;
        height_ = h;
    } else if (mode_ == Mode::Banner) {
        const int h = Scale(40);
        SelectObject(dc, fontText_);
        GetTextExtentPoint32W(dc, message_.c_str(), (int)message_.size(), &sz);
        int textW = sz.cx;
        int btnW = 0;
        if (hasButton_) {
            SelectObject(dc, fontButton_);
            GetTextExtentPoint32W(dc, buttonLabel_.c_str(), (int)buttonLabel_.size(), &sz);
            btnW = sz.cx + Scale(22);
        }
        int w = pad + textW + (hasButton_ ? Scale(12) + btnW : 0) + pad;
        if (w < Scale(220)) w = Scale(220);
        width_ = w;
        height_ = h;
        if (hasButton_) {
            buttonRect_ = {width_ - pad - btnW, Scale(7), width_ - pad, h - Scale(7)};
        }
    }

    SelectObject(dc, oldFont);
    ReleaseDC(hwnd_, dc);
}

void CandidateWindow::Present(POINT anchor) {
    Layout();
    HMONITOR mon = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(mon, &mi);

    int x = anchor.x;
    int y = anchor.y + Scale(8);
    if (x + width_ > mi.rcWork.right) x = mi.rcWork.right - width_ - Scale(8);
    if (x < mi.rcWork.left) x = mi.rcWork.left + Scale(8);
    if (y + height_ > mi.rcWork.bottom) y = anchor.y - height_ - Scale(14);
    if (y < mi.rcWork.top) y = mi.rcWork.top + Scale(8);

    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, width_, height_, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    // 圆角窗口区域，和设置窗口风格统一
    HRGN rgn = CreateRoundRectRgn(0, 0, width_ + 1, height_ + 1, Scale(12), Scale(12));
    SetWindowRgn(hwnd_, rgn, TRUE);
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void CandidateWindow::Paint(HDC hdc) {
    RECT rc = {0, 0, width_, height_};
    const bool banner = (mode_ == Mode::Banner);

    HBRUSH bg = CreateSolidBrush(banner ? kBannerBg : RGB(255, 255, 255));
    FillRect(hdc, &rc, bg);
    DeleteObject(bg);

    HPEN borderPen = CreatePen(PS_SOLID, 1, banner ? kAmber : kBorder);
    HGDIOBJ oldPen = SelectObject(hdc, borderPen);
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, 0, 0, width_, height_);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(borderPen);

    SetBkMode(hdc, TRANSPARENT);

    if (mode_ == Mode::Candidates) {
        const int pad = Scale(12);
        RECT pr = {pad, 0, pad + composingWidth_ + Scale(4), height_};
        SelectObject(hdc, fontSmall_);
        SetTextColor(hdc, kMuted);
        DrawTextW(hdc, composing_.c_str(), (int)composing_.size(), &pr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        if (candidates_.empty()) {
            RECT hr = {pad + composingWidth_ + Scale(14), 0, width_ - pad, height_};
            SetTextColor(hdc, kMuted);
            DrawTextW(hdc, L"没有候选，空格直接上屏", -1, &hr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            return;
        }

        for (size_t i = 0; i < candidateRects_.size() && i < candidates_.size(); ++i) {
            RECT r = candidateRects_[i];
            const bool sel = (i == 0);
            if (sel) {
                HBRUSH soft = CreateSolidBrush(kAmberSoft);
                HPEN pen = CreatePen(PS_SOLID, 1, kAmberBorder);
                HGDIOBJ op = SelectObject(hdc, pen);
                HGDIOBJ ob = SelectObject(hdc, soft);
                RoundRect(hdc, r.left, r.top, r.right, r.bottom, Scale(6), Scale(6));
                SelectObject(hdc, ob);
                SelectObject(hdc, op);
                DeleteObject(pen);
                DeleteObject(soft);
            }
            wchar_t num[8] = {0};
            wsprintfW(num, L"%d", (int)i + 1);
            RECT nr = {r.left + Scale(7), r.top, r.left + Scale(17), r.bottom};
            SelectObject(hdc, fontSmall_);
            SetTextColor(hdc, sel ? kAmberDark : kMuted);
            DrawTextW(hdc, num, (int)wcslen(num), &nr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            RECT wr = {r.left + Scale(16), r.top, r.right - Scale(4), r.bottom};
            SelectObject(hdc, sel ? fontBold_ : fontText_);
            SetTextColor(hdc, sel ? kAmberDark : kInk);
            DrawTextW(hdc, candidates_[i].c_str(), (int)candidates_[i].size(), &wr,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }

        if (hasPager_) {
            SelectObject(hdc, fontSmall_);
            SetTextColor(hdc, kMuted);
            DrawTextW(hdc, pageLabel_.c_str(), (int)pageLabel_.size(), &pageTextRect_,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            auto chevron = [&](const RECT& r, bool left, bool enabled) {
                int cx = (r.left + r.right) / 2;
                int cy = (r.top + r.bottom) / 2;
                int dx = Scale(3), dy = Scale(5);
                HPEN pen = CreatePen(PS_SOLID, 1, enabled ? kMuted : RGB(205, 205, 205));
                HGDIOBJ op = SelectObject(hdc, pen);
                if (left) {
                    MoveToEx(hdc, cx + dx, cy - dy, nullptr);
                    LineTo(hdc, cx - dx, cy);
                    LineTo(hdc, cx + dx, cy + dy);
                } else {
                    MoveToEx(hdc, cx - dx, cy - dy, nullptr);
                    LineTo(hdc, cx + dx, cy);
                    LineTo(hdc, cx - dx, cy + dy);
                }
                SelectObject(hdc, op);
                DeleteObject(pen);
            };
            chevron(prevRect_, true, pageIndex_ > 0);
            chevron(nextRect_, false, pageIndex_ + 1 < pageCount_);
        }
        return;
    }

    if (mode_ == Mode::Banner) {
        const int pad = Scale(12);
        RECT tr = {pad, 0, width_ - (hasButton_ ? (width_ - buttonRect_.left) : pad), height_};
        SelectObject(hdc, fontText_);
        SetTextColor(hdc, kBannerInk);
        DrawTextW(hdc, message_.c_str(), (int)message_.size(), &tr,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

        if (hasButton_) {
            HBRUSH amber = CreateSolidBrush(kAmber);
            HPEN pen = CreatePen(PS_SOLID, 1, kAmber);
            HGDIOBJ op = SelectObject(hdc, pen);
            HGDIOBJ ob = SelectObject(hdc, amber);
            RoundRect(hdc, buttonRect_.left, buttonRect_.top, buttonRect_.right, buttonRect_.bottom, Scale(6), Scale(6));
            SelectObject(hdc, ob);
            SelectObject(hdc, op);
            DeleteObject(pen);
            DeleteObject(amber);

            SelectObject(hdc, fontButton_);
            SetTextColor(hdc, RGB(255, 255, 255));
            DrawTextW(hdc, buttonLabel_.c_str(), (int)buttonLabel_.size(), &buttonRect_,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }
}

LRESULT CALLBACK CandidateWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    CandidateWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<CandidateWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<CandidateWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CandidateWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd_, &ps);
            if (hdc) {
                HDC mem = CreateCompatibleDC(hdc);
                HBITMAP bmp = CreateCompatibleBitmap(hdc, width_, height_);
                HGDIOBJ old = SelectObject(mem, bmp);
                Paint(mem);
                BitBlt(hdc, 0, 0, width_, height_, mem, 0, 0, SRCCOPY);
                SelectObject(mem, old);
                DeleteObject(bmp);
                DeleteDC(mem);
            }
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_MOUSEMOVE: {
            if (mode_ == Mode::Candidates) {
                POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                bool hand = false;
                for (const auto& r : candidateRects_)
                    if (PtInRect(&r, pt)) { hand = true; break; }
                if (!hand && hasPager_) {
                    if ((PtInRect(&prevRect_, pt) && pageIndex_ > 0) ||
                        (PtInRect(&nextRect_, pt) && pageIndex_ + 1 < pageCount_))
                        hand = true;
                }
                SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (mode_ == Mode::Banner && hasButton_ && PtInRect(&buttonRect_, pt)) {
                if (onUndo) onUndo();
                return 0;
            }
            if (mode_ == Mode::Candidates) {
                if (hasPager_) {
                    if (PtInRect(&prevRect_, pt)) {
                        if (pageIndex_ > 0 && onPage) onPage(-1);
                        return 0;
                    }
                    if (PtInRect(&nextRect_, pt)) {
                        if (pageIndex_ + 1 < pageCount_ && onPage) onPage(1);
                        return 0;
                    }
                }
                for (size_t i = 0; i < candidateRects_.size(); ++i) {
                    if (PtInRect(&candidateRects_[i], pt)) {
                        if (onPick) onPick(firstIndex_ + (int)i);
                        return 0;
                    }
                }
            }
            return 0;
        }
        case WM_TIMER:
            if (onTimer) onTimer((UINT_PTR)wParam);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}
