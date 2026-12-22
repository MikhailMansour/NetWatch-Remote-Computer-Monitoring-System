
#pragma once
#define WIN32_LEAN_AND_MEAN
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#include <winsock2.h>   
#include <ws2tcpip.h>
#include <windows.h>
#include <string>
#include <vector>
#include <objidl.h>    
#include <gdiplus.h>
#include <bcrypt.h>   
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "bcrypt.lib")

#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

#define PORT      
#define WM_SOCKET (WM_APP + 1)


const int MIN_W = 760;      
const int MIN_H = 600;
const int HEADER_H = 60;


const COLORREF NAVY = RGB(20, 33, 61);     
const COLORREF BACK = RGB(244, 246, 250);  
const COLORREF BLACK = RGB(0, 0, 255);    
const COLORREF PINK = RGB(240, 62, 240);   
const COLORREF GREEN = RGB(22, 140, 90);    
const COLORREF RED = RGB(190, 50, 60);   
const COLORREF WHITE = RGB(255, 255, 255);
const COLORREF DISABLED_BACK = RGB(210, 213, 220);  
const COLORREF DISABLED_TEXT = RGB(90, 90, 100);

const COLORREF NONE = 0xFFFFFFFF;                 
const COLORREF LINE = RGB(205, 210, 220);        

static HWND lastClicked = nullptr;   

struct GdiPlusInit
{
    ULONG_PTR token = 0;
    GdiPlusInit() { Gdiplus::GdiplusStartupInput in; Gdiplus::GdiplusStartup(&token, &in, nullptr); }
    ~GdiPlusInit() { Gdiplus::GdiplusShutdown(token); }
};
static GdiPlusInit gdiPlusInit;


inline void RoundBox(HDC dc, RECT r, int radius, COLORREF fill, COLORREF border)
{
    using namespace Gdiplus;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    float x = r.left + 0.5f, y = r.top + 0.5f;
    float w = (float)(r.right - r.left) - 1, h = (float)(r.bottom - r.top) - 1;
    float d = (float)radius * 2;
    GraphicsPath path;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
    if (fill != NONE)
    {
        SolidBrush brush(Color(GetRValue(fill), GetGValue(fill), GetBValue(fill)));
        g.FillPath(&brush, &path);
    }
    if (border != NONE)
    {
        Pen pen(Color(GetRValue(border), GetGValue(border), GetBValue(border)), 1.0f);
        g.DrawPath(&pen, &path);
    }
}

struct Frame { HWND control; int pad; };
static std::vector<Frame> frames;

inline void AddFrame(HWND control, int pad) { frames.push_back({ control, pad }); }

inline HFONT MakeFont(int size, int weight, const wchar_t* face = L"Segoe UI")
{
    return CreateFontW(-size, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
        0, 0, CLEARTYPE_QUALITY, 0, face);
}


inline HWND MakeControl(HWND parent, const wchar_t* type, const wchar_t* text,
    DWORD style, int x, int y, int w, int h, int id, HFONT font)
{
    HWND c = CreateWindowW(type, text, WS_CHILD | WS_VISIBLE | style,
        x, y, w, h, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    return c;
}


inline HWND CreateMainWindow(HINSTANCE hInstance, const wchar_t* className, const wchar_t* title)
{
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);   
    int half = (area.right - area.left) / 2;
    int x = area.left;
    if (std::wstring(className) == L"NetWatchServer") x += half;

    int border = GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER) - 1;

    return CreateWindowW(className, title, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        x - border, area.top, half + 2 * border, area.bottom - area.top + border,
        nullptr, nullptr, hInstance, nullptr);
}

inline void LimitMinSize(LPARAM lParam)
{
    MINMAXINFO* mmi = (MINMAXINFO*)lParam;
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    int half = (area.right - area.left) / 2;
    mmi->ptMinTrackSize.x = half < MIN_W ? half : MIN_W;
    mmi->ptMinTrackSize.y = MIN_H;
}

