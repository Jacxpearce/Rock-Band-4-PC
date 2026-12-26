// A few words in the corner of the screen, for whoever does not look at the launcher: it takes neither the keyboard
// nor the mouse from the game, and goes by itself.
#include <cstdlib>
#include <thread>
#include "tunnel.h"

namespace {

constexpr UINT kMilliseconds = 9000;
constexpr int kWide = 440, kHigh = 104, kEdge = 24;

LRESULT CALLBACK OnNotice(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_PAINT: {
        PAINTSTRUCT paint;
        const HDC dc = BeginPaint(window, &paint);
        RECT area;
        GetClientRect(window, &area);
        const HBRUSH back = CreateSolidBrush(RGB(24, 24, 30));
        FillRect(dc, &area, back);
        DeleteObject(back);
        const HFONT font = CreateFontW(-20, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        const HGDIOBJ before = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(245, 245, 250));
        wchar_t text[512]{};
        GetWindowTextW(window, text, 511);
        InflateRect(&area, -20, -14);
        DrawTextW(dc, text, -1, &area, DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(dc, before);
        DeleteObject(font);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_TIMER:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

} // namespace

std::wstring Wide(const std::string& text) {
    std::wstring wide(text.size() + 1, L'\0');
    wide.resize(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide.data(), static_cast<int>(wide.size())) - 1));
    return wide;
}

void Notice(const std::string& text) {
    if (!Hidden()) { // its own window says everything
        return;
    }
    std::thread([text] {
        WNDCLASSW kind{};
        kind.lpfnWndProc = OnNotice;
        kind.hInstance = GetModuleHandleW(nullptr);
        kind.lpszClassName = L"RB4PCNotice";
        RegisterClassW(&kind); // again is no harm
        RECT desk{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &desk, 0);
        const HWND window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_LAYERED,
                                            kind.lpszClassName, Wide(text).c_str(), WS_POPUP, desk.right - kWide - kEdge,
                                            desk.top + kEdge, kWide, kHigh, nullptr, nullptr, kind.hInstance, nullptr);
        if (!window) {
            return;
        }
        SetLayeredWindowAttributes(window, 0, 235, LWA_ALPHA);
        SetTimer(window, 1, kMilliseconds, nullptr);
        ShowWindow(window, SW_SHOWNOACTIVATE);
        for (MSG message; GetMessageW(&message, nullptr, 0, 0) > 0;) {
            DispatchMessageW(&message);
        }
    }).detach();
}
