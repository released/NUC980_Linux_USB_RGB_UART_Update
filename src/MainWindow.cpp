#include "MainWindow.h"
#include "tool_build_identity.h"
#include <afxdialogex.h>
#include <afxdlgs.h>
#include <atlconv.h>
#include <filesystem>
enum
{
    ID_PORT = 100,
    ID_REFRESH,
    ID_QUERY,
    ID_BROWSE,
    ID_UPDATE,
    ID_ROLLBACK,
    ID_CANCEL,
    ID_FILE
};
BEGIN_MESSAGE_MAP(MainWindow, CFrameWnd)
ON_WM_CREATE()
ON_WM_SIZE() ON_WM_TIMER() ON_WM_CLOSE() ON_WM_GETMINMAXINFO() ON_BN_CLICKED(ID_REFRESH, OnRefresh)
    ON_BN_CLICKED(ID_QUERY, OnQuery) ON_BN_CLICKED(ID_BROWSE, OnBrowse)
        ON_BN_CLICKED(ID_UPDATE, OnUpdate) ON_BN_CLICKED(ID_ROLLBACK, OnRollback)
            ON_BN_CLICKED(ID_CANCEL, OnCancel) END_MESSAGE_MAP() MainWindow::MainWindow()
{
    preferences_ = settings_.Load();
}
MainWindow::~MainWindow()
{
    cancel_ = true;
    if (worker_.joinable())
        worker_.join();
}
int MainWindow::OnCreate(LPCREATESTRUCT create)
{
    if (CFrameWnd::OnCreate(create) == -1)
        return -1;
    const DWORD visible = WS_CHILD | WS_VISIBLE;
    font_.CreatePointFont(105, L"Segoe UI");
    title_.Create(L"UART Application Updater", visible, CRect(), this);
    build_.Create(L"v" TOOL_BUILD_VERSION_W L" | BUILD " TOOL_BUILD_DISPLAY_TIME_W,
                  visible | SS_RIGHT, CRect(), this);
    portLabel_.Create(L"COM port", visible, CRect(), this);
    ports_.Create(visible | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, CRect(), this, ID_PORT);
    baud_.Create(L"115200 baud  |  8N1  |  No flow control", visible, CRect(), this);
    refresh_.Create(L"&Refresh", visible | WS_TABSTOP, CRect(), this, ID_REFRESH);
    query_.Create(L"&Query device", visible | WS_TABSTOP, CRect(), this, ID_QUERY);
    fileLabel_.Create(L"Linux application (ELF)", visible, CRect(), this);
    file_.Create(visible | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL | ES_READONLY, CRect(), this,
                 ID_FILE);
    file_.SetWindowTextW(preferences_.file.c_str());
    browse_.Create(L"&Browse...", visible | WS_TABSTOP, CRect(), this, ID_BROWSE);
    hint_.Create(L"Updates m032_rgb_usb only. New version takes effect on its next launch.",
                 visible, CRect(), this);
    update_.Create(L"&Update application", visible | WS_TABSTOP, CRect(), this, ID_UPDATE);
    rollback_.Create(L"Select &previous version", visible | WS_TABSTOP, CRect(), this, ID_ROLLBACK);
    cancelButton_.Create(L"&Cancel transfer", visible | WS_TABSTOP, CRect(), this, ID_CANCEL);
    progress_.Create(visible | PBS_SMOOTH, CRect(), this, 200);
    progress_.SetRange32(0, 100);
    status_.Create(L"Ready. Port closed.", visible, CRect(), this);
    target_.Create(L"Target: no reply yet", visible, CRect(), this);
    log_.Create(visible | WS_TABSTOP | WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
                    ES_AUTOVSCROLL,
                CRect(), this, 201);
    for (CWnd *child = GetWindow(GW_CHILD); child; child = child->GetNextWindow())
        child->SetFont(&font_);
    Refresh();
    SetBusy(false);
    Layout();
    SetTimer(1, 80, nullptr);
    Save();
    return 0;
}
void MainWindow::Layout()
{
    if (!log_.GetSafeHwnd())
        return;
    CRect client;
    GetClientRect(&client);
    const int dpi = static_cast<int>(GetDpiForWindow(m_hWnd));
    auto d = [dpi](int x) { return MulDiv(x, dpi, 96); };
    const int w = (std::min)(client.Width() - d(40), d(1100)), x = (client.Width() - w) / 2;
    auto place = [&](CWnd &c, int left, int top, int width, int height)
    {
        if (c.GetSafeHwnd())
            c.MoveWindow(x + d(left), d(top), width <= 0 ? w + d(width) : d(width), d(height));
    };
    place(title_, 0, 18, 350, 26);
    build_.MoveWindow(x + w - d(460), d(18), d(460), d(26));
    place(portLabel_, 0, 64, 90, 26);
    place(ports_, 95, 60, 145, 220);
    place(refresh_, 250, 60, 100, 30);
    place(query_, 360, 60, 155, 30);
    place(baud_, 530, 66, 360, 24);
    place(fileLabel_, 0, 112, 230, 24);
    place(file_, 0, 140, -130, 30);
    browse_.MoveWindow(x + w - d(120), d(140), d(120), d(30));
    place(hint_, 0, 182, -0, 26);
    place(update_, 0, 226, 225, 36);
    place(rollback_, 240, 226, 235, 36);
    place(cancelButton_, 490, 226, 180, 36);
    place(progress_, 0, 282, 0, 22);
    place(status_, 0, 320, 0, 28);
    place(target_, 0, 355, 0, 58);
    log_.MoveWindow(x, d(424), w, (std::max)(d(70), client.Height() - d(450)));
}
void MainWindow::OnSize(UINT type, int w, int h)
{
    CFrameWnd::OnSize(type, w, h);
    Layout();
}
void MainWindow::OnGetMinMaxInfo(MINMAXINFO *p)
{
    CFrameWnd::OnGetMinMaxInfo(p);
    UINT dpi = GetSafeHwnd() ? GetDpiForWindow(m_hWnd) : 96;
    if (!dpi)
        dpi = 96;
    p->ptMinTrackSize = CPoint(MulDiv(960, static_cast<int>(dpi), 96),
                              MulDiv(660, static_cast<int>(dpi), 96));
}
void MainWindow::Refresh()
{
    CString selected;
    ports_.GetWindowTextW(selected);
    if (selected.IsEmpty())
        selected = preferences_.port.c_str();
    ports_.ResetContent();
    wchar_t target[4096];
    for (unsigned n = 1; n <= 256; ++n)
    {
        auto name = L"COM" + std::to_wstring(n);
        if (QueryDosDeviceW(name.c_str(), target, 4096))
            ports_.AddString(name.c_str());
    }
    int index = ports_.FindStringExact(-1, selected);
    if (index < 0 && !selected.IsEmpty())
        index = ports_.AddString(selected);
    if (index < 0 && ports_.GetCount())
        index = 0;
    if (index >= 0)
        ports_.SetCurSel(index);
}
void MainWindow::SetBusy(bool busy)
{
    busy_ = busy;
    CWnd *controls[] = {&ports_, &refresh_, &query_, &browse_, &update_, &rollback_};
    for (CWnd *control : controls)
        if (control->GetSafeHwnd())
            control->EnableWindow(!busy);
    cancelButton_.EnableWindow(busy);
    if (!busy)
    {
        std::error_code error;
        update_.EnableWindow(!preferences_.file.empty() &&
                             std::filesystem::is_regular_file(preferences_.file, error));
    }
}
void MainWindow::Save()
{
    CString port;
    ports_.GetWindowTextW(port);
    preferences_.port = port.GetString();
    std::wstring error;
    if (!settings_.Save(preferences_, error))
    {
        log_.SetSel(-1, -1);
        log_.ReplaceSel((error + L"\r\n").c_str());
    }
}
void MainWindow::Start(int action)
{
    if (busy_)
        return;
    CString port;
    ports_.GetWindowTextW(port);
    if (port.IsEmpty())
    {
        status_.SetWindowTextW(L"Select a COM port, then query the device.");
        return;
    }
    Save();
    SetBusy(true);
    cancel_ = false;
    finished_ = false;
    percent_ = 0;
    const std::wstring selectedPort = port.GetString(), file = preferences_.file;
    status_.SetWindowTextW(L"Opening UART and waiting for device reply...");
    worker_ = std::thread(
        [this, action, selectedPort, file]
        {
            auto report = [this](unsigned percent, const std::string &message)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                percent_ = percent;
                if (messages_.empty() || messages_.back() != message)
                    messages_.push_back(message);
            };
            try
            {
                SerialClient client(selectedPort);
                DeviceInfo result;
                if (action == 0)
                {
                    result = client.Query();
                    report(0, "Device query completed. Port closes after this operation.");
                }
                else if (action == 1)
                    result = client.Upload(file, cancel_, report);
                else
                {
                    result = client.Rollback();
                    report(100,
                           "Previous application selected and verified. Effective on next launch.");
                }
                std::lock_guard<std::mutex> lock(mutex_);
                result_ = result;
                success_ = true;
            }
            catch (const std::exception &e)
            {
                report(percent_, e.what());
                std::lock_guard<std::mutex> lock(mutex_);
                success_ = false;
            }
            finished_ = true;
        });
}
void MainWindow::OnTimer(UINT_PTR id)
{
    if (id != 1)
    {
        CFrameWnd::OnTimer(id);
        return;
    }
    std::vector<std::string> messages;
    unsigned percent;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        messages.swap(messages_);
        percent = percent_;
    }
    for (const auto &message : messages)
    {
        CString text(CA2W(message.c_str(), CP_UTF8));
        status_.SetWindowTextW(text);
        if (log_.GetWindowTextLengthW() > 100000)
            log_.SetWindowTextW(L"");
        log_.SetSel(-1, -1);
        log_.ReplaceSel(text + L"\r\n");
    }
    progress_.SetPos(static_cast<int>(percent));
    if (busy_ && finished_)
    {
        if (worker_.joinable())
            worker_.join();
        SetBusy(false);
        if (success_)
        {
            CString info;
            info.Format(L"Target machine %u / ELF%u  |  Port closed\r\nActive SHA256: %s",
                        result_.machine, result_.elfClass == 1 ? 32u : 64u,
                        static_cast<LPCWSTR>(CA2W(result_.active.c_str(), CP_UTF8)));
            target_.SetWindowTextW(info);
        }
        if (closing_)
            PostMessageW(WM_CLOSE);
    }
}
void MainWindow::OnClose()
{
    if (busy_)
    {
        closing_ = true;
        cancel_ = true;
        status_.SetWindowTextW(
            L"Waiting for transfer cancellation or commit result before closing...");
        return;
    }
    Save();
    KillTimer(1);
    CFrameWnd::OnClose();
}
void MainWindow::OnRefresh() { Refresh(); }
void MainWindow::OnQuery() { Start(0); }
void MainWindow::OnBrowse()
{
    CFileDialog dialog(TRUE, nullptr, preferences_.file.c_str(),
                       OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST, L"Linux ELF application|*.*||", this);
    if (dialog.DoModal() == IDOK)
    {
        preferences_.file = dialog.GetPathName().GetString();
        file_.SetWindowTextW(preferences_.file.c_str());
        Save();
        SetBusy(false);
    }
}
void MainWindow::OnUpdate() { Start(1); }
void MainWindow::OnRollback() { Start(2); }
void MainWindow::OnCancel()
{
    cancel_ = true;
    status_.SetWindowTextW(L"Cancel requested; an in-progress commit must finish or be queried.");
}
