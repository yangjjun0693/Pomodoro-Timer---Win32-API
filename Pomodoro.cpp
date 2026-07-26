// pomodoro.cpp
// Adjustable Pomodoro timer using Win32 API + GDI+ (rounded buttons, dropdown minute pickers)
//
// Build (MinGW):
//   g++ pomodoro.cpp -o pomodoro.exe -mwindows -static -municode -lgdi32 -luser32 -lgdiplus -lcomctl32

#include <windows.h>
#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <string>
#include <vector>

#pragma comment(lib, "gdiplus.lib")
using namespace Gdiplus;

// ---- Control / Timer IDs ----
#define ID_COMBO_WORK   101
#define ID_COMBO_BREAK  102
#define ID_BTN_START    103
#define ID_BTN_PAUSE    104
#define ID_BTN_RESET    105
#define ID_TIMER        1

// ---- App state ----
static int  g_workMinutes  = 25;
static int  g_breakMinutes = 5;
static int  g_remainingSec = 25 * 60;
static bool g_running      = false;
static bool g_isWorkPhase  = true;

static HWND g_hComboWork, g_hComboBreak, g_hLabelTime, g_hLabelPhase;
static HWND g_hBtnStart, g_hBtnPause, g_hBtnReset;
static HFONT g_hFontBig, g_hFontNormal, g_hFontBtn;

static ULONG_PTR g_gdiplusToken;
static HBRUSH g_hBgBrush;

static const int WORK_OPTIONS[]  = { 5, 10, 15, 20, 25, 30, 45, 60 };
static const int BREAK_OPTIONS[] = { 3, 5, 10, 15, 20 };

// ---------------------------------------------------------------------
// GDI+ rounded-rect helper
// ---------------------------------------------------------------------
static void DrawRoundedButton(LPDRAWITEMSTRUCT dis, const wchar_t* text) {
    Graphics g(dis->hDC);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

    RECT r = dis->rcItem;
    int w = r.right - r.left, h = r.bottom - r.top;
    int radius = 10;

    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;

    Color fillColor = disabled ? Color(255, 200, 200, 200)
                     : pressed ? Color(255, 190, 70, 60)
                               : Color(255, 220, 90, 75);

    GraphicsPath path;
    int d = radius * 2;
    path.AddArc(0, 0, d, d, 180, 90);
    path.AddArc(w - d, 0, d, d, 270, 90);
    path.AddArc(w - d, h - d, d, d, 0, 90);
    path.AddArc(0, h - d, d, d, 90, 90);
    path.CloseFigure();

    SolidBrush brush(fillColor);
    g.FillPath(&brush, &path);

    // Text
    FontFamily fam(L"Segoe UI");
    Font font(&fam, 12, FontStyleBold, UnitPoint);
    SolidBrush textBrush(Color(255, 255, 255, 255));
    StringFormat fmt;
    fmt.SetAlignment(StringAlignmentCenter);
    fmt.SetLineAlignment(StringAlignmentCenter);
    RectF layoutRect(0, 0, (REAL)w, (REAL)h);
    g.DrawString(text, -1, &font, layoutRect, &fmt, &textBrush);
}

static void UpdateTimeLabel() {
    int m = g_remainingSec / 60;
    int s = g_remainingSec % 60;
    wchar_t buf[16];
    wsprintfW(buf, L"%02d:%02d", m, s);
    SetWindowTextW(g_hLabelTime, buf);
    SetWindowTextW(g_hLabelPhase, g_isWorkPhase ? L"Focus" : L"Break");
}

static int GetComboMinutes(HWND combo, const int* options) {
    int idx = (int)SendMessageW(combo, CB_GETCURSEL, 0, 0);
    if (idx < 0) idx = 0;
    return options[idx];
}

static void ResetTimer(HWND hwnd) {
    g_running = false;
    g_isWorkPhase = true;
    KillTimer(hwnd, ID_TIMER);

    g_workMinutes  = GetComboMinutes(g_hComboWork, WORK_OPTIONS);
    g_breakMinutes = GetComboMinutes(g_hComboBreak, BREAK_OPTIONS);

    g_remainingSec = g_workMinutes * 60;
    UpdateTimeLabel();

    EnableWindow(g_hComboWork, TRUE);
    EnableWindow(g_hComboBreak, TRUE);
}

static void StartTimer(HWND hwnd) {
    if (g_running) return;
    g_running = true;
    EnableWindow(g_hComboWork, FALSE);
    EnableWindow(g_hComboBreak, FALSE);
    SetTimer(hwnd, ID_TIMER, 1000, NULL);
}

static void PauseTimer(HWND hwnd) {
    g_running = false;
    KillTimer(hwnd, ID_TIMER);
}

static void OnTick(HWND hwnd) {
    if (!g_running) return;
    if (g_remainingSec > 0) {
        g_remainingSec--;
    } else {
        g_isWorkPhase = !g_isWorkPhase;
        g_remainingSec = (g_isWorkPhase ? g_workMinutes : g_breakMinutes) * 60;
        MessageBeep(MB_ICONASTERISK);
    }
    UpdateTimeLabel();
}

