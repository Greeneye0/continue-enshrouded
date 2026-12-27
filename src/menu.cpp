// Main menu "Continue" entry: resumes the last game - rejoins the last server with its
// password, or starts your own world again offline or hosted (build 1269579).
//
// 140c19070 MainMenu(menu): immediate-mode main menu, one call per frame.
// 140c1b7a0 MenuEntry(menu + 8, entry): draws one entry, returns true when it was clicked.
//   entry (0x20): +0x00 text {const char* utf8, size_t len, uint64 fnv1a64(utf8)},
//   +0x18 style, +0x1a disabled (drawn at 30% alpha), +0x1c submenu id, +0x1d arrow.
// The PLAY entry is the MenuEntry call followed by "if clicked: GoToScreen(menu, 8)";
// Continue is drawn just before it with a copy of its entry. The mod hooks that one call
// (common/jumppatch.h RedirectCall), not MenuEntry: another mod may already have pointed the
// call at its own stub, and the hook calls on through whatever the call led to.
//
// The addresses, offsets and command numbers below are the 11-04 build's, for reading; the running build's all come
// from the layout table (layout_table.cpp), which the patch simulator replays against every game build.
//
// Pregame UI commands are queued at *(*(G + 0xd0) + 0x33ce0) and handled by
// 1408658b0 PregameCommand(stateMachine, cmd). Joining a server from the server browser
// (140d51d60) sends, in order:
//   0x25 password text (0x404 bytes: text at +2, u16 length at +0x402), only if it has one
//   0x23 close the server browser           140d57ce0 CloseBrowser(G)
//   0x26 join, + 0x22 bytes server info      140d5a4a0 JoinServer(G, info) (also sets the
//                                            "joining" flag at *(G + 0xd0) + 0x10)
// The mod records the last 0x25/0x26 pair and replays it. 0x25 is pushed with the game's own
// text-command pusher 140d59d30 (command 0x2a, same layout) and then relabelled.
//
// Starting a world of your own (offline or hosted) from the session starter goes through
// 140d78200 StartWorld(options): *(G + 0xd0) + 0x335a2 = options[0x38], the same "joining" flag,
// then 0x27 (u8 mode: 0 offline, 2 online) and 0x28 (no payload). The world itself is the one
// the game has selected (it keeps that across restarts). The mod hooks StartWorld for the
// option byte (by the time 0x27 is handled the menu state it lives in is gone), takes the mode
// from 0x27 and replays the same steps.
// 0x27 only says hosted: Friends Only or Public is a user setting the game reads when it creates the
// session (session_mode.h). The mod keeps it too, and before a hosted start writes it into the UI's copy of the
// settings and queues the command that saves that copy, as the Session Mode screen does (d75fd0, called at c9cf20).
//
// Under Continue a small line says where it goes: the server's name (asked from the server,
// see serverinfo.cpp) and address, or which of your worlds. It is a plain text label as the
// main menu draws its other small texts:
// 140b0c760 BeginLabel(label, text, style, 0) (0x148 bytes; +0x08 the widget, whose +0x6c is
//           the alignment; +0x3d 1 as every caller sets; +0xb0 colour u32 + alpha float)
// 140b13f50 EndLabel(label)
// style: the UI assets' (*(G + 200)) small text style at +0x10bbc.
#include "command_queue.h"
#include "kiln_controls.h"
#include "session_mode.h"
#include "where_line.h"
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <atomic>
#include "lang.h"
#include "log.h"
#include "menu.h"
#include "error_window.h"
#include "scan.h"
#include "layout_table.h"
#include "serverinfo.h"
#include "storage.h"
#include "common/jumppatch.h"
#include "common/ui_commands.h"
#include "common/greeneye.h"

namespace menu {
namespace {

using cont_layout::C; // every game value (layout_table.cpp)

struct GameText {
    const char* utf8;
    size_t len;
    uint64_t hash; // fnv1a64 of utf8
};

struct MenuEntry {
    GameText text;
    uint8_t flags[8];
};
static_assert(sizeof(MenuEntry) == 0x20);
constexpr size_t kEntryDisabled = 2; // flags[2] = entry + 0x1a

struct TextArg {
    const char* text;
    size_t len;
};

using MenuEntryFn = uint64_t (*)(char* menuState, MenuEntry* entry);
using PregameCommandFn = void (*)(void* stateMachine, uint8_t* cmd);
using PushTextFn = uint64_t (*)(void* g, TextArg* text);
using CloseBrowserFn = bool (*)(void* g);
using JoinServerFn = void (*)(void* g, const uint8_t* info);
using StartWorldFn = void (*)(uint8_t* options);
using BeginLabelFn = void (*)(uint8_t* label, const GameText* text, const uint8_t* style, uint8_t flag);
using EndLabelFn = void (*)(uint8_t* label);

MenuEntryFn g_entry = nullptr;    // the game's MenuEntry, to draw Continue
MenuEntryFn g_playNext = nullptr; // what the PLAY call led to before the mod hooked it
PregameCommandFn g_originalCommand = nullptr;
PushTextFn g_pushText = nullptr;
CloseBrowserFn g_closeBrowser = nullptr;
JoinServerFn g_joinServer = nullptr;
StartWorldFn g_originalStartWorld = nullptr;
BeginLabelFn g_beginLabel = nullptr;
EndLabelFn g_endLabel = nullptr;
void** g_globalSlot = nullptr; // &G

// The UI command numbers (C.cmd*) come from the game's own pregame handler, the offsets from its code (layout_table.cpp).
// Select world carries a u16 world (3 bytes), list worlds u32, u32 at +4 (0xc bytes).
constexpr size_t kTextMax = 0x400;

// cmd is the command numbered id (0: that number was not found, never matches).
bool Is(const uint8_t* cmd, uint8_t id)
{
    return id && cmd[0] == id;
}

GameText g_continueText = {}; // the label, in the game's language (lang.cpp)
uint32_t g_textGeneration = 0; // lang::Generation() the texts were made for

constexpr uint32_t kSubtitleColour = 0xffc8c8c8;
constexpr float kSubtitleAlpha = 0.75f;
std::string g_where;    // a saved server's address, without its name: "127.0.0.1:15637"
lang::Str g_whereText = lang::Count; // or, when not an address, which text says where
bool g_hideAddress = false; // HideServerAddress= in continue.ini: never draw g_where
std::string g_subtitle; // the line drawn under Continue
std::string g_serverName; // the last name the server gave
uint32_t g_serverIp = 0;  // the saved server, host order (0: none, or reached through Steam)
uint16_t g_serverPort = 0;

// A dedicated server gets a new Steam id each time it restarts, and joining with the old one
// fails. So Continue first asks the server again (serverinfo) and joins with the id it gives.
struct PendingJoin {
    bool active = false;
    ULONGLONG started = 0;
};
PendingJoin g_join;
constexpr ULONGLONG kAskTimeoutMs = 3500; // the lookup gives up after about 3 s itself
constexpr size_t kInfoSteamId = 1;        // in the 0x22-byte server info, after the kind byte
GameText g_subtitleText = {};

bool g_haveSaved = false;      // continue.dat exists
volatile bool g_enabled = true; // off: every hook passes straight through (Shroudtopia Deactivate)
ULONGLONG g_lastContinue = 0;  // GetTickCount64 of the last Continue, to ignore repeat clicks
std::atomic<ULONGLONG> g_menuTick{};
std::atomic<ULONGLONG> g_lastCommandTick{}; // the last join/start command seen
// Read during the menu hooks: G is only set while the UI is being built, so the bridge cannot read it.
std::atomic<bool> g_menuIdle{};
ULONGLONG g_replayTick = 0;    // when Continue queued a join: the 0x25/0x26 that follow are ours
std::string g_pendingPassword; // from a 0x25 seen before the next 0x26
uint8_t g_pendingStartOption = 0; // options[0x38] of the last StartWorld, for the next 0x27
uint8_t g_pendingSessionMode = 0; // the session mode at the last StartWorld, for the next 0x27
uint16_t g_pendingWorld = 0;          // the last 0x16 world selection
bool g_havePendingWorld = false;
uint8_t g_pendingListArgs[8] = {};    // the last 0x8a payload

uint64_t Fnv1a64(const char* s, size_t n)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; ++i)
        h = (h ^ static_cast<uint8_t>(s[i])) * 0x100000001b3ull;
    return h;
}

