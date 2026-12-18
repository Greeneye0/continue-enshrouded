#pragma once

#define CM_VERSION "1.3.12"

// Starts Continue once per game process: opens continue.log and hooks the game (menu::Init).
// how says who started it ("proxy" or "Shroudtopia plugin"). Returns false if another copy
// already runs in this process (proxy and plugin both installed) or the game is not supported.
// reload: a hot reload under the Greeneye Loader (the first copy already claimed the process).
bool StartContinue(const char* how, bool reload = false);
