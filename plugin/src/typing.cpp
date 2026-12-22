// Text entry (uixl.TextEntry): Flash only gets key codes of a US keyboard, and the game's window is an ANSI window, so
// its WM_CHAR has no character outside the system's code page. While a text entry runs, a message hook on the window's
// thread asks the keyboard layout for the character of every key (ToUnicodeEx): umlauts, AltGr, dead keys, Caps Lock
// and key repeat are right on every layout. The hook only reads; the game gets its messages as before, except for the
// console's key (VK_OEM_3), which would open the console in the middle of a word. The game takes its keys from raw
// input (WM_INPUT; its window ignores WM_KEYDOWN), so that message of the key is held back.
//
// Flash reads the keys once per frame ("read"), in order, as one text. Keys that are not characters are in it as
// U+E000 + virtual key code, + 0x100 with Shift, + 0x200 with Ctrl. Ctrl+V comes as the clipboard's text itself.
//
// Input methods (Chinese, Japanese, Korean) take the keys themselves and send WM_IME_... to the window, some by the queue
// and some directly: a window procedure in front of the game's takes both, and the game gets none of them (Windows would
// draw the unfinished word in a corner). Finished words are typed text like any other. The unfinished one and the choices
// are for Flash to draw; the input method does not draw its own list when a TSF sink asks it not to. When they changed, "read"
// has them after the keys: U+F000 caret U+F001 word, and with choices U+F002 selected (-1: none yet, and no
// digits to choose with), then each one behind a U+F002.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <imm.h>
#include <msctf.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <vector>

#include "typing.hpp"
#include "uixl.hpp"

namespace uixl {

namespace {

constexpr size_t MAX_TYPED = 4096;      // between two reads
constexpr size_t MAX_PASTE = 1000;
constexpr size_t MAX_CHOICES = 10;
constexpr ULONGLONG GIVE_UP_MS = 5000;  // nobody reads any more (a menu that was closed): the hook goes

HHOOK g_hook = nullptr;
HWND g_window = nullptr;                // the game's window, while its input method messages are taken
WNDPROC g_game_proc = nullptr;          // what on_window hands the others to; stays set as long as on_window is in the window
std::wstring g_word;                    // the input method's unfinished word
int g_word_caret = 0;
std::vector<std::wstring> g_choices;    // the page of its list that is shown
UINT g_page = 0;                        // where that begins in the whole list
int g_chosen = 0;
bool g_guessing = false;                // Japanese offers words while the player still types: digits belong to the word then
bool g_ime_changed = false;             // Flash does not know the last four yet
std::wstring g_typed;
ULONGLONG g_read_at = 0;
bool g_console_down = false;             // the game did not get the press of the console's key: nor its release

// characters a line of text can have: no control characters, no halves of a pair (the game's fonts have none of those
// characters), nothing of the private area used for keys
void add_line(std::wstring& to, const wchar_t* text, size_t length) {
    for (size_t i = 0; i < length && to.size() < MAX_TYPED; i++) {
        wchar_t c = text[i];
        if (c == L'\r' && i + 1 < length && text[i + 1] == L'\n') continue;
        if (c == L'\n' || c == L'\r' || c == L'\t') c = L' ';
        if (c < 0x20 || (c >= 0x7F && c < 0xA0) || (c >= 0xD800 && c < 0xF900) || c == 0xFEFF) continue;
        to += c;
    }
}

void add_text(const wchar_t* text, size_t length) { add_line(g_typed, text, length); }

void paste() {
    if (!OpenClipboard(nullptr)) return;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(h))) {
            add_text(p, wcsnlen(p, std::min<size_t>(MAX_PASTE, GlobalSize(h) / sizeof(wchar_t))));
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
}

void copy(const std::wstring& text) {
    if (text.empty() || !OpenClipboard(nullptr)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* p = GlobalLock(h)) {
            CopyMemory(p, text.c_str(), bytes);
            GlobalUnlock(h);
        }
        if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
    }
    CloseClipboard();
}