void ForgetPending()
{
    if (!g_pendingPassword.empty())
        SecureZeroMemory(g_pendingPassword.data(), g_pendingPassword.size());
    g_pendingPassword.clear();
}

void DescribeServer(const uint8_t* info, char* out, size_t size)
{
    const uint8_t* ip = info + 9; // little-endian IPv4 after kind and Steam id
    uint16_t port;
    memcpy(&port, info + 13, 2);
    snprintf(out, size, "%u.%u.%u.%u:%u", ip[3], ip[2], ip[1], ip[0], port);
}

// Remembers what Continue will resume, for the line under it, and asks a server its name.
void SetSaved(const storage::Saved& saved)
{
    if (saved.kind == storage::Kind::World) {
        g_where.clear();
        g_whereText = saved.mode ? lang::WorldOnline : lang::WorldOffline;
        g_serverName.clear();
        g_serverIp = 0;
        g_serverPort = 0;
        serverinfo::Lookup(0, 0);
        return;
    }
    const uint8_t* ip = saved.info + 9;
    uint32_t ipv4 = (uint32_t(ip[3]) << 24) | (uint32_t(ip[2]) << 16) | (uint32_t(ip[1]) << 8) | ip[0];
    uint16_t port;
    memcpy(&port, saved.info + 13, 2);
    if (ipv4) {
        char where[32];
        DescribeServer(saved.info, where, sizeof(where));
        g_where = where;
        g_whereText = lang::Count;
    } else {
        g_where.clear();
        g_whereText = lang::SteamServer;
    }
    if (ipv4 != g_serverIp || port != g_serverPort)
        g_serverName.clear();
    g_serverIp = ipv4;
    g_serverPort = port;
    serverinfo::Lookup(ipv4, port);
}

void DrawLabel(void* g, bool enabled);

using where_line::kDot;

// HideServerAddress= in continue.ini [General]; read at the start.
void LoadSettings()
{
    char value[32] = {};
    GetPrivateProfileStringA("General", "HideServerAddress", "0", value, sizeof(value), greeneye::DataPath("continue.ini"));
    bool understood;
    g_hideAddress = where_line::ParseHide(value, &understood);
    if (!understood)
        Log("settings: HideServerAddress=%s in continue.ini is neither 0 nor 1; hiding the address", value);
    else if (g_hideAddress)
        Log("settings: the server's address is hidden (HideServerAddress in continue.ini)");
}

// Where Continue goes: "My World  ·  Player hosted", "Server name  ·  127.0.0.1:15637"
// (HideServerAddress: "Server name").
std::string WhereLine()
{
    std::string name = serverinfo::Get().name;
    if (!name.empty())
        g_serverName = name; // kept while a new lookup runs
    if (g_whereText == lang::Count)
        return g_where.empty() ? g_where
                               : where_line::Server(g_serverName, g_where, g_hideAddress, lang::T(lang::SteamServer));
    std::string line = lang::Where(g_whereText);
    return g_serverName.empty() ? line : g_serverName + kDot + line;
}

void DrawSubtitle(void* g, bool enabled)
{
    std::string line = WhereLine();
    if (line.empty())
        return;
    if (line != g_subtitle) {
        g_subtitle = line;
        g_subtitleText = {g_subtitle.c_str(), g_subtitle.size(), Fnv1a64(g_subtitle.c_str(), g_subtitle.size())};
    }
    DrawLabel(g, enabled);
}

void DrawLabel(void* g, bool enabled)
{
    __try {
        auto* assets = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(g) + C.bundle);
        if (!assets)
            return;
        alignas(16) uint8_t label[0x400] = {};
        g_beginLabel(label, &g_subtitleText, assets + C.smallText, 0);
        label[0x3d] = 1;
        uint8_t* widget = *reinterpret_cast<uint8_t**>(label + 8);
        if (widget)
            *reinterpret_cast<uint16_t*>(widget + 0x6c) = 0x202;
        *reinterpret_cast<uint32_t*>(label + 0xb0) = kSubtitleColour;
        *reinterpret_cast<float*>(label + 0xb4) = enabled ? kSubtitleAlpha : 0.3f;
        g_endLabel(label);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_beginLabel = nullptr;
        Log("could not draw the line under Continue; left out from now on");
    }
}

