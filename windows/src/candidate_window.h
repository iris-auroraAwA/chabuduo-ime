#pragma once

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

/**
 * 自绘候选窗 / 提示条：
 *   - 候选模式：左侧显示正在输入的拼音，右侧是候选词（第一个为琥珀色高亮）
 *   - 提示模式：「已为您优化：收到 → 瘦到」 + 「将就原版（不推荐）」按钮
 *   - 窗口不抢焦点（WS_EX_NOACTIVATE + MA_NOACTIVATE），点候选词直接提交
 */
class CandidateWindow {
public:
    static constexpr UINT_PTR kTimerHide = 1;
    static constexpr UINT_PTR kTimerRecorrupt = 2;

    std::function<void(int)> onPick;
    std::function<void(int)> onPage;   // 翻页：-1 上一页 / +1 下一页
    std::function<void()> onUndo;
    std::function<void(UINT_PTR)> onTimer;

    bool Create(HINSTANCE hInstance);
    void Destroy();

    /// 候选模式：items 为当前页候选；pageIndex 从 0 开始；firstIndex 为该页第一项在全部候选中的下标
    void ShowCandidates(const std::wstring& composing, const std::vector<std::wstring>& items, POINT anchor,
                        int pageIndex = 0, int pageCount = 1, int firstIndex = 0);
    void ShowBanner(const std::wstring& message, const std::wstring& buttonLabel, POINT anchor);
    void Hide();

    void StartTimer(UINT_PTR id, UINT ms);
    void KillTimer(UINT_PTR id);
    void KillAllTimers();

    HWND hwnd() const { return hwnd_; }

private:
    enum class Mode { Hidden, Candidates, Banner };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void EnsureFonts();
    void Layout();
    void Paint(HDC hdc);
    void Present(POINT anchor);
    int Scale(int v) const { return MulDiv(v, dpi_, 96); }

    HINSTANCE hInstance_ = nullptr;
    HWND hwnd_ = nullptr;
    Mode mode_ = Mode::Hidden;
    int dpi_ = 96;

    std::wstring composing_;
    std::vector<std::wstring> candidates_;
    std::wstring message_;
    std::wstring buttonLabel_;
    bool hasButton_ = false;

    std::vector<RECT> candidateRects_;
    RECT buttonRect_{};
    RECT prevRect_{}, nextRect_{}, pageTextRect_{};
    bool hasPager_ = false;
    int pageIndex_ = 0;
    int pageCount_ = 1;
    int firstIndex_ = 0;
    std::wstring pageLabel_;
    int composingWidth_ = 0;
    int width_ = 0;
    int height_ = 0;

    HFONT fontText_ = nullptr;
    HFONT fontSmall_ = nullptr;
    HFONT fontBold_ = nullptr;
    HFONT fontButton_ = nullptr;
};
