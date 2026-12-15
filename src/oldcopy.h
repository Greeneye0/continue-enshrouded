#pragma once

// Continue 1.0 to 1.1.x installed itself as xinput1_4.dll in the game folder. Left there next to
// a newer copy (Greeneye Loader or Shroudtopia plugin) it still runs, and since it does not know
// newer copies it adds a second, greyed-out CONTINUE (its continue.dat has moved on).
namespace oldcopy {

// If dir\xinput1_4.dll is Continue older than 1.2, renames it to xinput1_4.dll.old-continue so
// the game no longer loads it from the next start on (this start it is already loaded). Returns
// what it did, for the log, or nullptr if there was nothing to do. dir ends in a backslash.
const char* Retire(const wchar_t* dir);

} // namespace oldcopy
