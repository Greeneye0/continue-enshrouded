#pragma once
#include <cctype>
#include <cstring>
#include <string>

// The line under CONTINUE for a saved server, and the setting that keeps its address off the screen
// (HideServerAddress= in continue.ini [General], for streaming and screen sharing). No game or
// Windows calls here, so tools\wheretest.cpp can check it.
namespace where_line {

constexpr char kDot[] = "  \xC2\xB7  "; // middle dot, between the parts of the line

// 1, true, yes or on; 0, false, no, off or nothing. Anything else is not understood (ok = false) and
// hides the address: someone wrote the line to hide it.
inline bool ParseHide(const char* value, bool* ok = nullptr)
{
    std::string v;
    for (; *value; ++value)
        if (!isspace(static_cast<unsigned char>(*value)))
            v += static_cast<char>(tolower(static_cast<unsigned char>(*value)));
    bool off = v.empty() || v == "0" || v == "false" || v == "no" || v == "off";
    if (ok)
        *ok = off || v == "1" || v == "true" || v == "yes" || v == "on";
    return !off;
}

// address: "127.0.0.1:15637". hidden: what to say instead when there is no name to show ("Steam server").
inline std::string Server(const std::string& name, const std::string& address, bool hide, const char* hidden)
{
    if (!hide)
        return name.empty() ? address : name + kDot + address;
    // Some servers have their own address as their name.
    std::string ip = address.substr(0, address.find(':'));
    if (name.empty() || (!ip.empty() && name.find(ip) != std::string::npos))
        return hidden;
    return name;
}

} // namespace where_line
