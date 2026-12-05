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
#define FONT_SIZE_BTN     13

// 字号调节
#define FONT_MIN         10
#define FONT_MAX         28
#define FONT_DEFAULT     14
#define FONT_STEP        1

// 右侧控制条
#define BAR_W            34
#define BTN_H            28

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

// 保存字号到 config.txt（保留其他配置项）
void saveFontSize(int size) {
    char buf[MAX_PATH * 2];
    wstring wp = ExeDir() + L"\\config.txt";
    int n = WideCharToMultiByte(CP_ACP, 0, wp.c_str(), (int)wp.size(), buf, sizeof(buf) - 1, NULL, NULL);
    if (n <= 0) return;
    buf[n] = '\0';

    vector<string> lines;
    {
        ifstream f(buf);
        string line;
        while (getline(f, line)) lines.push_back(line);
        f.close();
    }
    bool found = false;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].find("fontSize=") == 0) {
            lines[i] = "fontSize=" + to_string(size);
            found = true;
            break;
        }
    }
    if (!found) lines.push_back("fontSize=" + to_string(size));

    ofstream f(buf);
    for (size_t i = 0; i < lines.size(); ++i) f << lines[i] << "\n";
    f.close();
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
int  g_fontSize = FONT_DEFAULT;
bool g_passthrough = (START_PASSTHROUGH != 0);
bool g_btnHover = false;
bool g_btnSmaller = false;
bool g_btnBigger = false;
bool g_hidden = false;

RECT CloseBtnRect(int winW) {
    RECT r;
    r.right = winW - BTN_GAP;
    r.top = BTN_GAP;
    r.left = r.right - BTN_SIZE;
    r.bottom = r.top + BTN_SIZE;
    return r;
}

RECT SmallerBtnRect(int winH) {
    RECT r;
    r.right = BAR_W - 2;
    r.bottom = winH - BTN_GAP;
    r.left = r.right - (BAR_W - 6);
    r.top = r.bottom - BTN_H;
    return r;
}

RECT BiggerBtnRect(int winH) {
    RECT r = SmallerBtnRect(winH);
    r.bottom = r.top - 2;
    r.top = r.bottom - BTN_H;
    return r;
}

