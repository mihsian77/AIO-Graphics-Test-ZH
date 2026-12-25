// Shared helpers for the GDI surfaces (classic menu, HUD overlay, CursorTest,
// NPU window). The subsetted CJK font is linked into the exe as the
// AIO_GDI_FONT RCDATA resource and registered for this process only, so the
// container does not need system Chinese fonts. Source strings stay UTF-8;
// window controls and GDI text calls go through the wide Win32 APIs so the
// bytes are not reinterpreted in the system ANSI code page.
#ifndef AIO_GDI_FONT_H
#define AIO_GDI_FONT_H

#include <windows.h>
#include <wchar.h>
#include <string.h>

static inline const char *aio_gdi_font_face(void) {
    static int tried;
    static HANDLE loaded;
    if (!tried) {
        tried = 1;
        HRSRC hr = FindResourceA(NULL, "AIO_GDI_FONT", RT_RCDATA);
        if (hr) {
            DWORD size = SizeofResource(NULL, hr);
            HGLOBAL hg = LoadResource(NULL, hr);
            void *data = hg ? LockResource(hg) : NULL;
            DWORD count = 0;
            if (data && size)
                loaded = AddFontMemResourceEx(data, size, NULL, &count);
        }
    }
    return loaded ? "Noto Sans CJK SC" : "Segoe UI";
}

// Convert a UTF-8 string to UTF-16. The returned buffer lives in a small ring
// and is valid until the next few conversions (enough for calls that pass two
// or three strings in one expression).
static inline const wchar_t *aio_gdi_wide(const char *s) {
    enum { WIDE_SLOTS = 4, WIDE_CAP = 16384 };
    static wchar_t ring[WIDE_SLOTS][WIDE_CAP];
    static unsigned slot;
    if (!s) return NULL;
    wchar_t *out = ring[slot++ & (WIDE_SLOTS - 1)];
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, out, WIDE_CAP);
    if (n <= 0) out[0] = 0;
    return out;
}

static inline HWND aio_gdi_CreateWindowEx(DWORD exStyle, LPCSTR cls, LPCSTR title, DWORD style,
                                          int x, int y, int w, int h, HWND parent, HMENU menu,
                                          HINSTANCE inst, LPVOID param) {
    return CreateWindowExW(exStyle, aio_gdi_wide(cls), aio_gdi_wide(title), style, x, y, w, h,
                           parent, menu, inst, param);
}

static inline HWND aio_gdi_CreateWindowA(LPCSTR cls, LPCSTR title, DWORD style, int x, int y,
                                         int w, int h, HWND parent, HMENU menu, HINSTANCE inst,
                                         LPVOID param) {
    return aio_gdi_CreateWindowEx(0, cls, title, style, x, y, w, h, parent, menu, inst, param);
}

static inline BOOL aio_gdi_SetWindowText(HWND hwnd, LPCSTR text) {
    return SetWindowTextW(hwnd, aio_gdi_wide(text));
}

// Register a window class for Unicode windows. Backends keep their WNDCLASSEXA
// tables; only the class name is widened (via the ring above), so window titles
// and DefWindowProc handle UTF-8 text without going through the ANSI code page.
static inline ATOM aio_gdi_RegisterClassA(const WNDCLASSA *src) {
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.style = src->style;
    wc.lpfnWndProc = src->lpfnWndProc;
    wc.cbClsExtra = src->cbClsExtra;
    wc.cbWndExtra = src->cbWndExtra;
    wc.hInstance = src->hInstance;
    wc.hIcon = src->hIcon;
    wc.hCursor = src->hCursor;
    wc.hbrBackground = src->hbrBackground;
    wc.lpszMenuName = src->lpszMenuName ? aio_gdi_wide(src->lpszMenuName) : NULL;
    wc.lpszClassName = aio_gdi_wide(src->lpszClassName);
    return RegisterClassW(&wc);
}

static inline LRESULT aio_gdi_DefWindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    return IsWindowUnicode(hwnd) ? DefWindowProcW(hwnd, msg, wp, lp)
                                 : DefWindowProcA(hwnd, msg, wp, lp);
}

static inline int aio_gdi_DrawText(HDC dc, LPCSTR text, int cch, LPRECT rc, UINT flags) {
    if (cch < 0) return DrawTextW(dc, aio_gdi_wide(text), -1, rc, flags);
    wchar_t buf[2048];
    int n = MultiByteToWideChar(CP_UTF8, 0, text, cch, buf, (int)(sizeof(buf) / sizeof(buf[0])));
    return DrawTextW(dc, buf, n, rc, flags);
}

static wchar_t aio_gdi_mb_text[2048];
static wchar_t aio_gdi_mb_title[256];
static HFONT aio_gdi_mb_font;
static int aio_gdi_mb_done;
static int aio_gdi_mb_icon = 32513;

