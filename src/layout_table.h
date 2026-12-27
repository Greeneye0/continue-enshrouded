#pragma once
// Continue's game layout: every game value it depends on, found in the running build by layout::Table (layout.h;
// tools/patchsim/DESIGN.md). The same Resolve runs in the game (any host: Greeneye Loader, the xinput1_4 proxy or the
// Shroudtopia plugin) and in the offline replay (tools/patchsim/replay). A value that is not found is missing, never
// a stale number: the features that need it switch off.
//
// The UI command numbers are not constants here: each is the one case of the game's own pregame command handler whose
// code has that command's shape (common/ui_commands.h kPregameShapes). 2026-12-01 renumbered them (+4, not in one
// block) and a stale number deleted a world; reading them from the handler follows any renumbering.
#include "layout.h"

namespace cont_layout {

struct Layout {
    // ---- the main menu entry ----
    uint8_t *menuEntry, *playCall, *playTarget;
    void** g;                    // &G
    uint64_t pregameUi, bundle;  // G + 0xd0: the pregame UI state; G + 0xc8: keen::FbUiBundle
    uint64_t smallText;          // the bundle's default text style
    uint8_t *beginLabel, *endLabel;

    // ---- the pregame commands ----
    uint8_t *pregameCommand, *pushText, *closeBrowser, *joinServer, *startWorld, *dispatch;
    uint8_t cmdPassword, cmdCloseBrowser, cmdJoin, cmdText, cmdStartWorld, cmdLoadWorld, cmdSelectWorld, cmdListWorlds;
    uint64_t queue;                                       // pregame UI -> command queue
    uint64_t queueData, queueCount, queueCapacity, queueArena, queueUsed;
    uint64_t textLength;                                  // the text command's u16 length (+0x402)
    uint64_t startOption, startingFlag;                   // in the pregame UI
    uint64_t startOptionArg;                              // StartWorld's argument: the option byte

    // ---- the session mode a hosted start uses (session_mode.h) ----
    uint64_t settingsBlock, settingsCount; // in the pregame UI: its copy of the settings, and whether there is one
    uint64_t sessionMode;                  // settings block -> hosting.selectedSessionMode
    uint8_t cmdApplySettings;              // saves the UI's copy of the settings, as the Session Mode screen does

    // ---- the Play Selection tile ----
    uint8_t *joinSize, *row, *tile, *texts, *size, *gap, *focus;
    uint64_t tilePicture, tileSize, loreIntro;

    // ---- the game's words ----
    uint8_t* locaText;
    uint64_t locaLegendary, locaContinue, locaMyWorld, locaOffline, locaPlayerHosted;

    // ---- connection-lost recovery ----
    uint8_t *errorDraw, *errorRespond;
    uint64_t errState, errPending, errResponse, errVisible, errDesc; // G -> error state; its fields; the descriptor

    // ---- features ----
    bool menu, line, join, world, hosting, tile_, focus_, words, recovery;
};

extern Layout C;

void Resolve(layout::Table& t);

} // namespace cont_layout
