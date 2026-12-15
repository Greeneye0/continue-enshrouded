// Server lookup with the Steam server query protocol (A2S_INFO): send
// FF FF FF FF 'T' "Source Engine Query\0"; a server may answer FF FF FF FF 'A' + a 4-byte
// challenge, which is then appended to the same request. The answer is FF FF FF FF 'I',
// protocol byte, name, map, folder, game (zero-terminated strings), u16 app id, players,
// max players, bots, server type, environment, visibility, VAC (bytes), version string, and
// an extra data flag byte: 0x80 u16 game port, 0x10 u64 Steam id, 0x40 u16 + string
// (SourceTV), 0x20 keywords string, 0x01 u64 game id.
//
// The port the game's join command carries is the server's query port (15637 by default for
// Enshrouded); port + 1 is tried as well in case it is the game port.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstring>
#include <mutex>
#include "log.h"
#include "serverinfo.h"

namespace serverinfo {
namespace {

std::mutex g_lock;
Info g_info;
bool g_done = true;
uint32_t g_generation = 0; // a newer Lookup makes older threads drop their result

constexpr char kQuery[] = "\xFF\xFF\xFF\xFFTSource Engine Query"; // + the terminating zero
constexpr int kTimeoutMs = 1500;

struct Request {
    uint32_t ip;
    uint16_t port;
    uint32_t generation;
};

bool Ask(SOCKET s, const sockaddr_in& to, Info& info)
{
    uint8_t request[sizeof(kQuery) + 4];
    memcpy(request, kQuery, sizeof(kQuery));
    int requestLen = sizeof(kQuery);
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (sendto(s, reinterpret_cast<const char*>(request), requestLen, 0, reinterpret_cast<const sockaddr*>(&to),
                   sizeof(to)) != requestLen)
            return false;
        uint8_t reply[1400];
        int n = recv(s, reinterpret_cast<char*>(reply), sizeof(reply), 0);
        if (n < 5 || memcmp(reply, "\xFF\xFF\xFF\xFF", 4) != 0)
            return false;
        if (reply[4] == 'A' && n >= 9) { // challenge: ask again with it
            memcpy(request + sizeof(kQuery), reply + 5, 4);
            requestLen = sizeof(kQuery) + 4;
            continue;
        }
        return ParseInfo(reply + 4, static_cast<size_t>(n - 4), info);
    }
    return false;
}

DWORD WINAPI LookupThread(void* param)
{
    Request req = *static_cast<Request*>(param);
    delete static_cast<Request*>(param);
    Info info;
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) == 0) {
        SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s != INVALID_SOCKET) {
            DWORD timeout = kTimeoutMs;
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
            sockaddr_in to = {};
            to.sin_family = AF_INET;
            to.sin_addr.s_addr = htonl(req.ip);
            for (uint16_t port : {req.port, static_cast<uint16_t>(req.port + 1)}) {
                to.sin_port = htons(port);
                if (Ask(s, to, info))
                    break;
            }
            closesocket(s);
        }
        WSACleanup();
    }
    std::lock_guard<std::mutex> lock(g_lock);
    if (req.generation != g_generation)
        return 0;
    g_info = info;
    g_done = true;
    if (info.name.empty())
        Log("server: no answer");
    else
        Log("server: %s (Steam id %016llx)", info.name.c_str(), static_cast<unsigned long long>(info.steamId));
    return 0;
}

// Reads a zero-terminated string at data[at]; false if it runs past the end.
bool ReadString(const uint8_t* data, size_t len, size_t& at, std::string* out)
{
    if (at >= len)
        return false;
    const char* s = reinterpret_cast<const char*>(data + at);
    size_t n = strnlen(s, len - at);
    if (n == len - at)
        return false;
    if (out)
        out->assign(s, n);
    at += n + 1;
    return true;
}

} // namespace

bool ParseInfo(const uint8_t* data, size_t len, Info& info)
{
    info = {};
    if (len < 2 || data[0] != 'I')
        return false;
    size_t at = 2; // after 'I' and the protocol byte
    std::string name;
    if (!ReadString(data, len, at, &name))
        return false;
    // Keep the name to one tidy line.
    for (char& c : name)
        if (static_cast<unsigned char>(c) < 0x20)
            c = ' ';
    while (!name.empty() && name.back() == ' ')
        name.pop_back();
    if (name.size() > 60)
        name = name.substr(0, 57) + "...";
    if (name.empty())
        return false;
    info.name = name;
    // The Steam id is optional: a reply cut short still gives the name.
    for (int i = 0; i < 3; ++i) // map, folder, game
        if (!ReadString(data, len, at, nullptr))
            return true;
    at += 2 + 6; // app id; players, max players, bots, server type, environment, visibility...
    at += 1;     // ...VAC
    if (!ReadString(data, len, at, nullptr) || at >= len) // version
        return true;
    uint8_t edf = data[at++];
    if (edf & 0x80)
        at += 2;
    if ((edf & 0x10) && at + 8 <= len)
        memcpy(&info.steamId, data + at, 8);
    return true;
}

void Lookup(uint32_t ipv4, uint16_t port)
{
    uint32_t generation;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        g_info = {};
        generation = ++g_generation;
        g_done = !ipv4 || !port;
    }
    if (!ipv4 || !port)
        return;
    HANDLE t = CreateThread(nullptr, 0, LookupThread, new Request{ipv4, port, generation}, 0, nullptr);
    if (t) {
        CloseHandle(t);
    } else {
        std::lock_guard<std::mutex> lock(g_lock);
        g_done = true;
    }
}

bool Done()
{
    std::lock_guard<std::mutex> lock(g_lock);
    return g_done;
}

Info Get()
{
    std::lock_guard<std::mutex> lock(g_lock);
    return g_info;
}

} // namespace serverinfo
