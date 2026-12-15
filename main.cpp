#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <commctrl.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

using namespace std;

#define APP_TITLE        L"课表"
#define WINDOW_WIDTH     320
#define WINDOW_HEIGHT    420
#define WINDOW_OPACITY   225
#define FONT_NAME        L"微软雅黑"
#define FONT_MIN         10
#define FONT_MAX         28
#define FONT_DEFAULT     14
#define FONT_STEP        1
#define BAR_W            34
#define BTN_H            28
#define COLOR_BG         RGB(30, 30, 50)
#define COLOR_TITLE      RGB(255, 210, 100)
#define COLOR_LINE       RGB(255, 180, 80)
#define COLOR_TEXT       RGB(255, 255, 255)
#define COLOR_TIME       RGB(255, 190, 120)
#define COLOR_BTN_BG     RGB(70, 70, 100)
#define COLOR_BTN_HOVER  RGB(200, 60, 70)
#define COLOR_BTN_FG     RGB(255, 255, 255)
#define MARGIN           12
#define BTN_SIZE         22
#define BTN_GAP          6
#define TITLE_H          32
#define HOTKEY_TOGGLE   0
#define HOTKEY_MOD       MOD_WIN
#define HOTKEY_VK        VK_F8
#define HOTKEY_MOD2      MOD_WIN
#define HOTKEY_VK2       VK_F9

struct Course {
    int weekday;     // 1=周一...7=周日
    string name;
    string room;     // 无教室则为空
    string time;
    int weekType;    // 0每周,1单周,2双周
};

