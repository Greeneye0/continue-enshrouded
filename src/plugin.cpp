// Shroudtopia plugin mode (trial). The same DLL, copied to mods\continue\continue.dll, is
// loaded by Shroudtopia (s0t7x/shroudtopia 0.1.1) instead of by the game as xinput1_4.dll:
// Shroudtopia calls CreateModInstance about bootDelay ms after the game starts, then Load,
// Activate, and Update every updateDelay ms, all from its own thread.
//
// Load hooks the game (menu::Init); Activate / Deactivate switch the hooks on and off, since
// they cannot be removed while the game may be inside them. If the proxy copy (xinput1_4.dll)
// already runs Continue in this process, the plugin stays idle so nothing is hooked twice.
//
// Only plain data crosses into Shroudtopia: the metadata strings fit std::string's inline
// buffer (15 chars), so no heap memory changes hands, and ModContext is never used.
#include <windows.h>
#include "continue.h"
#include "log.h"
#include "menu.h"
#include "shroudtopia.h"
#include "common/greeneye.h"

namespace {

class ContinuePlugin : public Mod {
public:
    ModMetaData GetMetaData() override
    {
        // name is also Shroudtopia's config key, so it matches the mod.json id.
        return {"continue", "Continue button", CM_VERSION, "GreeneyeDS", "0.1.1", true, false};
    }

    void Load(ModContext*) override
    {
        greeneye::UseGameDirForData(); // Shroudtopia: settings stay in the game folder, as in the trial
        running_ = StartContinue("Shroudtopia plugin");
    }

    void Unload(ModContext*) override
    {
        if (running_)
            menu::SetEnabled(false);
    }

    void Activate(ModContext*) override
    {
        active = true;
        if (running_) {
            menu::SetEnabled(true);
            Log("Shroudtopia: active");
        }
    }

    void Deactivate(ModContext*) override
    {
        active = false;
        if (running_) {
            menu::SetEnabled(false);
            Log("Shroudtopia: switched off (hooks pass through)");
        }
    }

    void Update(ModContext*) override {}

private:
    bool running_ = false;
};

} // namespace

extern "C" __declspec(dllexport) Mod* CreateModInstance()
{
    static ContinuePlugin plugin;
    return &plugin;
}