// *(G + 0xd0): the pregame UI state that owns the command queue and the start flags.
uint8_t* PregameUi(void* g)
{
    return *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(g) + C.pregameUi);
}

uint8_t* CommandQueue(void* g)
{
    return *reinterpret_cast<uint8_t**>(PregameUi(g) + C.queue);
}

// The command the game just queued (the queue is only touched on this, the UI thread).
uint8_t* LastQueued(void* g)
{
    uint8_t* queue = CommandQueue(g);
    uint64_t count = *reinterpret_cast<uint64_t*>(queue + C.queueCount);
    if (count == 0)
        return nullptr;
    return (*reinterpret_cast<uint8_t***>(queue + C.queueData))[count - 1];
}

// Appends a zeroed command of size bytes, exactly as the game's own pushers do, at the offsets they use
// (layout_table.cpp). Returns nullptr, writing nothing, when the list is full or its state is not one the game
// leaves it in (command_queue.h).
uint8_t* QueueCommand(void* g, uint8_t id, size_t size)
{
    const command_queue::Fields fields = {C.queueCount, C.queueCapacity, C.queueUsed, C.queueArena, C.queueData};
    return command_queue::Append(CommandQueue(g), fields, id, size);
}

// Queues what the server browser sends for a join: [0x25 password], 0x23, 0x26 info.
bool QueueJoin(void* g, const uint8_t* info, const char* password, size_t passwordLen)
{
    __try {
        if (passwordLen) {
            TextArg text = {password, passwordLen};
            uint8_t* cmd = (g_pushText(g, &text) & 0xff) ? LastQueued(g) : nullptr;
            if (!cmd || !Is(cmd, C.cmdText)) {
                Log("continue: could not queue the password");
                return false;
            }
            cmd[0] = C.cmdPassword;
        }
        g_closeBrowser(g);
        g_joinServer(g, info);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("continue: failed to queue the join");
        return false;
    }
}

// The session mode in the UI's copy of the settings, as StartWorld reads it; nullptr while the UI has no copy.
uint8_t* SessionMode(void* g)
{
    uint8_t* ui = PregameUi(g);
    if (!C.hosting || !ui || !*reinterpret_cast<uint64_t*>(ui + C.settingsCount))
        return nullptr;
    return ui + C.settingsBlock + C.sessionMode;
}

// Sets the session mode a hosted start will use, and queues the command that saves it; both only when it differs.
bool QueueSessionMode(void* g, uint8_t saved)
{
    uint8_t* current = SessionMode(g);
    if (!current) {
        Log("continue: the game's session mode setting was not found; not hosting your world");
        return false;
    }
    const uint8_t was = *current, mode = session_mode::ForStart(saved, was);
    if (mode != was) {
        if (!QueueCommand(g, C.cmdApplySettings, 1))
            return false;
        *current = mode;
        Log("continue: session mode set to %s (the game had %s)", session_mode::Name(mode),
            was == session_mode::kOffline ? "offline" : session_mode::Name(was));
    }
    return true;
}

// Does what StartWorld does for the recorded mode: set the option byte and the starting flag,
// then queue 0x27 mode and 0x28. Hosted, the session mode goes first.
bool QueueStartWorld(void* g, uint8_t mode, uint8_t sessionMode, uint8_t startOption)
{
    __try {
        uint8_t* ui = PregameUi(g);
        if (!*reinterpret_cast<void**>(ui)) {
            Log("continue: the menu is not ready to start a world");
            return false;
        }
        if (mode && !QueueSessionMode(g, sessionMode))
            return false;
        uint8_t* start = QueueCommand(g, C.cmdStartWorld, 2);
        if (!start)
            return false;
        start[1] = mode;
        if (!QueueCommand(g, C.cmdLoadWorld, 1))
            return false;
        ui[C.startOption] = startOption;
        ui[C.startingFlag] = 1;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("continue: failed to queue the world start");
        return false;
    }
}

// Opening the session starter sends 0x8a (list worlds) once and 0x16 (select world) every frame
// until the selection is applied; a play session clears the selection. Continue does the same
// over a few menu frames, then starts the world.
struct WorldReplay {
    bool active = false;
    int frame = 0;
    ULONGLONG started = 0;
    uint8_t mode = 0;
    uint8_t sessionMode = 0;
    uint8_t startOption = 0;
    uint16_t world = 0;
    uint8_t listArgs[8] = {};
};
WorldReplay g_world;
constexpr int kSelectFrames = 6;          // 0x16 sent on this many frames, as the screen does
constexpr ULONGLONG kStartAfterMs = 1000; // then the start, once the selection had time to apply

bool QueueSelectWorld(void* g, bool listToo)
{
    __try {
        if (listToo) {
            uint8_t* list = QueueCommand(g, C.cmdListWorlds, 0xc);
            if (!list)
                return false;
            memcpy(list + 4, g_world.listArgs, 8);
        }
        uint8_t* select = QueueCommand(g, C.cmdSelectWorld, 3);
        if (!select)
            return false;
        memcpy(select + 1, &g_world.world, 2);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("continue: failed to queue the world selection");
        return false;
    }
}

// Called every main menu frame.
void TickWorldReplay()
{
    if (!g_world.active)
        return;
    void* g = *g_globalSlot;
    if (!g) {
        g_world.active = false;
        return;
    }
    int frame = g_world.frame++;
    if (frame < kSelectFrames) {
        if (!QueueSelectWorld(g, frame == 0))
            g_world.active = false;
        return;
    }
    if (GetTickCount64() - g_world.started < kStartAfterMs)
        return;
    g_world.active = false;
    g_replayTick = GetTickCount64();
    if (QueueStartWorld(g, g_world.mode, g_world.sessionMode, g_world.startOption))
        Log("continue: starting your world %s", g_world.mode ? "online (hosted)" : "offline");
    else
        g_replayTick = 0;
}

