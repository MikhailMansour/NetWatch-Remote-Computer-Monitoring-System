#include "..\NetWatchServer\Common.h"
#include <stdio.h>
#include <vector>
#include <fstream>
#include <commdlg.h>
#include <shellapi.h>
#pragma comment(lib, "comdlg32.lib")
#define ID_EXPORT 4
#define ID_START  1
#define ID_STOP   2
#define ID_LIST   3
#define ID_SEARCH 5
#define ID_FILTER 6
#define ID_DELETE 7


struct Client
{
    SOCKET sock;
    std::string buffer;
    std::wstring ip, id, name, os, cpu, ram, nonce;
    bool accepted;
};

struct Device
{
    std::wstring id, name, ip, os, cpu, ram, lastSeen;   
};


std::vector<Client> clients;
std::vector<Device> database;
std::wstring selectedId;
int serverPort = PORT 5050;
SOCKET listener = INVALID_SOCKET;
std::wstring password;
HWND hPassword, hPort, hStart, hStop, hStatus, hList, hDetails, hLog;
HWND hGroupList, hGroupDetails, hGroupLog, hExport;
HWND hSearch, hFilter, hDelete;
HFONT fTitle, fNormal, fMono;
HBRUSH backBrush;
COLORREF statusColor = RED;


std::wstring Now()
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t s[32];
    swprintf_s(s, L"%04d-%02d-%02d %02d:%02d:%02d",
        t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return s;
}

void SaveLine(const wchar_t* file, const std::wstring& line)
{
    std::wofstream f(file, std::ios::app);

    if (f.is_open())
    {
        f << line << L"\n";
        f.close();
    }
}
void Log(const std::wstring& text)
{
    std::wstring time = Now();
    std::wstring line = time + L"   " + text;
    LRESULT i = SendMessageW(hLog, LB_ADDSTRING, 0, (LPARAM)line.c_str());
    SendMessageW(hLog, LB_SETTOPINDEX, i, 0);
    SaveLine(L"log.csv", L"\"" + time + L"\",\"" + text + L"\"");
}


std::vector<std::wstring> Split(const std::wstring& line)
{
    std::vector<std::wstring> part;
    size_t from = 0, bar;
    while ((bar = line.find(L'|', from)) != std::wstring::npos)
    {
        part.push_back(line.substr(from, bar - from));
        from = bar + 1;
    }
    part.push_back(line.substr(from));
    return part;
}
int FindDevice(const std::wstring& id)
{
    for (int i = 0; i < (int)database.size(); i++)
        if (database[i].id == id) return i;
    return -1;
}

int FindLegacy(const std::wstring& name)
{
    for (int i = 0; i < (int)database.size(); i++)
        if (database[i].name == name && database[i].id.compare(0, 7, L"legacy:") == 0) return i;
    return -1;
}

void LoadDatabase()
{
    FILE* f = nullptr;
    if (_wfopen_s(&f, L"devices.db", L"r, ccs=UTF-8") != 0 || !f) return;
    wchar_t line[4096];
    while (fgetws(line, 4096, f))
    {
        std::wstring s = line;
        if (!s.empty() && s.back() == L'\n') s.pop_back();
        std::vector<std::wstring> p = Split(s);
        if (p.size() == 7) database.push_back({ p[0], p[1], p[2], p[3], p[4], p[5], p[6] });
        else if (p.size() == 6)  
            database.push_back({ L"legacy:" + p[0], p[0], p[1], p[2], p[3], p[4], p[5] });
    }
    fclose(f);
}

void SaveDatabase()
{
    FILE* f = nullptr;
    bool ok = _wfopen_s(&f, L"devices.tmp", L"w, ccs=UTF-8") == 0 && f;
    if (ok)
    {
        for (Device& d : database)
            fwprintf(f, L"%s|%s|%s|%s|%s|%s|%s\n", d.id.c_str(), d.name.c_str(), d.ip.c_str(),
                d.os.c_str(), d.cpu.c_str(), d.ram.c_str(), d.lastSeen.c_str());
        ok = fclose(f) == 0;
    }
    if (!ok || !MoveFileExW(L"devices.tmp", L"devices.db", MOVEFILE_REPLACE_EXISTING))
        Log(L"Could not save the database");
}


