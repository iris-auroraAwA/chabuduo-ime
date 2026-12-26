#include "text_service.h"

#include <cwctype>

namespace {

class CEditSession : public ITfEditSession {
public:
    explicit CEditSession(std::function<HRESULT(TfEditCookie)> fn) : fn_(std::move(fn)) {}

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_INVALIDARG;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfEditSession)) {
            *ppv = static_cast<ITfEditSession*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return (ULONG)InterlockedIncrement(&ref_); }
    STDMETHODIMP_(ULONG) Release() override {
        LONG c = InterlockedDecrement(&ref_);
        if (c == 0) delete this;
        return (ULONG)c;
    }
    STDMETHODIMP DoEditSession(TfEditCookie ec) override { return fn_(ec); }

private:
    LONG ref_ = 1;
    std::function<HRESULT(TfEditCookie)> fn_;
};

bool IsModifierDown() {
    return (GetKeyState(VK_CONTROL) & 0x8000) || (GetKeyState(VK_MENU) & 0x8000) ||
           (GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000);
}

bool IsLetterKey(WPARAM vk) { return vk >= 'A' && vk <= 'Z'; }

bool IsDigitKey(WPARAM vk) {
    return (vk >= '1' && vk <= '9') || (vk >= VK_NUMPAD1 && vk <= VK_NUMPAD9);
}

int DigitValue(WPARAM vk) {
    if (vk >= '1' && vk <= '9') return (int)(vk - '0');
    if (vk >= VK_NUMPAD1 && vk <= VK_NUMPAD9) return (int)(vk - VK_NUMPAD0);
    return -1;
}

bool IsPagePrevKey(WPARAM vk) {
    return vk == VK_OEM_MINUS || vk == VK_PRIOR || vk == VK_OEM_COMMA || vk == VK_LEFT;
}

bool IsPageNextKey(WPARAM vk) {
    return vk == VK_OEM_PLUS || vk == VK_NEXT || vk == VK_OEM_PERIOD || vk == VK_RIGHT;
}

bool IsHandledWhileComposing(WPARAM vk) {
    if (IsLetterKey(vk) || IsDigitKey(vk)) return true;
    if (IsPagePrevKey(vk) || IsPageNextKey(vk)) return true;
    switch (vk) {
        case VK_SPACE:
        case VK_BACK:
        case VK_RETURN:
        case VK_ESCAPE:
            return true;
        default:
            return false;
    }
}

DWORD ReadDwordSetting(const wchar_t* name, DWORD defaultValue) {
    DWORD value = defaultValue;
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\ChabuduoIME", name, RRF_RT_REG_DWORD, nullptr, &value, &size) !=
        ERROR_SUCCESS) {
        return defaultValue;
    }
    return value;
}

}  // namespace

CTextService::CTextService() {
    InterlockedIncrement(&g_objectCount);
}

CTextService::~CTextService() {
    Teardown();
    InterlockedDecrement(&g_objectCount);
}

// ------------------------------------------------------------------ IUnknown

STDMETHODIMP CTextService::QueryInterface(REFIID riid, void** ppvObj) {
    if (!ppvObj) return E_INVALIDARG;
    *ppvObj = nullptr;
    if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfTextInputProcessor)) {
        *ppvObj = static_cast<ITfTextInputProcessor*>(this);
    } else if (IsEqualIID(riid, IID_ITfThreadMgrEventSink)) {
        *ppvObj = static_cast<ITfThreadMgrEventSink*>(this);
    } else if (IsEqualIID(riid, IID_ITfKeyEventSink)) {
        *ppvObj = static_cast<ITfKeyEventSink*>(this);
    } else if (IsEqualIID(riid, IID_ITfCompositionSink)) {
        *ppvObj = static_cast<ITfCompositionSink*>(this);
    } else {
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG) CTextService::AddRef() {
    return (ULONG)InterlockedIncrement(&refCount_);
}

STDMETHODIMP_(ULONG) CTextService::Release() {
    LONG c = InterlockedDecrement(&refCount_);
    if (c == 0) delete this;
    return (ULONG)c;
}

