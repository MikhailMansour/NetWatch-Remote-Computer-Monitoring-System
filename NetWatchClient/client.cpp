#include "..\NetWatchServer\Common.h"
#include <stdio.h>

#define ID_CONNECT    1
#define ID_DISCONNECT 2

SOCKET sock = INVALID_SOCKET;
std::string reply;
std::wstring pcId, pcName, pcOs, pcCpu, pcRam;
bool helloSent = false;
HWND hIp, hPort, hPortLabel, hPassword, hAgree, hConnect, hDisconnect, hStatus;
HWND hGroup, hInfo, hHint;
HFONT fTitle, fNormal, fInfo;
HBRUSH backBrush;
COLORREF statusColor = NAVY;

std::wstring ReadRegistry(const wchar_t* path, const wchar_t* name)
{
    wchar_t value[256] = L"";
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, path, name, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY,
        nullptr, value, &size) != ERROR_SUCCESS)
        return L"Unknown";
    return value;
}

std::wstring Clean(std::wstring text)
{
    for (wchar_t& ch : text)
        if (ch == L'|' || ch == L'\n' || ch == L'\r' || ch == L'"') ch = L' ';
    return text;
}

void CollectInfo()
{
    wchar_t name[MAX_COMPUTERNAME_LENGTH + 1] = L"";
    DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
    GetComputerNameW(name, &size);
    pcName = Clean(name);

    pcId = Clean(ReadRegistry(L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid"));
    if (pcId == L"Unknown") pcId = pcName;

    const wchar_t* win = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    std::wstring product = ReadRegistry(win, L"ProductName");
    std::wstring build = ReadRegistry(win, L"CurrentBuild");

    size_t at = product.find(L"Windows 10");
    if (at != std::wstring::npos && _wtoi(build.c_str()) >= 22000)
        product.replace(at, 10, L"Windows 11");
    pcOs = Clean(product + L" (build " + build + L")");

    pcCpu = Clean(ReadRegistry(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
        L"ProcessorNameString"));

    MEMORYSTATUSEX memory = {};
    memory.dwLength = sizeof(memory);
    GlobalMemoryStatusEx(&memory);
    const double GB = 1024.0 * 1024.0 * 1024.0;
    wchar_t ram[80];
    swprintf_s(ram, L"%.1f GB total, %.1f GB free",
        memory.ullTotalPhys / GB, memory.ullAvailPhys / GB);
    pcRam = ram;
}

std::wstring InfoText()
{
    return L"Name:  " + pcName + L"\n\nID:  " + pcId + L"\n\nOS:  " + pcOs +
        L"\n\nCPU:  " + pcCpu + L"\n\nRAM:  " + pcRam;
}

void SetStatus(const wchar_t* text, COLORREF color)
{
    statusColor = color;
    SetWindowTextW(hStatus, text);
}

void SetBusy(bool busy)
{
    EnableWindow(hConnect, !busy);
    EnableWindow(hDisconnect, busy);
    EnableWindow(hIp, !busy);
    EnableWindow(hPort, !busy);
    EnableWindow(hPassword, !busy);
    EnableWindow(hAgree, !busy);
}

void Disconnect(const wchar_t* reason, COLORREF color = RED)
{
    if (sock != INVALID_SOCKET) closesocket(sock);
    sock = INVALID_SOCKET;
    SetBusy(false);
    SetStatus(reason, color);
}

void Connect(HWND hwnd)
{
    if (SendMessageW(hAgree, BM_GETCHECK, 0, 0) != BST_CHECKED)
    {
        MessageBoxW(hwnd, L"You must agree to share this PC's information first.",
            L"NetWatch", MB_ICONINFORMATION);
        return;
    }
    std::wstring password = GetText(hPassword);
    if (password.empty() || password.find(L'|') != std::wstring::npos)
    {
        MessageBoxW(hwnd, L"Type the password (without the | symbol).", L"NetWatch", MB_ICONWARNING);
        return;
    }
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    int port = PORT 5050 ;
    if (!ParsePort(GetText(hPort), port))
    {
        MessageBoxW(hwnd, L"The port must be a number between 1024 and 65535.", L"NetWatch", MB_ICONWARNING);
        return;
    }
    address.sin_port = htons((u_short)port);
    if (InetPtonW(AF_INET, GetText(hIp).c_str(), &address.sin_addr) != 1)
    {
        MessageBoxW(hwnd, L"The IP address is not valid.", L"NetWatch", MB_ICONWARNING);
        return;
    }

    CollectInfo();
    SetWindowTextW(hInfo, InfoText().c_str());

    reply.clear();
    helloSent = false;
    sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET ||
        WSAAsyncSelect(sock, hwnd, WM_SOCKET, FD_CONNECT | FD_READ | FD_CLOSE) == SOCKET_ERROR)
    {
        Disconnect(L"\x25CF Network error");
        return;
    }
    SetBusy(true);
    SetStatus(L"\x25CF Connecting...", NAVY);
    if (connect(sock, (sockaddr*)&address, sizeof(address)) == SOCKET_ERROR &&
        WSAGetLastError() != WSAEWOULDBLOCK)
        Disconnect(L"\x25CF Could not connect");
}

void SendInfo(const std::wstring& nonce)
{
    std::wstring proof = Sha256Hex(GetText(hPassword) + L":" + nonce);
    if (proof.empty()) { Disconnect(L"\x25CF Network error"); return; }
    std::string message = ToUtf8(L"HELLO|" + proof + L"|" + pcId + L"|" + pcName +
        L"|" + pcOs + L"|" + pcCpu + L"|" + pcRam + L"\n");
    if (send(sock, message.c_str(), (int)message.size(), 0) == SOCKET_ERROR)
        Disconnect(L"\x25CF Sending failed");
}

void ReadReply()
{
    char data[128];
    int n = recv(sock, data, sizeof(data), 0);
    if (n <= 0) return;
    reply.append(data, n);

    size_t end = reply.find('\n');
    if (!helloSent && end != std::string::npos && reply.compare(0, 10, "CHALLENGE|") == 0)
    {
        std::wstring nonce = FromUtf8(reply.substr(10, end - 10));
        reply.erase(0, end + 1);
        helloSent = true;
        SendInfo(nonce);
        if (sock == INVALID_SOCKET) return;
    }
    if (reply.find("OK\n") != std::string::npos)
        SetStatus(L"\x25CF Connected, information sent", GREEN);
    else if (reply.find("BAD\n") != std::string::npos)
        Disconnect(L"\x25CF Wrong password");
}

void CreateUI(HWND hwnd)
{
    MakeControl(hwnd, L"STATIC", L"Server IP:", 0, 30, 92, 100, 24, 0, fNormal);
    hIp = MakeControl(hwnd, L"EDIT", L"127.0.0.1", WS_TABSTOP | ES_AUTOHSCROLL,
        146, 92, 200, 20, 0, fNormal);
    AddFrame(hIp, 6);
    hPortLabel = MakeControl(hwnd, L"STATIC", L"Port:", 0, 360, 92, 45, 24, 0, fNormal);
    hPort = MakeControl(hwnd, L"EDIT", L"5050", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL,
        416, 92, 54, 20, 0, fNormal);
    SendMessageW(hPort, EM_SETLIMITTEXT, 5, 0);
    AddFrame(hPort, 6);
    MakeControl(hwnd, L"STATIC", L"Password:", 0, 30, 138, 100, 24, 0, fNormal);
    hPassword = MakeControl(hwnd, L"EDIT", L"", WS_TABSTOP | ES_PASSWORD | ES_AUTOHSCROLL,
        146, 138, 288, 20, 0, fNormal);
    SendMessageW(hPassword, EM_SETLIMITTEXT, 32, 0);
    AddFrame(hPassword, 6);

    hGroup = MakeControl(hwnd, L"BUTTON", L"This computer (what will be sent)", BS_GROUPBOX,
        0, 0, 0, 0, 0, fNormal);
    ShowWindow(hGroup, SW_HIDE);

    hInfo = MakeControl(hwnd, L"STATIC", InfoText().c_str(), SS_NOPREFIX, 0, 0, 0, 0, 0, fInfo);
    hHint = MakeControl(hwnd, L"STATIC",
        L"Nothing is sent until you tick the box and press Connect.", SS_NOPREFIX,
        0, 0, 0, 0, 0, fNormal);

    hAgree = MakeControl(hwnd, L"BUTTON", L"I agree to share this information with the server",
        BS_AUTOCHECKBOX | WS_TABSTOP, 0, 0, 0, 0, 0, fNormal);
    hConnect = MakeControl(hwnd, L"BUTTON", L"Connect", BS_OWNERDRAW | WS_TABSTOP,
        0, 0, 0, 0, ID_CONNECT, fNormal);
    hDisconnect = MakeControl(hwnd, L"BUTTON", L"Disconnect", BS_OWNERDRAW | WS_TABSTOP | WS_DISABLED,
        0, 0, 0, 0, ID_DISCONNECT, fNormal);
    hStatus = MakeControl(hwnd, L"STATIC", L"\x25CF Not connected", SS_CENTER,
        0, 0, 0, 0, 0, fNormal);
}

void Layout(HWND hwnd)
{
    if (!hStatus) return;
    RECT rc;
    GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    const int m = 30, gap = 20;

    MoveWindow(hIp, 146, 92, w - m - 282, 20, TRUE);
    MoveWindow(hPortLabel, w - m - 120, 92, 45, 24, TRUE);
    MoveWindow(hPort, w - m - 60, 92, 54, 20, TRUE);
    MoveWindow(hPassword, 146, 138, w - 146 - m - 6, 20, TRUE);

    int bottomH = 170;
    int groupTop = 185;
    int groupH = h - groupTop - bottomH;
    MoveWindow(hGroup, m, groupTop, w - 2 * m, groupH, TRUE);
    MoveWindow(hInfo, m + 18, groupTop + 32, w - 2 * m - 36, groupH - 32 - 50, TRUE);
    MoveWindow(hHint, m + 18, groupTop + groupH - 40, w - 2 * m - 36, 24, TRUE);

    int y = h - bottomH + 15;
    MoveWindow(hAgree, m, y, w - 2 * m, 26, TRUE);
    int bw = (w - 2 * m - gap) / 2;
    MoveWindow(hConnect, m, y + 40, bw, 46, TRUE);
    MoveWindow(hDisconnect, m + bw + gap, y + 40, bw, 46, TRUE);
    MoveWindow(hStatus, m, y + 100, w - 2 * m, 26, TRUE);

    RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
        CollectInfo();
        CreateUI(hwnd);
        return 0;

    case WM_SIZE:
        Layout(hwnd);
        return 0;

    case WM_GETMINMAXINFO:
        LimitMinSize(lParam);
        return 0;

    case WM_COMMAND:
        if (LOWORD(wParam) == ID_CONNECT) Connect(hwnd);
        if (LOWORD(wParam) == ID_DISCONNECT) Disconnect(L"\x25CF Not connected", NAVY);
        return 0;

    case WM_SOCKET:
    {
        if ((SOCKET)wParam != sock) return 0;
        int event = WSAGETSELECTEVENT(lParam);
        int error = WSAGETSELECTERROR(lParam);
        if (event == FD_CONNECT)
        {
            if (error) Disconnect(L"\x25CF Server is closed or unreachable");

        }
        else if (event == FD_READ) ReadReply();
        else if (event == FD_CLOSE)
        {
            ReadReply();
            if (sock != INVALID_SOCKET) Disconnect(L"\x25CF Connection lost");
        }
        return 0;
    }

    case WM_PAINT:
        DrawHeader(hwnd, L"NetWatch  |  Client", fTitle, hGroup);
        return 0;

    case WM_DRAWITEM:
        DrawButton((LPDRAWITEMSTRUCT)lParam, NAVY);
        return TRUE;

    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wParam, BACK);
        SetTextColor((HDC)wParam, (HWND)lParam == hStatus ? statusColor : NAVY);
        return (LRESULT)backBrush;

    case WM_DESTROY:
        if (sock != INVALID_SOCKET) closesocket(sock);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(_In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE,
    _In_ PWSTR,
    _In_ int nCmdShow)
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 0;

    fTitle = MakeFont(24, FW_BOLD);
    fNormal = MakeFont(15, FW_NORMAL);
    fInfo = MakeFont(18, FW_NORMAL);
    backBrush = CreateSolidBrush(BACK);

    WNDCLASSW wc = {};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"NetWatchClient";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = backBrush;
    RegisterClassW(&wc);

    HWND hwnd = CreateMainWindow(hInstance, L"NetWatchClient", L"NetWatch Client");
    if (!hwnd) return 0;
    ShowWindow(hwnd, nCmdShow);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        if (IsDialogMessageW(hwnd, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    WSACleanup();
    return (int)msg.wParam;
}