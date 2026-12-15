// Continue's texts in the game's language (build 1269579). Built with /utf-8: the literals are
// UTF-8, as the game's UI text is. Only ASCII punctuation, which every game font has.
//
// The game's localized texts: *(G + 200) (the UI assets) + 0x10 is FbUiLocaLinks, a tree of
// 16-byte text keys; a key's text is 1412xxxxx LocaText(&out, fnv1a32(key)). The lookup reads
// a pointer that is only set while the UI is built, so it is called from the menu's frame.
// Offsets from the game's reflection data (FbUiLocaLinks members):
//   + 0x40 rpgTerms, its rarityLegendary at + 0x1dd0   -> assets + 0x1e20 ("Legendary")
//   + 0x20c0 uiActions, its continueAction at + 0x8b0  -> assets + 0x2980 ("Continue")
//   + 0x54b0 menuStrings, its pregame texts: mainMenuPlay -> assets + 0x5f90 ("Play"),
//            myWorld 0x6670 ("My World"), offlineGame 0x67f0 ("Offline"),
//            playerHostedLabel 0x65d0 ("Player hosted") (build 26320373: +0x90 from 26083076)
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include "lang.h"
#include "log.h"
#include "scan.h"
#include "layout_table.h"
#include "common/greeneye.h"

namespace lang {
namespace {

enum Lang : int {
    English, German, French, Italian, Spanish, Brazilian, Polish, Russian, Ukrainian, Turkish,
    Japanese, Korean, SChinese, TChinese, Thai, LangCount
};

const char* const kNames[LangCount] = {
    "English", "German", "French", "Italian", "Spanish", "Portuguese (Brazil)", "Polish", "Russian", "Ukrainian",
    "Turkish", "Japanese", "Korean", "Simplified Chinese", "Traditional Chinese", "Thai",
};

// Steam's language codes, also what Language= takes.
const char* const kCodes[LangCount] = {
    "english", "german", "french", "italian", "spanish", "brazilian", "polish", "russian", "ukrainian", "turkish",
    "japanese", "koreana", "schinese", "tchinese", "thai",
};

// clang-format off
const char* const kTable[Count][LangCount] = {
    // Continue (the label when the game's own text is not used)
    {"Continue", "Fortsetzen", "Continuer", "Continua", "Continuar", "Continuar", "Kontynuuj", "Продолжить",
     "Продовжити", "Devam et", "続ける", "계속하기", "继续", "繼續", "เล่นต่อ"},
    // WorldOffline
    {"Your world, offline", "Deine Welt, offline", "Votre monde, hors ligne", "Il tuo mondo, offline",
     "Tu mundo, sin conexión", "Seu mundo, offline", "Twój świat, offline", "Ваш мир, офлайн", "Ваш світ, офлайн",
     "Dünyan, çevrimdışı", "自分のワールド (オフライン)", "내 월드, 오프라인", "你的世界 (离线)", "你的世界 (離線)",
     "โลกของคุณ, ออฟไลน์"},
    // WorldOnline
    {"Your world, hosted online", "Deine Welt, online gehostet", "Votre monde, hébergé en ligne",
     "Il tuo mondo, ospitato online", "Tu mundo, alojado en línea", "Seu mundo, hospedado online",
     "Twój świat, hostowany online", "Ваш мир, вы хост онлайн", "Ваш світ, ви хост онлайн",
     "Dünyan, çevrimiçi barındırılıyor", "自分のワールド (オンラインでホスト)", "내 월드, 온라인 호스팅",
     "你的世界 (在线主持)", "你的世界 (線上主持)", "โลกของคุณ, โฮสต์ออนไลน์"},
    // SteamServer
    {"Steam server", "Steam-Server", "Serveur Steam", "Server Steam", "Servidor de Steam", "Servidor Steam",
     "Serwer Steam", "Сервер Steam", "Сервер Steam", "Steam sunucusu", "Steamサーバー", "Steam 서버",
     "Steam 服务器", "Steam 伺服器", "เซิร์ฟเวอร์ Steam"},
};
// clang-format on

struct Text {
    const char* utf8;
    size_t len;
    uint64_t hash;
};
using LocaTextFn = Text* (*)(Text* out, uint32_t key);

// The text keys' places in the UI bundle, read by name from the game's own type tables (layout_table.cpp; a patch moves
// them: on 2026-12-01 "Continue" landed on "Next"). With any missing, Continue's own texts.
size_t kLocaLegendary, kLocaContinue, kLocaMyWorld, kLocaOffline, kLocaPlayerHosted;
constexpr ULONGLONG kCheckEveryMs = 2000;

LocaTextFn g_locaText = nullptr;
Lang g_lang = English;
bool g_forced = false;     // Language= in continue.ini
bool g_decided = false;
std::string g_how;         // what the language was told by, for the log
std::string g_label;       // the game's "Continue", empty: T(Continue)
std::string g_worldOffline, g_worldOnline; // the game's "My World  ·  Offline" / "... Player hosted"
uint32_t g_generation = 1;
ULONGLONG g_lastCheck = 0;

uint32_t Fnv1a32(const uint8_t* p, size_t n)
{
    uint32_t h = 0x811c9dc5u;
    for (size_t i = 0; i < n; ++i)
        h = (h ^ p[i]) * 0x1000193u;
    return h;
}

// The game's text for the key at assets + offset; false when there is none.
bool RawLoca(void* g, size_t offset, Text* out)
{
    if (!g_locaText || !g)
        return false;
    __try {
        auto* assets = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(g) + cont_layout::C.bundle);
        if (!assets)
            return false;
        *out = {"", 0, 0xcbf29ce484222325ull};
        g_locaText(out, Fnv1a32(assets + offset, 16));
        return out->utf8 && out->len && out->len <= 256;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_locaText = nullptr;
        Log("language: could not read the game's texts; Continue's own from now on");
        return false;
    }
}

std::string Loca(void* g, size_t offset)
{
    Text t;
    return RawLoca(g, offset, &t) ? std::string(t.utf8, t.len) : std::string();
}

bool CodeToLang(const char* code, Lang& out)
{
    char lower[32] = {};
    for (size_t i = 0; i + 1 < sizeof(lower) && code[i]; ++i)
        lower[i] = (code[i] >= 'A' && code[i] <= 'Z') ? static_cast<char>(code[i] - 'A' + 'a') : code[i];
    for (int i = 0; i < LangCount; ++i) {
        if (strcmp(lower, kCodes[i]) == 0) {
            out = static_cast<Lang>(i);
            return true;
        }
    }
    // Names people may type, and Steam languages the game has no text for.
    static const struct { const char* code; Lang lang; } kAliases[] = {
        {"korean", Korean}, {"portuguese", Brazilian}, {"latam", Spanish}, {"chinese", SChinese},
    };
    for (const auto& a : kAliases) {
        if (strcmp(lower, a.code) == 0) {
            out = a.lang;
            return true;
        }
    }
    return false;
}

using SteamAppsFn = void* (*)();
using GameLanguageFn = const char* (*)(void* apps);

// Steam's language for the game; null while Steam is not up.
const char* SteamLanguage()
{
    HMODULE steam = GetModuleHandleW(L"steam_api64.dll");
    if (!steam)
        return nullptr;
    auto apps = reinterpret_cast<SteamAppsFn>(GetProcAddress(steam, "SteamAPI_SteamApps_v009"));
    if (!apps)
        apps = reinterpret_cast<SteamAppsFn>(GetProcAddress(steam, "SteamAPI_SteamApps_v008"));
    auto language = reinterpret_cast<GameLanguageFn>(GetProcAddress(steam, "SteamAPI_ISteamApps_GetCurrentGameLanguage"));
    if (!apps || !language)
        return nullptr;
    void* a = apps();
    return a ? language(a) : nullptr;
}

uint32_t NextCodepoint(const unsigned char*& p, const unsigned char* end)
{
    uint32_t c = *p++;
    if (c < 0x80)
        return c;
    int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    c &= extra == 3 ? 0x07 : extra == 2 ? 0x0f : 0x1f;
    while (extra-- > 0 && p < end && (*p & 0xc0) == 0x80)
        c = (c << 6) | (*p++ & 0x3f);
    return c;
}

bool StartsWith(const std::string& s, const char* prefix)
{
    size_t n = strlen(prefix);
    if (s.size() < n)
        return false;
    for (size_t i = 0; i < n; ++i) {
        char a = s[i];
        if (a >= 'A' && a <= 'Z')
            a = static_cast<char>(a - 'A' + 'a');
        if (a != prefix[i])
            return false;
    }
    return true;
}

// The language of the game's word for "Legendary".
bool FromLegendary(const std::string& s, Lang& out)
{
    bool cyrillic = false, ru = false, uk = false, kana = false, hangul = false, thai = false, han = false;
    bool hans = false, hant = false;
    auto* p = reinterpret_cast<const unsigned char*>(s.data());
    auto* end = p + s.size();
    while (p < end) {
        uint32_t c = NextCodepoint(p, end);
        if (c >= 0x0400 && c <= 0x04ff) {
            cyrillic = true;
            ru |= c == 0x044b || c == 0x042b || c == 0x0451 || c == 0x044d || c == 0x044a; // ы Ы ё э ъ
            uk |= c == 0x0456 || c == 0x0406 || c == 0x0457 || c == 0x0454 || c == 0x0491; // і І ї є ґ
        }
        kana |= c >= 0x3040 && c <= 0x30ff;
        hangul |= c >= 0xac00 && c <= 0xd7a3;
        thai |= c >= 0x0e00 && c <= 0x0e7f;
        han |= c >= 0x4e00 && c <= 0x9fff;
        hans |= c == 0x4f20 || c == 0x8bf4; // 传 说
        hant |= c == 0x50b3 || c == 0x8aaa; // 傳 說
        if (c == 0x4f1d) // 伝
            kana = true;
    }
    if (thai)
        out = Thai;
    else if (hangul)
        out = Korean;
    else if (kana)
        out = Japanese;
    else if (han)
        out = hant && !hans ? TChinese : SChinese;
    else if (cyrillic)
        out = (uk && !ru) || s.find(reinterpret_cast<const char*>(u8"Легендарн.")) != std::string::npos ? Ukrainian : Russian; // the game: ru "Легенд.", uk "Легендарн."
    else if (StartsWith(s, "legendary"))
        out = English;
    else if (StartsWith(s, "legendär") || StartsWith(s, "legendÄr"))
        out = German;
    else if (StartsWith(s, "légend") || StartsWith(s, "lÉgend"))
        out = French;
    else if (StartsWith(s, "leggend"))
        out = Italian;
    else if (StartsWith(s, "legendari"))
        out = Spanish;
    else if (StartsWith(s, "lend"))
        out = Brazilian;
    else if (StartsWith(s, "legendarn"))
        out = Polish;
    else if (StartsWith(s, "efsane"))
        out = Turkish;
    else
        return false;
    return true;
}

void Set(Lang lang, const std::string& how)
{
    if (g_decided && lang == g_lang)
        return;
    g_lang = lang;
    g_how = how;
    g_decided = true;
    ++g_generation;
    Log("language: %s (%s)", kNames[lang], how.c_str());
}

} // namespace

