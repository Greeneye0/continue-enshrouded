// An old Continue (before 1.2) left in the game folder as xinput1_4.dll: see oldcopy.h.
#include <windows.h>
#include <cstdio>
#include <cwchar>
#include <vector>
#include "oldcopy.h"

#pragma comment(lib, "version.lib")

namespace oldcopy {

namespace {

// The file's version (major << 16 | minor) if it is Continue (its ProductName), else 0.
DWORD ContinueVersion(const wchar_t* path)
{
    DWORD unused = 0, size = GetFileVersionInfoSizeW(path, &unused);
    if (!size)
        return 0;
    std::vector<char> info(size);
    if (!GetFileVersionInfoW(path, 0, size, info.data()))
        return 0;
    struct Translation { WORD lang, codepage; }* tr = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(info.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&tr), &len) ||
        len < sizeof(Translation))
        return 0;
    wchar_t key[64];
    swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\ProductName", tr->lang, tr->codepage);
    wchar_t* name = nullptr;
    if (!VerQueryValueW(info.data(), key, reinterpret_cast<void**>(&name), &len) || !name ||
        wcscmp(name, L"Continue for Enshrouded") != 0)
        return 0;
    VS_FIXEDFILEINFO* fixed = nullptr;
    if (!VerQueryValueW(info.data(), L"\\", reinterpret_cast<void**>(&fixed), &len) || !fixed)
        return 0;
    return fixed->dwFileVersionMS;
}

} // namespace

const char* Retire(const wchar_t* dir)
{
    static char said[160];
    wchar_t from[MAX_PATH], to[MAX_PATH];
    swprintf_s(from, L"%sxinput1_4.dll", dir);
    swprintf_s(to, L"%sxinput1_4.dll.old-continue", dir);
    DWORD version = ContinueVersion(from);
    // 1.2 and later run only one copy per game, so those are left alone.
    if (!version || version >= MAKELONG(2, 1))
        return nullptr;
    // A loaded DLL can be renamed (not deleted); an older .old-continue gives way.
    BOOL moved = MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING);
    DWORD error = GetLastError();
    if (moved)
        snprintf(said, sizeof(said),
                 "old Continue %u.%u (xinput1_4.dll) found: renamed to xinput1_4.dll.old-continue,"
                 " its greyed-out CONTINUE goes away after a restart",
                 HIWORD(version), LOWORD(version));
    else
        snprintf(said, sizeof(said),
                 "old Continue %u.%u (xinput1_4.dll) found, could not rename it (error %lu):"
                 " please delete xinput1_4.dll from the game folder",
                 HIWORD(version), LOWORD(version), error);
    return said;
}

} // namespace oldcopy
