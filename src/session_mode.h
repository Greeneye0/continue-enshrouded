#pragma once
// Which session mode a hosted start uses. The start command only says offline or hosted; whether hosted means
// Friends Only or Public is the game's own setting (user settings, hosting.selectedSessionMode), which the game reads
// when the session is created: with Offline there a hosted start ends in "[play] Host Setting error" and the main menu
// again. The Session Mode screen saves that setting as soon as its highlight moves, so it need not be the one your
// world was started with. Continue therefore keeps the mode with the world and sets it again before a hosted start.
#include <cstdint>

namespace session_mode {

// keen::g38_options::common::user::SessionMode; the layout table checks these against the game's own enum.
constexpr uint8_t kOffline = 0; // in continue.dat: not recorded (written before the mode was kept)
constexpr uint8_t kInviteOnly = 1;
constexpr uint8_t kFriends = 2;
constexpr uint8_t kPublic = 3;

constexpr bool Hosted(uint8_t mode) { return mode >= kInviteOnly && mode <= kPublic; }

// The mode to host with: the one the world was last started with; for a continue.dat without one, the game's current
// setting, or Friends Only when that is Offline: the narrowest mode the Session Mode screen offers (it no longer shows
// InviteOnly, which the game still knows).
constexpr uint8_t ForStart(uint8_t saved, uint8_t current)
{
    return Hosted(saved) ? saved : Hosted(current) ? current : kFriends;
}

constexpr const char* Name(uint8_t mode)
{
    return mode == kInviteOnly ? "invite only" : mode == kFriends ? "friends only" : mode == kPublic ? "public" : "mode not known";
}

} // namespace session_mode
