// continue.dat in the game folder: how the last game was started.
// Layout (version 3): "ECON", u32 version, u8 kind, u8 mode, u8 startOption, u16 world,
// 8 bytes listArgs, server info (kServerInfoSize bytes, as the game sends it), u32 blob size,
// then the server password encrypted with DPAPI for the current Windows user (blob size 0 =
// no password). Version 1 files (servers only) had no kind..listArgs; version 2 had no
// world/listArgs, so its worlds cannot be resumed and only its servers are read.
// The password never touches disk in plain text.
#include <windows.h>
#include <wincrypt.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include "log.h"
#include "storage.h"
#include "common/greeneye.h"

namespace storage {
namespace {

constexpr char kFile[] = "continue.dat";
constexpr char kMagic[4] = {'E', 'C', 'O', 'N'};
constexpr uint32_t kVersion = 3;
constexpr size_t kMaxPassword = 0x400;

bool ReadAll(std::vector<uint8_t>& data)
{
    FILE* f = fopen(greeneye::DataPath(kFile), "rb");
    if (!f)
        return false;
    uint8_t buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
        data.insert(data.end(), buf, buf + n);
    fclose(f);
    return true;
}

} // namespace

bool Save(const Saved& saved)
{
    DATA_BLOB out = {};
    if (!saved.password.empty()) {
        DATA_BLOB in = {static_cast<DWORD>(saved.password.size()),
                        reinterpret_cast<BYTE*>(const_cast<char*>(saved.password.data()))};
        if (!CryptProtectData(&in, L"Enshrouded Continue", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
            Log("storage: could not encrypt the password (%lu)", GetLastError());
            return false;
        }
    }
    FILE* f = fopen(greeneye::DataPath(kFile), "wb");
    bool ok = f != nullptr;
    if (f) {
        uint8_t head[3] = {static_cast<uint8_t>(saved.kind), saved.mode, saved.startOption};
        // A world has no server info: its first byte holds the session mode. Always 0 in older files, and older
        // versions of Continue ignore it, so the file's version stays 3 both ways.
        uint8_t info[kServerInfoSize] = {};
        if (saved.kind == Kind::World)
            info[0] = saved.sessionMode;
        else
            memcpy(info, saved.info, sizeof(info));
        uint32_t blobSize = out.cbData;
        ok = fwrite(kMagic, 1, 4, f) == 4 && fwrite(&kVersion, 4, 1, f) == 1 && fwrite(head, 1, 3, f) == 3 &&
             fwrite(&saved.world, 2, 1, f) == 1 && fwrite(saved.listArgs, 1, 8, f) == 8 &&
             fwrite(info, 1, kServerInfoSize, f) == kServerInfoSize && fwrite(&blobSize, 4, 1, f) == 1 &&
             (blobSize == 0 || fwrite(out.pbData, 1, blobSize, f) == blobSize);
        ok = fclose(f) == 0 && ok;
    }
    if (out.pbData)
        LocalFree(out.pbData);
    if (!ok)
        Log("storage: could not write %s", kFile);
    return ok;
}

bool Load(Saved& saved)
{
    saved = {};
    std::vector<uint8_t> data;
    if (!ReadAll(data) || data.size() < 8 || memcmp(data.data(), kMagic, 4) != 0)
        return false;
    uint32_t version;
    memcpy(&version, data.data() + 4, 4);
    size_t pos = 8;
    if (version == 2 || version == 3) {
        if (data.size() < pos + 3)
            return false;
        saved.kind = static_cast<Kind>(data[pos]);
        saved.mode = data[pos + 1];
        saved.startOption = data[pos + 2];
        pos += 3;
        if (version == 2 && saved.kind == Kind::World)
            return false; // saved without the world selection: cannot be resumed
        if (version == 3) {
            if (data.size() < pos + 10)
                return false;
            memcpy(&saved.world, data.data() + pos, 2);
            memcpy(saved.listArgs, data.data() + pos + 2, 8);
            pos += 10;
        }
    } else if (version != 1) {
        return false;
    }
    if (saved.kind != Kind::Server && saved.kind != Kind::World)
        return false;
    uint32_t blobSize;
    if (data.size() < pos + kServerInfoSize + 4)
        return false;
    if (saved.kind == Kind::World)
        saved.sessionMode = data[pos];
    else
        memcpy(saved.info, data.data() + pos, kServerInfoSize);
    memcpy(&blobSize, data.data() + pos + kServerInfoSize, 4);
    pos += kServerInfoSize + 4;
    if (data.size() != pos + blobSize)
        return false;
    if (blobSize) {
        DATA_BLOB in = {blobSize, data.data() + pos};
        DATA_BLOB out = {};
        if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
            Log("storage: could not decrypt the saved password (%lu)", GetLastError());
            return false;
        }
        if (out.cbData > kMaxPassword) {
            SecureZeroMemory(out.pbData, out.cbData);
            LocalFree(out.pbData);
            return false;
        }
        saved.password.assign(reinterpret_cast<char*>(out.pbData), out.cbData);
        SecureZeroMemory(out.pbData, out.cbData);
        LocalFree(out.pbData);
    }
    return true;
}

bool Exists()
{
    FILE* f = fopen(greeneye::DataPath(kFile), "rb");
    if (f)
        fclose(f);
    return f != nullptr;
}

void Wipe(Saved& saved)
{
    if (!saved.password.empty())
        SecureZeroMemory(saved.password.data(), saved.password.size());
    saved.password.clear();
}

} // namespace storage
