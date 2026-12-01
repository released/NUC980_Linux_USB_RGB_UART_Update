#include "Settings.h"
#include "../shared/sha256.h"
#include "tool_build_identity.h"
#include <filesystem>
#include <fstream>
#include <vector>
#include <windows.h>

static std::wstring Fingerprint(const std::wstring &path)
{
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
        return L"missing";
    std::ifstream file(std::filesystem::path(path), std::ios::binary | std::ios::ate);
    if (!file || file.tellg() > 1024 * 1024)
        return L"unreadable";
    auto n = static_cast<size_t>(file.tellg());
    std::vector<unsigned char> data(n);
    file.seekg(0);
    if (n && !file.read(reinterpret_cast<char *>(data.data()), static_cast<std::streamsize>(n)))
        return L"unreadable";
    NU_SHA256 sha;
    unsigned char digest[32];
    char hex[65];
    nu_sha_init(&sha);
    nu_sha_update(&sha, data.data(), data.size());
    nu_sha_final(&sha, digest);
    nu_hex(digest, hex);
    return std::wstring(hex, hex + 64);
}
Settings::Settings()
{
    wchar_t exe[32768]{};
    auto n = GetModuleFileNameW(nullptr, exe, 32768);
    if (!n || n >= 32768)
        throw std::runtime_error("Cannot resolve delivery location.");
    path_ = (std::filesystem::path(exe).parent_path() / L"INI" / L"user_config.ini").wstring();
}
Preferences Settings::Load()
{
    Preferences p;
    wchar_t text[32768]{};
    fingerprint_ = Fingerprint(path_);
    if (fingerprint_ != L"missing")
    {
        std::ifstream input(std::filesystem::path(path_), std::ios::binary);
        unsigned char bom[2]{};
        input.read(reinterpret_cast<char *>(bom), 2);
        valid_ = fingerprint_ != L"unreadable" && bom[0] == 0xff && bom[1] == 0xfe &&
                 GetPrivateProfileIntW(L"meta", L"config_schema", 0, path_.c_str()) == 1;
    }
    if (!valid_)
        return p;
    GetPrivateProfileStringW(L"connection", L"port", L"", text, 32768, path_.c_str());
    p.port = text;
    GetPrivateProfileStringW(L"application", L"file", L"", text, 32768, path_.c_str());
    p.file = text;
    return p;
}
bool Settings::Save(const Preferences &p, std::wstring &error)
{
    if (!valid_)
    {
        error = L"INI schema/encoding invalid; original settings preserved.";
        return false;
    }
    if (Fingerprint(path_) != fingerprint_)
    {
        error = L"INI changed externally; settings were not overwritten.";
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path_).parent_path(), ec);
    if (ec)
    {
        error = L"Cannot create INI directory.";
        return false;
    }
    auto staging = path_ + L"." + std::to_wstring(GetCurrentProcessId()) + L"." +
                   std::to_wstring(GetTickCount64()) + L".tmp";
    if (fingerprint_ != L"missing")
    {
        if (!CopyFileW(path_.c_str(), staging.c_str(), TRUE))
        {
            error = L"Cannot stage INI.";
            return false;
        }
    }
    else
    {
        HANDLE file = CreateFileW(staging.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
        {
            error = L"Cannot create staged INI.";
            return false;
        }
        const unsigned char bom[] = {0xff, 0xfe};
        DWORD sent = 0;
        bool ok = WriteFile(file, bom, 2, &sent, nullptr) && sent == 2 && FlushFileBuffers(file);
        CloseHandle(file);
        if (!ok)
        {
            DeleteFileW(staging.c_str());
            error = L"Cannot initialize INI.";
            return false;
        }
    }
    bool ok =
        WritePrivateProfileStringW(L"meta", L"config_schema", L"1", staging.c_str()) &&
        WritePrivateProfileStringW(L"connection", L"port", p.port.c_str(), staging.c_str()) &&
        WritePrivateProfileStringW(L"connection", L"baud", L"115200", staging.c_str()) &&
        WritePrivateProfileStringW(L"application", L"file", p.file.c_str(), staging.c_str()) &&
        WritePrivateProfileStringW(L"last_run_build", L"build_version", TOOL_BUILD_VERSION_W,
                                   staging.c_str()) &&
        WritePrivateProfileStringW(L"last_run_build", L"build_number", TOOL_BUILD_VERSION_W + 6,
                                   staging.c_str()) &&
        WritePrivateProfileStringW(L"last_run_build", L"build_datetime", TOOL_BUILD_TIMESTAMP_ISO_W,
                                   staging.c_str());
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, staging.c_str());
    if (ok && Fingerprint(path_) == fingerprint_)
        ok = MoveFileExW(staging.c_str(), path_.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    else
        ok = false;
    if (!ok)
    {
        DeleteFileW(staging.c_str());
        error = L"Settings save failed; previous INI preserved.";
        return false;
    }
    fingerprint_ = Fingerprint(path_);
    return true;
}