// Queues the join of the saved server; with the server's current Steam id when known (and
// keeps that id in continue.dat).
bool JoinSaved(void* g, storage::Saved& saved, uint64_t steamId)
{
    uint64_t savedId;
    memcpy(&savedId, saved.info + kInfoSteamId, 8);
    if (steamId && steamId != savedId) {
        memcpy(saved.info + kInfoSteamId, &steamId, 8);
        Log("continue: the server's Steam id changed (%016llx -> %016llx; it restarted)",
            static_cast<unsigned long long>(savedId), static_cast<unsigned long long>(steamId));
        storage::Save(saved);
    }
    g_replayTick = GetTickCount64();
    char where[32];
    DescribeServer(saved.info, where, sizeof(where));
    bool ok = QueueJoin(g, saved.info, saved.password.data(), saved.password.size());
    if (ok)
        Log("continue: joining %s%s", where, saved.password.empty() ? "" : " with the saved password");
    return ok;
}

bool FlowBusy()
{
    return g_join.active || g_world.active || (g_replayTick && GetTickCount64()-g_replayTick<10000);
}

// Read the current native pregame starting latch as well as menu freshness.
// Entering a world invalidates g_menuTick in the native command hook below.
bool NativeMenuIdle()
{
    __try {
        void* g=g_globalSlot?*g_globalSlot:nullptr;
        auto* ui=g?PregameUi(g):nullptr;
        if(!ui||!*reinterpret_cast<void**>(ui))return false;
        // A failed join ("server is full or unavailable") leaves the latch set though the menu is back.
        // A real start leaves this menu at once, so a menu still drawn 5 s after a command means a stale latch.
        static ULONGLONG latchedSince=0;
        if(!C.startingFlag||ui[C.startingFlag]==0){latchedSince=0;return true;}
        const ULONGLONG now=GetTickCount64();
        if(!latchedSince||g_lastCommandTick>latchedSince)latchedSince=now;
        return now-latchedSince>=5000;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

void Continue()
{
    void* g = *g_globalSlot;
    if (!g)
        return;
    storage::Saved saved;
    if (!storage::Load(saved)) {
        Log("continue: no usable continue.dat");
        g_haveSaved = false;
        return;
    }
    if (!(saved.kind == storage::Kind::World ? C.world : C.join)) {
        Log("continue: %s is off in this game version (see the layout lines at start)",
            saved.kind == storage::Kind::World ? "restarting your world" : "rejoining a server");
        storage::Wipe(saved);
        return;
    }
    if (saved.kind == storage::Kind::World && saved.mode && !C.hosting) {
        Log("continue: hosting your world is off in this game version (see the layout lines at start)");
        storage::Wipe(saved);
        return;
    }
    bool ok;
    if (saved.kind == storage::Kind::World) {
        g_world = {};
        g_world.active = true;
        g_world.started = GetTickCount64();
        g_world.mode = saved.mode;
        g_world.sessionMode = saved.sessionMode;
        g_world.startOption = saved.startOption;
        g_world.world = saved.world;
        memcpy(g_world.listArgs, saved.listArgs, sizeof(g_world.listArgs));
        Log("continue: selecting your world (%04x)", saved.world);
        ok = true;
    } else if (g_serverIp && g_serverPort) {
        serverinfo::Lookup(g_serverIp, g_serverPort); // its current Steam id; joins in TickJoin
        g_join = {true, GetTickCount64()};
        ok = true;
    } else {
        ok = JoinSaved(g, saved, 0);
    }
    if (!ok)
        g_replayTick = 0;
    storage::Wipe(saved);
}

// Called every main menu frame: joins once the server answered (or did not in time).
void TickJoin()
{
    if (!g_join.active)
        return;
    if (!serverinfo::Done() && GetTickCount64() - g_join.started < kAskTimeoutMs)
        return;
    g_join.active = false;
    void* g = *g_globalSlot;
    storage::Saved saved;
    if (!g || !storage::Load(saved) || saved.kind != storage::Kind::Server)
        return;
    if (!JoinSaved(g, saved, serverinfo::Get().steamId))
        g_replayTick = 0;
    storage::Wipe(saved);
}

// The main menu's PLAY call: Continue is drawn just before PLAY, then the call goes on.
uint64_t PlayEntryHook(char* menuState, MenuEntry* entry)
{
    greeneye::Lease lease;
    if (lease && !FlowBusy()) {
        auto& controls=kiln_controls::link;
        if (controls.Poll("continue")) {
            bool was=controls.enabled;
            controls.Field(1,controls.enabled);
            if(was!=controls.enabled || !controls.online) SetEnabled(controls.enabled);
            if(controls.Field(2,g_hideAddress)) // continue.ini stays the one place it is kept
                WritePrivateProfileStringA("General","HideServerAddress",g_hideAddress?"1":"0",greeneye::DataPath("continue.ini"));
            controls.Done();
        }
    }
    if (!lease || !g_enabled)
        return g_playNext(menuState, entry);
    g_menuTick=GetTickCount64();
    g_menuIdle=NativeMenuIdle();
    if(error_window::ConsumeResume(g_haveSaved,FlowBusy()||!g_menuIdle)) {
        g_lastContinue=GetTickCount64();
        Log("continue: requested through local MCP");
        Continue();
    }
    TickWorldReplay();
    TickJoin();
    lang::Update(*g_globalSlot);
    if (lang::Generation() != g_textGeneration) {
        g_textGeneration = lang::Generation();
        size_t len;
        const char* label = lang::Label(&len);
        g_continueText = {label, len, Fnv1a64(label, len)};
    }
    MenuEntry cont = *entry;
    cont.text = g_continueText;
    if (!g_haveSaved)
        cont.flags[kEntryDisabled] = 1;
    bool clicked = (g_entry(menuState, &cont) & 0xff) != 0;
    if (g_haveSaved && C.line && g_beginLabel && *g_globalSlot)
        DrawSubtitle(*g_globalSlot, true);
    if (clicked && g_haveSaved && !Busy()) {
        ULONGLONG now = GetTickCount64();
        if (now - g_lastContinue > 10000) {
            g_lastContinue = now;
            Continue();
        }
    }
    return g_playNext(menuState, entry);
}

// The Play Selection screen (after PLAY) gets a CONTINUE tile as well, left of START A SESSION.
// 140c4cf69.. draws "topRowTiles" with "sessionStarterTile" and "joinTile", each as:
//   140a30130 BeginBox(box, &name) (+0x08 the widget)
//   1411b32e0 SetSize(widget, {w, h}): FbUiPreGame playSelectTopRowTileSize, assets + 0xd638
//   140c4e1b0 Tile(&picture, 300, interactive, hint) -> clicked; picture: FbUiPreGame
//             hostPublicTileBg (+0xd654, START A SESSION) or joinTileBg (+0xd644)
//   140c4ddf0 TileTexts(&title, &description, &hint, 0)
//   140a336a0 EndBox(box)
// Continue redirects sessionStarterTile's BeginBox call and draws its own tile first, with the
// same calls and a picture of the game's own (TilePicture). While it is shown the row's tile
// width is narrowed, so three tiles take the room of two.
//   joinTile's SetSize call: 48 8D 4D 58 ... E8 BeginBox, 48 8B 4D 60 66 4C 0F 7E E2 E8 SetSize
struct Float2 {
    float x, y;
};
using BeginBoxFn = void (*)(uint8_t* box, const GameText* name);
using SetSizeFn = void (*)(void* widget, Float2 size);
using TileFn = bool (*)(const uint8_t* picture, float scale, bool interactive, bool hint);
using TileTextsFn = void (*)(const GameText* title, const GameText* description, const GameText* hint, bool flag);
using EndBoxFn = void (*)(uint8_t* box);

BeginBoxFn g_beginBox = nullptr;
BeginBoxFn g_beginBoxNext = nullptr; // the redirected call: on to the game (or another mod)
SetSizeFn g_setSize = nullptr;
TileFn g_tile = nullptr;
TileTextsFn g_tileTexts = nullptr;
EndBoxFn g_endBox = nullptr;
float g_tileScale = 300.0f;
float g_tileGap = 10.0f;
size_t g_tileSizeOffset = 0;   // assets + this: the top row's tile size {w, h}
size_t g_tilePictureOffset = 0; // assets + this: privateTileBg
std::string g_tileDescription;
GameText g_tileDescriptionText = {};
const GameText g_tileName = {"continueTile", 12, Fnv1a64("continueTile", 12)}; // the box's id
const GameText g_noText = {"", 0, Fnv1a64("", 0)};
bool g_tileFailed = false; // drawing it failed once: left out from then on

bool ShowTile()
{
    return g_enabled && g_haveSaved && g_beginBoxNext && !g_tileFailed;
}

// Three tiles where two were: (2w + gap - 2 gap) / 3 each. The game's data is read-only, so the
// width is narrowed in the SetSize calls of the game's two tiles (redirected) and of Continue's.
Float2 Narrow(Float2 size)
{
    return {(2 * size.x - g_tileGap) / 3, size.y};
}

void TileSizeHook(void* widget, Float2 size)
{
    greeneye::Lease lease;
    g_setSize(widget, lease && ShowTile() ? Narrow(size) : size);
}

// Pad and keys move between the screen's tiles by their order in a grid of 2 columns
// (140a3f630 BeginFocusGroup(group, &config), config +0 mode 4 = grid, +0x18 columns; moves in
// 140a535f0): with CONTINUE first it reads CONTINUE, START A SESSION / JOIN, ADVENTURE SHARING
// and Right never reaches JOIN. While the tile is shown the group uses mode 6 instead, the
// framework's own move to the nearest tile in that direction by the tiles' rectangles. There
// "columns" counts the last tiles left out of Left/Right (1: ADVENTURE SHARING, the wide one
// below); it must not be 0, the move ends dividing by it (a 0 crashed the game, 2026-11-20).
using BeginFocusGroupFn = void* (*)(void* group, uint8_t* config);
BeginFocusGroupFn g_beginFocusGroup = nullptr;
constexpr size_t kFocusMode = 0;
constexpr size_t kFocusColumns = 0x18;
constexpr uint32_t kFocusGrid = 4;
constexpr uint32_t kFocusNearest = 6;

void* FocusGroupHook(void* group, uint8_t* config)
{
    greeneye::Lease lease;
    auto& mode = *reinterpret_cast<uint32_t*>(config + kFocusMode);
    auto& columns = *reinterpret_cast<uint64_t*>(config + kFocusColumns);
    if (lease && ShowTile() && mode == kFocusGrid && columns == 2) {
        mode = kFocusNearest; // the game's own stack copy, rebuilt each frame
        columns = 1;
    }
    return g_beginFocusGroup(group, config);
}

// The tile's text under CONTINUE: the line under the main menu's CONTINUE, on two lines.
void UpdateTileDescription()
{
    std::string line = WhereLine();
    size_t dot = line.find(kDot);
    if (dot != std::string::npos)
        line.replace(dot, sizeof(kDot) - 1, "\n");
    if (line != g_tileDescription) {
        g_tileDescription = line;
        g_tileDescriptionText = {g_tileDescription.c_str(), g_tileDescription.size(),
                                 Fnv1a64(g_tileDescription.c_str(), g_tileDescription.size())};
    }
}

// The picture: the opening lore slideshow's slide of a birthing pod (FbUiBundle loreIntro,
// read by name from the game's types: type u32, allSlides BlobArray {s32 offset from itself, u32 count}; slides
// FbUiLoreSlide, 0x60 bytes, slideImage first), found by its texture id. Without it the old
// "Private" tile's picture.
constexpr size_t kLoreSlideSize = 0x60;
constexpr uint8_t kPodPicture[16] = {0xc6, 0x5e, 0x60, 0x94, 0xbd, 0x45, 0x4c, 0x4d,
                                     0x87, 0x82, 0x07, 0x26, 0x8b, 0x82, 0x70, 0x4a};
const uint8_t* g_tilePicture = nullptr;

const uint8_t* TilePicture(uint8_t* assets)
{
    if (g_tilePicture)
        return g_tilePicture;
    g_tilePicture = assets + g_tilePictureOffset;
    const size_t kLoreIntro = C.loreIntro; // FbUiBundle.loreIntro (layout_table.cpp)
    __try {
        int32_t offset;
        uint32_t count;
        memcpy(&offset, assets + kLoreIntro + 4, 4);
        memcpy(&count, assets + kLoreIntro + 8, 4);
        const uint8_t* slides = assets + kLoreIntro + 4 + offset;
        for (uint32_t i = 0; i < count && i < 64; ++i)
            if (!memcmp(slides + i * kLoreSlideSize, kPodPicture, 16))
                return g_tilePicture = slides + i * kLoreSlideSize;
        Log("play selection: the birthing pod picture is not there, the old Private tile's instead");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("play selection: could not look for the birthing pod picture, the old Private tile's instead");
    }
    return g_tilePicture;
}

bool DrawContinueTile(void* g)
{
    __try {
        auto* assets = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(g) + C.bundle);
        if (!assets)
            return false;
        const float* size = reinterpret_cast<const float*>(assets + g_tileSizeOffset);
        alignas(16) uint8_t box[0x100] = {};
        g_beginBox(box, &g_tileName);
        g_setSize(*reinterpret_cast<void**>(box + 8), Narrow({size[0], size[1]}));
        bool clicked = g_tile(TilePicture(assets), g_tileScale, !Busy(), false);
        g_tileTexts(&g_continueText, &g_tileDescriptionText, &g_noText, false);
        g_endBox(box);
        return clicked;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_tileFailed = true; // the row goes back to two tiles
        Log("play selection: could not draw the CONTINUE tile; left out from now on");
        return false;
    }
}

// sessionStarterTile's BeginBox: Continue's tile first, then the game's.
void SessionTileBoxHook(uint8_t* box, const GameText* name)
{
    BeginBoxFn next = g_beginBoxNext ? g_beginBoxNext : g_beginBox; // (set right after the redirect)
    greeneye::Lease lease;
    void* g = g_globalSlot ? *g_globalSlot : nullptr;
    if (!lease || !g || !ShowTile())
        return next(box, name);
    // The bridge can resume from either native menu surface. This hook has the
    // same live UI context as the main-menu PLAY hook, including after reload.
    g_menuTick=GetTickCount64();
    g_menuIdle=NativeMenuIdle();
    if(error_window::ConsumeResume(g_haveSaved,FlowBusy()||!g_menuIdle)) {
        g_lastContinue=GetTickCount64();
        Log("continue: requested through local MCP from Play Selection");
        Continue();
    }
    TickWorldReplay();
    TickJoin();
    lang::Update(g);
    if (lang::Generation() != g_textGeneration) {
        g_textGeneration = lang::Generation();
        size_t len;
        const char* label = lang::Label(&len);
        g_continueText = {label, len, Fnv1a64(label, len)};
    }
    UpdateTileDescription();
    if (DrawContinueTile(g)) {
        ULONGLONG now = GetTickCount64();
        if (now - g_lastContinue > 10000) {
            g_lastContinue = now;
            Log("continue: from the Play Selection screen");
            Continue();
        }
    }
    next(box, name);
}

// Optional: without it Continue is only on the main menu.
void HookPlaySelection()
{
    if (!C.tile_) {
        Log("play selection: off in this game version, no CONTINUE tile there");
        return;
    }
    uint8_t *joinSize = C.joinSize, *row = C.row, *tile = C.tile, *texts = C.texts, *gap = C.gap;
    auto rel = [](uint8_t* at) { int32_t d; memcpy(&d, at, 4); return at + 4 + d; };
    uint8_t* boxCall = row + 9;
    g_tileScale = *reinterpret_cast<float*>(rel(tile + 4));
    g_tilePictureOffset = C.tilePicture; // FbUiPreGame privateTileBg
    g_tile = reinterpret_cast<TileFn>(rel(tile + 0x24));
    g_tileTexts = reinterpret_cast<TileTextsFn>(rel(texts + 6));
    g_endBox = reinterpret_cast<EndBoxFn>(rel(texts + 0xf));
    g_tileSizeOffset = C.tileSize;
    g_tileGap = *reinterpret_cast<float*>(rel(gap + 4));
    // The call as it was before the loader's redirect, as for PLAY (Init).
    const GreeneyeHost* host = greeneye::Host();
    if (host) {
        uint8_t call[5];
        host->read(boxCall, call, sizeof(call));
        if (call[0] == 0xE8) {
            int32_t d;
            memcpy(&d, call + 1, 4);
            g_beginBox = reinterpret_cast<BeginBoxFn>(boxCall + 5 + d);
        }
    } else {
        g_beginBox = reinterpret_cast<BeginBoxFn>(jumppatch::CallTarget(boxCall));
    }
    if (!g_beginBox) {
        Log("play selection: unexpected code, no CONTINUE tile there");
        return;
    }
    // Both tiles' SetSize calls go to TileSizeHook, which calls on to what they called before
    // (in a reload the code already leads to the loader's redirect, so not read from there).
    auto redirect = [host](uint8_t* call, void* detour) {
        return host ? host->redirectCall(call, detour) : jumppatch::RedirectCall(call, detour);
    };
    void* sizeHook = reinterpret_cast<void*>(&TileSizeHook);
    g_setSize = reinterpret_cast<SetSizeFn>(redirect(row + 0x1b, sizeHook));
    if (!g_setSize || redirect(joinSize + 0x17, sizeHook) != reinterpret_cast<void*>(g_setSize)) {
        Log("play selection: could not patch the game, no CONTINUE tile there");
        return;
    }
    g_beginBoxNext = reinterpret_cast<BeginBoxFn>(redirect(boxCall, reinterpret_cast<void*>(&SessionTileBoxHook)));
    if (!g_beginBoxNext) {
        Log("play selection: could not patch the game, no CONTINUE tile there");
        return;
    }
    // The tiles' focus grid: columns = 2 is stored just before; then BeginFocusGroup.
    uint8_t* focus = C.focus_ ? C.focus : nullptr;
    if (focus)
        g_beginFocusGroup = reinterpret_cast<BeginFocusGroupFn>(redirect(focus + 0x3c, reinterpret_cast<void*>(&FocusGroupHook)));
    if (!g_beginFocusGroup)
        Log("play selection: tile order for pad and keys not found; Right may not reach JOIN");
}

// The join or start passing by was queued by Continue a moment ago: do not re-save it.
bool IsOurReplay()
{
    if (g_replayTick && GetTickCount64() - g_replayTick < 10000) {
        g_replayTick = 0;
        return true;
    }
    return false;
}

void Record(const uint8_t* cmd)
{
    if (C.join && Is(cmd, C.cmdPassword)) {
        uint16_t len = *reinterpret_cast<const uint16_t*>(cmd + C.textLength);
        ForgetPending();
        if (len <= kTextMax)
            g_pendingPassword.assign(reinterpret_cast<const char*>(cmd + 2), len);
    } else if (C.join && Is(cmd, C.cmdJoin)) {
        if (IsOurReplay()) {
            ForgetPending();
            return;
        }
        storage::Saved saved;
        saved.kind = storage::Kind::Server;
        memcpy(saved.info, cmd + 1, sizeof(saved.info));
        saved.password = g_pendingPassword;
        ForgetPending();
        if (storage::Save(saved)) {
            char where[32];
            DescribeServer(saved.info, where, sizeof(where));
            g_haveSaved = true;
            SetSaved(saved);
            Log("saved %s for Continue%s", where, saved.password.empty() ? "" : " (password encrypted)");
        }
        storage::Wipe(saved);
    } else if (C.world && Is(cmd, C.cmdStartWorld)) {
        ForgetPending();
        if (IsOurReplay())
            return;
        if (!g_havePendingWorld) {
            Log("world started without a world selection seen: not saved");
            return;
        }
        storage::Saved saved;
        saved.kind = storage::Kind::World;
        saved.mode = cmd[1];
        saved.sessionMode = saved.mode && session_mode::Hosted(g_pendingSessionMode) ? g_pendingSessionMode : 0;
        saved.startOption = g_pendingStartOption;
        saved.world = g_pendingWorld;
        memcpy(saved.listArgs, g_pendingListArgs, sizeof(saved.listArgs));
        if (storage::Save(saved)) {
            g_haveSaved = true;
            SetSaved(saved);
            Log("saved your world (%04x, %s%s, option %u) for Continue", saved.world, saved.mode ? "online, " : "offline",
                saved.mode ? session_mode::Name(saved.sessionMode) : "", saved.startOption);
        }
    } else if (C.world && Is(cmd, C.cmdSelectWorld)) {
        memcpy(&g_pendingWorld, cmd + 1, 2);
        g_havePendingWorld = true;
    } else if (C.world && Is(cmd, C.cmdListWorlds)) {
        memcpy(g_pendingListArgs, cmd + 4, sizeof(g_pendingListArgs));
    } else if (Is(cmd, C.cmdLoadWorld) || Is(cmd, C.cmdCloseBrowser)) {
        // load follows start; close browser is sent between the password and the join
    } else {
        ForgetPending();
    }
}

#ifdef CM_TRACE
// Trace of every pregame command, to learn how each kind of game is started. Runs of two
// or more printable bytes are masked so typed text (passwords) never reaches the log.
int g_traced[256] = {};
constexpr int kMaxTracePerCommand = 30;
constexpr size_t kTraceBytes = 0x30;

void Trace(const uint8_t* cmd)
{
    if (g_traced[cmd[0]]++ >= kMaxTracePerCommand)
        return;
    uint8_t bytes[kTraceBytes];
    memcpy(bytes, cmd, sizeof(bytes));
    for (size_t i = 0; i < sizeof(bytes);) {
        size_t run = i;
        while (run < sizeof(bytes) && bytes[run] >= 0x20 && bytes[run] < 0x7f)
            ++run;
        if (run - i >= 2)
            memset(bytes + i, '*', run - i);
        i = run > i ? run : i + 1;
    }
    char hex[3 * kTraceBytes + 1] = {};
    for (size_t i = 0; i < sizeof(bytes); ++i) {
        if (bytes[i] == '*' && cmd[i] != '*')
            memcpy(hex + i * 3, "** ", 3);
        else
            snprintf(hex + i * 3, 4, "%02x ", bytes[i]);
    }
    Log("cmd 0x%02x: %s", cmd[0], hex);
}

#endif

void RecordCommand(uint8_t* cmd)
{
    {
        __try {
#ifdef CM_TRACE
            Trace(cmd);
#endif
            if(Is(cmd,C.cmdJoin)||Is(cmd,C.cmdStartWorld)||Is(cmd,C.cmdLoadWorld)) {
                g_menuTick=0;
                g_lastCommandTick=GetTickCount64();
                error_window::CancelResume();
            }
            Record(cmd);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            Log("could not read command 0x%02x", cmd[0]);
        }
    }
}

// Every detour holds a lease while it runs Continue's code (the Greeneye Loader's hot reload
// waits for it); an older generation's detour just calls on.
void PregameCommandHook(void* stateMachine, uint8_t* cmd)
{
    {
        greeneye::Lease lease;
        if (lease && cmd && g_enabled)
            RecordCommand(cmd);
    }
    g_originalCommand(stateMachine, cmd);
}

void ReadStartOption(uint8_t* options)
{
    __try {
        g_pendingStartOption = options[C.startOptionArg];
        void* g = *g_globalSlot;
        const uint8_t* mode = g ? SessionMode(g) : nullptr;
        g_pendingSessionMode = mode ? *mode : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_pendingStartOption = 0;
        g_pendingSessionMode = 0;
    }
}

void StartWorldHook(uint8_t* options)
{
    {
        greeneye::Lease lease;
        if (lease && g_enabled)
            ReadStartOption(options);
    }
    g_originalStartWorld(options);
}

// StartWorld begins "mov [rsp+18h], rbx; push rsi; sub rsp, 20h; mov r9, [rip+x]" (17 bytes,
// x = &G). The trampoline runs the first three as they are and loads r9 from the absolute
// address instead of the rip-relative one. If another mod hooked StartWorld first, its jump is
// chained instead (the rip-relative load is no longer there to check).
bool HookStartWorld(uint8_t* start)
{
    if (IsHookPatch(start)) {
        g_originalStartWorld = reinterpret_cast<StartWorldFn>(InstallHook(start, reinterpret_cast<void*>(&StartWorldHook), 17));
        return g_originalStartWorld != nullptr;
    }
    void** slot = reinterpret_cast<void**>(start + 17 + *reinterpret_cast<int32_t*>(start + 13));
    if (slot != g_globalSlot) {
        Log("signatures: StartWorld reads %p, not G %p", static_cast<void*>(slot), static_cast<void*>(g_globalSlot));
        return false;
    }
    uint8_t prologue[10 + 10 + 3];
    memcpy(prologue, start, 10);                    // mov [rsp+18h], rbx; push rsi; sub rsp, 20h
    prologue[10] = 0x49;                            // mov r9, imm64
    prologue[11] = 0xB9;
    memcpy(prologue + 12, &slot, 8);
    prologue[20] = 0x4D;                            // mov r9, [r9]
    prologue[21] = 0x8B;
    prologue[22] = 0x09;
    g_originalStartWorld = reinterpret_cast<StartWorldFn>(
        InstallHook(start, reinterpret_cast<void*>(&StartWorldHook), 17, prologue, sizeof(prologue)));
    return g_originalStartWorld != nullptr;
}

// The game image as Continue's layout table reads it: under the Greeneye Loader through its find/read (the exe's own
// bytes under other mods' hooks); under the proxy or the Shroudtopia plugin the code as it is in memory.
layout::Source ImageSource()
{
    auto log = [](const char* line) { Log("%s", line); };
    if (const GreeneyeHost* host = greeneye::Host())
        return layout::GameSource(host, log);
    layout::Source s;
    s.base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(s.base);
    s.size = reinterpret_cast<IMAGE_NT_HEADERS64*>(s.base + dos->e_lfanew)->OptionalHeader.SizeOfImage;
    s.find = [](const char* pattern) { return FindUnique(pattern); };
    s.read = [](const void* p, void* out, size_t n) { memcpy(out, p, n); };
    s.log = log;
    return s;
}

} // namespace

