#pragma once
// The game's UI command numbers (the first byte of a command handed to UiDispatch), as numbered since the
// 2026-12-01 patch. It inserted 4 commands, NOT in one block: new 0x15, 0x18, 0x19 and 0x1c. So 0x12-0x14 kept their
// numbers, 0x15 -> 0x16, 0x16 (select world) -> 0x17, 0x17 (delete world) -> 0x1a, 0x18 -> 0x1b, and 0x19 and up +4
// (0x74 -> 0x78, ...). Read from the pregame command handler's own cases (old 873710, new 879b30) and the command
// pushers; UiDispatch's jump table sends 0x12-0x2f to one default case, so it can't tell these apart.
// 2026-12-01: a first version had select world at 0x1a and Continue deleted the user's main world with it.
//
// A wrong number makes the game run a different command, so a mod sends commands only when the dispatcher
// has the table these numbers belong to: UiDispatch starts
//   mov r11, rsp; push rbp, rsi, rdi; lea rbp, [r11-x]; sub rsp, x;          (20 bytes)
//   movzx eax, byte [rdx]; mov rsi, rdx; dec eax; mov rdi, rcx; cmp eax, count-1
// and TableMatches reads that count. Any other table: the mod turns the feature that sends commands off.
#include <cstdint>
#include <cstring>

