#include "MainWindow.h"
#include "resource.h"
#include <afxwin.h>
class UpdateApp final : public CWinApp
{
    HANDLE instance_ = nullptr;

  public:
    BOOL InitInstance() override
    {
        CWinApp::InitInstance();
        instance_ = CreateMutexW(nullptr, FALSE, L"Local\\Released.NuAppUartUpdater.Primary");
        if (!instance_)
            return FALSE;
        if (GetLastError() == ERROR_ALREADY_EXISTS)
        {
            HWND old = FindWindowW(L"Released.NuAppUartUpdater.Main", nullptr);
            if (old)
            {
                ShowWindow(old, SW_RESTORE);
                SetForegroundWindow(old);
            }
            return FALSE;
        }
        INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
        InitCommonControlsEx(&controls);
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = AfxGetInstanceHandle();
        wc.lpszClassName = L"Released.NuAppUartUpdater.Main";
        wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = ::LoadIconW(wc.hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
        if (!wc.hIcon)
            return FALSE;
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        RegisterClassW(&wc);
        auto window = new MainWindow;
        if (!window->Create(wc.lpszClassName, L"UART Application Updater", WS_OVERLAPPEDWINDOW,
                            CRect(100, 100, 1200, 850)))
        {
            delete window;
            return FALSE;
        }
        m_pMainWnd = window;
        window->SetIcon(wc.hIcon, TRUE);
        auto smallIcon = static_cast<HICON>(::LoadImageW(
            wc.hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
            GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
        window->SetIcon(smallIcon ? smallIcon : wc.hIcon, FALSE);
        window->ShowWindow(SW_SHOWMAXIMIZED);
        window->UpdateWindow();
        return TRUE;
    }
    int ExitInstance() override
    {
        if (instance_)
            CloseHandle(instance_);
        return CWinApp::ExitInstance();
    }
} app;
