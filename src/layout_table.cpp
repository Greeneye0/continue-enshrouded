// Continue's game layout (see layout_table.h). No game state is touched here: only the exe's code and data are read,
// so this file also builds into the offline replay (tools/patchsim/replay).
#include "layout_table.h"
#include "common/ui_commands.h"
#include "session_mode.h"
#include <cstdio>

namespace cont_layout {

Layout C{};

namespace {

constexpr char kMenuEntry[] = "48 8B C4 55 53 56 57 41 54 41 56 41 57 48 8D A8 ?? ?? FF FF 48 81 EC ?? 08 00 00 0F 29 70 B8 48 8B FA";
constexpr char kPlayCall[] = "E8 ?? ?? ?? ?? 84 C0 74 ?? 80 BD ?? ?? ?? ?? 00 74 ?? 66 C7 47 54 ?? 00 EB ?? BA 08 00 00 00";
constexpr char kPregameCommand[] = "48 89 5C 24 18 48 89 74 24 20 55 57 41 55 41 56 41 57 48 8D 6C 24 C9 48 81 EC 00 01 00 00";
// The game's text-command pusher: its "mov byte [rdi], id" is the text command's number (twins push other commands).
constexpr char kPushTextHead[] =
    "48 89 5C 24 10 48 89 6C 24 18 56 57 41 56 48 83 EC 20 48 8B 81 D0 00 00 00 4C 8B F2 48 8B B0 ?? ?? 03 00 8B 46 10 48 3B 46 "
    "18 0F 84 ?? ?? ?? ?? 8B 5E 40 8B C3 83 E0 0F 74 ?? 2B D8 83 C3 10 48 8B 7E 30 33 D2 8B CB 41 B8 01 04 00 00 48 03 F9 48 8D 4F 01 "
    "E8 ?? ?? ?? ?? 33 C0 C6 07";
// The close-browser pusher: the same shape for many commands, told apart by the number it writes last. Up to the
// 2026-12-06 table this signature kept the old number 0x23 and, since 12-01, matched a twin that pushes a do-nothing
// command; now the number comes from the handler.
constexpr char kCloseBrowserHead[] =
    "48 89 5C 24 10 57 48 83 EC 20 48 8B 81 D0 00 00 00 48 8B 98 ?? ?? 03 00 4C 8D 43 18 8B 43 10 49 3B 00 75 ?? 33 FF 48 85 FF 0F 95 "
    "C0 48 8B 5C 24 38 48 83 C4 20 5F C3 8B 53 40 8B C2 83 E0 0F 74 ?? 2B D0 83 C2 10 48 8B 7B 30 8D 42 01 8B CA 48 03 F9 C6 07";
constexpr char kJoinServer[] = "40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 48 8B 83 D0 00 00 00";
constexpr char kStartWorld[] = "48 89 5C 24 18 56 48 83 EC 20 4C 8B 0D ?? ?? ?? ?? 41 B8 ?? ?? 03 00";
// StartWorld reads the session mode: cmp [ui+count], 0; lea rax, [ui+block]; (none: 0); add rax, mode; or the bare offset
constexpr char kReadSessionMode[] = "4C 39 83 ?? ?? ?? 00 48 8D 83 ?? ?? ?? 00 49 0F 46 C0 48 85 C0 74 08 48 05 ?? ?? 00 00 EB 05 B8 ?? ?? 00 00 0F B6 00";
// The app's command loop, which handles the settings commands: its switch, and the case that saves the UI's copy of the
// settings (render settings, then the user's, then a fresh copy for the UI). Its neighbours reload or reset them.
constexpr char kAppSwitch[] =
    "49 8B 36 0F B6 06 83 C0 ?? 83 F8 ?? 0F 87 ?? ?? ?? ?? 48 98 0F B6 84 02 ?? ?? ?? ?? 8B 8C 82 ?? ?? ?? ?? 48 03 CA FF E1";
constexpr char kApplySettingsCase[] = "48 8B 8F ?? ?? 00 00 48 8D 97 ?? ?? ?? 00 E8 ?? ?? ?? ?? 8B 97 ?? ?? ?? 00 4C 8D 87 ?? ?? ?? 00 48 8B 8F ?? ?? "
                                      "00 00 E8 ?? ?? ?? ?? 48 8B CF E8";
constexpr char kDispatch[] = "4C 8B DC 55 56 57 49 8D AB ?? ?? FF FF 48 81 EC ?? ?? 00 00 0F B6 02 48 8B F2 FF";
constexpr char kBeginLabel[] = "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 56 48 83 EC 50 48 8B DA 41 0F B6 F9";
constexpr char kEndLabel[] = "40 55 56 57 48 8D 6C 24 B9 48 81 EC F0 00 00 00 0F 29 BC 24 B0 00 00 00";
// Play Selection
constexpr char kJoinSize[] = "48 8D 4D ?? 48 89 44 24 40 E8 ?? ?? ?? ?? 48 8B 4D ?? 66 4C 0F 7E ?? E8";
constexpr char kRow[] = "48 8D 4D ?? 48 89 44 24 40 E8 ?? ?? ?? ?? 48 8B 4D ?? 45 0F 14 ?? 66 4C 0F 7E ?? E8";
constexpr char kTile[] = "F3 0F 10 0D ?? ?? ?? ?? 41 B0 01 48 8B 88 C8 00 00 00 0F 10 81 ?? ?? ?? ?? 48 8D 4C 24 ?? 0F 29 44 24 ?? E8";
constexpr char kTexts[] = "F2 0F 11 4D ?? E8 ?? ?? ?? ?? 48 8D 4D ?? E8 ?? ?? ?? ?? 48 8D 05";
constexpr char kSize[] = "F3 44 0F 10 ?? ?? ?? ?? ?? F3 44 0F 10 81 ?? ?? ?? ?? 48 8D 4D ?? E8";
constexpr char kGap[] = "F3 0F 10 35 ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 89 44 24 30 48 8D 54 24 30 48 B8 ?? ?? ?? ?? ?? ?? ?? ?? 48 C7 44 24 38 "
                        "09 00 00 00 85 DB";
constexpr char kFocus[] = "48 C7 85 ?? ?? ?? ?? 02 00 00 00 48 8B 88 C8 00 00 00 48 8D 87 ?? ?? ?? ?? 0F 10 81 ?? ?? ?? ?? 48 8D 8D ?? ?? ?? ?? "
                          "48 89 85 ?? ?? ?? ?? 44 89 BD ?? ?? ?? ?? 0F 11 85 ?? ?? ?? ?? E8 ?? ?? ?? ??";
// words
constexpr char kLocaText[] = "48 89 5C 24 10 48 89 74 24 18 55 57 41 55 41 56 41 57 48 8D AC 24 F0 F8 FF FF";
// connection-lost recovery
constexpr char kErrorRespond[] = "48 8B 41 10 80 B8 81 06 00 00 00 75 07 C6 80 81 06 00 00 01 88 90 80 06 00 00 C3";
constexpr char kErrorDraw[] = "48 8B C4 55 56 48 8D A8 48 F9 FF FF 48 81 EC A8 07 00 00 80 B9 50 05 00 00 00 48 8B F1";

// G: every "mov rax, [rip+d]; mov rcx, [rax+0xd0]" loads the same pointer (two at least).
void** FindG(const layout::Table& t, std::vector<uint32_t>* uiSites = nullptr)
{
    uint8_t* text = nullptr;
    size_t size = 0;
    if (!t.Section(".text", text, size)) return nullptr;
    std::vector<uint8_t> code(size);
    t.Src().read(text, code.data(), size);
    static const uint8_t kTail[] = {0x48, 0x8B, 0x88, 0xD0, 0x00, 0x00, 0x00};
    uint8_t* found = nullptr;
    int matches = 0;
    for (size_t i = 0; i + 14 <= code.size(); ++i) {
        if (code[i] != 0x48 || code[i + 1] != 0x8B || code[i + 2] != 0x05 || memcmp(&code[i + 7], kTail, sizeof(kTail)) != 0) continue;
        int32_t disp;
        memcpy(&disp, &code[i + 3], 4);
        uint8_t* target = text + i + 7 + disp;
        if (found && target != found) return nullptr;
        found = target;
        ++matches;
        if (uiSites) uiSites->push_back(uint32_t(text + i + 10 - t.Src().base)); // the 0xd0 in "mov rcx, [rax+0xd0]"
    }
    return matches >= 2 ? reinterpret_cast<void**>(found) : nullptr;
}

// Each command's number: the one case of the pregame handler whose body has its shape (kPregameShapes). -1 when no
// case or several have it.
void PregameIds(const layout::Table& t, int ids[], const char*& why, int64_t& caseByte0, int64_t& lastId)
{
    caseByte0 = lastId = -1;
    using namespace greeneye::uicmd;
    const auto& s = t.Src();
    for (size_t i = 0; i < std::size(kPregameShapes); ++i) ids[i] = -1;
    why = "the pregame command handler was not found";
    uint8_t* handler = s.find ? s.find(kPregameSwitch) : nullptr;
    if (!handler) return;
    uint8_t head[0x60]{};
    s.read(handler, head, sizeof(head));
    why = "the pregame command handler has another shape";
    if (head[0x1a] != 0x83 || head[0x1b] != 0xC0 || head[0x20] != 0x3D) return;
    const int lo = -static_cast<int8_t>(head[0x1c]);
    uint32_t max = 0;
    memcpy(&max, head + 0x21, 4);
    int32_t bt = 0, dt = 0;
    for (size_t i = 0x25; i + 8 <= sizeof(head); ++i) {
        if (!bt && head[i] == 0x0F && head[i + 1] == 0xB6 && head[i + 2] == 0x84) memcpy(&bt, head + i + 4, 4);
        if (!dt && head[i] == 0x8B && head[i + 1] == 0x84 && (head[i - 1] & 0xF0) == 0x40) memcpy(&dt, head + i + 3, 4);
    }
    if (lo < 0 || lo > 8 || max == 0 || max > 0x200 || bt <= 0 || dt <= 0 || uint64_t(bt) + max >= s.size) return;
    why = "";
    caseByte0 = int64_t(bt) - lo; // the byte table's entry for command number 0 (the patch simulator renumbers cases there)
    lastId = int64_t(max) + lo;
    for (size_t k = 0; k < std::size(kPregameShapes); ++k) {
        const CaseShape& shape = kPregameShapes[k];
        int hit = -1, hits = 0;
        for (uint32_t index = 0; index <= max; ++index) {
            uint8_t entry = 0;
            s.read(s.base + bt + index, &entry, 1);
            int32_t target = 0;
            s.read(s.base + dt + 4 * size_t(entry), &target, 4);
            if (target <= 0 || uint64_t(target) + 40 >= s.size) continue;
            uint8_t body[40]{};
            s.read(s.base + target, body, shape.count);
            bool same = true;
            for (uint8_t b = 0; b < shape.count && same; ++b) same = shape.bytes[b] == A || body[b] == shape.bytes[b];
            if (same) hit = int(index) + lo, ++hits;
        }
        // one case only, and a number a command byte can hold (a case past 0xff would wrap to another command)
        ids[k] = hits == 1 && hit >= 1 && hit <= 0xff ? hit : -1;
    }
}

// The number of the one app command whose case is at body; -1 when none or several lead there.
int AppCommand(const layout::Table& t, const uint8_t* sw, const uint8_t* body)
{
    const auto& s = t.Src();
    if (!sw || !body) return -1;
    uint8_t head[40]{};
    s.read(sw, head, sizeof(head));
    const int lo = -static_cast<int8_t>(head[8]);
    const int max = static_cast<int8_t>(head[11]);
    int32_t bt = 0, dt = 0;
    memcpy(&bt, head + 24, 4);
    memcpy(&dt, head + 31, 4);
    if (lo < 0 || max <= 0 || bt <= 0 || dt <= 0 || uint64_t(bt) + max >= s.size) return -1;
    int hit = -1, hits = 0;
    for (int index = 0; index <= max; ++index) {
        uint8_t entry = 0;
        s.read(s.base + bt + index, &entry, 1);
        if (uint64_t(dt) + 4 * size_t(entry) + 4 > s.size) return -1;
        int32_t target = 0;
        s.read(s.base + dt + 4 * size_t(entry), &target, 4);
        if (target > 0 && s.base + target == body) hit = index + lo, ++hits;
    }
    return hits == 1 ? hit : -1;
}

// The id of the shape named name, as found (or -1).
int IdOf(const int ids[], const char* name)
{
    using namespace greeneye::uicmd;
    for (size_t k = 0; k < std::size(kPregameShapes); ++k)
        if (!strcmp(kPregameShapes[k].name, name)) return ids[k];
    return -1;
}

} // namespace

void Resolve(layout::Table& t)
{
    t.Declare("menu", "CONTINUE on the main menu");
    t.Declare("line", "the server line under CONTINUE");
    t.Declare("join", "rejoining the last server");
    t.Declare("world", "restarting your own world");
    t.Declare("hosting", "restarting your own world hosted for others");
    t.Declare("tile", "the CONTINUE tile on the Play Selection screen");
    t.Declare("focus", "pad and keys order of the Play Selection tiles");
    t.Declare("words", "the game's own words");
    t.Declare("recovery", "connection-lost recovery");
    const auto& s = t.Src();
    const char* why = "";

    // ---- the main menu entry ----
    C.menuEntry = t.Function("fn.MenuEntry", "menu", kMenuEntry);
    C.playCall = t.Function("fn.PlayCall", "menu", kPlayCall);
    C.playTarget = t.CallTarget(C.playCall);
    t.Derived("fn.PlayCall.target", "menu", C.playTarget && C.playTarget == C.menuEntry ? 1 : -1, "PLAY does not call the menu entry");
    std::vector<uint32_t> uiSites;
    C.g = FindG(t, &uiSites);
    t.Derived("g.slot", "menu,join,world,tile,recovery", C.g ? int64_t(reinterpret_cast<uint8_t*>(C.g) - s.base) : -1,
              "the loads of G disagree or were not found");
    C.pregameUi = C.g ? 0xd0 : 0;
    // 0xd0 is part of the G scan's own pattern ("mov rcx, [rax+0xd0]"): if it moves, G goes missing (never a stale 0xd0)
    t.Derived("g.pregameUi", "menu,join,world", C.g ? 0xd0 : -1, "the G scan found no \"mov rcx, [rax+0xd0]\" loads");
    t.Sites("g.pregameUi", uiSites, 4);
    // G + 0xc8 = keen::FbUiBundle: read by the tile and focus code ("mov rcx, [rax+0xc8]")
    C.bundle = t.Code("g.uiAssets", "menu,line,tile,words", kTile, 14, kFocus, 14, 0x10, 0x1000);
    const char* B = "keen::FbUiBundle";
    C.smallText = t.FieldIn("assets.smallTextStyle", "line", B, "keen::FbUiCharacterStyles", "defaultStyle");
    C.beginLabel = t.Function("fn.BeginLabel", "line", kBeginLabel);
    C.endLabel = t.Function("fn.EndLabel", "line", kEndLabel);
    t.Fixed("label.fields", "line", 0x3d, "label +0x3d, +0xb0 colour, +0xb4 alpha (our stack copy), widget +0x6c alignment; not in the game's types");

    // ---- the pregame commands: numbers from the game's own handler ----
    int ids[std::size(greeneye::uicmd::kPregameShapes)];
    int64_t caseByte0 = -1, lastId = -1;
    PregameIds(t, ids, why, caseByte0, lastId);
    t.Derived("uicmd.cases", "join,world", caseByte0, "the pregame command handler was not found or has another shape");
    t.Derived("uicmd.casesLast", "join,world", lastId, "the pregame command handler was not found or has another shape");
    auto id = [&](const char* name, const char* shape, const char* features) {
        const int v = IdOf(ids, shape);
        return (t.Byte(name, features, v, *why ? why : "no case or several cases have its shape"));
    };
    C.cmdSelectWorld = id("uicmd.selectWorld", "select world", "world");
    C.cmdStartWorld = id("uicmd.startWorld", "start mode", "world");
    C.cmdLoadWorld = id("uicmd.loadWorld", "start play", "world");
    C.cmdListWorlds = id("uicmd.listWorlds", "list worlds", "world");
    C.cmdJoin = id("uicmd.join", "join", "join");
    C.cmdPassword = id("uicmd.password", "password", "join");
    C.cmdCloseBrowser = id("uicmd.closeBrowser", "close browser", "join");
    C.cmdText = id("uicmd.text", "text", "join");
    C.dispatch = t.Function("fn.UiDispatch", "join,world", kDispatch);
    C.pregameCommand = t.Function("fn.PregameCommand", "join,world", kPregameCommand);
    // the pushers, told from their twins by the number they write
    char pattern[512];
    snprintf(pattern, sizeof(pattern), "%s %02X", kPushTextHead, C.cmdText);
    C.pushText = C.cmdText ? t.Function("fn.PushText", "join", pattern) : (t.Derived("fn.PushText", "join", -1, "no text command number"), nullptr);
    char closePattern[512];
    snprintf(closePattern, sizeof(closePattern), "%s %02X", kCloseBrowserHead, C.cmdCloseBrowser);
    C.closeBrowser = C.cmdCloseBrowser ? t.Function("fn.CloseBrowser", "join", closePattern)
                                       : (t.Derived("fn.CloseBrowser", "join", -1, "no close-browser command number"), nullptr);
    C.joinServer = t.Function("fn.JoinServer", "join", kJoinServer);
    // the command queue in the pregame UI: read by both pushers (0x33ce0 up to 11-04, 0x34320 since 12-01)
    C.queue = C.cmdText && C.cmdCloseBrowser ? t.Code("pregame.commandQueue", "join,world", pattern, 31, closePattern, 20, 0x1000, 0x100000)
                                             : t.Derived("pregame.commandQueue", "join,world", -1, "no pusher");
    // the queue's fields, in the close-browser pusher's own bytes
    C.queueCapacity = C.cmdCloseBrowser ? t.Imm("queue.capacity", "join,world", closePattern, 27, 1, 1, 0xff) : 0;
    C.queueCount = C.cmdCloseBrowser ? t.Imm("queue.count", "join,world", closePattern, 30, 1, 1, 0xff) : 0;
    C.queueUsed = C.cmdCloseBrowser ? t.Imm("queue.used", "join,world", closePattern, 57, 1, 1, 0xff) : 0;
    C.queueArena = C.cmdCloseBrowser ? t.Imm("queue.arena", "join,world", closePattern, 73, 1, 1, 0xff) : 0;
    // the queue's pointer list: PushText stores the new command at list[count] ("mov rax, [rsi+8]; mov [rax+rcx*8], rdi")
    C.queueData = C.pushText ? t.At("queue.data", "join,world", C.pushText, 0x9d, "48 8B 46 ?? 48 89 3C C8", 3, 1, 1, 0xff)
                             : t.Derived("queue.data", "join,world", -1, "no text pusher");
    // the text command's length: the handler's password case reads the u16 at text + 0x400 (text at +2)
    C.textLength = t.Derived("cmd.text.length", "join", IdOf(ids, "password") > 0 ? 0x402 : -1, "pinned by the password case's shape");
    // StartWorld: its option byte's offset - 0x10 (mov r8d, imm32); it must read G
    C.startWorld = t.Function("fn.StartWorld", "world", kStartWorld);
    const uint64_t option = t.Imm("pregame.startOption", "world", kStartWorld, 19, 4, 0x10000, 0x100000);
    C.startOption = option ? option + 0x10 : 0;
    {
        int32_t d = 0;
        if (C.startWorld) s.read(C.startWorld + 13, &d, 4);
        t.Derived("fn.StartWorld.readsG", "world", C.startWorld && C.g && C.startWorld + 17 + d == reinterpret_cast<uint8_t*>(C.g) ? 1 : -1,
                  "StartWorld does not read G");
    }
    // StartWorld's own bytes: the option byte it copies from its argument, then the joining/starting latch it sets to 1
    C.startOptionArg = t.At("startWorld.options.startOption", "world", C.startWorld, 0x29, "0F B6 41 ?? 4C 0F 45 C2 41 88 00", 3, 1, 1, 0xff);
    C.startingFlag = t.At("pregame.startingFlag", "world", C.startWorld, 0x41, "48 8D 50 ?? 48 85 C9 41 8B C0 48 0F 45 C2 C6 00 01", 3, 1, 1, 0xff);

    // ---- the session mode of a hosted start ----
    C.settingsCount = t.At("pregame.settings.count", "hosting", C.startWorld, 0x59, kReadSessionMode, 3, 4, 0x10000, 0x100000);
    C.settingsBlock = t.At("pregame.settings.block", "hosting", C.startWorld, 0x59, kReadSessionMode, 10, 4, 0x10000, 0x100000);
    C.sessionMode = t.At("pregame.settings.sessionMode", "hosting", C.startWorld, 0x59, kReadSessionMode, 25, 4, 1, 0x1000);
    const uint64_t userMode = t.At("settings.sessionMode.code", "hosting", C.startWorld, 0x59, kReadSessionMode, 32, 4, 1, 0x1000);
    const uint64_t userModeByName = t.FieldIn("settings.sessionMode", "hosting", "keen::ds::g38_options::pc::user::Settings",
                                              "keen::ds::g38_options::common::user::HostingSettings", "selectedSessionMode");
    t.Check("settings.sessionMode", userMode && userMode == userModeByName && C.sessionMode >= userMode && C.sessionMode < C.settingsCount - C.settingsBlock,
            "StartWorld reads another field than hosting.selectedSessionMode");
    const char* E = "keen::g38_options::common::user::SessionMode";
    const uint64_t inviteOnly = t.Enum("enum.sessionMode.inviteOnly", "hosting", E, "InviteOnly");
    const uint64_t friends = t.Enum("enum.sessionMode.friends", "hosting", E, "Friends");
    const uint64_t everyone = t.Enum("enum.sessionMode.public", "hosting", E, "Public");
    t.Check("enum.sessionMode.inviteOnly", inviteOnly == session_mode::kInviteOnly && friends == session_mode::kFriends && everyone == session_mode::kPublic,
            "the session modes were renumbered");
    // Its number moves with the game (0x1a up to 11-04, 0x1e since 12-01, when 0x1a became Delete World), so it is only
    // ever the number of the case that does this. The loop sees every command first, so its cases are the final word.
    uint8_t* appSwitch = t.Function("fn.AppCommands.switch", "hosting", kAppSwitch);
    uint8_t* applyCase = t.Function("fn.AppCommands.applySettings", "hosting", kApplySettingsCase);
    C.cmdApplySettings = t.Byte("uicmd.applySettings", "hosting", AppCommand(t, appSwitch, applyCase), "no case or several cases of the app's command loop lead there");
    // The case saves the same copy StartWorld reads: the UI lies a little way (0x730) into the app's state.
    const uint64_t applied = t.Imm("app.settings", "hosting", kApplySettingsCase, 28, 4, 0x10000, 0x100000);
    const uint64_t read = C.settingsBlock + C.sessionMode - userMode;
    t.Check("app.settings", applied > read && applied - read < 0x4000 && (applied - read) % 0x10 == 0,
            "the command saves other settings than StartWorld reads");

    // ---- the Play Selection tile ----
    C.joinSize = t.Function("playsel.joinSize", "tile", kJoinSize);
    C.row = t.Function("playsel.row", "tile", kRow);
    C.tile = t.Function("playsel.tile", "tile", kTile);
    C.texts = t.Function("playsel.texts", "tile", kTexts);
    C.size = t.Function("playsel.size", "tile", kSize);
    C.gap = t.Function("playsel.gap", "tile", kGap);
    const char* P = "keen::FbUiPreGame";
    const uint64_t hostTile = t.Code1("playsel.hostTileBg", "tile", kTile, 0x15, 4, 1, 0x100000);
    const uint64_t hostTileByName = t.FieldIn("assets.hostPublicTileBg", "tile", B, P, "hostPublicTileBg");
    t.Check("playsel.hostTileBg", hostTile == hostTileByName, "the tile's code reads another field than hostPublicTileBg");
    C.tilePicture = t.FieldIn("assets.privateTileBg", "tile", B, P, "privateTileBg");
    C.tileSize = t.Code1("playsel.tileSize", "tile", kSize, 5, 4, 1, 0x100000);
    t.Check("playsel.tileSize", C.tileSize == t.FieldIn("assets.tileSize", "tile", B, P, "playSelectTopRowTileSize"),
            "the size's code reads another field than playSelectTopRowTileSize");
    C.loreIntro = t.Field("assets.loreIntro", "tile", B, "loreIntro");
    t.Fixed("lore.slides", "tile", 0x60, "FbUiLoreSlide stride 0x60, BlobArray {s32, u32} at +4; checked against the slide's texture id");
    C.focus = t.Function("playsel.focus", "focus", kFocus);
    t.Fixed("focus.config", "focus", 0x18, "BeginFocusGroup config: +0 mode, +0x18 columns (written); not in the game's types");

    // ---- the game's words ----
    C.locaText = t.Function("fn.LocaText", "words", kLocaText);
    C.locaLegendary = t.FieldIn("loca.legendary", "words", B, "keen::FbUiLocaRpgTerms", "rarityLegendary");
    C.locaContinue = t.FieldIn("loca.continue", "words", B, "keen::FbUiLocaUiActionLabels", "continueAction");
    C.locaMyWorld = t.FieldIn("loca.myWorld", "words", B, "keen::FbUiLocaMenuPregame", "myWorld");
    C.locaOffline = t.FieldIn("loca.offline", "words", B, "keen::FbUiLocaMenuPregame", "offlineGame");
    C.locaPlayerHosted = t.FieldIn("loca.playerHosted", "words", B, "keen::FbUiLocaMenuPregame", "playerHostedLabel");

    // ---- connection-lost recovery ----
    C.errorDraw = t.Function("fn.ErrorDraw", "recovery", kErrorDraw);
    C.errorRespond = t.Function("fn.ErrorRespond", "recovery", kErrorRespond);
    C.errState = t.Imm("err.state", "recovery", kErrorRespond, 3, 1, 1, 0xff);
    C.errPending = t.Imm("err.pending", "recovery", kErrorRespond, 6, 4, 1, 0x10000);
    C.errResponse = t.Imm("err.response", "recovery", kErrorRespond, 22, 4, 1, 0x10000);
    C.errVisible = t.Imm("err.visible", "recovery", kErrorDraw, 21, 4, 1, 0x10000);
    C.errDesc = t.Fixed("err.desc", "recovery", 0x120, "error state + 0x120 = the descriptor (kind +0x0c, responses +0x1c); seen live, no code site yet");

    C.menu = t.On("menu");
    t.Requires("line", "menu");
    C.line = t.On("line");
    t.Requires("join", "menu");
    C.join = t.On("join");
    t.Requires("world", "menu");
    C.world = t.On("world");
    t.Requires("hosting", "world");
    C.hosting = t.On("hosting");
    t.Requires("tile", "menu");
    C.tile_ = t.On("tile");
    t.Requires("focus", "tile");
    C.focus_ = t.On("focus");
    C.words = t.On("words");
    C.recovery = t.On("recovery");
}

} // namespace cont_layout