inline void DrawBox(HDC dc, HWND parent, HWND group)
{
    RECT r;
    GetWindowRect(group, &r);
    MapWindowPoints(nullptr, parent, (POINT*)&r, 2);

    RECT box = { r.left, r.top + 10, r.right, r.bottom };
    RoundBox(dc, box, 12, NONE, LINE);

    wchar_t title[64];
    GetWindowTextW(group, title, 64);
    HGDIOBJ oldFont = SelectObject(dc, (HFONT)SendMessageW(group, WM_GETFONT, 0, 0));
    SetBkMode(dc, OPAQUE);
    SetBkColor(dc, BACK);
    SetTextColor(dc, NAVY);
    TextOutW(dc, r.left + 12, r.top, title, lstrlenW(title));
    SelectObject(dc, oldFont);
}

inline void DrawHeader(HWND hwnd, const wchar_t* title, HFONT font,
    HWND box1, HWND box2 = nullptr, HWND box3 = nullptr)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT r;
    GetClientRect(hwnd, &r);
    r.bottom = HEADER_H;
    HBRUSH brush = CreateSolidBrush(PINK);
    FillRect(dc, &r, brush);
    DeleteObject(brush);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, WHITE);
    HGDIOBJ old = SelectObject(dc, font);
    r.left = 30;
    DrawTextW(dc, title, -1, &r, DT_SINGLELINE | DT_VCENTER);
    SelectObject(dc, old);

    if (box1) DrawBox(dc, hwnd, box1);
    if (box2) DrawBox(dc, hwnd, box2);
    if (box3) DrawBox(dc, hwnd, box3);
    for (Frame& f : frames)
    {
        RECT fr;
        GetWindowRect(f.control, &fr);
        MapWindowPoints(nullptr, hwnd, (POINT*)&fr, 2);
        InflateRect(&fr, f.pad, f.pad);
        RoundBox(dc, fr, 8, WHITE, LINE);
    }
    EndPaint(hwnd, &ps);
}
inline void DrawButton(LPDRAWITEMSTRUCT d, COLORREF)
{
    bool disabled = (d->itemState & ODS_DISABLED) != 0;
    if ((d->itemState & ODS_SELECTED) && !disabled && lastClicked != d->hwndItem)
    {
        HWND previous = lastClicked;
        lastClicked = d->hwndItem;
        if (previous) InvalidateRect(previous, nullptr, TRUE);
    }
    
    COLORREF color = disabled ? DISABLED_BACK : (d->hwndItem == lastClicked ? PINK : BLACK);

    HBRUSH back = CreateSolidBrush(BACK);   
    FillRect(d->hDC, &d->rcItem, back);
    DeleteObject(back);
    RoundBox(d->hDC, d->rcItem, 10, color, NONE);

    wchar_t text[64];
    GetWindowTextW(d->hwndItem, text, 64);
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, disabled ? DISABLED_TEXT : WHITE);
    DrawTextW(d->hDC, text, -1, &d->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}


inline std::wstring GetText(HWND control)
{
    wchar_t buffer[128];
    GetWindowTextW(control, buffer, 128);
    return buffer;
}

inline std::string ToUtf8(const std::wstring& w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    if (n) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

inline std::wstring FromUtf8(const std::string& s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    if (n) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}


inline bool ParsePort(const std::wstring& text, int& port)
{
    if (text.empty() || text.size() > 5) return false;
    for (wchar_t c : text)
        if (c < L'0' || c > L'9') return false;
    int value = _wtoi(text.c_str());
    if (value < 1024 || value > 65535) return false;
    port = value;
    return true;
}

inline std::wstring Sha256Hex(const std::wstring& text)
{
    std::string in = ToUtf8(text);
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    unsigned char digest[32] = {};
    bool ok = false;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0)
    {
        if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) >= 0)
        {
            ok = BCryptHashData(hash, (PUCHAR)in.data(), (ULONG)in.size(), 0) >= 0 &&
                BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0;
            BCryptDestroyHash(hash);
        }
        BCryptCloseAlgorithmProvider(alg, 0);
    }
    if (!ok) return L"";
    const wchar_t* digits = L"0123456789abcdef";
    std::wstring hex;
    for (unsigned char b : digest) { hex += digits[b >> 4]; hex += digits[b & 15]; }
    return hex;
}

inline std::wstring RandomHex(int bytes)
{
    unsigned char data[32] = {};
    if (bytes > 32) bytes = 32;
    if (BCryptGenRandom(nullptr, data, bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return L"";
    const wchar_t* digits = L"0123456789abcdef";
    std::wstring hex;
    for (int i = 0; i < bytes; i++) { hex += digits[data[i] >> 4]; hex += digits[data[i] & 15]; }
    return hex;
}