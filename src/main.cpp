#include "kiln_controls.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "continue.h"
#include "log.h"
#include "menu.h"
#include "oldcopy.h"
#include "common/greeneye.h"

bool LoadProxyTargets();

extern "C" __declspec(dllexport) int ContinueControl(uint32_t action,ContinueControlStatus* status)
{
    greeneye::Lease lease;
    return lease?menu::Control(action,status):0;
}

bool StartContinue(const char* how, bool reload)
{
    // One copy per process: the proxy (xinput1_4.dll) and the Shroudtopia plugin may both be
    // installed. The first to start wins; the handle stays open for the life of the process. A
    // hot reload (Greeneye Loader) belongs to the copy that already claimed it.
    // A Continue before 1.2 left as xinput1_4.dll knows nothing of that and runs anyway, so
    // the loader's and the plugin's copy rename it out of the way.
    const char* retired = nullptr;
    if (!reload && strcmp(how, "proxy") != 0) {
        wchar_t game[MAX_PATH];
        greeneye::GameDir(game, MAX_PATH);
        retired = oldcopy::Retire(game);
    }
    wchar_t name[64];
    swprintf_s(name, L"Local\\EnshroudedContinue-%lu", GetCurrentProcessId());
    HANDLE claim = reload ? INVALID_HANDLE_VALUE : CreateMutexW(nullptr, FALSE, name);
    if (!claim || (!reload && GetLastError() == ERROR_ALREADY_EXISTS)) {
        // continue.log belongs to the copy that runs; say so in a file of our own.
        if (FILE* f = fopen(greeneye::DataPath("continue.plugin.log"), "w")) {
            fprintf(f, "Continue " CM_VERSION " (%s): another copy already runs Continue in this game, so this one stays idle\n", how);
            fclose(f);
        }
        return false;
    }
    LogInit(reload);
    Log("Continue " CM_VERSION " loaded (%s%s)", how, reload ? ", reloaded" : "");
    if (retired)
        Log("%s", retired);
    if (!menu::Init()) {
        Log("inactive: this game version is not supported");
        return false;
    }
    return true;
}

// Greeneye Loader (greeneye\continue\continue.dll): settings and logs live in that folder; an
// existing continue.dat moves there from the game folder once.
GREENEYE_MOD_START
{
    if (!greeneye::HostOk(host) || host->side != kGreeneyeClient)
        return false;
    greeneye::UseHost(host); // API 2: hooks through the loader, so it can reload Continue
    greeneye::SetDataDir(kiln_controls::Storage(host->modDir,"continue"));
    kiln_controls::Import(L"continue.dat");
    greeneye::Migrate("continue.dat");
    return StartContinue("Greeneye Loader", greeneye::Host() && host->generation > 1);
}

// Hot reload: not while a CONTINUE join or world start is in progress.
static bool HotPrepare()
{
    return !menu::Busy();
}
static bool HotReady()
{
    return true;
}
static void HotResume() {}
static const GreeneyeHot kHot = {sizeof(GreeneyeHot), &HotPrepare, &HotReady, &HotResume};
GREENEYE_MOD_HOT
{
    return &kHot;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(instance);

    // Under any other name this is the Greeneye Loader's (greeneye\continue\continue.dll:
    // GreeneyeModStart above) or Shroudtopia's (mods\continue\continue.dll: plugin.cpp) copy,
    // which starts when its loader says so, not here.
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(instance, self, MAX_PATH);
    const wchar_t* file = wcsrchr(self, L'\\');
    if (_wcsicmp(file ? file + 1 : self, L"xinput1_4.dll") != 0)
        return TRUE;

    if (!LoadProxyTargets())
        return FALSE;

    // Only act inside the game itself, not tools that happen to load xinput1_4.dll from here.
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!wcsstr(_wcslwr(exe), L"\\enshrouded.exe"))
        return TRUE;

    // The game loads xinput1_4.dll from its main thread during start-up, before the main
    // menu runs, so the patch never races a running frame.
    greeneye::UseGameDirForData();
    StartContinue("proxy");
    return TRUE;
}
