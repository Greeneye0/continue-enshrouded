#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// The saved server's name and current Steam id, asked from the server itself with a Steam
// server query (A2S_INFO, the same query the game's server list sends) on a background thread.
// A dedicated server gets a new Steam id each time it restarts, so the id saved with the join
// goes stale; joining with it fails ("The server is full or unavailable").
namespace serverinfo {

struct Info {
    std::string name;
    uint64_t steamId = 0; // 0 if the server did not say
};

// Starts asking the server at ipv4 (host order) : port. Replaces any earlier lookup.
// Address or port 0: clears what is known.
void Lookup(uint32_t ipv4, uint16_t port);

// True once the latest lookup has finished (answered or not).
bool Done();

// What the latest lookup learned (empty name: nothing yet, or no answer).
Info Get();

// Parses an A2S_INFO reply (after the FF FF FF FF header). For the tests.
bool ParseInfo(const uint8_t* data, size_t len, Info& info);

} // namespace serverinfo