void key(const MSG& m) {
    UINT vk = static_cast<UINT>(m.wParam);
    if (vk == VK_PROCESSKEY) return;   // the input method took it
    bool repeated = (m.lParam & (1 << 30)) != 0;
    bool shift = GetKeyState(VK_SHIFT) < 0, ctrl = GetKeyState(VK_CONTROL) < 0, alt = GetKeyState(VK_MENU) < 0;
    bool command = ctrl && !alt;   // both: AltGr
    auto add = [&] {
        if (g_typed.size() < MAX_TYPED)
            g_typed += static_cast<wchar_t>(0xE000 + (vk & 0xFF) + (shift ? 0x100 : 0) + (command ? 0x200 : 0));
    };
    switch (vk) {
    case VK_LEFT: case VK_RIGHT: case VK_HOME: case VK_END: case VK_BACK: case VK_DELETE:
        if (!alt) add();
        return;
    case VK_RETURN: case VK_ESCAPE:
        if (!repeated && !alt) add();   // held down since before the entry began, it must not end it
        return;
    case VK_INSERT:
        if (shift && !ctrl) paste();
        return;
    }
    if (command) {
        if (vk == 'V') paste();
        else if (vk == 'A' || vk == 'C' || vk == 'X') add();
        return;
    }
    BYTE state[256];
    wchar_t out[8];
    if (!GetKeyboardState(state)) return;
    // flag 4: the layout's state stays as it is, so dead keys still work for everyone else. < 0: a dead key, which
    // gives no character before the next key
    int n = ToUnicodeEx(vk, (m.lParam >> 16) & 0xFF, state, out, 8, 4, GetKeyboardLayout(0));
    if (n > 0) add_text(out, n);
}

// WM_INPUT of the console's key: true when the game must not get it
bool console_raw(const MSG& m) {
    RAWINPUT in;
    UINT size = sizeof in;
    UINT got = GetRawInputData(reinterpret_cast<HRAWINPUT>(m.lParam), RID_INPUT, &in, &size, sizeof(RAWINPUTHEADER));
    if (got == 0 || got == static_cast<UINT>(-1)) return false;
    if (in.header.dwType != RIM_TYPEKEYBOARD || in.data.keyboard.VKey != VK_OEM_3) return false;
    bool up = (in.data.keyboard.Flags & RI_KEY_BREAK) != 0;
    if (up && !g_console_down) return false;   // pressed before the entry: the game knows the press
    g_console_down = !up;
    return true;
}

LRESULT CALLBACK on_message(int code, WPARAM w, LPARAM l) {
    if (code >= 0 && w == PM_REMOVE && g_hook) {
        MSG& m = *reinterpret_cast<MSG*>(l);
        bool down = m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN;
        if (down || m.message == WM_INPUT) {
            if (GetTickCount64() - g_read_at > GIVE_UP_MS) typing_stop();
            else if (down) key(m);
            else if (console_raw(m)) {
                DefWindowProcA(m.hwnd, m.message, m.wParam, m.lParam);   // frees the input, as the game's window would
                m.message = WM_NULL;
            }
        }
    }
    return CallNextHookEx(nullptr, code, w, l);
}

// ----- input methods -----

// the game's fonts have no full-width letters and digits, which Japanese input uses for what is not a syllable yet
void add_ime(std::wstring& to, std::wstring text) {
    for (wchar_t& c : text)
        if ((c >= 0xFF10 && c <= 0xFF19) || (c >= 0xFF21 && c <= 0xFF3A) || (c >= 0xFF41 && c <= 0xFF5A)) c -= 0xFEE0;
    add_line(to, text.data(), text.size());
}

// the language of the keyboard layout in use (LANG_JAPANESE, ...)
int keyboard_language() { return PRIMARYLANGID(LOWORD(reinterpret_cast<ULONG_PTR>(GetKeyboardLayout(0)))); }

std::wstring ime_string(HIMC c, DWORD what) {
    LONG bytes = ImmGetCompositionStringW(c, what, nullptr, 0);
    if (bytes <= 0) return L"";
    std::wstring w(bytes / sizeof(wchar_t), L'\0');
    bytes = ImmGetCompositionStringW(c, what, &w[0], bytes);
    w.resize(std::max<LONG>(bytes, 0) / sizeof(wchar_t));
    return w;
}

void clear_choices() {
    if (g_choices.empty()) return;
    g_choices.clear();
    g_ime_changed = true;
}

void clear_word() {
    clear_choices();
    if (g_word.empty()) return;
    g_word.clear();
    g_word_caret = 0;
    g_ime_changed = true;
}

void read_word(HIMC c, LPARAM what) {
    if (what & GCS_RESULTSTR) {
        add_ime(g_typed, ime_string(c, GCS_RESULTSTR));
        clear_word();
    }
    if (what & GCS_COMPSTR) {
        std::wstring now;
        add_ime(now, ime_string(c, GCS_COMPSTR));
        int caret = std::clamp<int>(ImmGetCompositionStringW(c, GCS_CURSORPOS, nullptr, 0) & 0xFFFF, 0, (int)now.size());
        BYTE marks[256] = {};
        LONG n = ImmGetCompositionStringW(c, GCS_COMPATTR, marks, sizeof marks);
        bool guessing = keyboard_language() == LANG_JAPANESE
            && std::all_of(marks, marks + std::clamp<LONG>(n, 0, sizeof marks), [](BYTE m) { return m == ATTR_INPUT; });
        if (now != g_word || caret != g_word_caret || guessing != g_guessing) g_ime_changed = true;
        g_word = now;
        g_word_caret = caret;
        g_guessing = guessing;
        if (g_word.empty()) clear_choices();
    } else if (!what) clear_word();       // given up
}