namespace greeneye::uicmd {

inline constexpr uint32_t kTableLast = 0x9c; // "cmp eax, 0x9c": 0x9d commands (0x98 / 0x99 up to the 11-04 build)

inline constexpr uint8_t kOpenScreen = 0x01;
inline constexpr uint8_t kSelectWorld = 0x17;   // 0x16 before 2026-12-01; + u16 world. NOT 0x1a: that is Delete World (old 0x17)
inline constexpr uint8_t kCloseBrowser = 0x27;  // 0x23
inline constexpr uint8_t kPassword = 0x29;      // 0x25
inline constexpr uint8_t kJoin = 0x2a;          // 0x26
inline constexpr uint8_t kStartWorld = 0x2b;    // 0x27
inline constexpr uint8_t kLoadWorld = 0x2c;     // 0x28
inline constexpr uint8_t kText = 0x2e;          // 0x2a
inline constexpr uint8_t kTransfer = 0x30;      // 0x2c: move items between inventories
inline constexpr uint8_t kSortInventory = 0x31; // 0x2d
inline constexpr uint8_t kSendChat = 0x78;      // 0x74: +1 type, +2 text
inline constexpr uint8_t kListWorlds = 0x8e;    // 0x8a

// The command count's check sits 0x1f bytes into UiDispatch: "48 8B F9 3D imm32" (mov rdi, rcx; cmp eax, imm32)
// from +0x1c. read copies bytes from the game's code as it was before any hooks (host->read), so another mod's
// hook at the start does not matter.
template <class Read> inline bool TableMatches(const uint8_t* dispatch, Read read)
{
    if (!dispatch)
        return false;
    uint8_t code[8]{};
    read(dispatch + 0x1c, code, sizeof(code));
    uint32_t last = 0;
    std::memcpy(&last, code + 4, 4);
    return code[0] == 0x48 && code[1] == 0x8B && code[2] == 0xF9 && code[3] == 0x3D && last == kTableLast;
}

// --- The pregame commands, checked against the game's own handler ---------------------------------------------------
// UiDispatch sends 0x12-0x2f to one default case, so TableMatches can't see the pregame numbers. The pregame handler
// (PregameCommandSwitch below; old 873710, new 879b30) switches on them itself: "movzx eax, byte [rdx]; mov rsi, rdx;
// add eax, -lo; mov rdi, rcx; cmp eax, max; ja default", then a byte table and a dword table of RVAs. A mod that sends a
// pregame command first checks that the number leads to the code that command runs (CaseIs). 2026-12-01: select world
// sent as 0x1a ran Delete World and deleted the user's main world; this check refuses that.

inline constexpr const char* kPregameSwitch =
    "4C 8B DC 55 56 57 49 8D AB ?? ?? FF FF 48 81 EC ?? ?? 00 00 0F B6 02 48 8B F2 83 C0 ?? 48 8B F9 3D";

// One expected case body: bytes, 0x100 = any byte.
struct CaseShape {
    uint8_t command;
    const char* name;
    uint16_t bytes[40];
    uint8_t count;
};

// The bodies the 11-04 and 12-01 builds both have (only call targets, jumps and struct offsets wildcarded).
inline constexpr uint16_t A = 0x100;
inline constexpr CaseShape kPregameShapes[] = {
    // select slot: the save manager's check, then SelectWorldSlot. Delete World (0x1a now) has the first call only.
    {kSelectWorld, "select world", {0x0F, 0xB7, 0x52, 0x01, 0x48, 0x8B, 0x89, A, A, 0x00, 0x00, 0xE8, A, A, A, A, 0x84, 0xC0,
                                   0x0F, 0x84, A, A, A, A, 0x0F, 0xB7, 0x56, 0x01, 0x48, 0x8B, 0xCF, 0xE8}, 32},
    // mode: 0 offline, 2 online
    {kStartWorld, "start mode", {0x0F, 0xB6, 0x42, 0x01, 0x84, 0xC0, 0x74, A, 0x3C, 0x02}, 10},
    // start play: lea rcx, [rdi + x]; xor edx, edx; call
    {kLoadWorld, "start play", {0x48, 0x8D, 0x8F, A, A, 0x00, 0x00, 0x33, 0xD2, 0xE8, A, A, A, A, 0xE9}, 15},
    // join: kind = 3, the 0x22-byte target from the command
    {kJoin, "join", {0x48, 0x8B, 0x49, 0x28, 0xC7, 0x81, A, A, A, 0x00, 0x03, 0x00, 0x00, 0x00, 0x0F, 0x10, 0x42, 0x01}, 18},
    {kPassword, "password", {0x48, 0x8B, 0x49, 0x28, 0x48, 0x8D, 0x42, 0x02, 0x48, 0x89, 0x44, 0x24, A, 0x48, 0x8D, 0x54,
                             0x24, A, 0x0F, 0xB7, 0x80, 0x00, 0x04, 0x00, 0x00}, 25},
    {kCloseBrowser, "close browser", {0x48, 0x8B, 0x49, A, 0xE8, A, A, A, A, 0xE9, A, A, A, A, 0x0F, 0x10, 0x42, 0x01}, 18},
    {kText, "text", {0x48, 0x8B, 0x51, 0x28, 0x48, 0x81, 0xC2, A, A, A, 0x00, 0x80, 0xBA, A, A, 0x00, 0x00, 0x00}, 18},
    {kListWorlds, "list worlds", {0x48, 0x8B, 0x99, A, A, 0x00, 0x00, 0x45, 0x33, 0xF6, 0x44, 0x8B, 0x42, 0x08, 0x8B, 0x52,
                                  0x04}, 17},
};

// The case body each listed command leads to in the game's handler, compared with kPregameShapes. handler is the
// start of the switch function (found with kPregameSwitch), base the exe's image base, read copies the game's bytes as
// they were before any hooks. Returns false with *bad naming the first command that doesn't match.
template <class Read>
inline bool PregameCasesMatch(const uint8_t* base, const uint8_t* handler, Read read, const char** bad)
{
    *bad = "the pregame command handler";
    if (!base || !handler)
        return false;
    uint8_t head[0x60]{};
    read(handler, head, sizeof(head));
    // add eax, -lo (83 C0 ib) and cmp eax, max (3D id) at their places in kPregameSwitch
    if (head[0x1a] != 0x83 || head[0x1b] != 0xC0 || head[0x20] != 0x3D)
        return false;
    const int lo = -static_cast<int8_t>(head[0x1c]);
    uint32_t max = 0;
    std::memcpy(&max, head + 0x21, 4);
    // movzx eax, byte [rX + rax + bt] (0F B6 84 SIB disp32) and mov rY, dword [rX + rax*4 + dt] (8B 84 SIB disp32)
    int32_t bt = 0, dt = 0;
    for (size_t i = 0x25; i + 8 <= sizeof(head); ++i) {
        if (!bt && head[i] == 0x0F && head[i + 1] == 0xB6 && head[i + 2] == 0x84)
            std::memcpy(&bt, head + i + 4, 4);
        if (!dt && head[i] == 0x8B && head[i + 1] == 0x84 && (head[i - 1] & 0xF0) == 0x40)
            std::memcpy(&dt, head + i + 3, 4);
    }
    if (lo < 0 || lo > 8 || max == 0 || max > 0x200 || bt <= 0 || dt <= 0)
        return false;
    for (const CaseShape& s : kPregameShapes) {
        *bad = s.name;
        const int index = s.command - lo;
        if (index < 0 || static_cast<uint32_t>(index) > max)
            return false;
        uint8_t entry = 0;
        read(base + bt + index, &entry, 1);
        int32_t target = 0;
        read(base + dt + 4 * static_cast<size_t>(entry), &target, 4);
        if (target <= 0)
            return false;
        uint8_t body[40]{};
        read(base + target, body, s.count);
        for (uint8_t k = 0; k < s.count; ++k)
            if (s.bytes[k] != A && body[k] != s.bytes[k])
                return false;
    }
    *bad = nullptr;
    return true;
}

} // namespace greeneye::uicmd
