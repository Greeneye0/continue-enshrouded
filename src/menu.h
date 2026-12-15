#pragma once
#include "common/continue_control.h"

namespace menu {
// Finds and hooks the main menu entry function and the pregame command handler.
bool Init();
// Off: the hooks stay in place but pass everything straight to the game (and to other mods).
void SetEnabled(bool enabled);
// A CONTINUE join or world start is in progress (a hot reload waits for it).
bool Busy();
int Control(uint32_t action,ContinueControlStatus* status);
}