// false when the input method has no list for programs (the sink is missing): Windows has to show its own
bool read_choices(HIMC c) {
    DWORD size = ImmGetCandidateListW(c, 0, nullptr, 0);
    if (size < sizeof(CANDIDATELIST)) return false;
    std::vector<DWORD> buffer(size / sizeof(DWORD) + 1);
    auto* list = reinterpret_cast<CANDIDATELIST*>(buffer.data());
    size = ImmGetCandidateListW(c, 0, list, size);
    if (size < sizeof(CANDIDATELIST) || list->dwCount == 0) return false;
    size_t page = list->dwPageSize ? std::min<size_t>(list->dwPageSize, MAX_CHOICES) : 9;
    size_t from = list->dwPageStart;
    if (from >= list->dwCount || list->dwSelection < from || list->dwSelection >= from + page) from = list->dwSelection / page * page;
    std::vector<std::wstring> now;
    for (size_t i = from; i < list->dwCount && i < from + page; i++) {
        if (offsetof(CANDIDATELIST, dwOffset) + (i + 1) * sizeof(DWORD) > size) break;   // a list that is shorter than it says
        DWORD at = list->dwOffset[i];
        if (at >= size) break;
        auto* text = reinterpret_cast<const wchar_t*>(reinterpret_cast<const char*>(list) + at);
        std::wstring line;
        add_ime(line, std::wstring(text, wcsnlen(text, std::min<size_t>(60, (size - at) / sizeof(wchar_t)))));
        now.push_back(line);
    }
    int chosen = static_cast<int>(list->dwSelection - from);
    g_page = static_cast<UINT>(from);
    if (chosen == g_chosen && now == g_choices) return true;      // many of these messages come twice
    g_chosen = chosen;
    g_choices.swap(now);
    g_ime_changed = true;
    return true;
}

ULONGLONG g_open_at = 0;    // when to switch the input method on; 0: not waiting

// The game's input context starts closed: an input method would type Latin letters until the player turns it on. It is
// turned on at the start of an entry and after a switch to it; when the player turns it off, it stays off
void open_ime() {
    g_open_at = 0;
    int lang = keyboard_language();
    if (lang != LANG_KOREAN && lang != LANG_JAPANESE && lang != LANG_CHINESE) return;
    HIMC c = ImmGetContext(g_window);
    if (!c) return;
    if (!ImmGetOpenStatus(c)) {
        ImmSetOpenStatus(c, TRUE);
        ImmSetConversionStatus(c, lang == LANG_JAPANESE ? IME_CMODE_NATIVE | IME_CMODE_FULLSHAPE | IME_CMODE_ROMAN : IME_CMODE_NATIVE, 0);
    }
    ImmReleaseContext(g_window, c);
}

LRESULT CALLBACK on_window(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (g_window) switch (m) {
    case WM_INPUTLANGCHANGE:
        g_open_at = GetTickCount64() + 300;      // the input method is not ready yet
        break;
    case WM_IME_SETCONTEXT:
        l &= ~static_cast<LPARAM>(ISC_SHOWUICOMPOSITIONWINDOW);
        break;
    case WM_IME_STARTCOMPOSITION:
    case WM_IME_CHAR:                     // the finished word once more
        return 0;
    case WM_IME_COMPOSITION:
        if (HIMC c = ImmGetContext(h)) {
            read_word(c, l);
            ImmReleaseContext(h, c);
        }
        return 0;
    case WM_IME_ENDCOMPOSITION:
        clear_word();
        return 0;
    case WM_IME_NOTIFY:
        if (w == IMN_CLOSECANDIDATE) clear_choices();
        else if (w == IMN_OPENCANDIDATE || w == IMN_CHANGECANDIDATE) {
            bool ours = false;
            if (HIMC c = ImmGetContext(h)) {
                ours = read_choices(c);
                ImmReleaseContext(h, c);
            }
            if (ours) return 0;
        }
        break;
    }
    return CallWindowProcA(g_game_proc, h, m, w, l);
}

