// Text entry (uixl.TextEntry): Flash only gets key codes of a US keyboard, and the game's window is an ANSI window, so
// its WM_CHAR has no character outside the system's code page. While a text entry runs, a message hook on the window's
// thread asks the keyboard layout for the character of every key (ToUnicodeEx): umlauts, AltGr, dead keys, Caps Lock
// and key repeat are right on every layout. The hook only reads; the game gets its messages as before, except for the
// console's key (VK_OEM_3), which would open the console in the middle of a word. The game takes its keys from raw
// input (WM_INPUT; its window ignores WM_KEYDOWN), so that message of the key is held back.
//
// Flash reads the keys once per frame ("read"), in order, as one text. Keys that are not characters are in it as
// U+E000 + virtual key code, + 0x100 with Shift, + 0x200 with Ctrl. Ctrl+V comes as the clipboard's text itself.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cwchar>

#include "typing.hpp"

namespace uixl {

namespace {

constexpr size_t MAX_TYPED = 4096;      // between two reads
constexpr size_t MAX_PASTE = 1000;
constexpr ULONGLONG GIVE_UP_MS = 5000;  // nobody reads any more (a menu that was closed): the hook goes

HHOOK g_hook = nullptr;
std::wstring g_typed;
ULONGLONG g_read_at = 0;
bool g_console_down = false;             // the game did not get the press of the console's key: nor its release

std::string to_utf8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

std::wstring to_wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

// characters a line of text can have: no control characters, no halves of a pair (the game's fonts have none of those
// characters), nothing of the private area used for keys
void add_text(const wchar_t* text, size_t length) {
    for (size_t i = 0; i < length && g_typed.size() < MAX_TYPED; i++) {
        wchar_t c = text[i];
        if (c == L'\r' && i + 1 < length && text[i + 1] == L'\n') continue;
        if (c == L'\n' || c == L'\r' || c == L'\t') c = L' ';
        if (c < 0x20 || (c >= 0x7F && c < 0xA0) || (c >= 0xD800 && c < 0xF900) || c == 0xFEFF) continue;
        g_typed += c;
    }
}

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

BOOL CALLBACK find_window(HWND h, LPARAM out) {
    DWORD pid = 0;
    RECT r;
    DWORD thread = GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || !GetClientRect(h, &r) || r.right < 600) return TRUE;
    *reinterpret_cast<DWORD*>(out) = thread;
    return FALSE;
}

}  // namespace

void typing_stop() {
    if (g_hook) UnhookWindowsHookEx(g_hook);
    g_hook = nullptr;
    g_typed.clear();
    g_console_down = false;
}

std::string typing_command(const std::string& command) {
    if (command == "start") {
        typing_stop();
        DWORD thread = 0;
        EnumWindows(find_window, reinterpret_cast<LPARAM>(&thread));
        // the window's thread runs the scripts too (game test), which is why nothing here is locked
        if (thread != GetCurrentThreadId()) return "";
        g_read_at = GetTickCount64();
        g_hook = SetWindowsHookExW(WH_GETMESSAGE, on_message, nullptr, thread);
        return g_hook ? "ok" : "";
    }
    if (command == "read") {
        g_read_at = GetTickCount64();
        std::string s = to_utf8(g_typed);
        g_typed.clear();
        return s;
    }
    if (command == "stop") typing_stop();
    else if (command.rfind("copy ", 0) == 0) copy(to_wide(command.substr(5)));
    return "";
}

}  // namespace uixl