// ==================== 绘制 ====================
void Paint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    SetBkMode(hdc, TRANSPARENT);

    int winW = rc.right;
    int winH = rc.bottom;

    HBRUSH bg = CreateSolidBrush(COLOR_BG);
    HBRUSH old = (HBRUSH)SelectObject(hdc, bg);
    RoundRect(hdc, 0, 0, winW, winH, 18, 18);
    SelectObject(hdc, old);
    DeleteObject(bg);

    HFONT hTitle = CreateFontW(FONT_SIZE_TITLE, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, FONT_NAME);
    HFONT hText = CreateFontW(g_fontSize, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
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
    RECT rt = { MARGIN, 6, winW - BTN_SIZE - BTN_GAP - 4, 6 + TITLE_H };
    DrawTextW(hdc, title.c_str(), -1, &rt, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    HPEN pen = CreatePen(PS_SOLID, 1, COLOR_LINE);
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
    MoveToEx(hdc, MARGIN, TITLE_H + 8, NULL);
    LineTo(hdc, winW - MARGIN, TITLE_H + 8);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);

    // ===== 课程列表（行高已修复）=====
    int textRight = winW - BAR_W - MARGIN;
    int y = TITLE_H + 16;
    int lineH = g_fontSize * 2 + 10;      // ★ 修复：字号×2+10，放大不截断
    int timeH = g_fontSize + 4;           // ★ 修复：时间行多留
    int bottomLimit = winH - BTN_H * 2 - BTN_GAP - 10;  // ★ 修复：底部留白

    SelectObject(hdc, hText);

    if (wd == 0) {
        SetTextColor(hdc, COLOR_TEXT);
        RECT rl = { MARGIN, y, textRight, y + 26 };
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

            SetTextColor(hdc, COLOR_TIME);
            RECT r1 = { MARGIN, y, textRight, y + timeH };
            DrawTextW(hdc, U8ToW(c.time).c_str(), -1, &r1, DT_LEFT | DT_SINGLELINE);

            SetTextColor(hdc, COLOR_TEXT);
            wstring line2 = U8ToW(c.name) + L"  @" + U8ToW(c.room);
            RECT r2 = { MARGIN + 4, y + timeH, textRight, y + lineH - 2 };
            DrawTextW(hdc, line2.c_str(), -1, &r2, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

            if (c.weekType > 0) {
                SelectObject(hdc, hSmall);
                SetTextColor(hdc, COLOR_WEEK);
                wstring wtag = (c.weekType == 1) ? L"单" : L"双";
                RECT rw = { textRight - 24, y + timeH, textRight, y + lineH - 4 };
                DrawTextW(hdc, wtag.c_str(), -1, &rw, DT_RIGHT | DT_SINGLELINE);
                SelectObject(hdc, hText);
            }

            y += lineH;
        }
        if (shown == 0) {
            SetTextColor(hdc, COLOR_TEXT);
            RECT rl = { MARGIN, y, textRight, y + 26 };
            DrawTextW(hdc, L"今天没课", -1, &rl, DT_LEFT | DT_SINGLELINE);
        }
    }

    // ===== 右侧控制条 =====
    if (!g_passthrough) {
        RECT rcClose = CloseBtnRect(winW);
        RECT rcSmaller = SmallerBtnRect(winH);
        RECT rcBigger = BiggerBtnRect(winH);

        auto drawBtn = [&](RECT r, const wchar_t* txt, bool hover) {
            HBRUSH bb = CreateSolidBrush(hover ? COLOR_BTN_HOVER : COLOR_BTN_BG);
            SelectObject(hdc, bb);
            RoundRect(hdc, r.left, r.top, r.right, r.bottom, 6, 6);
            SelectObject(hdc, old);
            DeleteObject(bb);
            SelectObject(hdc, hBtn);
            SetTextColor(hdc, COLOR_BTN_FG);
            DrawTextW(hdc, txt, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            };

        drawBtn(rcClose, L"✕", g_btnHover);
        drawBtn(rcSmaller, L"A-", g_btnSmaller);
        drawBtn(rcBigger, L"A+", g_btnBigger);

        // 当前字号
        SelectObject(hdc, hSmall);
        SetTextColor(hdc, RGB(150, 150, 180));
        RECT rtSize = { 0, rcBigger.top - 18, BAR_W, rcBigger.top - 2 };
        wstring sz = to_wstring(g_fontSize);
        DrawTextW(hdc, sz.c_str(), -1, &rtSize, DT_CENTER | DT_SINGLELINE);
    }
    else {
        SetTextColor(hdc, RGB(150, 150, 180));
        RECT tip = { MARGIN, winH - 20, winW - MARGIN, winH - 6 };
        DrawTextW(hdc, L"穿透中 Win+F8恢复", -1, &tip, DT_LEFT | DT_SINGLELINE);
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
            RECT rc; GetClientRect(hwnd, &rc);
            POINT pt; pt.x = LOWORD(lp); pt.y = HIWORD(lp);
            RECT c = CloseBtnRect(rc.right);
            RECT s = SmallerBtnRect(rc.bottom);
            RECT b = BiggerBtnRect(rc.bottom);
            bool inC = (pt.x >= c.left && pt.x < c.right && pt.y >= c.top && pt.y < c.bottom);
            bool inS = (pt.x >= s.left && pt.x < s.right && pt.y >= s.top && pt.y < s.bottom);
            bool inB = (pt.x >= b.left && pt.x < b.right && pt.y >= b.top && pt.y < b.bottom);
            if (inC != g_btnHover || inS != g_btnSmaller || inB != g_btnBigger) {
                g_btnHover = inC;
                g_btnSmaller = inS;
                g_btnBigger = inB;
                InvalidateRect(hwnd, NULL, TRUE);
            }
        }
        return 0;

    case WM_LBUTTONDOWN:
        if (!g_passthrough) {
            RECT rc; GetClientRect(hwnd, &rc);
            POINT pt; pt.x = LOWORD(lp); pt.y = HIWORD(lp);
            RECT c = CloseBtnRect(rc.right);
            RECT s = SmallerBtnRect(rc.bottom);
            RECT b = BiggerBtnRect(rc.bottom);

            if (pt.x >= c.left && pt.x < c.right && pt.y >= c.top && pt.y < c.bottom) {
                PostMessage(hwnd, WM_CLOSE, 0, 0);
                return 0;
            }
            if (pt.x >= s.left && pt.x < s.right && pt.y >= s.top && pt.y < s.bottom) {
                g_fontSize -= FONT_STEP;
                if (g_fontSize < FONT_MIN) g_fontSize = FONT_MIN;
                saveFontSize(g_fontSize);
                InvalidateRect(hwnd, NULL, TRUE);
                return 0;
            }
            if (pt.x >= b.left && pt.x < b.right && pt.y >= b.top && pt.y < b.bottom) {
                g_fontSize += FONT_STEP;
                if (g_fontSize > FONT_MAX) g_fontSize = FONT_MAX;
                saveFontSize(g_fontSize);
                InvalidateRect(hwnd, NULL, TRUE);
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
    g_fontSize = loadConfigInt("fontSize", FONT_DEFAULT);
    if (opacity < 0)   opacity = 0;
    if (opacity > 255) opacity = 255;
    if (g_fontSize < FONT_MIN) g_fontSize = FONT_MIN;
    if (g_fontSize > FONT_MAX) g_fontSize = FONT_MAX;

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