// ------------------------------------------------------- ITfTextInputProcessor

STDMETHODIMP CTextService::Activate(ITfThreadMgr* ptim, TfClientId tid) {
    if (!ptim) return E_INVALIDARG;
    if (active_) return S_OK;

    threadMgr_ = ptim;
    threadMgr_->AddRef();
    clientId_ = tid;

    // 加载与 Android/macOS 共用的词库与规则（与 DLL 同目录）
    wchar_t modulePath[MAX_PATH] = {0};
    GetModuleFileNameW(g_hInstance, modulePath, MAX_PATH);
    std::wstring path(modulePath);
    size_t slash = path.find_last_of(L"\\/");
    std::wstring dir = (slash == std::wstring::npos) ? L"." : path.substr(0, slash);
    engine_.Load(dir);

    if (window_.Create(g_hInstance)) {
        window_.onPick = [this](int index) {
            if (context_) HandleSelect(context_, index);
        };
        window_.onPage = [this](int delta) { ChangePage(delta); };
        window_.onUndo = [this]() { UndoLast(); };
        window_.onTimer = [this](UINT_PTR id) { OnWindowTimer(id); };
    }

    ITfSource* source = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfSource, (void**)&source)) && source) {
        source->AdviseSink(IID_ITfThreadMgrEventSink, static_cast<ITfThreadMgrEventSink*>(this),
                           &threadMgrSinkCookie_);
        source->Release();
    }
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfKeystrokeMgr, (void**)&keystrokeMgr_)) && keystrokeMgr_) {
        keystrokeMgr_->AdviseKeyEventSink(clientId_, static_cast<ITfKeyEventSink*>(this), TRUE);
    }

    ITfDocumentMgr* docMgr = nullptr;
    if (SUCCEEDED(threadMgr_->GetFocus(&docMgr)) && docMgr) {
        ITfContext* ctx = nullptr;
        if (SUCCEEDED(docMgr->GetTop(&ctx)) && ctx) {
            SetContext(ctx);
            ctx->Release();
        }
        docMgr->Release();
    }

    cloudSync_.Start();
    active_ = true;
    return S_OK;
}

STDMETHODIMP CTextService::Deactivate() {
    Teardown();
    return S_OK;
}

void CTextService::Teardown() {
    cloudSync_.Stop();
    window_.KillAllTimers();
    window_.Hide();

    if (keystrokeMgr_) {
        keystrokeMgr_->UnadviseKeyEventSink(clientId_);
        keystrokeMgr_->Release();
        keystrokeMgr_ = nullptr;
    }
    if (threadMgr_) {
        if (threadMgrSinkCookie_ != 0xFFFFFFFF) {
            ITfSource* source = nullptr;
            if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfSource, (void**)&source)) && source) {
                source->UnadviseSink(threadMgrSinkCookie_);
                source->Release();
            }
            threadMgrSinkCookie_ = 0xFFFFFFFF;
        }
    }
    if (composition_) {
        composition_->Release();
        composition_ = nullptr;
    }
    if (range_) {
        range_->Release();
        range_ = nullptr;
    }
    if (context_) {
        context_->Release();
        context_ = nullptr;
    }
    if (threadMgr_) {
        threadMgr_->Release();
        threadMgr_ = nullptr;
    }
    window_.Destroy();
    composing_.clear();
    candidates_.clear();
    page_ = 0;
    lastRight_.clear();
    lastWrong_.clear();
    active_ = false;
}

// ----------------------------------------------------- ITfThreadMgrEventSink

STDMETHODIMP CTextService::OnInitDocumentMgr(ITfDocumentMgr* pdim) {
    return S_OK;
}

STDMETHODIMP CTextService::OnUninitDocumentMgr(ITfDocumentMgr* pdim) {
    return S_OK;
}

