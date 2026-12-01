#pragma once
#include <windows.h>
#include <atomic>
#include <functional>
#include <string>
#include <vector>
#include "../shared/update_protocol.h"
struct DeviceInfo {
    std::string text,active,previous;
    unsigned machine=0,elfClass=0;
};
class SerialClient {
public:
    explicit SerialClient(const std::wstring& port);
    ~SerialClient();
    SerialClient(const SerialClient&)=delete;
    SerialClient& operator=(const SerialClient&)=delete;
    DeviceInfo Query();
    DeviceInfo Upload(const std::wstring& file,std::atomic_bool& cancel,
                      const std::function<void(unsigned,const std::string&)>& progress);
    DeviceInfo Rollback();
private:
    HANDLE port_=INVALID_HANDLE_VALUE;
    uint32_t sequence_=0;
    std::vector<unsigned char> Request(unsigned char op,uint32_t offset,
                                      const unsigned char* data,size_t size,DWORD timeout=10000);
    void Read(void* data,size_t size,ULONGLONG deadline);
    void Write(const void* data,size_t size);
};
