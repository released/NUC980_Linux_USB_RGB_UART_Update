#pragma once
#include <afxwin.h>
#include <afxcmn.h>
#include <atomic>
#include <mutex>
#include <thread>
#include "SerialClient.h"
#include "Settings.h"
class MainWindow final:public CFrameWnd {
public:
    MainWindow();
    ~MainWindow() override;
private:
    CFont font_;
    CStatic title_,build_,portLabel_,baud_,fileLabel_,hint_,status_,target_;
    CComboBox ports_;
    CEdit file_,log_;
    CButton refresh_,query_,browse_,update_,rollback_,cancelButton_;
    CProgressCtrl progress_;
    Settings settings_;
    Preferences preferences_;
    std::thread worker_;
    std::atomic_bool cancel_{false},finished_{false};
    std::mutex mutex_;
    std::vector<std::string> messages_;
    unsigned percent_=0;
    bool busy_=false,closing_=false,success_=false;
    DeviceInfo result_;
    void Layout();
    void Refresh();
    void SetBusy(bool busy);
    void Start(int action);
    void Save();
    afx_msg int OnCreate(LPCREATESTRUCT);
    afx_msg void OnSize(UINT,int,int);
    afx_msg void OnTimer(UINT_PTR);
    afx_msg void OnClose();
    afx_msg void OnRefresh();
    afx_msg void OnQuery();
    afx_msg void OnBrowse();
    afx_msg void OnUpdate();
    afx_msg void OnRollback();
    afx_msg void OnCancel();
    afx_msg void OnGetMinMaxInfo(MINMAXINFO*);
    DECLARE_MESSAGE_MAP()
};