static LRESULT CALLBACK aio_gdi_msgproc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT rc;
            GetClientRect(h, &rc);
            FillRect(dc, &rc, GetSysColorBrush(COLOR_BTNFACE));
            HICON ic = LoadIconW(NULL, MAKEINTRESOURCEW(aio_gdi_mb_icon));
            if (ic) DrawIconEx(dc, 16, 16, ic, 32, 32, 0, NULL, DI_NORMAL);
            HFONT of = aio_gdi_mb_font ? (HFONT)SelectObject(dc, aio_gdi_mb_font) : NULL;
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
            RECT tr = { 60, 16, rc.right - 16, rc.bottom - 48 };
            DrawTextW(dc, aio_gdi_mb_text, -1, &tr, DT_LEFT | DT_TOP | DT_NOPREFIX | DT_WORDBREAK);
            if (of) SelectObject(dc, of);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                DestroyWindow(h);
                return 0;
            }
            break;
        case WM_CLOSE:
            DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            aio_gdi_mb_done = 1;
            return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static inline int aio_gdi_MessageBox(HWND owner, LPCSTR text, LPCSTR title, UINT type) {
    aio_gdi_mb_icon = 32516;
    if (type & MB_ICONERROR) aio_gdi_mb_icon = 32513;
    else if (type & MB_ICONWARNING) aio_gdi_mb_icon = 32515;
    else if (type & MB_ICONQUESTION) aio_gdi_mb_icon = 32514;
    MultiByteToWideChar(CP_UTF8, 0, text ? text : "", -1, aio_gdi_mb_text, 2048);
    MultiByteToWideChar(CP_UTF8, 0, title ? title : "", -1, aio_gdi_mb_title, 256);
    if (!aio_gdi_mb_font)
        aio_gdi_mb_font = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                      DEFAULT_PITCH | FF_SWISS, aio_gdi_wide(aio_gdi_font_face()));
    HDC dc = GetDC(NULL);
    HFONT of = (dc && aio_gdi_mb_font) ? (HFONT)SelectObject(dc, aio_gdi_mb_font) : NULL;
    RECT calc = { 0, 0, 460, 0 };
    if (dc) DrawTextW(dc, aio_gdi_mb_text, -1, &calc, DT_CALCRECT | DT_LEFT | DT_NOPREFIX | DT_WORDBREAK);
    if (of) SelectObject(dc, of);
    if (dc) ReleaseDC(NULL, dc);
    int tw = calc.right, th = calc.bottom;
    int client_w = 60 + tw + 16;
    if (client_w < 300) client_w = 300;
    int content_h = th > 32 ? th : 32;
    int client_h = 16 + content_h + 16 + 28 + 14;
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT wr = { 0, 0, client_w, client_h };
    AdjustWindowRectEx(&wr, style, FALSE, WS_EX_DLGMODALFRAME | WS_EX_TOPMOST);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int x = (GetSystemMetrics(SM_CXSCREEN) - ww) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - wh) / 2;
    if (owner && IsWindowVisible(owner)) {
        RECT orc;
        GetWindowRect(owner, &orc);
        x = orc.left + ((orc.right - orc.left) - ww) / 2;
        y = orc.top + ((orc.bottom - orc.top) - wh) / 2;
    }
    HINSTANCE inst = GetModuleHandleW(NULL);
    static int reg;
    if (!reg) {
        WNDCLASSW wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = aio_gdi_msgproc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
        wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
        wc.lpszClassName = L"AIOGdiMsgBox";
        RegisterClassW(&wc);
        reg = 1;
    }
    if (owner) EnableWindow(owner, FALSE);
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, L"AIOGdiMsgBox", aio_gdi_mb_title,
                                style, x, y, ww, wh, owner, NULL, inst, NULL);
    if (!hwnd) {
        if (owner) EnableWindow(owner, TRUE);
        return IDOK;
    }
    int bx = (client_w - 80) / 2;
    int by = 16 + content_h + 16;
    HWND btn = CreateWindowExW(0, L"BUTTON", L"确定", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, bx, by, 80, 28,
                               hwnd, (HMENU)IDOK, inst, NULL);
    if (btn && aio_gdi_mb_font) SendMessageW(btn, WM_SETFONT, (WPARAM)aio_gdi_mb_font, TRUE);
    aio_gdi_mb_done = 0;
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    if (btn) SetFocus(btn);
    MSG msg;
    while (!aio_gdi_mb_done) {
        BOOL r = GetMessageW(&msg, NULL, 0, 0);
        if (r <= 0) {
            if (r == 0) PostQuitMessage((int)msg.wParam);
            break;
        }
        if (msg.message == WM_KEYDOWN && (msg.wParam == VK_ESCAPE || msg.wParam == VK_RETURN)) {
            DestroyWindow(hwnd);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (owner) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
    }
    return IDOK;
}

static inline HFONT aio_gdi_CreateFont(int height, int width, int escapement, int orientation,
                                       int weight, DWORD italic, DWORD underline, DWORD strikeout,
                                       DWORD charset, DWORD out_precision, DWORD clip_precision,
                                       DWORD quality, DWORD pitch_family, LPCSTR face) {
    return CreateFontW(height, width, escapement, orientation, weight, italic, underline, strikeout,
                       charset, out_precision, clip_precision, quality, pitch_family,
                       aio_gdi_wide(face));
}

static inline BOOL aio_gdi_TextOut(HDC dc, int x, int y, LPCSTR text, int cch) {
    (void)cch;
    const wchar_t *w = aio_gdi_wide(text);
    return TextOutW(dc, x, y, w, (int)wcslen(w));
}

static inline LRESULT aio_gdi_ComboAddString(HWND combo, LPCSTR text) {
    return SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)aio_gdi_wide(text));
}

#endif  // AIO_GDI_FONT_H