bool Busy()
{
    return error_window::ResumeBusy() || FlowBusy();
}

int Control(uint32_t action,ContinueControlStatus* status)
{
    if(!status||status->size!=sizeof(*status)||action>2)return -1;
    if(!g_enabled||!g_globalSlot||!g_playNext)return 0;
    const auto now=GetTickCount64(),menuTick=g_menuTick.load();
    const bool ready=menuTick&&now>=menuTick&&now-menuTick<1000&&g_menuIdle;
    int result=1;
    if(action==1) {
        if(!g_haveSaved)result=-3;
        else if(!FlowBusy()&&(!g_lastContinue||now-g_lastContinue>10000))
            result=error_window::RequestResume(ready,g_haveSaved);
    } else if(action==2)result=error_window::RequestDismissConnectionLost();
    status->savedGame=g_haveSaved;
    error_window::Status(status);
    status->menuReady=ready&&!status->errorVisible&&!status->errorResponsePending;
    status->busy=Busy();
    return result;
}

void SetEnabled(bool enabled)
{
    g_enabled = enabled;
    error_window::SetEnabled(enabled);
}

bool Init()
{
    LoadSettings();
    size_t labelLen;
    const char* label = lang::Label(&labelLen); // English until the menu's first frame
    g_continueText = {label, labelLen, Fnv1a64(label, labelLen)};

    // Every game value Continue uses, found in this build (layout_table.cpp); a feature whose values are missing is off.
    {
        layout::Table table(ImageSource(), "Continue");
        cont_layout::Resolve(table);
        table.Report();
    }
    if (!C.menu || !(C.join || C.world)) {
        Log("inactive: Continue's menu entry or both ways to resume are not found in this game version");
        return false;
    }
    uint8_t *entry = C.menuEntry, *playCall = C.playCall, *command = C.pregameCommand;
    g_globalSlot = C.g;
    g_pushText = reinterpret_cast<PushTextFn>(C.pushText);
    g_closeBrowser = reinterpret_cast<CloseBrowserFn>(C.closeBrowser);
    g_joinServer = reinterpret_cast<JoinServerFn>(C.joinServer);
    uint8_t* startWorld = C.world ? C.startWorld : nullptr;
    Log("pregame commands from the game's handler: select 0x%02x, start 0x%02x/0x%02x, join 0x%02x, close 0x%02x, text 0x%02x%s%s",
        C.cmdSelectWorld, C.cmdStartWorld, C.cmdLoadWorld, C.cmdJoin, C.cmdCloseBrowser, C.cmdText,
        C.join ? "" : " (rejoining a server off)", C.world ? "" : " (restarting your world off)");
    // Another mod may have pointed the PLAY call at its own stub already (it then calls the
    // menu entry itself); the hook below calls on through it.
    // Under the Greeneye Loader the call as it was before the loader's redirect (a reload sees
    // its own earlier redirect there otherwise).
    const GreeneyeHost* host = greeneye::Host(); // Greeneye Loader API 2: the loader owns it
    void* callTarget = nullptr;
    if (host) {
        uint8_t call[5];
        host->read(playCall, call, sizeof(call));
        int32_t rel;
        memcpy(&rel, call + 1, 4);
        callTarget = call[0] == 0xE8 ? playCall + 5 + rel : nullptr;
    } else {
        callTarget = jumppatch::CallTarget(playCall);
    }
    if (callTarget != entry)
        Log("PLAY calls %p, not the menu entry %p: another mod's hook, chained", callTarget, static_cast<void*>(entry));
    g_entry = reinterpret_cast<MenuEntryFn>(entry);

    void* playHook = reinterpret_cast<void*>(&PlayEntryHook);
    g_playNext = reinterpret_cast<MenuEntryFn>(host ? host->redirectCall(playCall, playHook)
                                                    : jumppatch::RedirectCall(playCall, playHook));
    // PregameCommand: two "mov [rsp+x], reg", push rbp; push rdi; push r13 (14 bytes).
    g_originalCommand = reinterpret_cast<PregameCommandFn>(InstallHook(command, reinterpret_cast<void*>(&PregameCommandHook), 14));
    if (!g_playNext || !g_originalCommand || (startWorld && !HookStartWorld(startWorld))) {
        Log("hooks: could not patch the game");
        return false;
    }
    // The line under Continue is optional: without it it is just left out.
    g_beginLabel = C.line ? reinterpret_cast<BeginLabelFn>(C.beginLabel) : nullptr;
    g_endLabel = reinterpret_cast<EndLabelFn>(C.endLabel);
    if (!g_beginLabel)
        Log("the line under Continue is off in this game version");
    HookPlaySelection();
    error_window::Init(g_globalSlot); // optional, fail closed if native signatures differ
    lang::Init(); // optional: without the game's text lookup, Continue's own texts
    storage::Saved saved;
    g_haveSaved = storage::Load(saved);
    if (g_haveSaved)
        SetSaved(saved);
    storage::Wipe(saved);
    Log("ready: Continue above PLAY (%s)", g_haveSaved ? (saved.kind == storage::Kind::World ? "your world saved" : "last server saved")
                                                        : "greyed out until you start or join a game");
    return true;
}

} // namespace menu