STDMETHODIMP CTextService::OnSetFocus(ITfDocumentMgr* pdimFocus, ITfDocumentMgr* pdimPrevFocus) {
    if (pdimFocus) {
        ITfContext* ctx = nullptr;
        if (SUCCEEDED(pdimFocus->GetTop(&ctx)) && ctx) {
            SetContext(ctx);
            ctx->Release();
        }
    } else {
        SetContext(nullptr);
    }
    return S_OK;
}

STDMETHODIMP CTextService::OnPushContext(ITfContext* pic) {
    if (pic) SetContext(pic);
    return S_OK;
}

STDMETHODIMP CTextService::OnPopContext(ITfContext* pic) {
    if (pic && pic == context_) {
        ITfDocumentMgr* docMgr = nullptr;
        if (SUCCEEDED(pic->GetDocumentMgr(&docMgr)) && docMgr) {
            ITfContext* top = nullptr;
            if (SUCCEEDED(docMgr->GetTop(&top)) && top && top != pic) {
                SetContext(top);
            }
            if (top) top->Release();
            docMgr->Release();
        }
    }
    return S_OK;
}

// ---------------------------------------------------------- ITfKeyEventSink

STDMETHODIMP CTextService::OnSetFocus(WINBOOL fForeground) {
    if (!fForeground) {
        window_.KillAllTimers();
        window_.Hide();
    }
    return S_OK;
}

STDMETHODIMP CTextService::OnTestKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam, WINBOOL* pfEaten) {
    if (!pfEaten) return E_INVALIDARG;
    *pfEaten = FALSE;
    if (IsModifierDown()) return S_OK;
    if (composing_.empty()) {
        if (IsLetterKey(wParam)) *pfEaten = TRUE;
    } else if (IsHandledWhileComposing(wParam)) {
        *pfEaten = TRUE;
    }
    return S_OK;
}

STDMETHODIMP CTextService::OnTestKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam, WINBOOL* pfEaten) {
    if (!pfEaten) return E_INVALIDARG;
    *pfEaten = (!composing_.empty() && IsHandledWhileComposing(wParam) && !IsModifierDown()) ? TRUE : FALSE;
    return S_OK;
}

STDMETHODIMP CTextService::OnKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam, WINBOOL* pfEaten) {
    if (!pfEaten) return E_INVALIDARG;
    *pfEaten = FALSE;
    if (IsModifierDown() || !pic) return S_OK;

    SetContext(pic);

    if (IsLetterKey(wParam)) {
        wchar_t ch = (wchar_t)towlower((wint_t)wParam);
        HandleLetter(pic, ch);
        *pfEaten = TRUE;
        return S_OK;
    }

    if (composing_.empty()) return S_OK;

    if (IsPagePrevKey(wParam)) {
        ChangePage(-1);
        *pfEaten = TRUE;
        return S_OK;
    }
    if (IsPageNextKey(wParam)) {
        ChangePage(1);
        *pfEaten = TRUE;
        return S_OK;
    }

    switch (wParam) {
        case VK_BACK:
            HandleBackspace(pic);
            *pfEaten = TRUE;
            break;
        case VK_SPACE:
        case VK_RETURN:
            if (!candidates_.empty()) {
                int first = page_ * kPageSize;
                if (first >= (int)candidates_.size()) first = 0;
                HandleSelect(pic, first);
            } else {
                CommitRawAndClear(pic);
            }
            *pfEaten = TRUE;
            break;
        case VK_ESCAPE:
            CancelComposition(pic);
            *pfEaten = TRUE;
            break;
        default: {
            int digit = DigitValue(wParam);
            int index = page_ * kPageSize + (digit - 1);
            if (digit >= 1 && index < (int)candidates_.size()) {
                HandleSelect(pic, index);
                *pfEaten = TRUE;
            }
            break;
        }
    }
    return S_OK;
}

STDMETHODIMP CTextService::OnKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam, WINBOOL* pfEaten) {
    if (!pfEaten) return E_INVALIDARG;
    *pfEaten = (!composing_.empty() && IsHandledWhileComposing(wParam) && !IsModifierDown()) ? TRUE : FALSE;
    return S_OK;
}

