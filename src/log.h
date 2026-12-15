#pragma once

// Appends a timestamped line to continue.log in the game folder.
// reload: a newer generation of the mod (hot reload) appends instead of starting the file anew.
void LogInit(bool reload = false);
void Log(const char* fmt, ...);