wstring U8ToW(const string& s) {
    if (s.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
    wstring ws(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &ws[0], len);
    return ws;
}

wstring ExeDir() {
    wchar_t p[MAX_PATH]; GetModuleFileNameW(NULL, p, MAX_PATH);
    wstring s(p); size_t pos = s.find_last_of(L'\\');
    return (pos == wstring::npos) ? L"" : s.substr(0, pos);
}

bool OpenRead(ifstream& f, const wstring& path) {
    char buf[MAX_PATH * 2];
    int n = WideCharToMultiByte(CP_ACP, 0, path.c_str(), (int)path.size(), buf, sizeof(buf) - 1, NULL, NULL);
    if (n <= 0) return false; buf[n] = '\0'; f.open(buf); return f.is_open();
}

vector<Course> loadCourses() {
    vector<Course> out;
    ifstream f;
    if (!OpenRead(f, ExeDir() + L"\\schedule.txt")) return out;
    string line;
    while (getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        while (!line.empty() && isspace((unsigned char)line[0])) line.erase(0, 1);
        if (line.empty()) continue;
        vector<string> p; stringstream ss(line); string t;
        while (getline(ss, t, '|')) p.push_back(t);
        if (p.size() >= 4) {
            Course c;
            c.weekday = atoi(p[0].c_str());
            if (c.weekday < 1 || c.weekday > 7) continue;
            c.name = p[1];
            // ★兼容：5段(星期|科目|教室|时间|单双周) 或 4段(星期|科目|时间|单双周)
            if (p.size() >= 5) { c.room = p[2]; c.time = p[3]; c.weekType = atoi(p[4].c_str()); }
            else { c.room = "";  c.time = p[2]; c.weekType = atoi(p[3].c_str()); }
            out.push_back(c);
        }
    }
    f.close();
    return out;
}

int loadConfigInt(const string& key, int def) {
    ifstream f; if (!OpenRead(f, ExeDir() + L"\\config.txt")) return def;
    string line; while (getline(f, line)) if (line.find(key + "=") == 0) { int v = atoi(line.substr(key.size() + 1).c_str()); f.close(); return v; }
    f.close(); return def;
}

void saveFontSize(int size) {
    char buf[MAX_PATH * 2]; wstring wp = ExeDir() + L"\\config.txt";
    int n = WideCharToMultiByte(CP_ACP, 0, wp.c_str(), (int)wp.size(), buf, sizeof(buf) - 1, NULL, NULL); if (n <= 0)return; buf[n] = '\0';
    vector<string> lines; { ifstream f(buf); string l; while (getline(f, l))lines.push_back(l); f.close(); }
    bool found = false; for (auto& l : lines) if (l.find("fontSize=") == 0) { l = "fontSize=" + to_string(size);found = true;break; }
    if (!found)lines.push_back("fontSize=" + to_string(size));
    ofstream f(buf); for (auto& l : lines)f << l << "\n"; f.close();
}

void loadStartDate(int& y, int& m, int& d) { y = 2026;m = 9;d = 1; ifstream f; if (!OpenRead(f, ExeDir() + L"\\config.txt"))return; string l; while (getline(f, l))if (l.find("start=") == 0) { l = l.substr(6);char dash;stringstream ss(l);ss >> y >> dash >> m >> dash >> d; } f.close(); }

int getCurrentWeek() {
    int sy, sm, sd; loadStartDate(sy, sm, sd); SYSTEMTIME st; GetLocalTime(&st);
    auto toD = [](int y, int m, int d)->long long {SYSTEMTIME t;memset(&t, 0, sizeof(t));t.wYear = y;t.wMonth = m;t.wDay = d;FILETIME ft;SystemTimeToFileTime(&t, &ft);ULARGE_INTEGER u;u.LowPart = ft.dwLowDateTime;u.HighPart = ft.dwHighDateTime;return(long long)(u.QuadPart / 864000000000ULL);};
    long long days = toD(st.wYear, st.wMonth, st.wDay) - toD(sy, sm, sd); if (days < 0)return 1; return(int)(days / 7) + 1;
}

int getWeekday() { SYSTEMTIME st; GetLocalTime(&st); return st.wDayOfWeek; }

const wchar_t* CLS = L"SchWndClass";
vector<Course> g_courses; int g_week = 1, g_fontSize = FONT_DEFAULT;
bool g_passthrough = false, g_btnHover = false, g_btnSmaller = false, g_btnBigger = false, g_hidden = false;

RECT CloseBtnRect(int w) { RECT r;r.right = w - BTN_GAP;r.top = BTN_GAP;r.left = r.right - BTN_SIZE;r.bottom = r.top + BTN_SIZE;return r; }
RECT SmallerBtnRect(int h) { RECT r;r.right = BAR_W - 2;r.bottom = h - BTN_GAP;r.left = r.right - (BAR_W - 6);r.top = r.bottom - BTN_H;return r; }
RECT BiggerBtnRect(int h) { RECT r = SmallerBtnRect(h);r.bottom = r.top - 2;r.top = r.bottom - BTN_H;return r; }

void Paint(HWND hwnd) {
    PAINTSTRUCT ps; HDC hdc = BeginPaint(hwnd, &ps); RECT rc; GetClientRect(hwnd, &rc); SetBkMode(hdc, TRANSPARENT);
    int winW = rc.right, winH = rc.bottom;
    HBRUSH bg = CreateSolidBrush(COLOR_BG), old = (HBRUSH)SelectObject(hdc, bg); RoundRect(hdc, 0, 0, winW, winH, 18, 18); SelectObject(hdc, old); DeleteObject(bg);
    HFONT hTitle = CreateFontW(18, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, FONT_NAME);
    HFONT hText = CreateFontW(g_fontSize, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, FONT_NAME);
    HFONT hSmall = CreateFontW(11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, FONT_NAME);
    HFONT hBtn = CreateFontW(13, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Segoe UI");
    int wd = getWeekday(); const wchar_t* wdn[] = { L"周日",L"周一",L"周二",L"周三",L"周四",L"周五",L"周六" };
    wstring title = wstring(L"📅 ") + wdn[wd % 7] + L" · 第" + to_wstring(g_week) + L"周"; if (g_passthrough)title += L" 🔓";
    SelectObject(hdc, hTitle); SetTextColor(hdc, COLOR_TITLE); RECT rt = { MARGIN,6,winW - BTN_SIZE - BTN_GAP - 4,6 + TITLE_H }; DrawTextW(hdc, title.c_str(), -1, &rt, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    HPEN pen = CreatePen(PS_SOLID, 1, COLOR_LINE), oldPen = (HPEN)SelectObject(hdc, pen); MoveToEx(hdc, MARGIN, TITLE_H + 8, NULL); LineTo(hdc, winW - MARGIN, TITLE_H + 8); SelectObject(hdc, oldPen); DeleteObject(pen);
    int textRight = winW - BAR_W - MARGIN, y = TITLE_H + 16, lineH = g_fontSize * 2 + 10, timeH = g_fontSize + 4, bottomLimit = winH - BTN_H * 2 - BTN_GAP - 10;
    SelectObject(hdc, hText);
    if (wd == 0) { SetTextColor(hdc, COLOR_TEXT);RECT rl = { MARGIN,y,textRight,y + 26 };DrawTextW(hdc, L"周末", -1, &rl, DT_LEFT | DT_SINGLELINE); }
    else {
        int shown = 0;
        for (auto& c : g_courses) {
            int cwd = (c.weekday == 7) ? 0 : c.weekday; if (cwd != wd)continue;
            // ★正确单双周：1=单周(奇数),2=双周(偶数),0=每周
            if (c.weekType == 1 && g_week % 2 == 0)continue;
            if (c.weekType == 2 && g_week % 2 == 1)continue;
            if (y + lineH > bottomLimit)break; shown++;
            SetTextColor(hdc, COLOR_TIME); RECT r1 = { MARGIN,y,textRight,y + timeH }; DrawTextW(hdc, U8ToW(c.time).c_str(), -1, &r1, DT_LEFT | DT_SINGLELINE);
            SetTextColor(hdc, COLOR_TEXT); wstring l2 = U8ToW(c.name); if (!c.room.empty())l2 += L"  @" + U8ToW(c.room); RECT r2 = { MARGIN + 4,y + timeH,textRight,y + lineH - 2 }; DrawTextW(hdc, l2.c_str(), -1, &r2, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
            y += lineH;
        }
        if (shown == 0) { SetTextColor(hdc, COLOR_TEXT);RECT rl = { MARGIN,y,textRight,y + 26 };DrawTextW(hdc, L"今天没课", -1, &rl, DT_LEFT | DT_SINGLELINE); }
    }
    if (!g_passthrough) {
        RECT c = CloseBtnRect(winW), s = SmallerBtnRect(winH), b = BiggerBtnRect(winH);
        auto db = [&](RECT r, const wchar_t* t, bool h) {HBRUSH bb = CreateSolidBrush(h ? COLOR_BTN_HOVER : COLOR_BTN_BG);SelectObject(hdc, bb);RoundRect(hdc, r.left, r.top, r.right, r.bottom, 6, 6);SelectObject(hdc, old);DeleteObject(bb);SelectObject(hdc, hBtn);SetTextColor(hdc, COLOR_BTN_FG);DrawTextW(hdc, t, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);};
        db(c, L"✕", g_btnHover); db(s, L"A-", g_btnSmaller); db(b, L"A+", g_btnBigger);
        SelectObject(hdc, hSmall); SetTextColor(hdc, RGB(150, 150, 180)); RECT rs = { 0,b.top - 18,BAR_W,b.top - 2 }; wstring sz = to_wstring(g_fontSize); DrawTextW(hdc, sz.c_str(), -1, &rs, DT_CENTER | DT_SINGLELINE);
    }
    else { SetTextColor(hdc, RGB(150, 150, 180));RECT tip = { MARGIN,winH - 20,winW - MARGIN,winH - 6 };DrawTextW(hdc, L"穿透中 Win+F8恢复", -1, &tip, DT_LEFT | DT_SINGLELINE); }
    DeleteObject(hTitle);DeleteObject(hText);DeleteObject(hSmall);DeleteObject(hBtn);EndPaint(hwnd, &ps);
}

void SetPassthrough(HWND h, bool on) { g_passthrough = on;LONG_PTR ex = GetWindowLongPtr(h, GWL_EXSTYLE);if (on)ex |= WS_EX_TRANSPARENT;else ex &= ~WS_EX_TRANSPARENT;SetWindowLongPtr(h, GWL_EXSTYLE, ex);SetLayeredWindowAttributes(h, 0, (BYTE)WINDOW_OPACITY, LWA_ALPHA);InvalidateRect(h, NULL, TRUE); }

LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: Paint(h); return 0;
    case WM_TIMER: if (wp == 1) { g_week = getCurrentWeek();g_courses = loadCourses();InvalidateRect(h, NULL, TRUE); } return 0;
    case WM_MOUSEMOVE: if (!g_passthrough) { RECT rc;GetClientRect(h, &rc);POINT pt;pt.x = LOWORD(lp);pt.y = HIWORD(lp);RECT c = CloseBtnRect(rc.right), s = SmallerBtnRect(rc.bottom), b = BiggerBtnRect(rc.bottom);bool ic = pt.x >= c.left && pt.x < c.right && pt.y >= c.top && pt.y < c.bottom, is = pt.x >= s.left && pt.x < s.right && pt.y >= s.top && pt.y < s.bottom, ib = pt.x >= b.left && pt.x < b.right && pt.y >= b.top && pt.y < b.bottom;if (ic != g_btnHover || is != g_btnSmaller || ib != g_btnBigger) { g_btnHover = ic;g_btnSmaller = is;g_btnBigger = ib;InvalidateRect(h, NULL, TRUE); } } return 0;
    case WM_LBUTTONDOWN: if (!g_passthrough) { RECT rc;GetClientRect(h, &rc);POINT pt;pt.x = LOWORD(lp);pt.y = HIWORD(lp);RECT c = CloseBtnRect(rc.right), s = SmallerBtnRect(rc.bottom), b = BiggerBtnRect(rc.bottom);if (pt.x >= c.left && pt.x < c.right && pt.y >= c.top && pt.y < c.bottom) { PostMessage(h, WM_CLOSE, 0, 0);return 0; }if (pt.x >= s.left && pt.x < s.right && pt.y >= s.top && pt.y < s.bottom) { g_fontSize -= FONT_STEP;if (g_fontSize < FONT_MIN)g_fontSize = FONT_MIN;saveFontSize(g_fontSize);InvalidateRect(h, NULL, TRUE);return 0; }if (pt.x >= b.left && pt.x < b.right && pt.y >= b.top && pt.y < b.bottom) { g_fontSize += FONT_STEP;if (g_fontSize > FONT_MAX)g_fontSize = FONT_MAX;saveFontSize(g_fontSize);InvalidateRect(h, NULL, TRUE);return 0; }ReleaseCapture();SendMessage(h, WM_NCLBUTTONDOWN, HTCAPTION, 0); } return 0;
    case WM_RBUTTONDOWN: SetPassthrough(h, !g_passthrough); return 0;
    case WM_HOTKEY: if (wp == HOTKEY_TOGGLE)SetPassthrough(h, !g_passthrough);else { g_hidden = !g_hidden;ShowWindow(h, g_hidden ? SW_HIDE : SW_SHOW); } return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: UnregisterHotKey(h, HOTKEY_TOGGLE);UnregisterHotKey(h, HOTKEY_TOGGLE + 1);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE, LPSTR, int) {
    InitCommonControls();
    int w = loadConfigInt("width", WINDOW_WIDTH), h = loadConfigInt("height", WINDOW_HEIGHT), op = loadConfigInt("opacity", WINDOW_OPACITY);
    g_fontSize = loadConfigInt("fontSize", FONT_DEFAULT); if (op < 0)op = 0;if (op > 255)op = 255;if (g_fontSize < FONT_MIN)g_fontSize = FONT_MIN;if (g_fontSize > FONT_MAX)g_fontSize = FONT_MAX;
    WNDCLASSW wc;memset(&wc, 0, sizeof(wc));wc.lpfnWndProc = WndProc;wc.hInstance = hi;wc.lpszClassName = CLS;wc.hCursor = LoadCursor(NULL, IDC_ARROW);wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);RegisterClassW(&wc);
    DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE; if (g_passthrough)ex |= WS_EX_TRANSPARENT;
    HWND hw = CreateWindowExW(ex, CLS, APP_TITLE, WS_POPUP, 0, 0, w, h, NULL, NULL, hi, NULL); if (!hw)return 1;
    SetLayeredWindowAttributes(hw, 0, (BYTE)op, LWA_ALPHA); int x = GetSystemMetrics(SM_CXSCREEN) - w - 15; SetWindowPos(hw, NULL, x, 15, w, h, SWP_NOACTIVATE);
    RegisterHotKey(hw, HOTKEY_TOGGLE, HOTKEY_MOD, HOTKEY_VK); RegisterHotKey(hw, HOTKEY_TOGGLE + 1, HOTKEY_MOD2, HOTKEY_VK2);
    g_week = getCurrentWeek(); g_courses = loadCourses(); ShowWindow(hw, SW_SHOW); UpdateWindow(hw); SetTimer(hw, 1, 60000, NULL);
    MSG msg; while (GetMessageW(&msg, NULL, 0, 0)) { TranslateMessage(&msg);DispatchMessageW(&msg); } return 0;
}