STDMETHODIMP CTextService::OnPreservedKey(ITfContext* pic, REFGUID rguid, WINBOOL* pfEaten) {
    if (pfEaten) *pfEaten = FALSE;
    return S_OK;
}

// ------------------------------------------------------- ITfCompositionSink

STDMETHODIMP CTextService::OnCompositionTerminated(TfEditCookie ecWrite, ITfComposition* pComposition) {
    if (pComposition && pComposition == composition_) {
        if (range_) {
            range_->Release();
            range_ = nullptr;
        }
        composition_->Release();
        composition_ = nullptr;
        composing_.clear();
        candidates_.clear();
    page_ = 0;
        window_.KillAllTimers();
        window_.Hide();
    }
    return S_OK;
}

// ----------------------------------------------------------------- internals

HRESULT CTextService::RunEditSession(ITfContext* context, DWORD flags,
                                     const std::function<HRESULT(TfEditCookie)>& fn) {
    if (!context) return E_FAIL;
    CEditSession* session = new CEditSession(fn);
    HRESULT hrSession = S_OK;
    HRESULT hr = context->RequestEditSession(clientId_, session, flags, &hrSession);
    session->Release();
    if (FAILED(hr)) return hr;
    return hrSession;
}

void CTextService::SetContext(ITfContext* context) {
    if (context_ == context) return;
    window_.KillAllTimers();
    window_.Hide();
    if (composition_) {
        composition_->Release();
        composition_ = nullptr;
    }
    if (range_) {
        range_->Release();
        range_ = nullptr;
    }
    composing_.clear();
    candidates_.clear();
    page_ = 0;
    if (context_) context_->Release();
    context_ = context;
    if (context_) context_->AddRef();
}

void CTextService::StartComposition(ITfContext* pic, const std::wstring& text) {
    RunEditSession(pic, TF_ES_SYNC | TF_ES_READWRITE, [&](TfEditCookie ec) -> HRESULT {
        ITfInsertAtSelection* insert = nullptr;
        HRESULT hr = pic->QueryInterface(IID_ITfInsertAtSelection, (void**)&insert);
        if (FAILED(hr) || !insert) return FAILED(hr) ? hr : E_FAIL;

        ITfRange* range = nullptr;
        hr = insert->InsertTextAtSelection(ec, TF_IAS_QUERYONLY, nullptr, 0, &range);
        insert->Release();
        if (FAILED(hr) || !range) return FAILED(hr) ? hr : E_FAIL;

        hr = range->SetText(ec, 0, text.c_str(), (LONG)text.size());
        if (SUCCEEDED(hr)) {
            ITfContextComposition* contextComposition = nullptr;
            if (SUCCEEDED(pic->QueryInterface(IID_ITfContextComposition, (void**)&contextComposition)) &&
                contextComposition) {
                ITfComposition* composition = nullptr;
                hr = contextComposition->StartComposition(ec, range, static_cast<ITfCompositionSink*>(this),
                                                          &composition);
                contextComposition->Release();
                if (SUCCEEDED(hr) && composition) {
                    if (composition_) composition_->Release();
                    composition_ = composition;
                    if (range_) range_->Release();
                    range->AddRef();
                    range_ = range;
                }
            }
        }
        range->Release();
        return hr;
    });
}

void CTextService::UpdateCompositionText(ITfContext* pic, const std::wstring& text) {
    RunEditSession(pic, TF_ES_SYNC | TF_ES_READWRITE, [&](TfEditCookie ec) -> HRESULT {
        if (!range_) return E_FAIL;
        return range_->SetText(ec, 0, text.c_str(), (LONG)text.size());
    });
}

void CTextService::CommitComposition(ITfContext* pic, const std::wstring& finalText) {
    ITfComposition* composition = composition_;
    ITfRange* range = range_;
    composition_ = nullptr;
    range_ = nullptr;
    if (composition) composition->AddRef();
    if (range) range->AddRef();

    RunEditSession(pic, TF_ES_SYNC | TF_ES_READWRITE, [&](TfEditCookie ec) -> HRESULT {
        HRESULT hr = S_OK;
        if (range) hr = range->SetText(ec, 0, finalText.c_str(), (LONG)finalText.size());
        if (composition) composition->EndComposition(ec);
        return hr;
    });

    if (range) range->Release();
    if (composition) composition->Release();
}

