#include <windows.h>
#include <commctrl.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

using namespace std;

// ==================== 配置 ====================
#define APP_TITLE        L"课表"
#define WINDOW_WIDTH     320
#define WINDOW_HEIGHT    420
#define WINDOW_OPACITY   225
#define FONT_NAME        L"微软雅黑"
#define FONT_SIZE_TITLE   18
#define FONT_SIZE_TEXT    14
#define FONT_SIZE_BTN     14

#define COLOR_BG         RGB(30, 30, 50)
#define COLOR_TITLE      RGB(255, 210, 100)
#define COLOR_LINE       RGB(255, 180, 80)
#define COLOR_TEXT       RGB(255, 255, 255)
#define COLOR_TIME       RGB(255, 190, 120)
#define COLOR_WEEK       RGB(180, 180, 220)
#define COLOR_BTN_BG     RGB(70, 70, 100)
#define COLOR_BTN_HOVER  RGB(200, 60, 70)
#define COLOR_BTN_FG     RGB(255, 255, 255)

#define MARGIN           12
#define BTN_SIZE         22
#define BTN_GAP          6
#define TITLE_H          32

#define START_PASSTHROUGH  0

#define HOTKEY_TOGGLE   0
#define HOTKEY_MOD       MOD_WIN
#define HOTKEY_VK        VK_F8
#define HOTKEY_MOD2      MOD_WIN
#define HOTKEY_VK2       VK_F9
// ==============================================

struct Course {
    int weekday;
    string name;
    string room;
    string time;
    int weekType;
};

wstring U8ToW(const string& s) {
    if (s.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
    wstring ws(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &ws[0], len);
    return ws;
}

wstring ExeDir() {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(NULL, p, MAX_PATH);
    wstring s(p);
    size_t pos = s.find_last_of(L'\\');
    return (pos == wstring::npos) ? L"" : s.substr(0, pos);
}

bool OpenRead(ifstream& f, const wstring& path) {
    char buf[MAX_PATH * 2];
    int n = WideCharToMultiByte(CP_ACP, 0, path.c_str(), (int)path.size(), buf, sizeof(buf) - 1, NULL, NULL);
    if (n <= 0) return false;
    buf[n] = '\0';
    f.open(buf);
    return f.is_open();
}

vector<Course> loadCourses() {
    vector<Course> out;
    ifstream f;
    if (!OpenRead(f, ExeDir() + L"\\schedule.txt")) return out;
    string line;
    while (getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        while (!line.empty() && (isspace((unsigned char)line[0]) || (unsigned char)line[0] > 127))
            line.erase(0, 1);
        if (line.empty()) continue;
        vector<string> parts;
        stringstream ss(line);
        string part;
        while (getline(ss, part, '|')) parts.push_back(part);
        if (parts.size() >= 4) {
            Course c;
            c.weekday = atoi(parts[0].c_str());
            if (c.weekday < 1 || c.weekday > 6) continue;
            c.name = parts[1];
            c.room = parts[2];
            c.time = parts[3];
            c.weekType = (parts.size() >= 5) ? atoi(parts[4].c_str()) : 0;
            out.push_back(c);
        }
    }
    f.close();
    return out;
}

int loadConfigInt(const string& key, int def) {
    ifstream f;
    if (!OpenRead(f, ExeDir() + L"\\config.txt")) return def;
    string line;
    while (getline(f, line)) {
        if (line.find(key + "=") == 0) {
            int v = atoi(line.substr(key.size() + 1).c_str());
            f.close();
            return v;
        }
    }
    f.close();
    return def;
}

void loadStartDate(int& y, int& m, int& d) {
    y = 2026; m = 9; d = 1;
    ifstream f;
    if (!OpenRead(f, ExeDir() + L"\\config.txt")) return;
    string line;
    while (getline(f, line)) {
        if (line.find("start=") == 0) {
            line = line.substr(6);
            char dash;
            stringstream ss(line);
            ss >> y >> dash >> m >> dash >> d;
        }
    }
    f.close();
}

int getCurrentWeek() {
    int sy, sm, sd;
    loadStartDate(sy, sm, sd);
    SYSTEMTIME st;
    GetLocalTime(&st);
    auto toDays = [](int y, int m, int d) -> long long {
        SYSTEMTIME t;
        memset(&t, 0, sizeof(t));
        t.wYear = (WORD)y; t.wMonth = (WORD)m; t.wDay = (WORD)d;
        FILETIME ft;
        memset(&ft, 0, sizeof(ft));
        if (!SystemTimeToFileTime(&t, &ft)) return 0;
        ULARGE_INTEGER u;
        u.LowPart = ft.dwLowDateTime; u.HighPart = ft.dwHighDateTime;
        return (long long)(u.QuadPart / 864000000000ULL);
        };
    long long days = toDays(st.wYear, st.wMonth, st.wDay) - toDays(sy, sm, sd);
    if (days < 0) return 1;
    return (int)(days / 7) + 1;
}

int getWeekday() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    return st.wDayOfWeek;
}

