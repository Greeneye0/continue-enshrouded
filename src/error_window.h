#pragma once
#include "common/continue_control.h"

namespace error_window {
bool Init(void** uiBundleSlot);
void SetEnabled(bool enabled);
void Status(ContinueControlStatus* status);
int RequestDismissConnectionLost();
int RequestResume(bool currentMenuReady,bool saved);
bool ConsumeResume(bool saved,bool flowBusy);
bool ResumeBusy();
void CancelResume();
}