const GUID IID_SINK = {0xEA1EA136, 0x19DF, 0x11D7, {0xA6, 0xD2, 0x00, 0x06, 0x5B, 0x84, 0x43, 0x5C}};       // ITfUIElementSink
const GUID IID_ELEMENTS = {0xEA1EA135, 0x19DF, 0x11D7, {0xA6, 0xD2, 0x00, 0x06, 0x5B, 0x84, 0x43, 0x5C}};   // ITfUIElementMgr
const GUID IID_SOURCE = {0x4EA48A35, 0x60AE, 0x446F, {0x8F, 0xD6, 0xE6, 0xA8, 0xD8, 0x24, 0x59, 0xF7}};     // ITfSource
const GUID IID_UNKNOWN = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};

const GUID IID_CHOOSE = {0x85FAD185, 0x58CE, 0x497A, {0x94, 0x60, 0x35, 0x53, 0x66, 0xB6, 0x4B, 0x9A}};     // ITfCandidateListUIElementBehavior

// not in the compiler's msctf.h; the order of the methods is that of Microsoft's msctf.idl
struct ChooseElement : ITfUIElement {
    virtual HRESULT STDMETHODCALLTYPE GetUpdatedFlags(DWORD*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDocumentMgr(ITfDocumentMgr**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCount(UINT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSelection(UINT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetString(UINT, BSTR*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPageIndex(UINT*, UINT, UINT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPageIndex(UINT*, UINT) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentPage(UINT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetSelection(UINT) = 0;
    virtual HRESULT STDMETHODCALLTYPE Finalize() = 0;
    virtual HRESULT STDMETHODCALLTYPE Abort() = 0;
};

ITfUIElementMgr* g_elements = nullptr;
DWORD g_element = 0;                    // the last one that began or changed: the list, when there is one

// asks the input method not to draw its list. Only then ImmGetCandidateList has it
struct Sink : ITfUIElementSink {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        *out = IsEqualGUID(iid, IID_SINK) || IsEqualGUID(iid, IID_UNKNOWN) ? this : nullptr;
        return *out ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }    // lives as long as the DLL
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE BeginUIElement(DWORD id, WINBOOL* show) override {
        if (show) *show = FALSE;
        g_element = id;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE UpdateUIElement(DWORD id) override {
        g_element = id;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE EndUIElement(DWORD) override { return S_OK; }
} g_sink;

ITfSource* g_source = nullptr;
DWORD g_cookie = TF_INVALID_COOKIE;

void sink_start() {
    // no import library of the compiler has it; a thread without a manager has no input method to ask
    using GetManager = HRESULT(WINAPI*)(ITfThreadMgr**);
    static const GetManager get = [] {
        HMODULE dll = LoadLibraryW(L"msctf.dll");
        return dll ? reinterpret_cast<GetManager>(reinterpret_cast<void*>(GetProcAddress(dll, "TF_GetThreadMgr"))) : nullptr;
    }();
    ITfThreadMgr* manager = nullptr;
    if (!get || FAILED(get(&manager)) || !manager) return;
    if (SUCCEEDED(manager->QueryInterface(IID_ELEMENTS, reinterpret_cast<void**>(&g_elements))) && g_elements) {
        if (SUCCEEDED(g_elements->QueryInterface(IID_SOURCE, reinterpret_cast<void**>(&g_source))) && g_source
            && FAILED(g_source->AdviseSink(IID_SINK, &g_sink, &g_cookie))) {
            g_source->Release();
            g_source = nullptr;
        }
    }
    manager->Release();
}

void sink_stop() {
    if (g_elements) g_elements->Release();
    g_elements = nullptr;
    if (!g_source) return;
    g_source->UnadviseSink(g_cookie);
    g_source->Release();
    g_source = nullptr;
}

// takes choice number i of the page, as a click on it
void choose(int i) {
    if (i < 0 || i >= static_cast<int>(g_choices.size())) return;
    ITfUIElement* element = nullptr;
    ChooseElement* list = nullptr;
    if (g_elements && SUCCEEDED(g_elements->GetUIElement(g_element, &element)) && element) {
        element->QueryInterface(IID_CHOOSE, reinterpret_cast<void**>(&list));
        element->Release();
    }
    if (list) {
        if (SUCCEEDED(list->SetSelection(g_page + i))) list->Finalize();
        list->Release();
    } else if (HIMC c = ImmGetContext(g_window)) {       // an input method from before TSF
        ImmNotifyIME(c, NI_SELECTCANDIDATESTR, 0, g_page + i);
        ImmReleaseContext(g_window, c);
    }
}

// CPS_COMPLETE takes the unfinished word as it is, CPS_CANCEL drops it
void end_word(DWORD how) {
    if (!g_window || g_word.empty()) return;
    if (HIMC c = ImmGetContext(g_window)) {
        ImmNotifyIME(c, NI_COMPOSITIONSTR, how, 0);
        ImmReleaseContext(g_window, c);
    }
    clear_word();
}

// Where the word begins, for input methods that draw their list themselves whatever they are asked: x, top and bottom of
// the field's line, in 1/10000 of the window
void place(const std::string& where) {
    int x = 0, top = 0, bottom = 0;
    RECT r;
    if (!g_window || std::sscanf(where.c_str(), "%d %d %d", &x, &top, &bottom) != 3 || !GetClientRect(g_window, &r)) return;
    HIMC c = ImmGetContext(g_window);
    if (!c) return;
    COMPOSITIONFORM word{};
    word.dwStyle = CFS_POINT;
    word.ptCurrentPos = {MulDiv(x, r.right, 10000), MulDiv(top, r.bottom, 10000)};
    ImmSetCompositionWindow(c, &word);
    CANDIDATEFORM list{};
    list.dwStyle = CFS_EXCLUDE;
    list.ptCurrentPos = {word.ptCurrentPos.x, MulDiv(bottom, r.bottom, 10000)};
    list.rcArea = {word.ptCurrentPos.x, word.ptCurrentPos.y, word.ptCurrentPos.x + 1, list.ptCurrentPos.y};
    ImmSetCandidateWindow(c, &list);
    ImmReleaseContext(g_window, c);
}

void ime_start(HWND h) {
    // not SetWindowSubclass: it would make the game's ANSI window a Unicode one
    if (!g_game_proc) g_game_proc = reinterpret_cast<WNDPROC>(SetWindowLongPtrA(h, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(on_window)));
    if (!g_game_proc) return;
    g_window = h;
    sink_start();
    g_open_at = GetTickCount64();
}

void ime_stop() {
    if (!g_window) return;
    end_word(CPS_CANCEL);
    sink_stop();
    // when someone else put a procedure in front meanwhile, ours has to stay and only passes on
    if (GetWindowLongPtrA(g_window, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(on_window)) {
        SetWindowLongPtrA(g_window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_game_proc));
        g_game_proc = nullptr;
    }
    g_window = nullptr;
    g_open_at = 0;
    clear_word();
    g_ime_changed = false;
}

BOOL CALLBACK find_window(HWND h, LPARAM out) {
    DWORD pid = 0;
    RECT r;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || !GetClientRect(h, &r) || r.right < 600) return TRUE;
    *reinterpret_cast<HWND*>(out) = h;
    return FALSE;
}

std::string read() {
    std::wstring s;
    s.swap(g_typed);
    if (g_ime_changed) {
        g_ime_changed = false;
        s += L'\xF000' + std::to_wstring(g_word_caret) + L'\xF001' + g_word;
        if (!g_choices.empty()) s += L'\xF002' + std::to_wstring(g_guessing ? -1 : g_chosen);
        for (auto& choice : g_choices) s += L'\xF002' + choice;
    }
    return to_utf8(s);
}

}  // namespace

void typing_stop() {
    ime_stop();
    if (g_hook) UnhookWindowsHookEx(g_hook);
    g_hook = nullptr;
    g_typed.clear();
    g_console_down = false;
}

std::string typing_command(const std::string& command) {
    if (command == "start") {
        typing_stop();
        HWND window = nullptr;
        EnumWindows(find_window, reinterpret_cast<LPARAM>(&window));
        DWORD thread = window ? GetWindowThreadProcessId(window, nullptr) : 0;
        // the window's thread runs the scripts too, which is why nothing here is locked
        if (thread != GetCurrentThreadId()) return "";
        g_read_at = GetTickCount64();
        g_hook = SetWindowsHookExW(WH_GETMESSAGE, on_message, nullptr, thread);
        // from the start, whatever the keyboard language is now: the player may switch to an input method at any time.
        // With another language none of its messages come
        if (g_hook) ime_start(window);
        return g_hook ? "ok" : "";
    }
    if (command == "read") {
        g_read_at = GetTickCount64();
        if (g_window && g_open_at && g_read_at >= g_open_at) open_ime();
        return read();
    }
    if (command == "take") {      // the end of an entry, or the caret goes elsewhere
        end_word(CPS_COMPLETE);
        return read();
    }
    if (command.rfind("choose ", 0) == 0) {
        choose(std::atoi(command.c_str() + 7));
        return read();
    }
    if (command == "stop") typing_stop();
    else if (command.rfind("at ", 0) == 0) place(command.substr(3));
    else if (command.rfind("copy ", 0) == 0) copy(to_wide(command.substr(5)));
    return "";
}

}  // namespace uixl
