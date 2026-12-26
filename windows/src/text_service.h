#pragma once

#include <windows.h>
#include <msctf.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "candidate_window.h"
#include "cloud_sync.h"
#include "engine.h"

extern HINSTANCE g_hInstance;
extern LONG g_objectCount;

/**
 * 差不多输入法 Windows 文本服务（TSF）。
 * 实现 ITfTextInputProcessor / ITfThreadMgrEventSink / ITfKeyEventSink / ITfCompositionSink：
 *   打拼音 -> 组合串 + 候选窗 -> 选词上屏时按档位/词频拦截改写 -> 「已为您优化」提示条
 *   点「将就原版（不推荐）」-> 还原，2 秒后再次改回；同一词连点 3 次放行（事不过三）
 */
class CTextService : public ITfTextInputProcessor,
                     public ITfThreadMgrEventSink,
                     public ITfKeyEventSink,
                     public ITfCompositionSink {
public:
    CTextService();
    ~CTextService();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // ITfTextInputProcessor
    STDMETHODIMP Activate(ITfThreadMgr* ptim, TfClientId tid) override;
    STDMETHODIMP Deactivate() override;

    // ITfThreadMgrEventSink
    STDMETHODIMP OnInitDocumentMgr(ITfDocumentMgr* pdim) override;
    STDMETHODIMP OnUninitDocumentMgr(ITfDocumentMgr* pdim) override;
    STDMETHODIMP OnSetFocus(ITfDocumentMgr* pdimFocus, ITfDocumentMgr* pdimPrevFocus) override;
    STDMETHODIMP OnPushContext(ITfContext* pic) override;
    STDMETHODIMP OnPopContext(ITfContext* pic) override;

    // ITfKeyEventSink
    STDMETHODIMP OnSetFocus(WINBOOL fForeground) override;
    STDMETHODIMP OnTestKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam, WINBOOL* pfEaten) override;
    STDMETHODIMP OnTestKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam, WINBOOL* pfEaten) override;
    STDMETHODIMP OnKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam, WINBOOL* pfEaten) override;
    STDMETHODIMP OnKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam, WINBOOL* pfEaten) override;
    STDMETHODIMP OnPreservedKey(ITfContext* pic, REFGUID rguid, WINBOOL* pfEaten) override;

    // ITfCompositionSink
    STDMETHODIMP OnCompositionTerminated(TfEditCookie ecWrite, ITfComposition* pComposition) override;

private:
    HRESULT RunEditSession(ITfContext* context, DWORD flags, const std::function<HRESULT(TfEditCookie)>& fn);
    void SetContext(ITfContext* context);
    void StartComposition(ITfContext* pic, const std::wstring& text);
    void UpdateCompositionText(ITfContext* pic, const std::wstring& text);
    void CommitComposition(ITfContext* pic, const std::wstring& finalText);
    HRESULT ReplaceBeforeCaret(TfEditCookie ec, ITfContext* context, size_t count, const std::wstring& text);

    POINT QueryAnchor(ITfContext* pic);
    void HandleLetter(ITfContext* pic, wchar_t ch);
    void HandleBackspace(ITfContext* pic);
    void HandleSelect(ITfContext* pic, int index);
    void UpdateCandidateWindow();
    void ChangePage(int delta);
    void CommitRawAndClear(ITfContext* pic);
    void CancelComposition(ITfContext* pic);
    void UndoLast();
    void Recorrupt();
    void OnWindowTimer(UINT_PTR id);

    int ReadLevel() const;
    bool ReadSmart() const;
    void Teardown();

    LONG refCount_ = 1;
    bool active_ = false;

    ITfThreadMgr* threadMgr_ = nullptr;
    TfClientId clientId_ = 0;
    DWORD threadMgrSinkCookie_ = 0xFFFFFFFF;
    ITfKeystrokeMgr* keystrokeMgr_ = nullptr;
    ITfContext* context_ = nullptr;
    ITfComposition* composition_ = nullptr;
    ITfRange* range_ = nullptr;

    std::wstring composing_;
    std::vector<std::wstring> candidates_;
    int page_ = 0;                 // 候选窗当前页（每页 kPageSize 个）
    static constexpr int kPageSize = 9;
    std::wstring lastRight_;
    std::wstring lastWrong_;
    POINT lastAnchor_{0, 0};
    std::map<std::wstring, int> undoStreak_;

    ChabuduoEngine engine_;
    CandidateWindow window_;
    CloudSync cloudSync_;
};