struct Sheet
{
    std::wstring name;
    std::vector<double> widths;
    std::vector<std::wstring> header;
    std::vector<std::vector<std::wstring>> rows;
};


std::wstring Xml(const std::wstring& s)
{
    std::wstring r;
    for (wchar_t c : s)
    {
        if (c == L'&') r += L"&amp;";
        else if (c == L'<') r += L"&lt;";
        else if (c == L'>') r += L"&gt;";
        else if (c >= 32 || c == L'\t') r += c;   
    }
    return r;
}

unsigned Crc32(const std::string& s)
{
    static unsigned table[256];
    if (!table[1])
        for (unsigned i = 0; i < 256; i++)
        {
            unsigned c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
    unsigned crc = 0xFFFFFFFFu;
    for (unsigned char ch : s) crc = table[(crc ^ ch) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}


void Put16(std::string& o, unsigned v) { o += (char)(v & 255); o += (char)((v >> 8) & 255); }

void Put32(std::string& o, unsigned v) { Put16(o, v & 0xFFFF); Put16(o, v >> 16); }


std::string MakeZip(const std::vector<std::pair<std::string, std::string>>& files)
{
    std::string zip, central;
    for (auto& f : files)
    {
        unsigned crc = Crc32(f.second), offset = (unsigned)zip.size();
        Put32(zip, 0x04034b50); Put16(zip, 20); Put16(zip, 0); Put16(zip, 0);
        Put16(zip, 0); Put16(zip, 33);
        Put32(zip, crc); Put32(zip, (unsigned)f.second.size()); Put32(zip, (unsigned)f.second.size());
        Put16(zip, (unsigned)f.first.size()); Put16(zip, 0);
        zip += f.first; zip += f.second;

        Put32(central, 0x02014b50); Put16(central, 20); Put16(central, 20); Put16(central, 0); Put16(central, 0);
        Put16(central, 0); Put16(central, 33);
        Put32(central, crc); Put32(central, (unsigned)f.second.size()); Put32(central, (unsigned)f.second.size());
        Put16(central, (unsigned)f.first.size()); Put16(central, 0); Put16(central, 0);
        Put16(central, 0); Put16(central, 0); Put32(central, 0); Put32(central, offset);
        central += f.first;
    }
    unsigned start = (unsigned)zip.size();
    zip += central;
    Put32(zip, 0x06054b50); Put16(zip, 0); Put16(zip, 0);
    Put16(zip, (unsigned)files.size()); Put16(zip, (unsigned)files.size());
    Put32(zip, (unsigned)central.size()); Put32(zip, start); Put16(zip, 0);
    return zip;
}


std::string ColumnName(int i) { return std::string(1, (char)('A' + i)); }   

std::string CellXml(int row, int col, const std::wstring& text, int style)
{
    return "<c r=\"" + ColumnName(col) + std::to_string(row) + "\" t=\"inlineStr\" s=\"" +
        std::to_string(style) + "\"><is><t xml:space=\"preserve\">" + ToUtf8(Xml(text)) + "</t></is></c>";
}


std::string SheetXml(const Sheet& sh)
{
    int lastRow = (int)sh.rows.size() + 1, cols = (int)sh.header.size();
    std::string x = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<sheetViews><sheetView workbookViewId=\"0\"><pane ySplit=\"1\" topLeftCell=\"A2\" "
        "activePane=\"bottomLeft\" state=\"frozen\"/></sheetView></sheetViews><cols>";
    for (int c = 0; c < cols; c++)
        x += "<col min=\"" + std::to_string(c + 1) + "\" max=\"" + std::to_string(c + 1) +
        "\" width=\"" + std::to_string(sh.widths[c]) + "\" customWidth=\"1\"/>";
    x += "</cols><sheetData><row r=\"1\">";
    for (int c = 0; c < cols; c++) x += CellXml(1, c, sh.header[c], 1);
    x += "</row>";
    for (int r = 0; r < (int)sh.rows.size(); r++)
    {
        x += "<row r=\"" + std::to_string(r + 2) + "\">";
        for (int c = 0; c < cols; c++) x += CellXml(r + 2, c, sh.rows[r][c], 2);
        x += "</row>";
    }
    x += "</sheetData><autoFilter ref=\"A1:" + ColumnName(cols - 1) + std::to_string(lastRow) + "\"/></worksheet>";
    return x;
}


std::string BuildXlsx(const std::vector<Sheet>& sheets)
{
    const char* head = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
    std::string types = std::string(head) +
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>";
    std::string workbook = std::string(head) +
        "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><sheets>";
    std::string names, rels = std::string(head) +
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
    std::vector<std::pair<std::string, std::string>> files;

    for (int i = 0; i < (int)sheets.size(); i++)
    {
        std::string n = std::to_string(i + 1), name = ToUtf8(sheets[i].name);
        types += "<Override PartName=\"/xl/worksheets/sheet" + n +
            ".xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>";
        workbook += "<sheet name=\"" + name + "\" sheetId=\"" + n + "\" r:id=\"rId" + n + "\"/>";
        rels += "<Relationship Id=\"rId" + n + "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet" + n + ".xml\"/>";
        names += "<definedName name=\"_xlnm._FilterDatabase\" localSheetId=\"" + std::to_string(i) +
            "\" hidden=\"1\">" + name + "!$A$1:$" + ColumnName((int)sheets[i].header.size() - 1) +
            "$" + std::to_string(sheets[i].rows.size() + 1) + "</definedName>";
        files.push_back({ "xl/worksheets/sheet" + n + ".xml", SheetXml(sheets[i]) });
    }
    std::string styleId = std::to_string(sheets.size() + 1);
    rels += "<Relationship Id=\"rId" + styleId + "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/></Relationships>";
    workbook += "</sheets><definedNames>" + names + "</definedNames></workbook>";
    types += "</Types>";

    std::string styles = std::string(head) +
        "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<fonts count=\"2\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font>"
        "<font><b/><sz val=\"11\"/><color rgb=\"FFFFFFFF\"/><name val=\"Calibri\"/></font></fonts>"
        "<fills count=\"3\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill>"
        "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFF03EF0\"/><bgColor indexed=\"64\"/></patternFill></fill></fills>"
        "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
        "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
        "<cellXfs count=\"3\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
        "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"2\" borderId=\"0\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\"/>"
        "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyAlignment=\"1\"><alignment vertical=\"top\" wrapText=\"1\"/></xf></cellXfs>"
        "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles></styleSheet>";

    files.insert(files.begin(), { "[Content_Types].xml", types });
    files.push_back({ "_rels/.rels", std::string(head) +
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>" });
    files.push_back({ "xl/workbook.xml", workbook });
    files.push_back({ "xl/_rels/workbook.xml.rels", rels });
    files.push_back({ "xl/styles.xml", styles });
    return MakeZip(files);
}


bool IsOnline(const std::wstring& id)
{
    for (Client& c : clients)
        if (c.accepted && c.id == id) return true;
    return false;
}


bool MakeExcel(const wchar_t* path)
{
    Sheet devices = { L"Devices", { 22, 40, 15, 28, 42, 28, 21, 10 },
        { L"Name", L"Device ID", L"IP", L"OS", L"CPU", L"RAM", L"Last seen", L"Status" }, {} };
    for (Device& d : database)
        devices.rows.push_back({ d.name, d.id, d.ip, d.os, d.cpu, d.ram, d.lastSeen,
            IsOnline(d.id) ? L"Online" : L"Offline" });

    Sheet events = { L"Events", { 22, 60 }, { L"Time", L"Event" }, {} };
    FILE* in = nullptr;
    if (_wfopen_s(&in, L"log.csv", L"r, ccs=UTF-8") == 0 && in)
    {
        wchar_t line[4096];
        while (fgetws(line, 4096, in))
        {
            std::vector<std::wstring> cells(1);
            bool quoted = false;
            for (const wchar_t* p = line; *p && *p != L'\n'; p++)
            {
                if (*p == L'"') quoted = !quoted;
                else if (*p == L',' && !quoted) cells.push_back(L"");
                else cells.back() += *p;
            }
            if (cells.size() >= 2 && cells[0] != L"Time") events.rows.push_back({ cells[0], cells[1] });
        }
        fclose(in);
    }

    std::string data = BuildXlsx({ devices, events });
    FILE* out = nullptr;
    if (_wfopen_s(&out, path, L"wb") != 0 || !out) return false;
    bool ok = fwrite(data.data(), 1, data.size(), out) == data.size();
    return fclose(out) == 0 && ok;
}


void ExportLog(HWND hwnd)
{
    wchar_t path[MAX_PATH] = L"NetWatch-report.xlsx";
    OPENFILENAMEW file = {};
    file.lStructSize = sizeof(file);
    file.hwndOwner = hwnd;
    file.lpstrFilter = L"Excel Workbook (*.xlsx)\0*.xlsx\0";
    file.lpstrFile = path;
    file.nMaxFile = MAX_PATH;
    file.lpstrDefExt = L"xlsx";
    file.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&file)) return;

    if (!MakeExcel(path))
    {
        MessageBoxW(hwnd, L"Could not save the report.", L"NetWatch", MB_ICONERROR);
        return;
    }
    std::wstring done = L"Saved:\n" + std::wstring(path);
    MessageBoxW(hwnd, done.c_str(), L"NetWatch", MB_ICONINFORMATION);
}

void SetStatus(const wchar_t* text, COLORREF color)
{
    statusColor = color;
    SetWindowTextW(hStatus, text);
}


int FindClient(SOCKET s)
{
    for (int i = 0; i < (int)clients.size(); i++)
        if (clients[i].sock == s) return i;
    return -1;
}


void ShowDetails()
{
    int i = FindDevice(selectedId);
    EnableWindow(hDelete, i >= 0);
    if (i < 0)
    {
        
        int online = 0;
        const Device* last = nullptr;
        for (Device& d : database)
        {
            if (IsOnline(d.id)) online++;
            if (!last || d.lastSeen > last->lastSeen) last = &d;
        }
        std::wstring stats = L"Total devices:  " + std::to_wstring(database.size()) +
            L"\nOnline now:  " + std::to_wstring(online) +
            L"\nOffline:  " + std::to_wstring(database.size() - online);
        if (last) stats += L"\n\nLast seen:  " + last->name + L"\n" + last->lastSeen;
        SetWindowTextW(hDetails, stats.c_str());
        return;
    }
    Device& d = database[i];
    std::wstring text = L"Name:  " + d.name +
        L"\nStatus:  " + (IsOnline(d.id) ? L"Online" : L"Offline") +
        L"\nID:  " + d.id +
        L"\nIP:  " + d.ip +
        L"\nOS:  " + d.os +
        L"\nCPU:  " + d.cpu +
        L"\nRAM:  " + d.ram +
        L"\nLast seen:  " + d.lastSeen;
    SetWindowTextW(hDetails, text.c_str());
}


std::wstring Lower(std::wstring s)
{
    if (!s.empty()) CharLowerBuffW(&s[0], (DWORD)s.size());
    return s;
}

void RefreshList()
{
    std::wstring search = Lower(GetText(hSearch));
    LRESULT filter = SendMessageW(hFilter, CB_GETCURSEL, 0, 0);   
    SendMessageW(hList, LB_RESETCONTENT, 0, 0);

    bool stillShown = false;
    for (Device& d : database)
    {
        bool online = IsOnline(d.id);
        if ((filter == 1 && !online) || (filter == 2 && online)) continue;
        if (Lower(d.name + L" " + d.ip + L" " + d.os).find(search) == std::wstring::npos) continue;

        std::wstring item = (online ? L"\x25CF " : L"\x25CB ") + d.name + L"   (" + d.ip + L")";
        LRESULT i = SendMessageW(hList, LB_ADDSTRING, 0, (LPARAM)item.c_str());
        SendMessageW(hList, LB_SETITEMDATA, i, (LPARAM)(&d - database.data()));
        if (d.id == selectedId)
        {
            SendMessageW(hList, LB_SETCURSEL, i, 0);
            stillShown = true;
        }
    }
    if (!stillShown) selectedId.clear();
    ShowDetails();
}

void DropClient(int i)
{
    bool accepted = clients[i].accepted;
    std::wstring name = clients[i].name, id = clients[i].id;
    closesocket(clients[i].sock);
    clients.erase(clients.begin() + i);
    if (accepted)
    {
        Log(name + L" disconnected");
        int d = FindDevice(id);
        if (d >= 0) { database[d].lastSeen = Now(); SaveDatabase(); }
    }
    RefreshList();
}


void DeleteDevice(HWND hwnd)
{
    std::wstring id = selectedId;
    int found = FindDevice(id);
    if (found < 0) return;
    std::wstring name = database[found].name;
    std::wstring question = L"Delete " + name + L" ? It will also be disconnected.";
    if (MessageBoxW(hwnd, question.c_str(), L"NetWatch", MB_YESNO | MB_ICONQUESTION) != IDYES) return;

    for (int i = (int)clients.size() - 1; i >= 0; i--)
        if (clients[i].accepted && clients[i].id == id) DropClient(i);

    int d = FindDevice(id);
    if (d >= 0) database.erase(database.begin() + d);
    SaveDatabase();
    Log(name + L" deleted");
    RefreshList();
}


void StartServer(HWND hwnd)
{
    password = GetText(hPassword);
    if (password.empty() || password.find(L'|') != std::wstring::npos)
    {
        MessageBoxW(hwnd, L"Type a password (without the | symbol).", L"NetWatch", MB_ICONWARNING);
        return;
    }
    if (!ParsePort(GetText(hPort), serverPort))
    {
        MessageBoxW(hwnd, L"The port must be a number between 1024 and 65535.", L"NetWatch", MB_ICONWARNING);
        return;
    }
    listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons((u_short)serverPort);
    address.sin_addr.s_addr = htonl(INADDR_ANY);

    if (listener == INVALID_SOCKET ||
        bind(listener, (sockaddr*)&address, sizeof(address)) == SOCKET_ERROR ||
        listen(listener, SOMAXCONN) == SOCKET_ERROR ||
        WSAAsyncSelect(listener, hwnd, WM_SOCKET, FD_ACCEPT) == SOCKET_ERROR)
    {
        MessageBoxW(hwnd, L"Could not start. Is the port already in use?", L"NetWatch", MB_ICONERROR);
        closesocket(listener);
        listener = INVALID_SOCKET;
        return;
    }

    EnableWindow(hStart, FALSE);
    EnableWindow(hStop, TRUE);
    EnableWindow(hPassword, FALSE);
    EnableWindow(hPort, FALSE);
    std::wstring running = L"\x25CF Running on port " + std::to_wstring(serverPort);
    SetStatus(running.c_str(), GREEN);
    Log(L"Server started");
}

void StopServer()
{
    while (!clients.empty()) DropClient(0);
    closesocket(listener);
    listener = INVALID_SOCKET;
    EnableWindow(hStart, TRUE);
    EnableWindow(hStop, FALSE);
    EnableWindow(hPassword, TRUE);
    EnableWindow(hPort, TRUE);
    SetStatus(L"\x25CF Stopped", RED);
    Log(L"Server stopped");
}

void AcceptClient(HWND hwnd)
{
    sockaddr_in address = {};
    int size = sizeof(address);
    SOCKET s = accept(listener, (sockaddr*)&address, &size);
    if (s == INVALID_SOCKET) return;

    wchar_t ip[64] = L"";
    InetNtopW(AF_INET, &address.sin_addr, ip, 64);
    Client c = {};
    c.sock = s;
    c.ip = ip;
    c.nonce = RandomHex(16);   
    clients.push_back(c);
    WSAAsyncSelect(s, hwnd, WM_SOCKET, FD_READ | FD_CLOSE);

    std::string challenge = ToUtf8(L"CHALLENGE|" + c.nonce + L"\n");
    send(s, challenge.c_str(), (int)challenge.size(), 0);
}

void ReadClient(int i)
{
    char data[512];
    int n = recv(clients[i].sock, data, sizeof(data), 0);
    if (n <= 0 || clients[i].accepted) return;

    
    clients[i].buffer.append(data, n);
    if (clients[i].buffer.size() > 2048) { DropClient(i); return; }
    size_t end = clients[i].buffer.find('\n');
    if (end == std::string::npos) return;   

    std::vector<std::wstring> part = Split(FromUtf8(clients[i].buffer.substr(0, end)));
    if (part.size() != 7 || part[0] != L"HELLO" || part[2].empty() || part[2].size() > 64)
    {
        DropClient(i);
        return;
    }
    
    std::wstring expected = Sha256Hex(password + L":" + clients[i].nonce);
    if (expected.empty() || part[1] != expected)
    {
        send(clients[i].sock, "BAD\n", 4, 0);
        Log(L"Wrong password from " + clients[i].ip);
        DropClient(i);
        return;
    }

    Client& c = clients[i];
    c.id = part[2];
    c.name = part[3];
    c.os = part[4];
    c.cpu = part[5];
    c.ram = part[6];
    c.accepted = true;
    send(c.sock, "OK\n", 3, 0);
    Log(c.name + L" connected (" + c.ip + L")");

    
    Device device = { c.id, c.name, c.ip, c.os, c.cpu, c.ram, Now() };
    int d = FindDevice(c.id);
    if (d < 0) d = FindLegacy(c.name);  
    if (d >= 0) database[d] = device;
    else database.push_back(device);
    SaveDatabase();
    RefreshList();
}

void CreateUI(HWND hwnd)
{
    MakeControl(hwnd, L"STATIC", L"Password:", 0, 30, 85, 75, 24, 0, fNormal);
    hPassword = MakeControl(hwnd, L"EDIT", L"", WS_TABSTOP | ES_PASSWORD | ES_AUTOHSCROLL,
        118, 87, 124, 20, 0, fNormal);
    SendMessageW(hPassword, EM_SETLIMITTEXT, 32, 0);
    AddFrame(hPassword, 8);
    MakeControl(hwnd, L"STATIC", L"Port:", 0, 258, 85, 38, 24, 0, fNormal);
    hPort = MakeControl(hwnd, L"EDIT", L"5050", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL,
        308, 87, 54, 20, 0, fNormal);
    SendMessageW(hPort, EM_SETLIMITTEXT, 5, 0);
    AddFrame(hPort, 8);
    hStart = MakeControl(hwnd, L"BUTTON", L"Start Server", BS_OWNERDRAW | WS_TABSTOP,
        382, 79, 108, 36, ID_START, fNormal);
    hStop = MakeControl(hwnd, L"BUTTON", L"Stop", BS_OWNERDRAW | WS_TABSTOP | WS_DISABLED,
        498, 79, 80, 36, ID_STOP, fNormal);
    hStatus = MakeControl(hwnd, L"STATIC", L"\x25CF Stopped", SS_RIGHT,
        580, 85, 240, 24, 0, fNormal);

    hGroupList = MakeControl(hwnd, L"BUTTON", L"Devices", BS_GROUPBOX, 0, 0, 0, 0, 0, fNormal);
    ShowWindow(hGroupList, SW_HIDE);
    hSearch = MakeControl(hwnd, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 0, 0, ID_SEARCH, fNormal);
    AddFrame(hSearch, 7);
    SendMessageW(hSearch, EM_SETLIMITTEXT, 64, 0);
    SendMessageW(hSearch, 0x1501 /* EM_SETCUEBANNER */, TRUE, (LPARAM)L"Search name, IP or OS");
    hFilter = MakeControl(hwnd, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP,
        0, 0, 0, 0, ID_FILTER, fNormal);
    for (const wchar_t* option : { L"All", L"Online", L"Offline" })
        SendMessageW(hFilter, CB_ADDSTRING, 0, (LPARAM)option);
    SendMessageW(hFilter, CB_SETCURSEL, 0, 0);
    hList = MakeControl(hwnd, L"LISTBOX", L"", LBS_NOTIFY | WS_VSCROLL | WS_TABSTOP | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS,
        0, 0, 0, 0, ID_LIST, fNormal);
    AddFrame(hList, 6);
    hDelete = MakeControl(hwnd, L"BUTTON", L"Delete device", BS_OWNERDRAW | WS_TABSTOP | WS_DISABLED,
        0, 0, 0, 0, ID_DELETE, fNormal);

    hGroupDetails = MakeControl(hwnd, L"BUTTON", L"Device details", BS_GROUPBOX, 0, 0, 0, 0, 0, fNormal);
    ShowWindow(hGroupDetails, SW_HIDE);
    hDetails = MakeControl(hwnd, L"STATIC", L"", SS_NOPREFIX, 0, 0, 0, 0, 0, fNormal);

    hGroupLog = MakeControl(hwnd, L"BUTTON", L"Event log", BS_GROUPBOX, 0, 0, 0, 0, 0, fNormal);
    ShowWindow(hGroupLog, SW_HIDE);
    hLog = MakeControl(hwnd, L"LISTBOX", L"", WS_VSCROLL | LBS_NOINTEGRALHEIGHT,
        0, 0, 0, 0, 0, fMono);
    AddFrame(hLog, 6);
    hExport = MakeControl(hwnd, L"BUTTON", L"Save Excel", BS_OWNERDRAW | WS_TABSTOP,
        0, 0, 0, 0, ID_EXPORT, fNormal);
}

void DrawDevice(LPDRAWITEMSTRUCT d)
{
    if (d->itemID == (UINT)-1) return;
    bool selected = (d->itemState & ODS_SELECTED) != 0;

    HBRUSH brush = CreateSolidBrush(WHITE);
    FillRect(d->hDC, &d->rcItem, brush);
    DeleteObject(brush);
    if (selected)
    {
        RECT pill = d->rcItem;
        InflateRect(&pill, -3, -2);
        RoundBox(d->hDC, pill, 8, PINK, NONE);  
    }

    wchar_t text[256] = L"";
    if (SendMessageW(d->hwndItem, LB_GETTEXTLEN, d->itemID, 0) < 256)
        SendMessageW(d->hwndItem, LB_GETTEXT, d->itemID, (LPARAM)text);
    HGDIOBJ old = SelectObject(d->hDC, fNormal);
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, selected ? WHITE : NAVY);
    RECT r = d->rcItem;
    r.left += 6;
    DrawTextW(d->hDC, text, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SelectObject(d->hDC, old);
}


void Layout(HWND hwnd)
{
    if (!hExport) return;   
    RECT rc;
    GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    const int m = 30, gap = 20, top = 130;

    MoveWindow(hStatus, 590, 85, w - 590 - 15, 24, TRUE);

    int logH = max(170, h / 3);
    int logTop = h - m - logH;
    MoveWindow(hGroupLog, m, logTop, w - 2 * m, logH, TRUE);
    MoveWindow(hLog, m + 21, logTop + 34, w - 2 * m - 30 - 135 - 12, logH - 43 - 12, TRUE);
    MoveWindow(hExport, w - m - 15 - 120, logTop + 28, 120, 36, TRUE);

    int midH = logTop - gap - top;
    int gw = (w - 2 * m - gap) / 2;
    MoveWindow(hGroupList, m, top, gw, midH, TRUE);
    MoveWindow(hSearch, m + 22, top + 35, gw - 30 - 110 - 14, 20, TRUE);
    MoveWindow(hFilter, m + gw - 15 - 100, top + 31, 100, 200, TRUE);
    MoveWindow(hList, m + 21, top + 74, gw - 30 - 12, midH - 134, TRUE);
    MoveWindow(hDelete, m + 15, top + midH - 46, gw - 30, 34, TRUE);
    MoveWindow(hGroupDetails, m + gw + gap, top, gw, midH, TRUE);
    MoveWindow(hDetails, m + gw + gap + 15, top + 28, gw - 30, midH - 43, TRUE);

    RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
        CreateUI(hwnd);
        LoadDatabase();
        RefreshList();
        return 0;

    case WM_SIZE:
        Layout(hwnd);
        return 0;

    case WM_GETMINMAXINFO:
        LimitMinSize(lParam);
        return 0;

    case WM_COMMAND:
        if (LOWORD(wParam) == ID_EXPORT) ExportLog(hwnd);
        if (LOWORD(wParam) == ID_START) StartServer(hwnd);
        if (LOWORD(wParam) == ID_STOP) StopServer();
        if (LOWORD(wParam) == ID_DELETE) DeleteDevice(hwnd);
        if (LOWORD(wParam) == ID_SEARCH && HIWORD(wParam) == EN_CHANGE) RefreshList();
        if (LOWORD(wParam) == ID_FILTER && HIWORD(wParam) == CBN_SELCHANGE) RefreshList();
        if (LOWORD(wParam) == ID_LIST && HIWORD(wParam) == LBN_SELCHANGE)
        {
            LRESULT sel = SendMessageW(hList, LB_GETCURSEL, 0, 0);
            if (sel != LB_ERR && database[SendMessageW(hList, LB_GETITEMDATA, sel, 0)].id == selectedId)
            {
                selectedId.clear();  
                SendMessageW(hList, LB_SETCURSEL, (WPARAM)-1, 0);
            }
            else if (sel != LB_ERR)
                selectedId = database[SendMessageW(hList, LB_GETITEMDATA, sel, 0)].id;
            ShowDetails();
        }
        return 0;

      
    case WM_SOCKET:
    {
        SOCKET s = (SOCKET)wParam;
        if (s == listener)
        {
            if (WSAGETSELECTEVENT(lParam) == FD_ACCEPT) AcceptClient(hwnd);
            return 0;
        }
        int i = FindClient(s);
        if (i < 0) return 0;
        if (WSAGETSELECTEVENT(lParam) == FD_READ) ReadClient(i);
        else if (WSAGETSELECTEVENT(lParam) == FD_CLOSE) DropClient(i);
        return 0;
    }

    case WM_PAINT:
        DrawHeader(hwnd, L"NetWatch  |  Server Dashboard", fTitle,
            hGroupList, hGroupDetails, hGroupLog);
        return 0;

    case WM_MEASUREITEM:
        if (wParam != ID_LIST) break;
        ((LPMEASUREITEMSTRUCT)lParam)->itemHeight = 26;
        return TRUE;

       
    case WM_DRAWITEM:
        if (wParam == ID_LIST)
        {
            DrawDevice((LPDRAWITEMSTRUCT)lParam);
            return TRUE;
        }
        DrawButton((LPDRAWITEMSTRUCT)lParam, NAVY);
        return TRUE;

        
    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)wParam, BACK);
        SetTextColor((HDC)wParam, (HWND)lParam == hStatus ? statusColor : NAVY);
        return (LRESULT)backBrush;

    case WM_DESTROY:
        for (Client& c : clients)
        {
            int d = c.accepted ? FindDevice(c.id) : -1;
            if (d >= 0) database[d].lastSeen = Now();
            closesocket(c.sock);
        }
        SaveDatabase();
        if (listener != INVALID_SOCKET) closesocket(listener);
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
    fMono = MakeFont(14, FW_NORMAL, L"Consolas");
    backBrush = CreateSolidBrush(BACK);

    WNDCLASSW wc = {};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"NetWatchServer";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = backBrush;
    RegisterClassW(&wc);

    HWND hwnd = CreateMainWindow(hInstance, L"NetWatchServer", L"NetWatch Server");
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