bool Init()
{
    const auto& C = cont_layout::C;
    kLocaLegendary = C.locaLegendary, kLocaContinue = C.locaContinue, kLocaMyWorld = C.locaMyWorld;
    kLocaOffline = C.locaOffline, kLocaPlayerHosted = C.locaPlayerHosted;
    char setting[32] = {};
    GetPrivateProfileStringA("General", "Language", "auto", setting, sizeof(setting), greeneye::DataPath("continue.ini"));
    Lang forced;
    if (_stricmp(setting, "auto") != 0 && CodeToLang(setting, forced)) {
        g_forced = true;
        Set(forced, "Language= in continue.ini");
    } else if (_stricmp(setting, "auto") != 0) {
        Log("language: Language=%s in continue.ini is not a language; following the game", setting);
    }
    // Creative Mode hooks the text lookup; Continue only calls it (through that hook, as the
    // game does), so it is also found by the code after its first 18 bytes.
    g_locaText = reinterpret_cast<LocaTextFn>(C.locaText);
    if (!g_locaText && C.bundle && kLocaLegendary && kLocaContinue && kLocaMyWorld && kLocaOffline && kLocaPlayerHosted) {
        uint8_t* after = FindUnique("48 8D AC 24 F0 F8 FF FF 48 81 EC 10 08 00 00 4C 8B F1 48 C7 85 F0 00 00 00 40 00 00 00");
        if (after && IsHookPatch(after - 18))
            g_locaText = reinterpret_cast<LocaTextFn>(after - 18);
    }
    if (!C.bundle || !kLocaLegendary || !kLocaContinue || !kLocaMyWorld || !kLocaOffline || !kLocaPlayerHosted)
        g_locaText = nullptr;
    if (!g_locaText)
        Log("language: the game's words are off in this game version (Continue's own texts, language from Steam)");
    return g_locaText != nullptr;
}

