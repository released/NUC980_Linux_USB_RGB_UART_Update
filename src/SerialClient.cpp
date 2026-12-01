#include "SerialClient.h"
#include "../shared/sha256.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

static void Fail(const char *message) { throw std::runtime_error(message); }
SerialClient::SerialClient(const std::wstring &port)
{
    DCB d{};
    COMMTIMEOUTS timeouts{};
    if (port.size() < 4 || port.substr(0, 3) != L"COM" ||
        port.find_first_not_of(L"0123456789", 3) != std::wstring::npos)
        Fail("Select a valid COM port.");
    port_ = CreateFileW((L"\\\\.\\" + port).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                        OPEN_EXISTING, 0, nullptr);
    if (port_ == INVALID_HANDLE_VALUE)
        Fail("Cannot open COM port; check selection and other terminal applications.");
    d.DCBlength = sizeof(d);
    if (!GetCommState(port_, &d))
    {
        CloseHandle(port_);
        port_ = INVALID_HANDLE_VALUE;
        Fail("GetCommState failed.");
    }
    d.BaudRate = 115200;
    d.ByteSize = 8;
    d.Parity = NOPARITY;
    d.StopBits = ONESTOPBIT;
    d.fBinary = TRUE;
    d.fParity = FALSE;
    d.fOutxCtsFlow = FALSE;
    d.fOutxDsrFlow = FALSE;
    d.fDtrControl = DTR_CONTROL_DISABLE;
    d.fRtsControl = RTS_CONTROL_DISABLE;
    d.fDsrSensitivity = FALSE;
    d.fOutX = FALSE;
    d.fInX = FALSE;
    d.fNull = FALSE;
    d.fAbortOnError = FALSE;
    timeouts.ReadIntervalTimeout = 50;
    timeouts.ReadTotalTimeoutConstant = 100;
    timeouts.WriteTotalTimeoutConstant = 3000;
    if (!SetCommState(port_, &d) || !SetCommTimeouts(port_, &timeouts) ||
        !PurgeComm(port_, PURGE_RXCLEAR | PURGE_TXCLEAR))
    {
        CloseHandle(port_);
        port_ = INVALID_HANDLE_VALUE;
        Fail("COM configuration failed.");
    }
    sequence_ = static_cast<uint32_t>(GetTickCount64() ^ GetCurrentProcessId());
}
SerialClient::~SerialClient()
{
    if (port_ != INVALID_HANDLE_VALUE)
        CloseHandle(port_);
}
void SerialClient::Write(const void *data, size_t size)
{
    auto p = static_cast<const unsigned char *>(data);
    DWORD sent = 0;
    while (size)
    {
        if (!WriteFile(port_, p, static_cast<DWORD>(size), &sent, nullptr) || !sent)
            Fail("UART write failed. Device outcome may be unknown.");
        p += sent;
        size -= sent;
    }
}
void SerialClient::Read(void *data, size_t size, ULONGLONG deadline)
{
    auto p = static_cast<unsigned char *>(data);
    DWORD received = 0;
    while (size)
    {
        if (GetTickCount64() >= deadline)
            Fail("UART reply timeout. Use Query device to reconcile the active SHA256 before "
                 "another update.");
        if (!ReadFile(port_, p, static_cast<DWORD>(size), &received, nullptr))
            Fail("UART read failed. Reconnect and query active SHA256.");
        p += received;
        size -= received;
    }
}
std::vector<unsigned char> SerialClient::Request(unsigned char op, uint32_t offset,
                                                 const unsigned char *data, size_t size,
                                                 DWORD timeout)
{
    unsigned char packet[NU_HEADER + NU_CHUNK];
    auto seq = ++sequence_;
    auto n = nu_encode(packet, op, 0, seq, offset, data, size);
    if (!n)
        Fail("Request exceeds the protocol limit.");
    Write(packet, n);
    const auto deadline = GetTickCount64() + timeout;
    unsigned matched = 0;
    unsigned char ch = 0;
    while (matched < 4)
    {
        Read(&ch, 1, deadline);
        matched =
            ch == static_cast<unsigned char>("NUA1"[matched]) ? matched + 1 : (ch == 'N' ? 1u : 0u);
    }
    memcpy(packet, "NUA1", 4);
    Read(packet + 4, NU_HEADER - 4, deadline);
    size = static_cast<size_t>(packet[6]) + (static_cast<size_t>(packet[7]) << 8);
    if (size > NU_CHUNK)
        Fail("Invalid reply length.");
    Read(packet + NU_HEADER, size, deadline);
    if (nu_decode(packet, NU_HEADER + size) || packet[4] != (op | 0x80u) ||
        nu_get32(packet + 8) != seq)
        Fail("Invalid/stale UART reply; not retried.");
    std::vector<unsigned char> payload(packet + NU_HEADER, packet + NU_HEADER + size);
    if (packet[5] != NU_OK)
        throw std::runtime_error(std::string(payload.begin(), payload.end()));
    if (op == NU_DATA && nu_get32(packet + 12) != offset + n - NU_HEADER)
        Fail("Device accepted an unexpected offset.");
    return payload;
}
static std::string Field(const std::string &text, const std::string &name)
{
    auto at = text.find(";" + name + "=");
    if (at == std::string::npos)
        Fail("Device status lacks a required field.");
    at += name.size() + 2;
    return text.substr(at, text.find(';', at) - at);
}
static bool HashOrEmpty(const std::string &value)
{
    return value == "-" ||
           (value.size() == 64 && value.find_first_not_of("0123456789abcdef") == std::string::npos);
}
DeviceInfo SerialClient::Query()
{
    auto data = Request(NU_HELLO, 0, nullptr, 0);
    DeviceInfo info;
    info.text.assign(data.begin(), data.end());
    if (info.text.rfind("NUAPP1;", 0) != 0)
        Fail("Selected port is not an application updater protocol1 service.");
    info.active = Field(info.text, "active");
    info.previous = Field(info.text, "previous");
    info.machine = static_cast<unsigned>(std::stoul(Field(info.text, "machine")));
    info.elfClass = static_cast<unsigned>(std::stoul(Field(info.text, "class")));
    if (!HashOrEmpty(info.active) || !HashOrEmpty(info.previous))
        Fail("Invalid target version identity.");
    return info;
}
DeviceInfo SerialClient::Upload(const std::wstring &file, std::atomic_bool &cancel,
                                const std::function<void(unsigned, const std::string &)> &progress)
{
    auto info = Query();
    progress(0, "Device replied; checking application ELF and SHA256.");
    std::ifstream input(std::filesystem::path(file), std::ios::binary | std::ios::ate);
    if (!input)
        Fail("Cannot open the selected application.");
    const auto size = input.tellg();
    if (size < 52 || size > NU_MAX_FILE)
        Fail("Application size must be 52 bytes through 8 MiB.");
    std::vector<unsigned char> data(static_cast<size_t>(size));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char *>(data.data()),
                    static_cast<std::streamsize>(data.size())))
        Fail("Application read failed.");
    if (memcmp(data.data(), "\177ELF", 4) || data[5] != 1 || data[4] != info.elfClass ||
        static_cast<unsigned>(data[18] + (data[19] << 8)) != info.machine ||
        (data[16] != 2 && data[16] != 3) || data[17] != 0)
        Fail("ELF CPU/class does not match the Linux target.");
    NU_SHA256 sha;
    unsigned char begin[36];
    char hex[65];
    nu_sha_init(&sha);
    nu_sha_update(&sha, data.data(), data.size());
    nu_sha_final(&sha, begin + 4);
    nu_hex(begin + 4, hex);
    progress(0, std::string("Selected SHA256: ") + hex);
    if (info.active == hex)
    {
        progress(100, "This SHA256 is already selected; no update sent.");
        return info;
    }
    nu_put32(begin, static_cast<uint32_t>(data.size()));
    bool committed = false;
    Request(NU_BEGIN, 0, begin, sizeof(begin));
    try
    {
        for (size_t offset = 0; offset < data.size();)
        {
            if (cancel.load())
                Fail("Update canceled before commit; current application retained.");
            auto n = (std::min)(static_cast<size_t>(NU_CHUNK), data.size() - offset);
            Request(NU_DATA, static_cast<uint32_t>(offset), data.data() + offset, n);
            offset += n;
            progress(static_cast<unsigned>(offset * 95 / data.size()),
                     "Receiving application; current version retained.");
        }
        if (cancel.load())
            Fail("Update canceled before commit; current application retained.");
        progress(96, "Verifying and committing. Cancellation now waits for the result.");
        committed = true;
        Request(NU_COMMIT, static_cast<uint32_t>(data.size()), nullptr, 0, 120000);
        info = Query();
        if (info.active != hex)
            Fail(
                "Commit reply received but active SHA256 differs; manual reconciliation required.");
        progress(100,
                 "Application installed and active SHA256 verified; effective on next launch.");
        return info;
    }
    catch (...)
    {
        if (!committed)
        {
            try
            {
                Request(NU_ABORT, 0, nullptr, 0, 3000);
            }
            catch (...)
            {
            }
        }
        throw;
    }
}
DeviceInfo SerialClient::Rollback()
{
    auto before = Query();
    if (before.previous == "-")
        Fail("No previous application is available.");
    Request(NU_ROLLBACK, 0, nullptr, 0, 120000);
    auto after = Query();
    if (after.active != before.previous)
        Fail("Rollback result unknown; query current SHA256.");
    return after;
}
