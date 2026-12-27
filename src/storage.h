#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace storage {

// The server as the game's join command (0x26) carries it: u8 kind, u64 Steam id,
// u32 IPv4, u16 port, then fields not yet decoded.
constexpr size_t kServerInfoSize = 0x22;

enum class Kind : uint8_t {
    Server = 1, // joined a server from the server list
    World = 2,  // started a world of your own: offline, or hosted for others
};

struct Saved {
    Kind kind = Kind::Server;
    uint8_t info[kServerInfoSize] = {}; // Server
    std::string password;               // Server; empty: no password
    uint8_t mode = 0;                   // World: the 0x27 mode byte (0 offline, 2 online)
    uint8_t sessionMode = 0;            // World, online: session_mode.h; 0: not recorded (files before 1.3.13)
    uint8_t startOption = 0;            // World: the byte the start sets at *(G+0xd0)+0x335a2
    uint16_t world = 0;                 // World: the 0x16 "select world" value
    uint8_t listArgs[8] = {};           // World: the 0x8a "list worlds" payload
};

// Writes continue.dat; a password is encrypted for the current Windows user.
bool Save(const Saved& saved);
// Reads and decrypts continue.dat. Call Wipe when done with the password.
bool Load(Saved& saved);
bool Exists();
void Wipe(Saved& saved);

} // namespace storage
