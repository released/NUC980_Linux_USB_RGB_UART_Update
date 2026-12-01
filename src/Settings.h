#pragma once
#include <string>
struct Preferences { std::wstring port,file; };
class Settings {
public:
    Settings();
    Preferences Load();
    bool Save(const Preferences&,std::wstring& error);
private:
    std::wstring path_,fingerprint_;
    bool valid_=true;
};