void Update(void* g)
{
    ULONGLONG now = GetTickCount64();
    if (g_decided && now - g_lastCheck < kCheckEveryMs)
        return;
    g_lastCheck = now;
    if (!g_forced) {
        std::string legendary = Loca(g, kLocaLegendary);
        Lang lang;
        if (!legendary.empty() && FromLegendary(legendary, lang)) {
            Set(lang, "the game's \"Legendary\": " + legendary);
        } else if (const char* steam = SteamLanguage()) {
            Set(CodeToLang(steam, lang) ? lang : English,
                std::string(legendary.empty() ? "no game text" : "game text \"" + legendary + "\" not recognised") +
                    "; Steam's language: " + steam);
        } else if (!legendary.empty()) {
            Set(English, "game text \"" + legendary + "\" not recognised, no Steam language");
        }
        // else: neither yet, ask again next time (English meanwhile)
    }
    std::string label, offline, online;
    if (!g_forced) {
        label = Loca(g, kLocaContinue);
        std::string world = Loca(g, kLocaMyWorld), off = Loca(g, kLocaOffline), hosted = Loca(g, kLocaPlayerHosted);
        constexpr char kDot[] = "  \xC2\xB7  "; // middle dot (UTF-8), as between a server's name and address
        if (!world.empty() && !off.empty() && !hosted.empty()) {
            offline = world + kDot + off;
            online = world + kDot + hosted;
        }
    }
    if (label != g_label || offline != g_worldOffline || online != g_worldOnline) {
        g_label = label;
        g_worldOffline = offline;
        g_worldOnline = online;
        ++g_generation;
        if (!label.empty())
            Log("language: the game's own texts: \"%s\", \"%s\", \"%s\"", label.c_str(), offline.c_str(), online.c_str());
    }
}

const char* Where(Str s)
{
    if (s == WorldOffline && !g_worldOffline.empty())
        return g_worldOffline.c_str();
    if (s == WorldOnline && !g_worldOnline.empty())
        return g_worldOnline.c_str();
    return T(s);
}

const char* T(Str s)
{
    const char* text = (s >= 0 && s < Count) ? kTable[s][g_lang] : "";
    return text && *text ? text : kTable[s][English];
}

const char* Label(size_t* len)
{
    const char* text = g_label.empty() ? T(Continue) : g_label.c_str();
    *len = g_label.empty() ? strlen(text) : g_label.size();
    return text;
}

uint32_t Generation()
{
    return g_generation;
}

const char* Name()
{
    return kNames[g_lang];
}

} // namespace lang