HRESULT CTextService::ReplaceBeforeCaret(TfEditCookie ec, ITfContext* context, size_t count,
                                         const std::wstring& text) {
    TF_SELECTION selection = {};
    ULONG fetched = 0;
    HRESULT hr = context->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &fetched);
    if (FAILED(hr) || fetched == 0 || !selection.range) return FAILED(hr) ? hr : E_FAIL;

    LONG shifted = 0;
    hr = selection.range->ShiftStart(ec, -(LONG)count, &shifted, nullptr);
    if (SUCCEEDED(hr)) {
        hr = selection.range->SetText(ec, 0, text.c_str(), (LONG)text.size());
    }
    selection.range->Release();
    return hr;
}

POINT CTextService::QueryAnchor(ITfContext* pic) {
    POINT pt = {0, 0};
    bool got = false;
    RunEditSession(pic, TF_ES_SYNC | TF_ES_READ, [&](TfEditCookie ec) -> HRESULT {
        ITfContextView* view = nullptr;
        if (FAILED(pic->GetActiveView(&view)) || !view) return E_FAIL;
        if (range_) {
            RECT rc = {0, 0, 0, 0};
            BOOL clipped = FALSE;
            if (SUCCEEDED(view->GetTextExt(ec, range_, &rc, &clipped))) {
                HWND hwnd = nullptr;
                if (SUCCEEDED(view->GetWnd(&hwnd)) && hwnd) {
                    POINT tl = {rc.left, rc.bottom};
                    ClientToScreen(hwnd, &tl);
                    pt = tl;
                    got = true;
                }
            }
        }
        view->Release();
        return S_OK;
    });
    if (!got) GetCursorPos(&pt);
    return pt;
}

void CTextService::HandleLetter(ITfContext* pic, wchar_t ch) {
    window_.KillTimer(CandidateWindow::kTimerRecorrupt);
    composing_.push_back(ch);
    if (!composition_) {
        StartComposition(pic, composing_);
    } else {
        UpdateCompositionText(pic, composing_);
    }
    candidates_ = engine_.Candidates(composing_);
    page_ = 0;
    lastAnchor_ = QueryAnchor(pic);
    window_.KillTimer(CandidateWindow::kTimerHide);
    UpdateCandidateWindow();
}

void CTextService::UpdateCandidateWindow() {
    const int total = (int)candidates_.size();
    const int pageCount = total == 0 ? 1 : (total + kPageSize - 1) / kPageSize;
    if (page_ >= pageCount) page_ = pageCount - 1;
    if (page_ < 0) page_ = 0;

    std::vector<std::wstring> items;
    const int first = page_ * kPageSize;
    for (int i = first; i < total && i < first + kPageSize; ++i) items.push_back(candidates_[i]);
    window_.ShowCandidates(composing_, items, lastAnchor_, page_, pageCount, first);
}

void CTextService::ChangePage(int delta) {
    if (candidates_.empty()) return;
    const int total = (int)candidates_.size();
    const int pageCount = (total + kPageSize - 1) / kPageSize;
    const int target = page_ + delta;
    if (target < 0 || target >= pageCount) return;
    page_ = target;
    UpdateCandidateWindow();
}

void CTextService::HandleBackspace(ITfContext* pic) {
    if (composing_.empty()) return;
    composing_.pop_back();
    if (composing_.empty()) {
        CancelComposition(pic);
        return;
    }
    UpdateCompositionText(pic, composing_);
    candidates_ = engine_.Candidates(composing_);
    page_ = 0;
    lastAnchor_ = QueryAnchor(pic);
    window_.KillTimer(CandidateWindow::kTimerHide);
    UpdateCandidateWindow();
}