static void PopulateCombo(HWND combo, const int* options, int count, int defaultVal) {
    for (int i = 0; i < count; i++) {
        wchar_t buf[16];
        wsprintfW(buf, L"%d min", options[i]);
        SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)buf);
        if (options[i] == defaultVal)
            SendMessageW(combo, CB_SETCURSEL, i, 0);
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_hBgBrush = CreateSolidBrush(GetSysColor(COLOR_WINDOW));

        g_hFontNormal = CreateFontW(20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        g_hFontBig = CreateFontW(56, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

        // Phase label
        g_hLabelPhase = CreateWindowW(L"STATIC", L"Focus", WS_CHILD | WS_VISIBLE | SS_CENTER,
            0, 15, 300, 25, hwnd, NULL, NULL, NULL);
        SendMessageW(g_hLabelPhase, WM_SETFONT, (WPARAM)g_hFontNormal, TRUE);

        // Big time label
        g_hLabelTime = CreateWindowW(L"STATIC", L"25:00", WS_CHILD | WS_VISIBLE | SS_CENTER,
            0, 45, 300, 70, hwnd, NULL, NULL, NULL);
        SendMessageW(g_hLabelTime, WM_SETFONT, (WPARAM)g_hFontBig, TRUE);

        // Work dropdown
        CreateWindowW(L"STATIC", L"Focus", WS_CHILD | WS_VISIBLE,
            25, 132, 90, 20, hwnd, NULL, NULL, NULL);
        g_hComboWork = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
            110, 128, 100, 200, hwnd, (HMENU)ID_COMBO_WORK, NULL, NULL);

        // Break dropdown
        CreateWindowW(L"STATIC", L"Break", WS_CHILD | WS_VISIBLE,
            25, 167, 90, 20, hwnd, NULL, NULL, NULL);
        g_hComboBreak = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
            110, 163, 100, 200, hwnd, (HMENU)ID_COMBO_BREAK, NULL, NULL);

        SendMessageW(g_hComboWork, WM_SETFONT, (WPARAM)g_hFontNormal, TRUE);
        SendMessageW(g_hComboBreak, WM_SETFONT, (WPARAM)g_hFontNormal, TRUE);

        PopulateCombo(g_hComboWork, WORK_OPTIONS, ARRAYSIZE(WORK_OPTIONS), g_workMinutes);
        PopulateCombo(g_hComboBreak, BREAK_OPTIONS, ARRAYSIZE(BREAK_OPTIONS), g_breakMinutes);

        // Owner-drawn rounded buttons
        g_hBtnStart = CreateWindowW(L"BUTTON", L"Start", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            20, 210, 80, 34, hwnd, (HMENU)ID_BTN_START, NULL, NULL);
        g_hBtnPause = CreateWindowW(L"BUTTON", L"Pause", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            110, 210, 80, 34, hwnd, (HMENU)ID_BTN_PAUSE, NULL, NULL);
        g_hBtnReset = CreateWindowW(L"BUTTON", L"Reset", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            200, 210, 80, 34, hwnd, (HMENU)ID_BTN_RESET, NULL, NULL);

        UpdateTimeLabel();
        break;
    }
    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT dis = (LPDRAWITEMSTRUCT)lParam;
        if (dis->CtlID == ID_BTN_START) DrawRoundedButton(dis, L"Start");
        else if (dis->CtlID == ID_BTN_PAUSE) DrawRoundedButton(dis, L"Pause");
        else if (dis->CtlID == ID_BTN_RESET) DrawRoundedButton(dis, L"Reset");
        return TRUE;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == ID_BTN_START) StartTimer(hwnd);
        else if (id == ID_BTN_PAUSE) PauseTimer(hwnd);
        else if (id == ID_BTN_RESET) ResetTimer(hwnd);
        else if ((id == ID_COMBO_WORK || id == ID_COMBO_BREAK) && HIWORD(wParam) == CBN_SELCHANGE) {
            if (!g_running) {
                g_workMinutes  = GetComboMinutes(g_hComboWork, WORK_OPTIONS);
                g_breakMinutes = GetComboMinutes(g_hComboBreak, BREAK_OPTIONS);
                g_remainingSec = (g_isWorkPhase ? g_workMinutes : g_breakMinutes) * 60;
                UpdateTimeLabel();
            }
        }
        break;
    }
    case WM_TIMER:
        if (wParam == ID_TIMER) OnTick(hwnd);
        break;
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wParam;
        SetBkMode(hdc, TRANSPARENT);
        return (LRESULT)g_hBgBrush;
    }
    case WM_DESTROY:
        KillTimer(hwnd, ID_TIMER);
        DeleteObject(g_hFontBig);
        DeleteObject(g_hFontNormal);
        DeleteObject(g_hBgBrush);
        PostQuitMessage(0);
        break;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES };
    InitCommonControlsEx(&icc);

    GdiplusStartupInput gdiplusStartupInput;
    GdiplusStartup(&g_gdiplusToken, &gdiplusStartupInput, NULL);

    const wchar_t CLASS_NAME[] = L"PomodoroWindowClass";

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(0, CLASS_NAME, L"Pomodoro",
        WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX & ~WS_THICKFRAME,
        CW_USEDEFAULT, CW_USEDEFAULT, 316, 290,
        NULL, NULL, hInstance, NULL);

    if (!hwnd) return 0;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg = {};
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    GdiplusShutdown(g_gdiplusToken);
    return 0;
}