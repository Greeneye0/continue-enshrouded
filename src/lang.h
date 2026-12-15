#pragma once
#include <cstddef>
#include <cstdint>

// Continue's texts in the game's language, for all 15 languages Enshrouded has. The label
// and the world line under it are the game's own texts ("Continue", "My World", "Offline",
// "Player hosted"); the rest, and everything when those are missing, comes from lang.cpp.
//
// The language is the one set in the game, told by the game's own word for "Legendary"; if
// that cannot be read or is not recognised, Steam's game language; then English.
// Language= in continue.ini [General] (english, german, ..., auto) overrides it, and then every
// text, the label too, is Continue's own.
namespace lang {

enum Str : int { Continue, WorldOffline, WorldOnline, SteamServer, Count };

// Finds the game's text lookup. Without it Continue's own English texts are used.
bool Init();

// Call from the main menu's frame (the game's text lookup only works while the UI is built):
// checks the language now and then and logs it when it changes. g: the game's G.
void Update(void* g);

// Continue's own text in the current language.
const char* T(Str s);

// The line under CONTINUE for a world (WorldOffline, WorldOnline) or SteamServer: the game's
// own "My World  ·  Offline" / "My World  ·  Player hosted" when it has them, else T(s).
const char* Where(Str s);

// The CONTINUE label: the game's own text when it has one, else T(Continue).
const char* Label(size_t* len);

// Bumped whenever the language or the label changes, so callers can rebuild their texts.
uint32_t Generation();

// The current language's name for the log ("German").
const char* Name();

} // namespace lang