void CTextService::HandleSelect(ITfContext* pic, int index) {
    if (index < 0 || index >= (int)candidates_.size()) return;
    std::wstring word = candidates_[index];
    composing_.clear();
    candidates_.clear();
    page_ = 0;
    window_.KillAllTimers();

    const int level = ReadLevel();
    const bool smart = ReadSmart();
    const int useCount = cloudSync_.OnWordUsed(word);
    std::wstring variant = engine_.VariantFor(word, level);
    bool corrupt = !variant.empty() && engine_.ShouldCorrupt(level, smart, useCount);

    std::wstring finalText = corrupt ? variant : word;
    CommitComposition(pic, finalText);

    if (corrupt) {
        lastRight_ = word;
        lastWrong_ = variant;
        std::wstring message = L"已为您优化：" + word + L" → " + variant;
        window_.ShowBanner(message, L"将就原版（不推荐）", lastAnchor_);
        window_.StartTimer(CandidateWindow::kTimerHide, 6000);
    } else {
        lastRight_.clear();
        lastWrong_.clear();
        window_.Hide();
    }
}

void CTextService::CommitRawAndClear(ITfContext* pic) {
    std::wstring raw = composing_;
    composing_.clear();
    candidates_.clear();
    page_ = 0;
    window_.KillAllTimers();
    lastRight_.clear();
    lastWrong_.clear();
    CommitComposition(pic, raw);
    window_.Hide();
}

void CTextService::CancelComposition(ITfContext* pic) {
    composing_.clear();
    candidates_.clear();
    page_ = 0;
    window_.KillAllTimers();
    CommitComposition(pic, L"");
    window_.Hide();
}

void CTextService::UndoLast() {
    if (lastRight_.empty() || lastWrong_.empty() || !context_) return;
    window_.KillAllTimers();

    std::wstring right = lastRight_;
    std::wstring wrong = lastWrong_;
    ITfContext* ctx = context_;
    ctx->AddRef();
    RunEditSession(ctx, TF_ES_SYNC | TF_ES_READWRITE, [&](TfEditCookie ec) -> HRESULT {
        return ReplaceBeforeCaret(ec, ctx, wrong.size(), right);
    });
    ctx->Release();

    int streak = ++undoStreak_[right];
    if (streak >= 3) {
        undoStreak_.erase(right);
        lastRight_.clear();
        lastWrong_.clear();
        window_.ShowBanner(L"行吧，这次算您对。", L"", lastAnchor_);
        window_.StartTimer(CandidateWindow::kTimerHide, 3500);
        return;
    }

    window_.ShowBanner(L"已为您恢复原版，2 秒后继续优化……", L"", lastAnchor_);
    window_.StartTimer(CandidateWindow::kTimerRecorrupt, 2000);
}

void CTextService::Recorrupt() {
    if (lastRight_.empty() || lastWrong_.empty() || !context_ || !composing_.empty()) return;
    std::wstring right = lastRight_;
    std::wstring wrong = lastWrong_;
    ITfContext* ctx = context_;
    ctx->AddRef();
    RunEditSession(ctx, TF_ES_SYNC | TF_ES_READWRITE, [&](TfEditCookie ec) -> HRESULT {
        return ReplaceBeforeCaret(ec, ctx, right.size(), wrong);
    });
    ctx->Release();

    window_.ShowBanner(L"检测到您还在犹豫，已帮您改回差不多版本", L"将就原版（不推荐）", lastAnchor_);
    window_.StartTimer(CandidateWindow::kTimerHide, 6000);
}

void CTextService::OnWindowTimer(UINT_PTR id) {
    if (id == CandidateWindow::kTimerHide) {
        window_.KillTimer(CandidateWindow::kTimerHide);
        window_.Hide();
    } else if (id == CandidateWindow::kTimerRecorrupt) {
        window_.KillTimer(CandidateWindow::kTimerRecorrupt);
        Recorrupt();
    }
}

int CTextService::ReadLevel() const {
    int level = (int)ReadDwordSetting(L"Level", 1);
    if (level < 1) level = 1;
    if (level > 3) level = 3;
    return level;
}

bool CTextService::ReadSmart() const {
    return ReadDwordSetting(L"Smart", 1) != 0;
}