// ==================== 全局 ====================
const wchar_t* CLS = L"SchWndClass";
vector<Course> g_courses;
int  g_week = 1;
bool g_passthrough = (START_PASSTHROUGH != 0);
bool g_btnHover = false;
bool g_hidden = false;

RECT BtnRect() {
    RECT r;
    r.left = WINDOW_WIDTH - BTN_SIZE - BTN_GAP;
    r.top = BTN_GAP;
    r.right = WINDOW_WIDTH - BTN_GAP;
    r.bottom = BTN_GAP + BTN_SIZE;
    return r;
}

// ==================== 绘制 ====================
void Paint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    SetBkMode(hdc, TRANSPARENT);

    HBRUSH bg = CreateSolidBrush(COLOR_BG);
    HBRUSH old = (HBRUSH)SelectObject(hdc, bg);
    RoundRect(hdc, 0, 0, rc.right, rc.bottom, 18, 18);
    SelectObject(hdc, old);
    DeleteObject(bg);

    HFONT hTitle = CreateFontW(FONT_SIZE_TITLE, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, FONT_NAME);
    HFONT hText = CreateFontW(FONT_SIZE_TEXT, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, FONT_NAME);
    HFONT hSmall = CreateFontW(11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, FONT_NAME);
    HFONT hBtn = CreateFontW(FONT_SIZE_BTN, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

    int wd = getWeekday();
    const wchar_t* wdn[] = { L"周日", L"周一", L"周二", L"周三", L"周四", L"周五", L"周六" };
    wstring title = wstring(L"📅 ") + wdn[wd % 7] + L" · 第" + to_wstring(g_week) + L"周";
    if (g_passthrough) title += L" 🔓";

    SelectObject(hdc, hTitle);
    SetTextColor(hdc, COLOR_TITLE);
    RECT rt = { MARGIN, 6, rc.right - BTN_SIZE - BTN_GAP - 4, 6 + TITLE_H };
    DrawTextW(hdc, title.c_str(), -1, &rt, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    HPEN pen = CreatePen(PS_SOLID, 1, COLOR_LINE);
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
    MoveToEx(hdc, MARGIN, TITLE_H + 8, NULL);
    LineTo(hdc, rc.right - MARGIN, TITLE_H + 8);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);

    // 课程列表绘制
    int y = TITLE_H + 16;
    int lineH = 36;
    int bottomLimit = rc.bottom - 10;

    SelectObject(hdc, hText);

    // ★ 改动：周日才显示"周末"，周六不再拦截，正常走课程列表
    if (wd == 0) {
        SetTextColor(hdc, COLOR_TEXT);
        RECT rl = { MARGIN, y, rc.right - MARGIN, y + 26 };
        DrawTextW(hdc, L"周末", -1, &rl, DT_LEFT | DT_SINGLELINE);
    }
    else {
        int shown = 0;
        for (size_t i = 0; i < g_courses.size(); ++i) {
            const Course& c = g_courses[i];
            if (c.weekday != wd) continue;
            if (c.weekType == 1 && g_week % 2 == 0) continue;
            if (c.weekType == 2 && g_week % 2 == 1) continue;

            if (y + lineH > bottomLimit) break;

            shown++;

            // 时间
            SetTextColor(hdc, COLOR_TIME);
            RECT r1 = { MARGIN, y, rc.right - MARGIN, y + 16 };
            DrawTextW(hdc, U8ToW(c.time).c_str(), -1, &r1, DT_LEFT | DT_SINGLELINE);

            // 课程名 + 教室
            SetTextColor(hdc, COLOR_TEXT);
            wstring line2 = U8ToW(c.name) + L"  @" + U8ToW(c.room);
            RECT r2 = { MARGIN + 4, y + 16, rc.right - MARGIN, y + 32 };
            DrawTextW(hdc, line2.c_str(), -1, &r2, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

            // 单双周标记（右侧小字）
            if (c.weekType > 0) {
                SelectObject(hdc, hSmall);
                SetTextColor(hdc, COLOR_WEEK);
                wstring wtag = (c.weekType == 1) ? L"单" : L"双";
                RECT rw = { rc.right - 28, y + 16, rc.right - MARGIN, y + 30 };
                DrawTextW(hdc, wtag.c_str(), -1, &rw, DT_RIGHT | DT_SINGLELINE);
                SelectObject(hdc, hText);
            }

            y += lineH;
        }
        if (shown == 0) {
            SetTextColor(hdc, COLOR_TEXT);
            RECT rl = { MARGIN, y, rc.right - MARGIN, y + 26 };
            DrawTextW(hdc, L"今天没课", -1, &rl, DT_LEFT | DT_SINGLELINE);
        }
    }

    // 关闭按钮
    if (!g_passthrough) {
        RECT b = BtnRect();
        HBRUSH bb = CreateSolidBrush(g_btnHover ? COLOR_BTN_HOVER : COLOR_BTN_BG);
        SelectObject(hdc, bb);
        RoundRect(hdc, b.left, b.top, b.right, b.bottom, 6, 6);
        SelectObject(hdc, old);
        DeleteObject(bb);

        SelectObject(hdc, hBtn);
        SetTextColor(hdc, COLOR_BTN_FG);
        RECT bt = b;
        DrawTextW(hdc, L"✕", -1, &bt, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    else {
        SetTextColor(hdc, RGB(150, 150, 180));
        RECT tip = { MARGIN, rc.bottom - 34, rc.right - MARGIN, rc.bottom - 8 };
        DrawTextW(hdc, L"穿透中  Win+F8 恢复", -1, &tip, DT_LEFT | DT_SINGLELINE);
    }

    DeleteObject(hTitle);
    DeleteObject(hText);
    DeleteObject(hSmall);
    DeleteObject(hBtn);
    EndPaint(hwnd, &ps);
}

// ==================== 穿透 ====================
void SetPassthrough(HWND hwnd, bool on) {
    g_passthrough = on;
    LONG_PTR ex = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    if (on) ex |= WS_EX_TRANSPARENT;
    else    ex &= ~WS_EX_TRANSPARENT;
    SetWindowLongPtr(hwnd, GWL_EXSTYLE, ex);
    SetLayeredWindowAttributes(hwnd, 0, (BYTE)WINDOW_OPACITY, LWA_ALPHA);
    InvalidateRect(hwnd, NULL, TRUE);
}

// ==================== 窗口过程 ====================
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {

    case WM_PAINT:
        Paint(hwnd);
        return 0;

    case WM_TIMER:
        if (wp == 1) {
            g_week = getCurrentWeek();
            g_courses = loadCourses();
            InvalidateRect(hwnd, NULL, TRUE);
        }
        return 0;

    case WM_MOUSEMOVE:
        if (!g_passthrough) {
            POINT pt; pt.x = LOWORD(lp); pt.y = HIWORD(lp);
            RECT b = BtnRect();
            bool over = (pt.x >= b.left && pt.x < b.right && pt.y >= b.top && pt.y < b.bottom);
            if (over != g_btnHover) {
                g_btnHover = over;
                InvalidateRect(hwnd, &b, TRUE);
            }
        }
        return 0;

    case WM_LBUTTONDOWN:
        if (!g_passthrough) {
            POINT pt; pt.x = LOWORD(lp); pt.y = HIWORD(lp);
            RECT b = BtnRect();
            if (pt.x >= b.left && pt.x < b.right && pt.y >= b.top && pt.y < b.bottom) {
                PostMessage(hwnd, WM_CLOSE, 0, 0);
                return 0;
            }
            ReleaseCapture();
            SendMessage(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
        return 0;

    case WM_RBUTTONDOWN:
        SetPassthrough(hwnd, !g_passthrough);
        return 0;

    case WM_HOTKEY:
        if (wp == HOTKEY_TOGGLE) {
            SetPassthrough(hwnd, !g_passthrough);
        }
        else {
            g_hidden = !g_hidden;
            ShowWindow(hwnd, g_hidden ? SW_HIDE : SW_SHOW);
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        UnregisterHotKey(hwnd, HOTKEY_TOGGLE);
        UnregisterHotKey(hwnd, HOTKEY_TOGGLE + 1);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ==================== 入口 ====================
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    InitCommonControls();

    int w = loadConfigInt("width", WINDOW_WIDTH);
    int h = loadConfigInt("height", WINDOW_HEIGHT);
    int opacity = loadConfigInt("opacity", WINDOW_OPACITY);
    if (opacity < 0)   opacity = 0;
    if (opacity > 255) opacity = 255;

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = CLS;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassW(&wc);

    DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    if (g_passthrough) ex |= WS_EX_TRANSPARENT;

    HWND hwnd = CreateWindowExW(ex, CLS, APP_TITLE, WS_POPUP,
        0, 0, w, h, NULL, NULL, hInst, NULL);
    if (!hwnd) return 1;

    SetLayeredWindowAttributes(hwnd, 0, (BYTE)opacity, LWA_ALPHA);

    int x = GetSystemMetrics(SM_CXSCREEN) - w - 15;
    SetWindowPos(hwnd, NULL, x, 15, w, h, SWP_NOACTIVATE);

    RegisterHotKey(hwnd, HOTKEY_TOGGLE, HOTKEY_MOD, HOTKEY_VK);
    RegisterHotKey(hwnd, HOTKEY_TOGGLE + 1, HOTKEY_MOD2, HOTKEY_VK2);

    g_week = getCurrentWeek();
    g_courses = loadCourses();
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    SetTimer(hwnd, 1, 60000, NULL);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}