// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: Extends the engine's radio station roster so custom stations are real stations.
// File Version: 1.2.0
// Credits: RED4ext by WopsS. AudioXL by DigitalVixen for the plugin shape.
// ======================================================================================
//
// A radio station needs three things and this plugin supplies the first:
//
//   identity    its CName in the engine's station roster - a fixed 14-slot array, extended here
//   membership  its name in audioRadioStationMetadataMap.radioStations - the redscript half
//   content     an audioRadioStationMetadata entry with tracks     - the redscript half
//
// A station that gains membership without identity kills every radio in the game, so the roster is
// patched at plugin load, long before any script runs.
//
// Addresses come from RED4ext's shipped symbol database by hash. The RVAs in the comments are game
// 2.31 and are there to be read, not used.

#include <Windows.h>
#include <RED4ext/RED4ext.hpp>

#include "Broadcast.hpp"
#include "Build.hpp"
#include "Diag.hpp"
#include "Eq.hpp"
#include "Presets.hpp"
#include "Mix.hpp"
#include "Startup.hpp"
#include "Cache.hpp"
#include "Channels.hpp"
#include "Clock.hpp"
#include "Duration.hpp"
#include "Folder.hpp"
#include "Manifest.hpp"
#include "Schedule.hpp"
#include "Segments.hpp"
#include "Text.hpp"
#include "Sites251.hpp"
#include "Turndown.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace
{
// --- addresses, by RED4ext hash ---------------------------------------------------------------
constexpr uint32_t kHashRoster      = 893652571;   // 0x3586d70, the 14-slot CName array
constexpr uint32_t kHashResolve     = 4164035396;  // 0x4fe73c,  name -> index, bound is an imm8
constexpr uint32_t kHashIndexToName = 2956468185;  // 0x6bafe0,  index -> name, bound is an imm8
constexpr uint32_t kHashVehicleSet  = 4148435735;  // 0x25fdea8, the vehicle receiver's set-station
constexpr uint32_t kHashNameTable   = 1433472801;  // 0x3586de0, a SECOND 14-slot CName array
constexpr uint32_t kHashNameReader  = 2735481579;  // 0x1c55420, one reader
constexpr uint32_t kHashNameReader2 = 131147224;   // 0x1cb3320, the OTHER reader - the Radioport's

// --- patch sites, as offsets from those function starts ----------------------------------------
constexpr size_t kResolveLeaOpcode = 0x0B;  // 4C 8D 05   lea r8, [rip+disp32]
constexpr size_t kResolveLeaDisp   = 0x0E;
constexpr size_t kResolveCmpOpcode = 0x1D;  // 83 F8 0E   cmp eax, 14
constexpr size_t kResolveCmpImm    = 0x1F;

constexpr size_t kIndexCmpOpcode = 0x03;  // 83 F8 0D   cmp eax, 13
constexpr size_t kIndexCmpImm    = 0x05;
constexpr size_t kIndexLeaOpcode = 0x0C;  // 48 8D 15   lea rdx, [rip+disp32]
constexpr size_t kIndexLeaDisp   = 0x0F;

constexpr size_t kVehicleCmpOpcode = 0x5E;  // 83 FF 0E   cmp edi, 14
constexpr size_t kVehicleCmpImm    = 0x60;

// **A fourth bound, in the receiver's turn-on path.** Switching a vehicle radio back on runs the
// receiver's enable routine, whose turn-on block has no hash of its own. It is found from the
// routine's `test dl, dl` and the rel32 jump after it (the build table says which jump, and whether
// the block is its target or its fall-through). At +0x29 into the block the stored station is
// compared with the vanilla count: a station at or past the bound is taken as "none chosen yet" and
// the receiver picks one of the vehicle's own at random. The bound is raised to the station total.
constexpr uint32_t kHashReceiverEnable = 1795889442;  // the receiver's enable/disable
constexpr size_t kOnCmpOpcode   = 0x29;  // 83 7F 0C imm8    cmp dword [rdi+0xc], count
constexpr size_t kOnCmpImm      = 0x2C;
constexpr uint8_t kTestDl[] = {0x84, 0xD2, 0x0F};
constexpr uint8_t kOnBlockStart[] = {0x4C, 0x8B, 0x01, 0x49, 0x8B, 0xC8};  // mov r8,[rcx]; mov rcx,r8
constexpr uint8_t kCmpRdi0c[] = {0x83, 0x7F, 0x0C};

// The same block's SECOND bound, after the random pick: the picked name is resolved, stored at
// `[rdi+0xc]` and compared with the vanilla count again, and at or past it the receiver stays off.
// A car whose own list names a custom station came up silent when the pick landed on it.
constexpr uint8_t kMovRdi0cEax[] = {0x89, 0x47, 0x0C};
constexpr uint8_t kJaeRel32[] = {0x0F, 0x83};

// **The hand-over from a traffic car.** `vehicle::Audio::InitializeAudioSystem` gives the radio
// system a callback taking an entity id and a station name, which sets that vehicle's receiver
// station: resolved through the roster, then compared with 14, and at or past it the station is
// dropped and the receiver later picks one of the car's own. A car taken from traffic on a custom
// station came up on a random vanilla one (#68).
constexpr uint32_t kHashTrafficHandover = 1585323804;  // 0xdc85dc
constexpr size_t kHandoverCall   = 0x47;  // E8 rel32         call name -> index (0x100 on a miss)
constexpr size_t kHandoverCmp    = 0x4E;  // 83 F8 0E         cmp eax, 14
constexpr size_t kHandoverCmpImm = 0x50;
constexpr size_t kHandoverJae    = 0x51;  // 73 rel8          jae drop
constexpr size_t kLookupMissAt   = 0x09;  // in the called lookup: 41 B9 00 01 00 00   mov r9d, 0x100

// **A car loaded from a save.** `vehicle::Audio::LoadFromPSData` reads the saved station NAME and,
// in a cold block reached through its `jne` at +0x110, resolves it and compares with 14 the same
// way, so a car saved on a custom station loaded on a random vanilla one.
constexpr uint32_t kHashVehicleLoad = 821564187;  // 0xdc8328, vehicle::Audio::LoadFromPSData
constexpr size_t kLoadJne       = 0x110;  // 0F 85 rel32      jne cold block
constexpr size_t kLoadJneNext   = 0x116;
constexpr size_t kLoadColdCmpRcx = 0x00;  // 48 3B 0D         cmp rcx, [rip+disp32]   the none station
constexpr size_t kLoadColdCall  = 0x0D;   // E8 rel32         call name -> index
constexpr size_t kLoadColdCmp   = 0x12;   // 83 F8 0E         cmp eax, 14
constexpr size_t kLoadColdCmpImm = 0x14;
constexpr size_t kLoadColdJae   = 0x15;   // 0F 83 rel32
constexpr uint8_t kJneRel32[] = {0x0F, 0x85};
constexpr uint8_t kCmpRcxRip[] = {0x48, 0x3B, 0x0D};
constexpr uint8_t kJaeRel8[] = {0x73};

// The vehicle receiver's NEXT-station step, from `+0x68` of the same function to the build's
// `stepTo`. It takes the current index through a dial-order table (a switch over the vanilla
// stations), adds one, reduces it modulo the vanilla count with a magic-number division, maps back
// through the inverse table and drops the id bias. A custom index gets a wrong answer from each table
// before the modulo is reached, so the operand cannot be widened and the block is DETOURED whole: a
// stub reads two tables of this plugin's own, holding every station in dial order, and the switch is
// consulted once at patch time for the vanilla stations' order.
constexpr size_t kVehicleStepFrom     = 0x68;  // 8B 4B 0C         mov ecx, [rbx+0xc]
constexpr size_t kVehicleStepToDial   = 0x6B;  // E8 rel32         call index -> dial position
constexpr size_t kVehicleStepInc      = 0x70;  // 8D 48 01         lea ecx, [rax+1]
constexpr size_t kVehicleStepMagic    = 0x73;  // B8 imm32         mov eax, magic

constexpr uint8_t kMovEcxRbx0c[] = {0x8B, 0x4B, 0x0C};
constexpr uint8_t kLeaEcxRax1[] = {0x8D, 0x48, 0x01};
constexpr uint8_t kLeaEdiRaxM8[] = {0x8D, 0x78, 0xF8};
constexpr uint8_t kMovRbx0cEdi[] = {0x89, 0x7B, 0x0C};
constexpr uint8_t kCallRel32[] = {0xE8};

// The station NAME table's reader, offsets from its own start. It takes the station index in edx
// and reduces it MODULO the vanilla count before the bounds check, so **the first slot past the
// vanilla stations wraps to 0 and a custom station reports Radio Vexelstrom's name**. From `+0x03`
// to the build's `nameDivTo` is the magic-number division, ending in `sub r8d, eax`; then
// `cmp r8d, imm8` and the `lea` naming the table.
//
// The division is REMOVED rather than retuned: r8d already holds the index from `+0x00`, and
// `index % count == index` for every vanilla index, so erasing it changes nothing for them.
constexpr size_t kNameMovR8   = 0x00;  // 44 8B C2   mov r8d, edx
constexpr size_t kNameDivFrom = 0x03;  // first byte of the division

constexpr uint8_t kMovR8Edx[] = {0x44, 0x8B, 0xC2};
constexpr uint8_t kSubR8Eax[] = {0x44, 0x2B, 0xC0};
constexpr uint8_t kCmpR8[] = {0x41, 0x83, 0xF8};

// The SECOND reader of the same name table. It is the Radioport's, it wraps the index the same way,
// and it reaches the table as `[r14 + rcx*8 + disp32]` with r14 holding the image base - not the
// `lea` form the first uses.
//
// **An `inc qword [rdi]` sits INSIDE the division**, at +0x62, so the block cannot be filled with
// nops in one run without deleting a live side effect. Two runs skip over it.
constexpr size_t kName2MovEax   = 0x5D;  // B8 imm32         mov eax, magic
constexpr size_t kName2Keep     = 0x62;  // 48 FF 07         inc qword [rdi]   a live side effect, kept
constexpr size_t kName2DivFrom  = 0x65;  // F7 E1            mul ecx

constexpr uint8_t kIncRdi[] = {0x48, 0xFF, 0x07};
constexpr uint8_t kMulEcx[] = {0xF7, 0xE1};
constexpr uint8_t kSubEcxEax[] = {0x2B, 0xC8};
constexpr uint8_t kCmpEcx[] = {0x83, 0xF9};
constexpr uint8_t kMovR14Rcx[] = {0x49, 0x8B, 0x9C, 0xCE};

constexpr uint8_t kLeaR8[]  = {0x4C, 0x8D, 0x05};
constexpr uint8_t kLeaRdx[] = {0x48, 0x8D, 0x15};
constexpr uint8_t kCmpEax[] = {0x83, 0xF8};
constexpr uint8_t kCmpEdi[] = {0x83, 0xFF};

constexpr int kMaxVanilla = 15;    // the most vanilla stations any supported build has
// Internal id 255 is the game's "no station": the resolver hands that id out for the game's "no station"
// name, and the name readers answer enum 247 with that name's label. Enum 247 is left empty, and the
// custom stations run on past it.
constexpr int32_t kNoStationEnum = 247;

// The ceiling is 500 station mods. The roster then ends below enum 528: enum 26, the first custom
// one, plus 500, the shard slot and the empty enum 247.
constexpr int kMaxStationMods = 500;
constexpr int kMaxStations = 26 + kMaxStationMods + 1 + 1;

// The selected build's vanilla station count. Before a build is selected, the lowest any supported
// build has, which is every station the game is sure to have.
int VanillaCount()
{
    return radioxl::g_build ? radioxl::g_build->vanillaCount : radioxl::kBuild25.vanillaCount;
}

// **Two internal ids past the vanilla stations belong to stations outside the roster.**
// `TryGetRadioStationChannel` gives `radio_station_police` an internal id the build table holds
// (enum + 8) and `radio_station_kurtz` internal id 33 (enum 25). Custom stations start past the
// highest of them, at enum 26, so none sits among the game's own; the slots between the vanilla
// stations and 26 are empty but for those two, which carry the vanilla names so name -> id and
// id -> name agree with the game. None of them is on a dial.
struct ReservedSlot
{
    int32_t enumValue;
    const char* name;
    const char* labelKey;
};
std::vector<ReservedSlot> Reserved()
{
    return {
        {radioxl::g_build ? radioxl::g_build->policeEnum : radioxl::kBuild25.policeEnum, "radio_station_police",
         "Gameplay-Devices-Radio-PoliceStation"},
        {25, "radio_station_kurtz", "Gameplay-Devices-Radio-NoneStation"},  // the game has no Kurtz label key
    };
}

std::vector<int32_t> g_enumOf;  // custom station -> ERadioStationList value
std::vector<int32_t> g_slotOf;  // ERadioStationList value -> custom station, -1 for vanilla or reserved
int32_t g_enumEnd = 14;         // one past the last custom station's enum value; set by AssignEnums

constexpr int32_t kFirstCustomEnum = 26;  // one past Kurtz

void AssignEnums(size_t aCount)
{
    g_enumOf.clear();
    int32_t e = kFirstCustomEnum;
    for (size_t i = 0; i < aCount; ++i)
    {
        if (e == kNoStationEnum)
        {
            ++e;
        }
        g_enumOf.push_back(e++);
    }
    g_enumEnd = aCount ? g_enumOf.back() + 1 : VanillaCount();
    g_slotOf.assign(static_cast<size_t>(g_enumEnd), -1);
    for (size_t i = 0; i < aCount; ++i)
    {
        g_slotOf[static_cast<size_t>(g_enumOf[i])] = static_cast<int32_t>(i);
    }
}

using radioxl::kDefaultGain;
using radioxl::Station;
using radioxl::Track;

// --- the dial ----------------------------------------------------------------------------------
// The order a receiver steps through stations is by FREQUENCY, the manifest's own field, and the
// game has no field for it: the fourteen's order is compiled into
// two switches for the vehicle and two script maps for everything else. The plugin builds one
// table of every station in that order and hands it to both. The fourteen's order comes from the
// game's own switch at patch time; their frequencies, which decide where a custom station is
// inserted, are these, indexed by ERadioStationList.
// A build with fewer vanilla stations reads only the first `VanillaCount()` entries.
constexpr float kVanillaFrequency[kMaxVanilla] = {
    89.3f,   // AGGRO_INDUSTRIAL   Radio Vexelstrom
    92.9f,   // ELECTRO_INDUSTRIAL Night FM
    101.9f,  // HIP_HOP            The Dirge
    103.5f,  // AGGRO_TECHNO       Radio PEBKAC
    88.9f,   // DOWNTEMPO          Pacific Dreams
    107.3f,  // ATTITUDE_ROCK      Morro Rock Radio
    98.7f,   // POP                Body Heat Radio
    106.9f,  // LATINO             30 Principales
    96.1f,   // METAL              Ritual FM
    95.2f,   // MINIMAL_TECHNO     Samizdat Radio
    91.9f,   // JAZZ               Royal Blue Radio
    89.7f,   // GROWL              Growl FM
    107.5f,  // DARK_STAR          Dark Star
    99.9f,   // IMPULSE_FM         Impulse
    102.0f,  // EDGE_RUNNERS       HKGN (2.5)
};

// Vanilla puts a LOCALIZATION KEY in the engine's name table and in every audioRadioTrack row, and
// the UI resolves it. So the framework mints a key per station and registers the text against it,
// rather than writing raw text where the game expects something to look up. The key is derived
// from the station name so the plugin and the redscript half agree on it without passing it.
//
// **A key resolves by STRING only under one of the game's three namespaces: `Gameplay-`, `UI-` or
// `Common-`.** The localization manager indexes a key's text through a case-folded path only when it
// starts with one of those (Cyberpunk2077.exe 2.31, the register-entry loop at 0x58ddf0); any other
// key is reachable by hash alone. The dashboard, a world device and `GetLocalizedText` ask by string,
// so the keys sit in the same namespace as the vanilla station keys they stand beside.
std::string StationKey(const std::string& aStation)
{
    return "Gameplay-Devices-Radio-RadioXL-" + aStation;
}

std::string TwoDigit(size_t aIndex)
{
    const size_t n = aIndex + 1;
    return (n < 10 ? "0" : "") + std::to_string(n);
}

// A track's event name is DERIVED, never written in the manifest. The manifest names an audio file
// and a title; the name AudioXL registers and the station posts is this, so the two cannot drift
// and a filename with a space or an accent in it never reaches an event name.
//
// **The name comes from the track's own file, never its position.** A player's per-song settings
// are stored under it, so adding, removing or reordering files must leave every other name alone.
std::string TrackEvent(const Station& aStation, size_t aIndex)
{
    return aStation.name + "_" + aStation.tracks[aIndex].id;
}

std::string TrackKey(const Station& aStation, size_t aIndex)
{
    return "Gameplay-Devices-Radio_tracks-RadioXL-" + aStation.name + "-" + aStation.tracks[aIndex].id;
}

// The name a track carried when names were positions, kept only so stored settings can be moved.
std::string LegacyTrackEvent(const Station& aStation, size_t aIndex)
{
    return aStation.name + "_" + aStation.tracks[aIndex].legacy;
}

std::vector<Station> g_stations;
bool g_patched = false;
uint8_t* g_receiverOn = nullptr;  // the receiver's turn-on block, found by the selected build's checks

const RED4ext::v1::Sdk* g_sdk = nullptr;
RED4ext::v1::PluginHandle g_handle = nullptr;

void Log(const std::string& aText)
{
    if (g_sdk && g_sdk->logger)
    {
        g_sdk->logger->Info(g_handle, aText.c_str());
    }
}

uintptr_t ResolveByHash(uint32_t aHash)
{
    using ResolveFn = uintptr_t (*)(uint32_t);
    static const ResolveFn resolve = []() -> ResolveFn
    {
        const HMODULE red4ext = GetModuleHandleW(L"RED4ext.dll");
        return red4ext ? reinterpret_cast<ResolveFn>(GetProcAddress(red4ext, "RED4ext_ResolveAddress"))
                       : nullptr;
    }();
    return resolve ? resolve(aHash) : 0;
}

// A localization entry with a primaryKey of 0 is not looked up by anything. The game resolves a
// key by its FNV1a32, so the framework supplies that rather than leaving the row unindexed.
uint32_t Fnv1a32(const std::string& aText)
{
    uint32_t hash = 2166136261u;
    for (unsigned char c : aText)
    {
        hash ^= c;
        hash *= 16777619u;
    }
    return hash;
}

uint64_t Fnv1a64(const std::string& aText)
{
    uint64_t hash = 0xcbf29ce484222325ull;
    for (unsigned char c : aText)
    {
        hash ^= c;
        hash *= 0x100000001b3ull;
    }
    return hash;
}

// FNV-1a 32 of the file's path relative to the manifest, with forward slashes and ASCII lower case,
// so the same file named two ways is one track. A stream is identified by its URL.
std::string TrackIdentity(const Track& aTrack)
{
    std::string source = aTrack.url.empty() ? aTrack.file : aTrack.url;
    for (char& c : source)
    {
        if (c == '\\')
        {
            c = '/';
        }
        else if (c >= 'A' && c <= 'Z')
        {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    char hex[9];
    std::snprintf(hex, sizeof(hex), "%08x", Fnv1a32(source));
    return hex;
}

std::string Clock(double aSeconds)
{
    const int whole = static_cast<int>(aSeconds + 0.5);
    return std::to_string(whole / 60) + "m" + (whole % 60 < 10 ? "0" : "") + std::to_string(whole % 60) + "s";
}

// A path's UTF-8 text as a plain string. C++20 makes u8string() a char8_t string.
std::string Utf8(const std::filesystem::path& aPath)
{
    const auto u8 = aPath.u8string();
    return std::string(u8.begin(), u8.end());
}

std::string Hex(uintptr_t aValue)
{
    char buf[32];
    std::snprintf(buf, sizeof(buf), "0x%llx", static_cast<unsigned long long>(aValue));
    return buf;
}

std::filesystem::path PluginDirectory()
{
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&PluginDirectory), &self))
    {
        return {};
    }
    wchar_t path[MAX_PATH]{};
    if (!GetModuleFileNameW(self, path, MAX_PATH))
    {
        return {};
    }
    return std::filesystem::path(path).parent_path();
}

// Every mod drops its own folder, so nothing is shared and nothing can collide.
//   red4ext/plugins/RadioXL/stations/<ModName>/station.json

// Every file under a station's folder, as paths relative to it with forward slashes.
std::vector<std::string> ListFolder(const std::filesystem::path& aFolder)
{
    std::vector<std::string> files;
    std::error_code ec;
    for (auto it = std::filesystem::recursive_directory_iterator(aFolder, ec);
         !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec))
    {
        if (it->is_regular_file(ec))
        {
            const auto relative = it->path().lexically_relative(aFolder).generic_u8string();
            files.emplace_back(relative.begin(), relative.end());
        }
    }
    return files;
}

// A station with "addUnlistedFiles": true has its `tracks` brought in step with its folder, and
// station.json is written IN PLACE: under MO2 a new file lands in Overwrite and would shadow the
// mod's own manifest, where an existing file written in place stays in its mod. Nothing is written
// unless the new text reads back as a valid manifest.
void SyncStationFolder(const std::filesystem::path& aFolder, const std::filesystem::path& aFile,
                       const std::string& aSource, std::string& aText)
{
    if (aText.find("addUnlistedFiles") == std::string::npos)
    {
        return;
    }
    const auto sync = radioxl::SyncFolder(aText, ListFolder(aFolder));
    if (!sync.changed)
    {
        return;
    }
    Station check;
    if (!radioxl::ReadManifest(sync.text, aSource + "/station.json", check, [](const std::string&) {}))
    {
        Log(aSource + ": the track list built from the folder does not read back as a manifest - station.json left as it was");
        return;
    }
    std::ofstream out(aFile, std::ios::binary | std::ios::trunc);
    if (!out || !(out << sync.text))
    {
        Log(aSource + ": station.json could not be written - the folder's changes apply to this launch only");
    }
    for (const auto& path : sync.added)
    {
        Log(aSource + ": added '" + path + "' from the station folder - open the station in the builder to level it");
    }
    for (const auto& path : sync.removed)
    {
        Log(aSource + ": '" + path + "' is no longer in the station folder - removed from station.json");
    }
    aText = sync.text;
}

// AudioXL 0.11.1 and later play a 24-bit WAV. Each AudioXL release ships a version-marker script and keeps
// the older ones, so the 0.11.1 marker is there on every later version too. The plugin sits at
// red4ext/plugins/RadioXL, three folders below the game's root.
bool AudioXLTakes24Bit()
{
    std::error_code ec;
    const auto marker = PluginDirectory().parent_path().parent_path().parent_path() / "r6" / "scripts" / "AudioXL" /
                        "AudioXL_Api0_11_1.reds";
    return std::filesystem::exists(marker, ec);
}

void LoadManifests()
{
    radioxl::presets::Load(PluginDirectory() / "presets", [](const std::string& aLine) { Log(aLine); });
    const bool take24 = AudioXLTakes24Bit();
    Log(take24 ? "AudioXL 0.11.1 or later: 24-bit WAV tracks are taken"
               : "AudioXL older than 0.11.1, or not found: 24-bit WAV tracks are dropped");
    const auto root = PluginDirectory() / "stations";
    std::error_code ec;
    if (!std::filesystem::is_directory(root, ec))
    {
        Log("no stations directory - nothing to register");
        return;
    }
    radioxl::LengthCache cache;
    cache.Load(PluginDirectory() / "cache.json");

    for (const auto& entry : std::filesystem::directory_iterator(root, ec))
    {
        if (!entry.is_directory())
        {
            continue;
        }
        const auto file = entry.path() / "station.json";
        if (!std::filesystem::exists(file, ec))
        {
            continue;
        }

        Station station;
        station.source = Utf8(entry.path().filename());
        // Kept as UTF-8. A manifest is UTF-8 and a track file may carry any script in its name, and
        // std::filesystem::path(std::string) on Windows reads the system code page, not UTF-8.
        station.folder = Utf8(entry.path());
        const std::string where = station.source + "/station.json";

        std::ifstream in(file, std::ios::binary);
        if (!in)
        {
            Log(where + ": cannot be opened - skipped");
            continue;
        }
        std::stringstream buffer;
        buffer << in.rdbuf();
        in.close();
        std::string text = buffer.str();
        SyncStationFolder(entry.path(), file, station.source, text);

        // Every fault is logged as <Mod>/station.json:<line>: <what>, and a manifest with one is
        // skipped whole. A station loaded with a field missing looks like a bug somewhere else.
        if (!radioxl::ReadManifest(text, where, station, [](const std::string& aLine) { Log(aLine); }))
        {
            Log(where + ": skipped");
            continue;
        }
        // Each file's length, from its headers. The engine reads the event table while it boots,
        // before any audio framework has decoded a file, so this is the only source ready in time.
        // A track with no readable length is dropped: a zero in that table is what makes a station
        // pick a track at random instead of running on the clock.
        double total = 0.0;
        for (auto it = station.tracks.begin(); it != station.tracks.end();)
        {
            if (!it->url.empty())
            {
                Log(station.source + ": '" + station.name + "' streams " + it->url +
                    " - AudioXL plays it only when AudioXL.ini allows http and that host");
                total += it->duration;
                ++it;
                continue;
            }
            const auto path = std::filesystem::u8path(station.folder) / std::filesystem::u8path(it->file);
            const std::string lower = radioxl::NormalisePath(it->file);
            const bool wav = lower.size() > 4 && lower.compare(lower.size() - 4, 4, ".wav") == 0;
            if (wav && std::filesystem::exists(path, ec))
            {
                const std::string why = radioxl::WavRefusal(path, take24);
                if (!why.empty())
                {
                    Log(station.source + ": '" + it->file + "' is a WAV AudioXL will not play (" + why +
                        ") - dropped; export it as 16-bit PCM");
                    it = station.tracks.erase(it);
                    continue;
                }
            }
            it->duration = cache.Length(station.source + "/" + radioxl::NormalisePath(it->file), path,
                                        [](const std::filesystem::path& aPath) { return radioxl::AudioDuration(aPath); });
            if (it->duration <= 0.0f)
            {
                Log(station.source + ": '" + it->file +
                    "' has no readable length (missing, or not WAV/MP3/OGG/FLAC) - dropped");
                it = station.tracks.erase(it);
                continue;
            }
            total += it->duration;
            ++it;
        }

        // The legacy position counts the tracks that survived the length check, as older versions
        // numbered them; a track refused for a colliding identity below still holds its number.
        for (size_t i = 0; i < station.tracks.size(); ++i)
        {
            station.tracks[i].legacy = TwoDigit(i);
            station.tracks[i].id = TrackIdentity(station.tracks[i]);
        }
        for (auto it = station.tracks.begin(); it != station.tracks.end();)
        {
            const bool taken = std::any_of(station.tracks.begin(), it,
                                           [&](const Track& aEarlier) { return aEarlier.id == it->id; });
            if (taken)
            {
                Log(station.source + ": '" + (it->url.empty() ? it->file : it->url) +
                    "' names the same file as an earlier track, or one whose identity collides with it - dropped");
                it = station.tracks.erase(it);
                continue;
            }
            ++it;
        }

        if (station.tracks.empty())
        {
            Log(station.source + ": station '" + station.name +
                "' lists no usable tracks - each needs a \"file\" with a readable length - skipped");
            continue;
        }

        bool duplicate = false;
        for (const auto& known : g_stations)
        {
            if (known.name == station.name)
            {
                Log(station.source + ": station '" + station.name + "' is already registered by " +
                    known.source + " - skipped");
                duplicate = true;
                break;
            }
        }
        if (!duplicate)
        {
            Log(station.source + ": '" + station.name + "' with " +
                std::to_string(station.tracks.size()) + " track(s), " + Clock(total) + ", '" +
                radioxl::Label(station) + "'" +
                (station.displayName.empty() ? " (NO displayName - the CName stands in)" : ""));
            g_stations.push_back(std::move(station));
        }
    }
    cache.Save();
    if (cache.Hits() > 0)
    {
        Log(std::to_string(cache.Hits()) + " track length(s) taken from cache.json, unchanged since they were read");
    }
}

// The shard slot: one station the framework always registers, after every manifest, whose track
// list script replaces with the slotted shard's songs. It has no frequency, so it sits last on the
// dial and its label is the name alone. Its songs are other stations' events, vanilla and custom,
// already registered by those stations, so it brings no files and no event rows of its own.
constexpr const char* kShardStation = "radio_station_radioxl_shard";

void AddShardSlot()
{
    Station shard;
    shard.name = kShardStation;
    shard.displayName = "Shard";
    shard.showFrequency = false;
    shard.frequency = -1.0f;
    shard.source = "RadioXL (built in)";
    shard.shard = true;
    g_stations.push_back(std::move(shard));
    Log("shard slot: '" + std::string(kShardStation) + "', last on the dial");
}

std::vector<int32_t> g_dial;      // dial position -> ERadioStationList value
std::vector<int32_t> g_position;  // ERadioStationList value -> dial position

// Every station in dial order. The vanilla stations come first in the order the game's own switch
// gives them; each custom station is then inserted before the first station whose frequency is
// above its own, so a 93.7 lands between 92.9 and 95.2. Two stations on one frequency keep slot
// order, the vanilla one first, and the tie is logged.
// A build with no such switch passes null, and the vanilla stations are ordered by their frequencies.
using DialSwitch = uint32_t (*)(uint32_t);

void BuildDial(DialSwitch aIndexToDial)
{
    const int vanilla = VanillaCount();
    std::vector<int32_t> order(vanilla, -1);
    bool permutation = aIndexToDial != nullptr;
    for (int32_t i = 0; i < vanilla && permutation; ++i)
    {
        const uint32_t p = aIndexToDial(static_cast<uint32_t>(i));
        if (p >= static_cast<uint32_t>(vanilla) || order[p] != -1)
        {
            permutation = false;
        }
        else
        {
            order[p] = i;
        }
    }
    if (!permutation)
    {
        if (aIndexToDial)
        {
            Log("the game's dial switch is not a permutation of " + std::to_string(vanilla) +
                " - the vanilla stations are ordered by the frequency table instead");
        }
        for (int32_t i = 0; i < vanilla; ++i)
        {
            order[i] = i;
        }
        std::stable_sort(order.begin(), order.end(),
                         [](int32_t a, int32_t b) { return kVanillaFrequency[a] < kVanillaFrequency[b]; });
    }

    auto frequencyOf = [vanilla](int32_t aStation)
    {
        return aStation < vanilla ? kVanillaFrequency[aStation] : g_stations[g_slotOf[aStation]].frequency;
    };
    auto nameOf = [vanilla](int32_t aStation) -> std::string
    {
        return aStation < vanilla ? "vanilla station " + std::to_string(aStation) : g_stations[g_slotOf[aStation]].name;
    };

    std::vector<int32_t> customs(g_enumOf.begin(), g_enumOf.end());
    std::stable_sort(customs.begin(), customs.end(),
                     [&](int32_t a, int32_t b) { return frequencyOf(a) < frequencyOf(b); });

    int32_t shard = -1;
    std::vector<int32_t> shardsOnly;
    for (const int32_t station : customs)
    {
        // A shards-only station has no frequency either. Every station holds a dial position, so it
        // takes one past the stations that play, and script steps over it.
        if (g_stations[g_slotOf[station]].shardsOnly)
        {
            shardsOnly.push_back(station);
            continue;
        }
        // The shard slot has no frequency and goes after everything else, once every station with
        // one is placed; inserted with the others, a station above every vanilla frequency would
        // land behind it.
        if (g_stations[g_slotOf[station]].shard)
        {
            shard = station;
            continue;
        }
        const float f = frequencyOf(station);
        auto at = order.end();
        if (f >= 0.0f)
        {
            at = std::find_if(order.begin(), order.end(),
                              [&](int32_t other) { return frequencyOf(other) > f; });
            if (at != order.begin() && frequencyOf(*(at - 1)) == f)
            {
                Log(nameOf(station) + " shares " + radioxl::FrequencyText(f) + " with " + nameOf(*(at - 1)) +
                    " - it sits after it on the dial");
            }
        }
        order.insert(at, station);
    }
    order.insert(order.end(), shardsOnly.begin(), shardsOnly.end());
    if (shard >= 0)
    {
        order.push_back(shard);
    }

    g_dial = order;
    g_position.assign(static_cast<size_t>(g_enumEnd), -1);  // indexed by enum, so the reserved slots are -1
    for (size_t p = 0; p < order.size(); ++p)
    {
        g_position[order[p]] = static_cast<int32_t>(p);
    }
    // The order every receiver steps through, as ERadioStationList values: the fourteen, then each
    // custom station (14 and up) at its frequency. MAINTAINING.md reads this line after a patch.
    std::string line = "dial order:";
    for (const int32_t station : order)
    {
        line += " " + std::to_string(station);
    }
    Log(line);
}

// A rip-relative displacement is 32 bits signed, so the new roster has to land within 2 GB of the
// instructions that reach it.
void* AllocateNear(uintptr_t aAnchor, size_t aSize)
{
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uintptr_t step = si.dwAllocationGranularity;

    for (uintptr_t delta = step; delta < 0x7FF00000ull; delta += step)
    {
        if (aAnchor > delta)
        {
            const uintptr_t low = (aAnchor - delta) & ~(step - 1);
            if (void* p = VirtualAlloc(reinterpret_cast<void*>(low), aSize, MEM_COMMIT | MEM_RESERVE,
                                       PAGE_READWRITE))
            {
                return p;
            }
        }
        const uintptr_t high = (aAnchor + delta) & ~(step - 1);
        if (void* p = VirtualAlloc(reinterpret_cast<void*>(high), aSize, MEM_COMMIT | MEM_RESERVE,
                                   PAGE_READWRITE))
        {
            return p;
        }
    }
    return nullptr;
}

// The stub the vehicle receiver's next-station step is detoured to. Register use matches the block
// it replaces: ecx, eax and edx are scratch there, edi is the result and rbx holds the receiver.
// The two tables follow the code in the same allocation, reached rip-relative.
//
//   mov  ecx, [rbx+0xc]         the current ERadioStationList value
//   xor  eax, eax
//   cmp  ecx, total             a 32-bit immediate: this bound is not one of the 8-bit ones
//   jae  unknown                a value off the roster steps as vanilla did: from position 0
//   lea  rax, [rip+position]
//   mov  eax, [rax+rcx*4]       eax = dial position
// unknown:
//   inc  eax
//   xor  edx, edx
//   mov  ecx, total
//   div  ecx                    edx = (position + 1) % total
//   lea  rax, [rip+dial]
//   mov  edi, [rax+rdx*4]       edi = the station at that position
//   jmp  resume
constexpr size_t kStepStubCode = 0x31;
constexpr size_t kStepStubTables = 0x34;  // position[total] then dial[total], int32 each

bool Rel32(uintptr_t aFrom, uintptr_t aTo, int32_t& aOut)
{
    const int64_t d = static_cast<int64_t>(aTo) - static_cast<int64_t>(aFrom);
    if (d > INT32_MAX || d < INT32_MIN)
    {
        return false;
    }
    aOut = static_cast<int32_t>(d);
    return true;
}

// The enum range and the dial differ by the reserved slots inside the range: the bound and the
// position table run over enum values, the modulo and the dial table over dial positions.
size_t StepStubSize(size_t aEnums, size_t aDial)
{
    return kStepStubTables + (aEnums + aDial) * sizeof(int32_t);
}

bool BuildStepStub(uint8_t* aStub, uintptr_t aResume, uint32_t aEnums, uint32_t aDial)
{
    const auto base = reinterpret_cast<uintptr_t>(aStub);
    const uintptr_t position = base + kStepStubTables;
    const uintptr_t dial = position + aEnums * sizeof(int32_t);
    int32_t toPosition = 0, toDial = 0, resume = 0;
    if (!Rel32(base + 0x14, position, toPosition) || !Rel32(base + 0x29, dial, toDial) ||
        !Rel32(base + 0x31, aResume, resume))
    {
        return false;
    }

    uint8_t code[kStepStubCode] = {
        0x8B, 0x4B, 0x0C,              // 00  mov ecx, [rbx+0xc]
        0x33, 0xC0,                    // 03  xor eax, eax
        0x81, 0xF9, 0, 0, 0, 0,        // 05  cmp ecx, total
        0x73, 0x0A,                    // 0B  jae 17
        0x48, 0x8D, 0x05, 0, 0, 0, 0,  // 0D  lea rax, [rip+position]
        0x8B, 0x04, 0x88,              // 14  mov eax, [rax+rcx*4]
        0xFF, 0xC0,                    // 17  inc eax
        0x33, 0xD2,                    // 19  xor edx, edx
        0xB9, 0, 0, 0, 0,              // 1B  mov ecx, total
        0xF7, 0xF1,                    // 20  div ecx
        0x48, 0x8D, 0x05, 0, 0, 0, 0,  // 22  lea rax, [rip+dial]
        0x8B, 0x3C, 0x90,              // 29  mov edi, [rax+rdx*4]
        0xE9, 0, 0, 0, 0,              // 2C  jmp resume
    };
    std::memcpy(code + 0x07, &aEnums, sizeof(aEnums));
    std::memcpy(code + 0x10, &toPosition, sizeof(toPosition));
    std::memcpy(code + 0x1C, &aDial, sizeof(aDial));
    std::memcpy(code + 0x25, &toDial, sizeof(toDial));
    std::memcpy(code + 0x2D, &resume, sizeof(resume));
    std::memcpy(aStub, code, sizeof(code));
    std::memset(aStub + kStepStubCode, 0xCC, kStepStubTables - kStepStubCode);
    std::memcpy(reinterpret_cast<void*>(position), g_position.data(), aEnums * sizeof(int32_t));
    std::memcpy(reinterpret_cast<void*>(dial), g_dial.data(), aDial * sizeof(int32_t));
    return true;
}

// --- the bound detours -------------------------------------------------------------------------
// Nine places compare a station index with the vanilla count as `cmp <operand>, imm8` and branch on
// it with the next conditional jump. The imm8 is sign-extended, so no operand patch can hold more
// than 127. Each site is replaced by a jump to a stub that makes the same compare against a 32-bit
// immediate, runs the bytes that sat between the compare and the jump, takes the same jump to the
// same target, and otherwise returns past the replaced range. No branch in a supported build lands
// inside a replaced range; a new build is checked for that before its table is added (MAINTAINING.md).
struct BoundSite
{
    const char* name;
    uint8_t* at;                // the cmp
    size_t cmpLen;              // the cmp's length, its imm8 the last byte
    std::vector<uint8_t> keep;  // instructions between the cmp and the jump, which leave the flags alone
    std::vector<uint8_t> jcc;   // the jump's opcode: one byte for rel8, two for rel32
    int32_t bound;
    std::vector<uint8_t> emit = {};  // what the stub runs in place of `keep`, for a keep that cannot be moved
};

size_t BoundLength(const BoundSite& aSite)
{
    return aSite.cmpLen + aSite.keep.size() + aSite.jcc.size() + (aSite.jcc.size() == 1 ? 1 : 4);
}

constexpr size_t kBoundStubSize = 48;  // per site; the largest stub is 33 bytes

// Every bound site of the selected build. A site in a block that was not found is left out, and the
// checks report the block itself.
std::vector<BoundSite> BoundSites(uint8_t* aResolve, uint8_t* aIndexToName, uint8_t* aNameReader, uint8_t* aNameReader2,
                                  uint8_t* aVehicleSet, uint8_t* aHandover, uint8_t* aReceiverOn, uint8_t* aLoadCold,
                                  const radioxl::Build& aBuild, int32_t aTotal)
{
    const std::vector<uint8_t> none;
    std::vector<BoundSite> sites = {
        {"resolve", aResolve + kResolveCmpOpcode, 3, none, {0x72}, aTotal},                    // jb
        {"indexToName", aIndexToName + kIndexCmpOpcode, 3, none, {0x0F, 0x87}, aTotal - 1},    // ja
        {"nameReader", aNameReader + aBuild.nameCmp, 4, none, {0x77}, aTotal - 1},             // ja
        {"nameReader2", aNameReader2 + aBuild.name2Cmp, 3, none, {0x77}, aTotal - 1},          // ja
        {"vehicleSet", aVehicleSet + kVehicleCmpOpcode, 3, none, {0x72}, aTotal},              // jb
        {"handover", aHandover + kHandoverCmp, 3, none, {0x73}, aTotal},                       // jae
    };
    if (aReceiverOn)
    {
        sites.push_back({"receiverOn", aReceiverOn + kOnCmpOpcode, 4, {0x4D, 0x8B, 0xC8}, {0x0F, 0x82}, aTotal});  // mov r9, r8; jb
        sites.push_back({"receiverPick", aReceiverOn + aBuild.onPickCmp, 4, none, {0x0F, 0x83}, aTotal});          // jae
    }
    if (aLoadCold)
    {
        sites.push_back({"vehicleLoadCold", aLoadCold + kLoadColdCmp, 3, none, {0x0F, 0x83}, aTotal});  // jae
    }
    return sites;
}

// One site's stub, written at aStub (kBoundStubSize bytes). False when a displacement does not fit.
//
//   cmp  <operand>, imm32       the site's own compare, 83 widened to 81
//   <keep>
//   j<cc> target                rel32, the site's own condition and target
//   jmp  resume                 the first byte past the replaced range
bool BuildBoundStub(uint8_t* aStub, const BoundSite& aSite)
{
    const uint8_t* jcc = aSite.at + aSite.cmpLen + aSite.keep.size();
    uintptr_t target = 0;
    uint8_t condition = 0;
    if (aSite.jcc.size() == 1)
    {
        target = reinterpret_cast<uintptr_t>(jcc + 2) + static_cast<int8_t>(jcc[1]);
        condition = jcc[0] & 0x0F;
    }
    else
    {
        int32_t rel = 0;
        std::memcpy(&rel, jcc + 2, sizeof(rel));
        target = reinterpret_cast<uintptr_t>(jcc + 6) + rel;
        condition = jcc[1] & 0x0F;
    }

    std::vector<uint8_t> code(aSite.at, aSite.at + aSite.cmpLen - 1);  // the compare without its imm8
    const size_t opcode = (code[0] & 0xF0) == 0x40 ? 1 : 0;           // past a REX prefix
    code[opcode] = 0x81;
    const auto push32 = [&code](int32_t aValue)
    {
        const auto* p = reinterpret_cast<const uint8_t*>(&aValue);
        code.insert(code.end(), p, p + sizeof(aValue));
    };
    push32(aSite.bound);
    const std::vector<uint8_t>& between = aSite.emit.empty() ? aSite.keep : aSite.emit;
    code.insert(code.end(), between.begin(), between.end());

    const auto base = reinterpret_cast<uintptr_t>(aStub);
    int32_t toTarget = 0, toResume = 0;
    code.push_back(0x0F);
    code.push_back(static_cast<uint8_t>(0x80 | condition));
    if (!Rel32(base + code.size() + 4, target, toTarget))
    {
        return false;
    }
    push32(toTarget);
    code.push_back(0xE9);
    if (!Rel32(base + code.size() + 4, reinterpret_cast<uintptr_t>(aSite.at + BoundLength(aSite)), toResume))
    {
        return false;
    }
    push32(toResume);

    if (code.size() > kBoundStubSize)
    {
        return false;
    }
    std::memcpy(aStub, code.data(), code.size());
    std::memset(aStub + code.size(), 0xCC, kBoundStubSize - code.size());
    return true;
}

// The bytes written over one site: a jump to its stub, then nops to the end of the replaced range.
bool BoundDetour(const BoundSite& aSite, const uint8_t* aStub, std::vector<uint8_t>& aOut)
{
    int32_t rel = 0;
    if (!Rel32(reinterpret_cast<uintptr_t>(aSite.at) + 5, reinterpret_cast<uintptr_t>(aStub), rel))
    {
        return false;
    }
    aOut.assign(BoundLength(aSite), 0x90);
    aOut[0] = 0xE9;
    std::memcpy(aOut.data() + 1, &rel, sizeof(rel));
    return true;
}

// The target of a rel32 call or jump at aAt.
uintptr_t Rel32Target(const uint8_t* aAt)
{
    int32_t rel = 0;
    std::memcpy(&rel, aAt + 1, sizeof(rel));
    return reinterpret_cast<uintptr_t>(aAt) + 5 + rel;
}

bool WriteBytes(void* aAt, const void* aData, size_t aLen)
{
    DWORD old = 0;
    if (!VirtualProtect(aAt, aLen, PAGE_EXECUTE_READWRITE, &old))
    {
        return false;
    }
    std::memcpy(aAt, aData, aLen);
    VirtualProtect(aAt, aLen, old, &old);
    FlushInstructionCache(GetCurrentProcess(), aAt, aLen);
    return true;
}

// The functions the roster patch touches, by RED4ext hash. Every supported build has all of them.
struct RosterFunctions
{
    uint64_t* roster = nullptr;
    uint8_t* resolve = nullptr;
    uint8_t* indexToName = nullptr;
    uint8_t* vehicleSet = nullptr;
    uint64_t* nameTable = nullptr;
    uint8_t* nameReader = nullptr;
    uint8_t* nameReader2 = nullptr;
    uint8_t* receiverEnable = nullptr;
    uint8_t* handover = nullptr;
    uint8_t* vehicleLoad = nullptr;
};

bool ResolveRoster(RosterFunctions& aOut)
{
    struct Entry
    {
        uint32_t hash;
        const char* name;
        void** at;
    };
    const Entry entries[] = {
        {kHashRoster, "roster", reinterpret_cast<void**>(&aOut.roster)},
        {kHashResolve, "resolve", reinterpret_cast<void**>(&aOut.resolve)},
        {kHashIndexToName, "indexToName", reinterpret_cast<void**>(&aOut.indexToName)},
        {kHashVehicleSet, "vehicleSet", reinterpret_cast<void**>(&aOut.vehicleSet)},
        {kHashNameTable, "nameTable", reinterpret_cast<void**>(&aOut.nameTable)},
        {kHashNameReader, "nameReader", reinterpret_cast<void**>(&aOut.nameReader)},
        {kHashNameReader2, "nameReader2", reinterpret_cast<void**>(&aOut.nameReader2)},
        {kHashReceiverEnable, "receiverEnable", reinterpret_cast<void**>(&aOut.receiverEnable)},
        {kHashTrafficHandover, "handover", reinterpret_cast<void**>(&aOut.handover)},
        {kHashVehicleLoad, "vehicleLoad", reinterpret_cast<void**>(&aOut.vehicleLoad)},
    };
    std::string missing;
    for (const Entry& e : entries)
    {
        *e.at = reinterpret_cast<void*>(ResolveByHash(e.hash));
        if (!*e.at)
        {
            missing += (missing.empty() ? "" : ", ") + std::string(e.name) + " (hash " + std::to_string(e.hash) + ")";
        }
    }
    if (!missing.empty())
    {
        Log("address resolution failed for " + missing +
            " - is RED4ext's address database present for this build? Nothing patched");
        return false;
    }
    return true;
}

// The two blocks reached through a jump. Null when the jump is not where the build says.
struct RosterSites
{
    uint8_t* receiverOn = nullptr;
    uint8_t* vehicleLoadCold = nullptr;
};

// One failed check: the function it is in, for the region dump, and the line logged.
struct Failure
{
    std::string function;
    std::string line;
    bool bound = false;
    int found = 0;
    int wanted = 0;
};

// Every byte check of one build's table. An empty result is a match.
std::vector<Failure> CheckRoster(const RosterFunctions& aFn, const radioxl::Build& aBuild, RosterSites& aSites)
{
    using radioxl::diag::Mismatch;
    using radioxl::diag::Offset;
    std::vector<Failure> failures;
    const auto check = [&](const char* aName, const uint8_t* aBase, size_t aAt, const uint8_t* aWant, size_t aLen,
                           const char* aWhat)
    {
        if (std::memcmp(aBase + aAt, aWant, aLen) != 0)
        {
            failures.push_back(
                {aName, std::string(aName) + " " + Offset(aAt) + " " + aWhat + ": " + Mismatch(aBase + aAt, aWant, aLen)});
        }
    };
    const auto bound = [&](const char* aName, const uint8_t* aBase, size_t aAt, int aWant)
    {
        if (aBase[aAt] != aWant)
        {
            failures.push_back({aName,
                                std::string(aName) + " " + Offset(aAt) + " bound: found " + std::to_string(aBase[aAt]) +
                                    ", wanted " + std::to_string(aWant),
                                true, aBase[aAt], aWant});
        }
    };
    const int count = aBuild.vanillaCount;

    // The turn-on block is wherever the enable routine's own jump says it is.
    const uint8_t jump[] = {kTestDl[0], kTestDl[1], kTestDl[2], static_cast<uint8_t>(aBuild.enableJne ? 0x85 : 0x84)};
    const size_t before = failures.size();
    check("receiverEnable", aFn.receiverEnable, aBuild.enableTest, jump, sizeof(jump),
          aBuild.enableJne ? "test dl, dl; jne rel32" : "test dl, dl; je rel32");
    if (failures.size() == before)
    {
        int32_t disp = 0;
        std::memcpy(&disp, aFn.receiverEnable + aBuild.enableTest + 4, sizeof(disp));
        uint8_t* const next = aFn.receiverEnable + aBuild.enableTest + 8;
        aSites.receiverOn = aBuild.enableJne ? next + disp : next;
    }
    // So is the load path's.
    if (std::memcmp(aFn.vehicleLoad + kLoadJne, kJneRel32, sizeof(kJneRel32)) == 0)
    {
        int32_t disp = 0;
        std::memcpy(&disp, aFn.vehicleLoad + kLoadJne + 2, sizeof(disp));
        aSites.vehicleLoadCold = aFn.vehicleLoad + kLoadJneNext + disp;
    }
    else
    {
        check("vehicleLoad", aFn.vehicleLoad, kLoadJne, kJneRel32, sizeof(kJneRel32), "jne cold block");
    }

    check("resolve", aFn.resolve, kResolveLeaOpcode, kLeaR8, sizeof(kLeaR8), "lea r8, [rip+disp32]");
    check("resolve", aFn.resolve, kResolveCmpOpcode, kCmpEax, sizeof(kCmpEax), "cmp eax, imm8");
    check("indexToName", aFn.indexToName, kIndexCmpOpcode, kCmpEax, sizeof(kCmpEax), "cmp eax, imm8");
    check("indexToName", aFn.indexToName, kIndexLeaOpcode, kLeaRdx, sizeof(kLeaRdx), "lea rdx, [rip+disp32]");
    check("vehicleSet", aFn.vehicleSet, kVehicleCmpOpcode, kCmpEdi, sizeof(kCmpEdi), "cmp edi, imm8");
    check("vehicleSet", aFn.vehicleSet, kVehicleStepFrom, kMovEcxRbx0c, sizeof(kMovEcxRbx0c), "mov ecx, [rbx+0xc]");
    check("vehicleSet", aFn.vehicleSet, kVehicleStepToDial, kCallRel32, sizeof(kCallRel32), "call index->dial");
    check("vehicleSet", aFn.vehicleSet, kVehicleStepInc, kLeaEcxRax1, sizeof(kLeaEcxRax1), "lea ecx, [rax+1]");
    check("vehicleSet", aFn.vehicleSet, kVehicleStepMagic, aBuild.divMagic, sizeof(aBuild.divMagic), "mov eax, magic");
    check("vehicleSet", aFn.vehicleSet, aBuild.stepImul, aBuild.imulCount, sizeof(aBuild.imulCount), "imul by the count");
    check("vehicleSet", aFn.vehicleSet, aBuild.stepSub, kSubEcxEax, sizeof(kSubEcxEax), "sub ecx, eax");
    check("vehicleSet", aFn.vehicleSet, aBuild.stepFromDial, kCallRel32, sizeof(kCallRel32), "call dial->id");
    check("vehicleSet", aFn.vehicleSet, aBuild.stepBias, kLeaEdiRaxM8, sizeof(kLeaEdiRaxM8), "lea edi, [rax-8]");
    check("vehicleSet", aFn.vehicleSet, aBuild.stepTo, kMovRbx0cEdi, sizeof(kMovRbx0cEdi), "mov [rbx+0xc], edi");
    check("nameReader", aFn.nameReader, kNameMovR8, kMovR8Edx, sizeof(kMovR8Edx), "mov r8d, edx");
    check("nameReader", aFn.nameReader, kNameDivFrom, aBuild.divMagic, sizeof(aBuild.divMagic), "mov eax, magic");
    check("nameReader", aFn.nameReader, aBuild.nameImul, aBuild.imulCount, sizeof(aBuild.imulCount), "imul by the count");
    check("nameReader", aFn.nameReader, aBuild.nameSub, kSubR8Eax, sizeof(kSubR8Eax), "sub r8d, eax");
    check("nameReader", aFn.nameReader, aBuild.nameCmp, kCmpR8, sizeof(kCmpR8), "cmp r8d, imm8");
    check("nameReader", aFn.nameReader, aBuild.nameLea, kLeaRdx, sizeof(kLeaRdx), "lea rdx, [rip+disp32]");
    check("nameReader2", aFn.nameReader2, kName2MovEax, aBuild.divMagic, sizeof(aBuild.divMagic), "mov eax, magic");
    check("nameReader2", aFn.nameReader2, kName2Keep, kIncRdi, sizeof(kIncRdi), "inc qword [rdi]");
    check("nameReader2", aFn.nameReader2, kName2DivFrom, kMulEcx, sizeof(kMulEcx), "mul ecx");
    check("nameReader2", aFn.nameReader2, aBuild.name2Imul, aBuild.imulCount, sizeof(aBuild.imulCount), "imul by the count");
    check("nameReader2", aFn.nameReader2, aBuild.name2Sub, kSubEcxEax, sizeof(kSubEcxEax), "sub ecx, eax");
    check("nameReader2", aFn.nameReader2, aBuild.name2Cmp, kCmpEcx, sizeof(kCmpEcx), "cmp ecx, imm8");
    check("nameReader2", aFn.nameReader2, aBuild.name2Mov, kMovR14Rcx, sizeof(kMovR14Rcx), "mov rbx, [r14+rcx*8+disp32]");
    check("handover", aFn.handover, kHandoverCall, kCallRel32, sizeof(kCallRel32), "call name->index");
    check("handover", aFn.handover, kHandoverCmp, kCmpEax, sizeof(kCmpEax), "cmp eax, imm8");
    check("handover", aFn.handover, kHandoverJae, kJaeRel8, sizeof(kJaeRel8), "jae");

    bound("resolve", aFn.resolve, kResolveCmpImm, count);
    bound("indexToName", aFn.indexToName, kIndexCmpImm, count - 1);
    bound("vehicleSet", aFn.vehicleSet, kVehicleCmpImm, count);
    bound("nameReader", aFn.nameReader, aBuild.nameCmp + 3, count - 1);
    bound("nameReader2", aFn.nameReader2, aBuild.name2Cmp + 2, count - 1);
    bound("handover", aFn.handover, kHandoverCmpImm, count);

    if (const uint8_t* on = aSites.receiverOn)
    {
        check("receiverOn", on, 0, kOnBlockStart, sizeof(kOnBlockStart), "mov r8, [rcx]; mov rcx, r8");
        check("receiverOn", on, kOnCmpOpcode, kCmpRdi0c, sizeof(kCmpRdi0c), "cmp dword [rdi+0xc], imm8");
        check("receiverOn", on, aBuild.onPickStore, kMovRdi0cEax, sizeof(kMovRdi0cEax), "mov [rdi+0xc], eax");
        check("receiverOn", on, aBuild.onPickCmp, kCmpRdi0c, sizeof(kCmpRdi0c), "pick cmp dword [rdi+0xc], imm8");
        check("receiverOn", on, aBuild.onPickJae, kJaeRel32, sizeof(kJaeRel32), "pick jae");
        bound("receiverOn", on, kOnCmpImm, count);
        bound("receiverOn", on, aBuild.onPickCmp + 3, count);
    }
    if (const uint8_t* cold = aSites.vehicleLoadCold)
    {
        check("vehicleLoadCold", cold, kLoadColdCmpRcx, kCmpRcxRip, sizeof(kCmpRcxRip), "cmp rcx, [rip+disp32]");
        check("vehicleLoadCold", cold, kLoadColdCall, kCallRel32, sizeof(kCallRel32), "call name->index");
        check("vehicleLoadCold", cold, kLoadColdCmp, kCmpEax, sizeof(kCmpEax), "cmp eax, imm8");
        check("vehicleLoadCold", cold, kLoadColdJae, kJaeRel32, sizeof(kJaeRel32), "jae");
        bound("vehicleLoadCold", cold, kLoadColdCmpImm, count);
    }

    // What each bound detour moves into its stub: the bytes after the compare, up to and including
    // the jump's opcode. The compares themselves are checked above.
    for (const BoundSite& s : BoundSites(aFn.resolve, aFn.indexToName, aFn.nameReader, aFn.nameReader2, aFn.vehicleSet,
                                         aFn.handover, aSites.receiverOn, aSites.vehicleLoadCold, aBuild, 0))
    {
        const std::string region = std::string(s.name) == "receiverPick" ? "receiverOn" : s.name;
        std::vector<uint8_t> want = s.keep;
        want.insert(want.end(), s.jcc.begin(), s.jcc.end());
        if (std::memcmp(s.at + s.cmpLen, want.data(), want.size()) != 0)
        {
            failures.push_back({region, std::string(s.name) + " bound jump after the cmp: " +
                                            radioxl::diag::Mismatch(s.at + s.cmpLen, want.data(), want.size())});
        }
    }
    return failures;
}

// The code around every function that failed a check, so its new layout can be read from the log.
void DumpRoster(const RosterFunctions& aFn, const RosterSites& aSites, const std::vector<std::string>& aFailed)
{
    struct Region
    {
        const char* name;
        const uint8_t* base;
        size_t from;
        size_t to;
    };
    const Region regions[] = {
        {"resolve", aFn.resolve, 0x00, 0x40},       {"indexToName", aFn.indexToName, 0x00, 0x20},
        {"vehicleSet", aFn.vehicleSet, 0x50, 0xA0}, {"nameReader", aFn.nameReader, 0x00, 0x30},
        {"nameReader2", aFn.nameReader2, 0x50, 0x90}, {"receiverEnable", aFn.receiverEnable, 0x00, 0x60},
        {"receiverOn", aSites.receiverOn, 0x00, 0x180}, {"handover", aFn.handover, 0x40, 0x60},
        {"vehicleLoad", aFn.vehicleLoad, 0x100, 0x120}, {"vehicleLoadCold", aSites.vehicleLoadCold, 0x00, 0x20},
    };
    for (const Region& r : regions)
    {
        if (r.base && std::find(aFailed.begin(), aFailed.end(), r.name) != aFailed.end())
        {
            radioxl::diag::Region(&Log, r.name, r.base, r.from, r.to);
        }
    }
}

std::string GameVersion()
{
    if (!g_sdk || !g_sdk->runtime)
    {
        return "an unknown version";
    }
    // The game names its patches by minor and patch run together, with no trailing zero: RED4ext's
    // 2.3.1 is 2.31 and its 2.5.0 is 2.5.
    const auto* v = g_sdk->runtime;
    return std::to_string(v->major) + "." + std::to_string(v->minor) + (v->patch ? std::to_string(v->patch) : "");
}

// The build whose every check passes. None, or more than one, patches nothing.
const radioxl::Build* SelectBuild(const RosterFunctions& aFn, RosterSites& aSites)
{
    struct Result
    {
        const radioxl::Build* build;
        RosterSites sites;
        std::vector<Failure> failures;
    };
    std::vector<Result> results;
    std::vector<const Result*> matches;
    for (const radioxl::Build* b : radioxl::kBuilds)
    {
        Result r{b, {}, {}};
        r.failures = CheckRoster(aFn, *b, r.sites);
        results.push_back(std::move(r));
    }
    for (const Result& r : results)
    {
        if (r.failures.empty())
        {
            matches.push_back(&r);
        }
    }
    if (matches.size() == 1)
    {
        aSites = matches.front()->sites;
        Log("game build " + std::string(matches.front()->build->name) + " (RED4ext reports game " + GameVersion() +
            "): every byte check passed");
        return matches.front()->build;
    }
    if (matches.size() > 1)
    {
        Log("more than one build table passes every check (RED4ext reports game " + GameVersion() +
            ") - nothing patched");
        return nullptr;
    }

    Log("no supported build matches this game (RED4ext reports game " + GameVersion() +
        ") - nothing patched. Each build's failed checks:");
    std::vector<std::string> failed;
    RosterSites dumpSites;
    for (const Result& r : results)
    {
        Log("build " + std::string(r.build->name) + ": " + std::to_string(r.failures.size()) + " check(s) failed");
        bool allOnePast = true;
        bool aboveCount = false;
        for (const Failure& f : r.failures)
        {
            Log("  " + f.line);
            if (std::find(failed.begin(), failed.end(), f.function) == failed.end())
            {
                failed.push_back(f.function);
            }
            allOnePast = allOnePast && f.bound && f.found == f.wanted + 1;
            aboveCount = aboveCount || (f.bound && f.found > f.wanted + 1);
        }
        if (allOnePast)
        {
            Log("  every failure is a bound one past build " + std::string(r.build->name) +
                "'s: the game has one more vanilla station, and needs a build table of its own");
        }
        if (aboveCount)
        {
            Log("  a bound reads above the vanilla count: another plugin may have patched the roster already");
        }
        dumpSites.receiverOn = dumpSites.receiverOn ? dumpSites.receiverOn : r.sites.receiverOn;
        dumpSites.vehicleLoadCold = dumpSites.vehicleLoadCold ? dumpSites.vehicleLoadCold : r.sites.vehicleLoadCold;
    }
    DumpRoster(aFn, dumpSites, failed);
    return nullptr;
}

// What a slot's table entries hold, one entry per ERadioStationList value.
void FillTables(uint64_t* aTable, uint64_t* aNames, const uint64_t* aRoster, const uint64_t* aNameTable, int aTotal)
{
    const int vanilla = VanillaCount();
    std::memcpy(aTable, aRoster, vanilla * sizeof(uint64_t));

    // The name table holds a LOCALIZATION KEY, not the label itself - every vanilla slot is a
    // Gameplay-Devices-Radio-RadioStation* key that the UI looks up. Writing raw text here is what
    // made the station selector fail to match: it compares against a resolved string. So each
    // station gets a minted key, and the redscript half registers the text against it.
    std::memcpy(aNames, aNameTable, vanilla * sizeof(uint64_t));

    // The slots between the vanilla stations and the first custom one hold no station: an empty name
    // never matches one, and the label is the game's own "no station" key.
    for (int32_t e = vanilla; e < kFirstCustomEnum && e < aTotal; ++e)
    {
        aTable[e] = 0;
        aNames[e] = Fnv1a64("Gameplay-Devices-Radio-NoneStation");
    }
    if (kNoStationEnum < aTotal)
    {
        aTable[kNoStationEnum] = 0;
        aNames[kNoStationEnum] = Fnv1a64("Gameplay-Devices-Radio-NoneStation");
    }
    for (size_t i = 0; i < g_stations.size(); ++i)
    {
        aTable[g_enumOf[i]] = Fnv1a64(g_stations[i].name);
        aNames[g_enumOf[i]] = Fnv1a64(StationKey(g_stations[i].name));
    }
    for (const ReservedSlot& r : Reserved())
    {
        if (r.enumValue < aTotal)
        {
            aTable[r.enumValue] = Fnv1a64(r.name);
            aNames[r.enumValue] = Fnv1a64(r.labelKey);
        }
    }
}

// Both tables are filled by startup initialisers. Copying zeroes would erase every station.
bool TablesFilled(const uint64_t* aRoster, const uint64_t* aNameTable)
{
    for (int i = 0; i < VanillaCount(); ++i)
    {
        if (aNameTable[i] == 0 || aRoster[i] == 0)
        {
            Log(std::string(aNameTable[i] == 0 ? "name table" : "roster") + " slot " + std::to_string(i) +
                " is empty - too early to patch, abandoned");
            return false;
        }
    }
    return true;
}

bool TooManyStations(int aTotal)
{
    if (aTotal <= kMaxStations)
    {
        return false;
    }
    // The shard slot takes one of the custom slots, so station mods get one fewer.
    Log("too many stations - " + std::to_string(g_stations.size() - 1) + " installed, and " +
        std::to_string(kMaxStationMods) + " is the ceiling. Nothing patched");
    return true;
}

// Logs every slot past the vanilla stations; returns the dial order as text.
std::string LogSlots(int aTotal)
{
    for (size_t i = 0; i < g_stations.size(); ++i)
    {
        Log("slot " + std::to_string(g_enumOf[i]) + " (enum " + std::to_string(g_enumOf[i]) + ", internal id " +
            std::to_string(g_enumOf[i] + 8) + "): " + g_stations[i].name);
    }
    for (const ReservedSlot& r : Reserved())
    {
        if (r.enumValue < aTotal)
        {
            Log("slot " + std::to_string(r.enumValue) + " (internal id " + std::to_string(r.enumValue + 8) +
                ") reserved for " + r.name);
        }
    }
    std::string dial;
    for (const int32_t station : g_dial)
    {
        dial += (dial.empty() ? "" : " ") + std::to_string(station);
    }
    return dial;
}

// --- game 2.51 (Sites251.hpp) -------------------------------------------------------------------

// The next-station stub for 2.51: BuildStepStub's, with the receiver in r14, the result in ebx and rdx,
// which holds the image base, kept for the read after it.
bool BuildStepStub251(uint8_t* aStub, uintptr_t aResume, uint32_t aEnums, uint32_t aDial)
{
    const auto base = reinterpret_cast<uintptr_t>(aStub);
    const uintptr_t position = base + kStepStubTables;
    const uintptr_t dial = position + aEnums * sizeof(int32_t);
    int32_t toPosition = 0, toDial = 0, resume = 0;
    if (!Rel32(base + 0x16, position, toPosition) || !Rel32(base + 0x2B, dial, toDial) ||
        !Rel32(base + 0x34, aResume, resume))
    {
        return false;
    }
    uint8_t code[] = {
        0x52,                          // 00  push rdx
        0x41, 0x8B, 0x4E, 0x0C,        // 01  mov ecx, [r14+0xc]
        0x33, 0xC0,                    // 05  xor eax, eax
        0x81, 0xF9, 0, 0, 0, 0,        // 07  cmp ecx, total
        0x73, 0x0A,                    // 0D  jae 19
        0x48, 0x8D, 0x05, 0, 0, 0, 0,  // 0F  lea rax, [rip+position]
        0x8B, 0x04, 0x88,              // 16  mov eax, [rax+rcx*4]
        0xFF, 0xC0,                    // 19  inc eax
        0x33, 0xD2,                    // 1B  xor edx, edx
        0xB9, 0, 0, 0, 0,              // 1D  mov ecx, total
        0xF7, 0xF1,                    // 22  div ecx
        0x48, 0x8D, 0x05, 0, 0, 0, 0,  // 24  lea rax, [rip+dial]
        0x8B, 0x1C, 0x90,              // 2B  mov ebx, [rax+rdx*4]
        0x5A,                          // 2E  pop rdx
        0xE9, 0, 0, 0, 0,              // 2F  jmp resume
    };
    static_assert(sizeof(code) <= kStepStubTables);
    std::memcpy(code + 0x09, &aEnums, sizeof(aEnums));
    std::memcpy(code + 0x12, &toPosition, sizeof(toPosition));
    std::memcpy(code + 0x1E, &aDial, sizeof(aDial));
    std::memcpy(code + 0x27, &toDial, sizeof(toDial));
    std::memcpy(code + 0x30, &resume, sizeof(resume));
    std::memcpy(aStub, code, sizeof(code));
    std::memcpy(reinterpret_cast<void*>(position), g_position.data(), aEnums * sizeof(int32_t));
    std::memcpy(reinterpret_cast<void*>(dial), g_dial.data(), aDial * sizeof(int32_t));
    return true;
}

uint8_t* At251(uint32_t aFunction, size_t aOffset)
{
    auto* fn = reinterpret_cast<uint8_t*>(ResolveByHash(aFunction));
    return fn ? fn + aOffset : nullptr;
}

bool BoundMatches(const radioxl::sites251::Bound& aBound, const uint8_t* aAt)
{
    const uint8_t count = static_cast<uint8_t>(radioxl::kBuild251.vanillaCount - (aBound.last ? 1 : 0));
    return aAt && std::memcmp(aAt, aBound.cmp, aBound.cmpLen) == 0 && aAt[aBound.cmpLen] == count &&
           aAt[aBound.cmpLen + 1] == aBound.jcc;
}

// One site decides whether the 2.51 checks run at all. Its function has a hash on every supported build,
// and the rest of the list has hashes 2.5 may not know.
bool LooksLike251()
{
    const auto& first = radioxl::sites251::kBounds[0];
    return BoundMatches(first, At251(first.function, first.offset));
}

// Every byte the 2.51 patch relies on; empty when all match.
std::vector<std::string> Check251(const uint64_t* aRoster, const uint64_t* aLabels)
{
    namespace s = radioxl::sites251;
    std::vector<std::string> failures;
    const auto fail = [&failures](const std::string& aWhat, const uint8_t* aAt)
    {
        failures.push_back(aWhat + (aAt ? ": found " + radioxl::diag::Bytes(aAt, 16) : ": the function did not resolve"));
    };
    const auto bytes = [&fail](const char* aWhat, uint32_t aFunction, size_t aOffset, const uint8_t* aWant, size_t aLen)
    {
        const uint8_t* at = At251(aFunction, aOffset);
        if (!at || std::memcmp(at, aWant, aLen) != 0)
        {
            fail(aWhat, at);
        }
    };

    if (!aRoster || !aLabels)
    {
        failures.push_back("the station tables did not resolve");
        return failures;
    }
    for (const s::Bound& b : s::kBounds)
    {
        const uint8_t* at = At251(b.function, b.offset);
        if (!BoundMatches(b, at))
        {
            fail(b.name, at);
        }
    }
    for (const s::Load& l : s::kLoads)
    {
        const uint8_t* at = At251(l.function, l.offset);
        int32_t rel = 0;
        if (at)
        {
            std::memcpy(&rel, at + sizeof(l.lea), sizeof(rel));
        }
        if (!at || std::memcmp(at, l.lea, sizeof(l.lea)) != 0 ||
            at + 7 + rel != reinterpret_cast<const uint8_t*>(l.labels ? aLabels : aRoster))
        {
            fail("table load at " + std::to_string(l.function) + "+" + Hex(l.offset), at);
        }
    }
    const auto* image = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    for (const s::BaseRead& r : s::kBaseReads)
    {
        const uint8_t* at = At251(r.function, r.offset);
        int32_t rel = 0;
        if (at)
        {
            std::memcpy(&rel, at + sizeof(r.op), sizeof(rel));
        }
        if (!at || std::memcmp(at, r.op, sizeof(r.op)) != 0 ||
            image + rel != reinterpret_cast<const uint8_t*>(r.labels ? aLabels : aRoster))
        {
            fail("table read at " + std::to_string(r.function) + "+" + Hex(r.offset), at);
        }
    }
    for (const s::Modulo& m : s::kModulos)
    {
        bytes("label modulo", m.function, m.offset, m.bytes, m.len);
    }

    constexpr uint8_t jb[] = {0x0F, 0x82};
    constexpr uint8_t jae[] = {0x0F, 0x83};
    const uint8_t count = static_cast<uint8_t>(radioxl::kBuild251.vanillaCount);
    bytes("turn-on cmp", s::kReceiverEnable, s::kOnCmp, s::kCmpStation, sizeof(s::kCmpStation));
    bytes("turn-on count", s::kReceiverEnable, s::kOnCmp + 5, &count, 1);
    bytes("turn-on lea", s::kReceiverEnable, s::kOnLea, s::kLeaRbx, sizeof(s::kLeaRbx));
    bytes("turn-on mov", s::kReceiverEnable, s::kOnMov, s::kMovRcxRdx, sizeof(s::kMovRcxRdx));
    bytes("turn-on jb", s::kReceiverEnable, s::kOnMov + 3, jb, sizeof(jb));
    bytes("pick cmp", s::kReceiverEnable, s::kPickCmp, s::kCmpStation, sizeof(s::kCmpStation));
    bytes("pick count", s::kReceiverEnable, s::kPickCmp + 5, &count, 1);
    bytes("pick mov", s::kReceiverEnable, s::kPickCmp + 6, s::kRestoreR13, sizeof(s::kRestoreR13));
    bytes("pick jae", s::kReceiverEnable, s::kPickCmp + 14, jae, sizeof(jae));
    bytes("next-station step", s::kVehicleSet, s::kStepFrom, s::kStepBytes, sizeof(s::kStepBytes));
    bytes("next-station end", s::kVehicleSet, s::kStepTo, s::kStepToBytes, sizeof(s::kStepToBytes));
    return failures;
}

// Checks every 2.51 site, prepares every byte, then writes. Nothing is written when anything fails before that.
void PatchRoster251()
{
    namespace s = radioxl::sites251;
    const auto* roster = reinterpret_cast<const uint64_t*>(ResolveByHash(kHashRoster));
    const auto* labels = reinterpret_cast<const uint64_t*>(ResolveByHash(kHashNameTable));
    const std::vector<std::string> failures = Check251(roster, labels);
    if (!failures.empty())
    {
        Log("game 2.51's roster code does not match (RED4ext reports game " + GameVersion() + "), " +
            std::to_string(failures.size()) + " check(s) failed - nothing patched:");
        for (const std::string& f : failures)
        {
            Log("  " + f);
        }
        return;
    }
    radioxl::g_build = &radioxl::kBuild251;
    Log("game build 2.51 (RED4ext reports game " + GameVersion() + "): every byte check passed");
    if (g_stations.empty())
    {
        Log("no stations installed - roster left unpatched, " + std::to_string(VanillaCount()) + " vanilla stations");
        return;
    }
    if (!TablesFilled(roster, labels))
    {
        return;
    }
    AssignEnums(g_stations.size());
    const int total = g_enumEnd;
    const int dialCount = VanillaCount() + static_cast<int>(g_stations.size());
    if (TooManyStations(total))
    {
        return;
    }

    // Beside the image, so a rip-relative read in any of its code and one from its base both reach.
    const auto image = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    auto* table = static_cast<uint64_t*>(AllocateNear(image, 2 * total * sizeof(uint64_t)));
    const size_t stubSize = StepStubSize(static_cast<size_t>(total), static_cast<size_t>(dialCount));
    auto* stub = static_cast<uint8_t*>(AllocateNear(image, stubSize));
    if (!table || !stub)
    {
        Log("could not allocate the station tables near the game's code - nothing patched");
        return;
    }
    uint64_t* const names = table + total;
    FillTables(table, names, roster, labels, total);
    BuildDial(nullptr);

    struct Write
    {
        uint8_t* at;
        std::vector<uint8_t> bytes;
    };
    std::vector<Write> writes;
    const auto rel32 = [&writes](uint8_t* aAt, uintptr_t aFrom, uintptr_t aTo)
    {
        int32_t d = 0;
        if (!Rel32(aFrom, aTo, d))
        {
            return false;
        }
        const auto* p = reinterpret_cast<const uint8_t*>(&d);
        writes.push_back({aAt, std::vector<uint8_t>(p, p + sizeof(d))});
        return true;
    };

    bool reach = true;
    for (const s::Load& l : s::kLoads)
    {
        uint8_t* const at = At251(l.function, l.offset);
        reach = reach && rel32(at + 3, reinterpret_cast<uintptr_t>(at + 7), reinterpret_cast<uintptr_t>(l.labels ? names : table));
    }
    for (const s::BaseRead& r : s::kBaseReads)
    {
        reach = reach && rel32(At251(r.function, r.offset) + 4, image, reinterpret_cast<uintptr_t>(r.labels ? names : table));
    }
    for (const s::Modulo& m : s::kModulos)
    {
        writes.push_back({At251(m.function, m.offset), std::vector<uint8_t>(m.len, 0x90)});
    }

    std::vector<BoundSite> bounds;
    for (const s::Bound& b : s::kBounds)
    {
        bounds.push_back({b.name, At251(b.function, b.offset), static_cast<size_t>(b.cmpLen) + 1, {}, {b.jcc},
                          b.last ? total - 1 : total});
    }
    uint8_t* const on = At251(s::kReceiverEnable, s::kOnCmp);
    // The roster's lea sits between this compare and its jump: the stub loads the new roster itself.
    std::vector<uint8_t> loadRoster = {0x48, 0xBB};  // mov rbx, imm64
    const auto tableAt = reinterpret_cast<uint64_t>(table);
    const auto* tableBytes = reinterpret_cast<const uint8_t*>(&tableAt);
    loadRoster.insert(loadRoster.end(), tableBytes, tableBytes + sizeof(tableAt));
    loadRoster.insert(loadRoster.end(), std::begin(s::kMovRcxRdx), std::end(s::kMovRcxRdx));
    bounds.push_back({"turn-on", on, 6, std::vector<uint8_t>(on + 6, on + 16), {0x0F, 0x82}, total, loadRoster});
    bounds.push_back({"turn-on pick", At251(s::kReceiverEnable, s::kPickCmp), 6,
                      std::vector<uint8_t>(std::begin(s::kRestoreR13), std::end(s::kRestoreR13)), {0x0F, 0x83}, total});

    const size_t boundsSize = bounds.size() * kBoundStubSize;
    auto* boundStubs = static_cast<uint8_t*>(AllocateNear(image, boundsSize));
    if (!boundStubs)
    {
        Log("could not allocate the bound stubs near the game's code - nothing patched");
        return;
    }
    for (size_t i = 0; reach && i < bounds.size(); ++i)
    {
        uint8_t* const at = boundStubs + i * kBoundStubSize;
        Write w{bounds[i].at, {}};
        reach = BuildBoundStub(at, bounds[i]) && BoundDetour(bounds[i], at, w.bytes);
        writes.push_back(std::move(w));
    }

    uint8_t* const step = At251(s::kVehicleSet, s::kStepFrom);
    int32_t toStub = 0;
    reach = reach &&
            BuildStepStub251(stub, reinterpret_cast<uintptr_t>(At251(s::kVehicleSet, s::kStepTo)),
                             static_cast<uint32_t>(total), static_cast<uint32_t>(dialCount)) &&
            Rel32(reinterpret_cast<uintptr_t>(step) + 5, reinterpret_cast<uintptr_t>(stub), toStub);
    if (!reach)
    {
        Log("a station table or stub is out of reach of the game's code - nothing patched");
        return;
    }
    Write detour{step, std::vector<uint8_t>(s::kStepLen, 0x90)};
    detour.bytes[0] = 0xE9;
    std::memcpy(detour.bytes.data() + 1, &toStub, sizeof(toStub));
    writes.push_back(std::move(detour));

    DWORD old = 0;
    if (!VirtualProtect(stub, stubSize, PAGE_EXECUTE_READ, &old) ||
        !VirtualProtect(boundStubs, boundsSize, PAGE_EXECUTE_READ, &old))
    {
        Log("could not make the stubs executable - nothing patched");
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), stub, stubSize);
    FlushInstructionCache(GetCurrentProcess(), boundStubs, boundsSize);

    for (const Write& w : writes)
    {
        if (!WriteBytes(w.at, w.bytes.data(), w.bytes.size()))
        {
            Log("a write failed - the roster may be half patched, restart the game");
            return;
        }
    }
    g_patched = true;
    const std::string dial = LogSlots(total);
    Log("roster patched to " + std::to_string(total) + " stations at " + Hex(tableAt) + ", " +
        std::to_string(writes.size()) + " sites written, " + std::to_string(bounds.size()) + " bounds detoured to " +
        Hex(reinterpret_cast<uintptr_t>(boundStubs)) + ", next-station step to " +
        Hex(reinterpret_cast<uintptr_t>(stub)) + ", dial order " + dial);
}

void PatchRoster()
{
    if (LooksLike251())
    {
        PatchRoster251();
        return;
    }
    RosterFunctions fn;
    if (!ResolveRoster(fn))
    {
        return;
    }
    RosterSites sites;
    radioxl::g_build = SelectBuild(fn, sites);
    if (!radioxl::g_build)
    {
        return;
    }
    // The build is identified with or without stations: the equaliser, the mix switches and the
    // schedule natives read it and serve the vanilla stations too.
    if (g_stations.empty())
    {
        Log("no stations installed - roster left unpatched, " + std::to_string(VanillaCount()) + " vanilla stations");
        return;
    }
    const radioxl::Build& build = *radioxl::g_build;
    const int vanilla = build.vanillaCount;
    uint64_t* const roster = fn.roster;
    uint8_t* const resolve = fn.resolve;
    uint8_t* const indexToName = fn.indexToName;
    uint8_t* const vehicleSet = fn.vehicleSet;
    uint64_t* const nameTable = fn.nameTable;
    uint8_t* const nameReader = fn.nameReader;
    uint8_t* const nameReader2 = fn.nameReader2;
    uint8_t* const handover = fn.handover;
    uint8_t* const receiverOn = sites.receiverOn;
    uint8_t* const vehicleLoadCold = sites.vehicleLoadCold;

    if (!TablesFilled(roster, nameTable))
    {
        return;
    }

    // The roster runs to the last custom station's enum value, reserved slots included; the dial
    // holds the vanilla stations and the custom stations only.
    AssignEnums(g_stations.size());
    const int total = g_enumEnd;
    const int dialCount = vanilla + static_cast<int>(g_stations.size());
    if (TooManyStations(total))
    {
        return;
    }
    void* fresh = AllocateNear(reinterpret_cast<uintptr_t>(resolve), total * sizeof(uint64_t));
    if (!fresh)
    {
        Log("could not allocate the new roster within rip-relative reach");
        return;
    }

    void* freshNames = AllocateNear(reinterpret_cast<uintptr_t>(nameReader), total * sizeof(uint64_t));
    if (!freshNames)
    {
        Log("could not allocate the new name table within rip-relative reach");
        return;
    }

    // The dial order. The vanilla stations' order is asked of the game's own switch, whose address is read
    // from the block verified above rather than resolved by hash.
    BuildDial(reinterpret_cast<DialSwitch>(Rel32Target(vehicleSet + kVehicleStepToDial)));

    // The next-station stub, built and made executable before any game byte is touched, so a
    // failure here still leaves the game unpatched.
    const size_t stubSize = StepStubSize(static_cast<size_t>(total), static_cast<size_t>(dialCount));
    void* freshStub = AllocateNear(reinterpret_cast<uintptr_t>(vehicleSet), stubSize);
    if (!freshStub)
    {
        Log("could not allocate the next-station stub within rip-relative reach");
        return;
    }
    auto* stub = static_cast<uint8_t*>(freshStub);
    if (!BuildStepStub(stub, reinterpret_cast<uintptr_t>(vehicleSet + build.stepTo), static_cast<uint32_t>(total),
                       static_cast<uint32_t>(dialCount)))
    {
        Log("the next-station stub cannot reach its site - nothing patched");
        return;
    }
    DWORD oldProtect = 0;
    if (!VirtualProtect(stub, stubSize, PAGE_EXECUTE_READ, &oldProtect))
    {
        Log("could not make the next-station stub executable - nothing patched");
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), stub, stubSize);

    int32_t dispStub = 0;
    if (!Rel32(reinterpret_cast<uintptr_t>(vehicleSet + kVehicleStepFrom + 5), reinterpret_cast<uintptr_t>(stub), dispStub))
    {
        Log("the next-station stub is out of reach of its site - nothing patched");
        return;
    }
    std::vector<uint8_t> detour(build.stepTo - kVehicleStepFrom, 0x90);
    detour[0] = 0xE9;
    std::memcpy(detour.data() + 1, &dispStub, sizeof(dispStub));

    // The name lookup the traffic hand-over and a car's save load call starts its answer at 0x100, its
    // "not found", and both callers drop an answer at or past the station total. Past enum 256 that
    // answer is a station, so a roster that long makes "not found" 0xFFFFFFFF, which every total is below.
    uint8_t* const lookup = handover + kHandoverCall + 5 + [&]() { int32_t d = 0; std::memcpy(&d, handover + kHandoverCall + 1, 4); return d; }();
    const uint8_t kLookupMiss[] = {0x41, 0xB9, 0x00, 0x01, 0x00, 0x00};  // mov r9d, 0x100
    const bool missPatch = total > 0x100;
    if (missPatch && std::memcmp(lookup + kLookupMissAt, kLookupMiss, sizeof(kLookupMiss)) != 0)
    {
        Log("the name lookup's \"not found\" is not mov r9d, 0x100 - nothing patched");
        return;
    }

    // The bound stubs, likewise built and made executable before any game byte is touched.
    const std::vector<BoundSite> bounds = BoundSites(resolve, indexToName, nameReader, nameReader2, vehicleSet, handover,
                                                     receiverOn, vehicleLoadCold, build, total);
    const size_t boundsSize = bounds.size() * kBoundStubSize;
    auto* boundStubs = static_cast<uint8_t*>(AllocateNear(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)), boundsSize));
    if (!boundStubs)
    {
        Log("could not allocate the bound stubs within rip-relative reach - nothing patched");
        return;
    }
    std::vector<std::vector<uint8_t>> boundDetours(bounds.size());
    for (size_t i = 0; i < bounds.size(); ++i)
    {
        uint8_t* const at = boundStubs + i * kBoundStubSize;
        if (!BuildBoundStub(at, bounds[i]) || !BoundDetour(bounds[i], at, boundDetours[i]))
        {
            Log(std::string("the ") + bounds[i].name + " bound stub is out of reach of its site - nothing patched");
            return;
        }
    }
    if (!VirtualProtect(boundStubs, boundsSize, PAGE_EXECUTE_READ, &oldProtect))
    {
        Log("could not make the bound stubs executable - nothing patched");
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), boundStubs, boundsSize);

    auto* table = static_cast<uint64_t*>(fresh);
    auto* names = static_cast<uint64_t*>(freshNames);
    FillTables(table, names, roster, nameTable, total);

    // Each table is allocated within reach of ONE reader, and the other reader of the same table
    // is only near it by the layout of this build, so every displacement is range-checked and the
    // patch abandoned if one does not fit. Nothing has been written yet.
    int32_t dispResolve = 0, dispIndex = 0, dispNames = 0;
    if (!Rel32(reinterpret_cast<uintptr_t>(resolve) + kResolveLeaDisp + 4, reinterpret_cast<uintptr_t>(table), dispResolve) ||
        !Rel32(reinterpret_cast<uintptr_t>(indexToName) + kIndexLeaDisp + 4, reinterpret_cast<uintptr_t>(table), dispIndex) ||
        !Rel32(reinterpret_cast<uintptr_t>(nameReader) + build.nameLea + 3 + 4, reinterpret_cast<uintptr_t>(names), dispNames))
    {
        Log("a roster table is out of rip-relative reach of one of its readers - nothing patched");
        return;
    }
    // Erasing the modulo leaves r8d holding the index the caller passed, which is what the bounds
    // check below already expects.
    const std::vector<uint8_t> nops(build.nameDivTo - kNameDivFrom, 0x90);

    // The second reader addresses the table from the image base, not from itself, so its
    // displacement is measured from there.
    const auto imageBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const int64_t fromBase = static_cast<int64_t>(reinterpret_cast<uintptr_t>(names)) -
                             static_cast<int64_t>(imageBase);
    if (!imageBase || fromBase > INT32_MAX || fromBase < INT32_MIN)
    {
        Log("the new name table is out of 32-bit reach of the image base - nothing patched");
        return;
    }
    const int32_t dispNames2 = static_cast<int32_t>(fromBase);

    const std::vector<uint8_t> nops2a(kName2Keep - kName2MovEax, 0x90);
    const std::vector<uint8_t> nops2b(build.name2DivTo - kName2DivFrom, 0x90);

    bool ok = WriteBytes(resolve + kResolveLeaDisp, &dispResolve, sizeof(dispResolve)) &&
              WriteBytes(nameReader2 + kName2MovEax, nops2a.data(), nops2a.size()) &&
              WriteBytes(nameReader2 + kName2DivFrom, nops2b.data(), nops2b.size()) &&
              WriteBytes(nameReader2 + build.name2Mov + 4, &dispNames2, sizeof(dispNames2)) &&
              WriteBytes(indexToName + kIndexLeaDisp, &dispIndex, sizeof(dispIndex)) &&
              WriteBytes(nameReader + build.nameLea + 3, &dispNames, sizeof(dispNames)) &&
              WriteBytes(nameReader + kNameDivFrom, nops.data(), nops.size()) &&
              WriteBytes(vehicleSet + kVehicleStepFrom, detour.data(), detour.size());
    for (size_t i = 0; ok && i < bounds.size(); ++i)
    {
        ok = WriteBytes(bounds[i].at, boundDetours[i].data(), boundDetours[i].size());
    }
    if (ok && missPatch)
    {
        const uint32_t notFound = 0xFFFFFFFF;
        ok = WriteBytes(lookup + kLookupMissAt + 2, &notFound, sizeof(notFound));
    }

    if (!ok)
    {
        Log("a write failed - the roster may be half patched, restart the game");
        return;
    }

    g_patched = true;
    g_receiverOn = receiverOn;
    const std::string dial = LogSlots(total);
    std::string boundList;
    for (const BoundSite& s : bounds)
    {
        boundList += (boundList.empty() ? "" : ", ") + std::string(s.name) + " " + Hex(reinterpret_cast<uintptr_t>(s.at)) +
                     " < " + std::to_string(s.bound);
    }
    Log("roster patched to " + std::to_string(total) + " stations at " +
        Hex(reinterpret_cast<uintptr_t>(table)) + ", vehicle next-station step detoured to " +
        Hex(reinterpret_cast<uintptr_t>(stub)) + ", " + std::to_string(bounds.size()) + " bounds detoured to " +
        Hex(reinterpret_cast<uintptr_t>(boundStubs)) + " (" + boundList + "), dial order " + dial);
}

// --- the script side of the manifest -----------------------------------------------------------
// The redscript half needs the same list, and it must not be declared twice. These hand it over.

// --- the script side of the manifest -----------------------------------------------------------
// Everything the redscript half needs, so the station is declared once in the manifest and read
// twice. String getters return "" and index getters 0 for anything out of range, so a caller that
// loops past the end gets nothing rather than a crash.

namespace
{
const Station* At(int32_t aIndex)
{
    if (!g_patched || aIndex < 0 || aIndex >= static_cast<int32_t>(g_stations.size()))
    {
        return nullptr;
    }
    return &g_stations[aIndex];
}

void OutString(RED4ext::CString* aOut, const std::string& aText)
{
    if (aOut)
    {
        *aOut = RED4ext::CString(aText.c_str());
    }
}
} // namespace

// --- segment starts (Segments.hpp): Next takes the oldest into the current one the getters read ---

void RadioXL_SegmentNext(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, bool* aOut, const RED4ext::rtti::IType*)
{
    ++aFrame->code;
    const bool taken = radioxl::segments::Next();
    if (aOut)
    {
        *aOut = taken;
    }
}

void RadioXL_SegmentStation(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CName* aOut, const RED4ext::rtti::IType*)
{
    ++aFrame->code;
    if (aOut)
    {
        *aOut = RED4ext::CName(radioxl::segments::g_current.station);
    }
}

void RadioXL_SegmentKind(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, int32_t* aOut, const RED4ext::rtti::IType*)
{
    ++aFrame->code;
    if (aOut)
    {
        *aOut = radioxl::segments::g_current.kind;
    }
}

void RadioXL_SegmentScene(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CString* aOut, const RED4ext::rtti::IType*)
{
    ++aFrame->code;
    const int32_t i = radioxl::segments::g_current.scene;
    if (aOut)
    {
        *aOut = RED4ext::CString(i >= 0 ? radioxl::segments::kScenes[i].path : "");
    }
}

void RadioXL_SegmentEntry(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CName* aOut, const RED4ext::rtti::IType*)
{
    ++aFrame->code;
    if (aOut)
    {
        *aOut = RED4ext::CName(radioxl::segments::g_current.entry);
    }
}

void RadioXL_StationCount(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, int32_t* aOut, const RED4ext::rtti::IType*)
{
    ++aFrame->code;
    if (aOut)
    {
        *aOut = g_patched ? static_cast<int32_t>(g_stations.size()) : 0;
    }
}

// The shard slot's station index, or -1 when the roster is not patched.
void RadioXL_ShardSlot(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, int32_t* aOut, const RED4ext::rtti::IType*)
{
    ++aFrame->code;
    if (!aOut)
    {
        return;
    }
    *aOut = -1;
    if (!g_patched)
    {
        return;
    }
    for (size_t i = 0; i < g_stations.size(); ++i)
    {
        if (g_stations[i].shard)
        {
            *aOut = static_cast<int32_t>(i);
            return;
        }
    }
}

// The dial order, for the script-side receivers. -1 when the roster is not patched or the value
// is off the dial, and the caller falls back to the vanilla maps.
void RadioXL_DialPosition(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, int32_t* aOut, const RED4ext::rtti::IType*)
{
    int32_t station = -1;
    RED4ext::GetParameter(aFrame, &station);
    ++aFrame->code;
    if (aOut)
    {
        const bool known = g_patched && station >= 0 && static_cast<size_t>(station) < g_position.size();
        *aOut = known ? g_position[station] : -1;
    }
}

void RadioXL_DialStation(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, int32_t* aOut, const RED4ext::rtti::IType*)
{
    int32_t position = -1;
    RED4ext::GetParameter(aFrame, &position);
    ++aFrame->code;
    if (aOut)
    {
        const bool known = g_patched && position >= 0 && static_cast<size_t>(position) < g_dial.size();
        *aOut = known ? g_dial[position] : -1;
    }
}

void RadioXL_StationName(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CName* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::GetParameter(aFrame, &index);
    ++aFrame->code;
    const Station* s = At(index);
    if (aOut)
    {
        *aOut = s ? RED4ext::CName(s->name.c_str()) : RED4ext::CName();
    }
}

void RadioXL_StationKey(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CName* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::GetParameter(aFrame, &index);
    ++aFrame->code;
    const Station* s = At(index);
    if (aOut)
    {
        *aOut = s ? RED4ext::CName(StationKey(s->name).c_str()) : RED4ext::CName();
    }
}

void RadioXL_StationDisplayName(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CString* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::GetParameter(aFrame, &index);
    ++aFrame->code;
    const Station* s = At(index);
    OutString(aOut, s ? radioxl::Label(*s) : std::string());
}

void RadioXL_StationIcon(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CString* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::GetParameter(aFrame, &index);
    ++aFrame->code;
    const Station* s = At(index);
    OutString(aOut, s ? s->icon : std::string());
}

void RadioXL_StationAtlas(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CString* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::GetParameter(aFrame, &index);
    ++aFrame->code;
    const Station* s = At(index);
    OutString(aOut, s ? s->atlas : std::string());
}

void RadioXL_StationNews(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, bool* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::GetParameter(aFrame, &index);
    ++aFrame->code;
    const Station* s = At(index);
    if (aOut)
    {
        *aOut = s && s->news;
    }
}

// Whether a station's songs are for shards only, by its name. False for a vanilla or unknown station.
void RadioXL_StationShardsOnly(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, bool* aOut, const RED4ext::rtti::IType*)
{
    RED4ext::CName station;
    RED4ext::GetParameter(aFrame, &station);
    ++aFrame->code;
    if (aOut)
    {
        *aOut = std::any_of(g_stations.begin(), g_stations.end(), [&](const Station& s)
                            { return s.shardsOnly && RED4ext::CName(s.name.c_str()) == station; });
    }
}

// The level trim for every track of a station, applied through AudioXL's SetGain once the row
// exists. RegisterSoundEx's own gain argument is stored in the engine's registry entry and never
// reaches the samples, so it is not the way to set this.
void RadioXL_StationGain(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, float* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::GetParameter(aFrame, &index);
    ++aFrame->code;
    const Station* s = At(index);
    if (aOut)
        *aOut = s ? s->gain : kDefaultGain;
}

// One track's own level, multiplied with the station's by script before SetGain. A track the
// manifest gave no gain answers 1.
// Equaliser presets, in their sorted order (Flat first).
void RadioXL_EqPresetCount(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, int32_t* aOut, const RED4ext::rtti::IType*)
{
    ++aFrame->code;
    if (aOut)
        *aOut = static_cast<int32_t>(radioxl::presets::g_presets.size());
}

void RadioXL_EqPresetName(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CString* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::GetParameter(aFrame, &index);
    ++aFrame->code;
    const auto* p = radioxl::presets::At(index);
    OutString(aOut, p ? p->name : std::string());
}

// A preset band's gain in dB with the preset's level trim already applied.
void RadioXL_EqPresetBand(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, float* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    int32_t band = -1;
    RED4ext::GetParameter(aFrame, &index);
    RED4ext::GetParameter(aFrame, &band);
    ++aFrame->code;
    const auto* p = radioxl::presets::At(index);
    if (aOut)
        *aOut = p && band >= 0 && band < static_cast<int32_t>(radioxl::presets::kBands) ? p->bands[band] + p->trim : 0.0f;
}

// Sets the text the game shows for a localization key, under both hash widths; empty text gives
// the key back to its loaded row. False when the lookup is not hooked.
void RadioXL_SetText(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, bool* aOut, const RED4ext::rtti::IType*)
{
    RED4ext::CString key;
    RED4ext::CString text;
    RED4ext::GetParameter(aFrame, &key);
    RED4ext::GetParameter(aFrame, &text);
    ++aFrame->code;
    const std::string k = key.c_str();
    const bool ok = !k.empty() && radioxl::text::Set(k, Fnv1a32(k), Fnv1a64(k), text.c_str());
    if (aOut)
        *aOut = ok;
}

// Writes a new preset file from nine band gains and reloads the presets; the new preset's index, or
// -1 (a name a preset cannot have), -2 (the name is taken) or -3 (the file could not be written).
void RadioXL_SavePreset(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, int32_t* aOut, const RED4ext::rtti::IType*)
{
    RED4ext::CString name;
    RED4ext::DynArray<int32_t> bands;
    RED4ext::GetParameter(aFrame, &name);
    RED4ext::GetParameter(aFrame, &bands);
    ++aFrame->code;
    const std::vector<int32_t> gains(bands.begin(), bands.end());
    const int32_t result = radioxl::presets::Save(PluginDirectory() / "presets", name.c_str(), gains,
                                                  [](const std::string& aLine) { Log(aLine); });
    if (aOut)
        *aOut = result;
}

void RadioXL_StationTrackGain(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, float* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    int32_t track = -1;
    RED4ext::GetParameter(aFrame, &index);
    RED4ext::GetParameter(aFrame, &track);
    ++aFrame->code;
    const Station* s = At(index);
    if (aOut)
    {
        *aOut = (s && track >= 0 && track < static_cast<int32_t>(s->tracks.size())) ? s->tracks[track].gain : kDefaultGain;
    }
}

void RadioXL_StationTrackCount(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, int32_t* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::GetParameter(aFrame, &index);
    ++aFrame->code;
    const Station* s = At(index);
    if (aOut)
    {
        *aOut = s ? static_cast<int32_t>(s->tracks.size()) : 0;
    }
}

void RadioXL_StationTrack(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CName* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    int32_t track = -1;
    RED4ext::GetParameter(aFrame, &index);
    RED4ext::GetParameter(aFrame, &track);
    ++aFrame->code;
    if (!aOut)
    {
        return;
    }
    const Station* s = At(index);
    *aOut = (s && track >= 0 && track < static_cast<int32_t>(s->tracks.size()))
                ? RED4ext::CName(TrackEvent(*s, track).c_str())
                : RED4ext::CName();
}

void RadioXL_StationTrackLegacy(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CName* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    int32_t track = -1;
    RED4ext::GetParameter(aFrame, &index);
    RED4ext::GetParameter(aFrame, &track);
    ++aFrame->code;
    if (!aOut)
    {
        return;
    }
    const Station* s = At(index);
    *aOut = (s && track >= 0 && track < static_cast<int32_t>(s->tracks.size()))
                ? RED4ext::CName(LegacyTrackEvent(*s, track).c_str())
                : RED4ext::CName();
}

void RadioXL_StationTrackKey(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CName* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    int32_t track = -1;
    RED4ext::GetParameter(aFrame, &index);
    RED4ext::GetParameter(aFrame, &track);
    ++aFrame->code;
    if (!aOut)
    {
        return;
    }
    const Station* s = At(index);
    *aOut = (s && track >= 0 && track < static_cast<int32_t>(s->tracks.size()))
                ? RED4ext::CName(TrackKey(*s, track).c_str())
                : RED4ext::CName();
}

// An absolute path, because AudioXL's RegisterSound takes one and the station mod's folder is the
// only place the file is known to be. A stream track answers its URL, which AudioXL takes in place of
// a path.
void RadioXL_StationTrackFile(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CString* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    int32_t track = -1;
    RED4ext::GetParameter(aFrame, &index);
    RED4ext::GetParameter(aFrame, &track);
    ++aFrame->code;
    const Station* s = At(index);
    if (s && track >= 0 && track < static_cast<int32_t>(s->tracks.size()))
    {
        if (!s->tracks[track].url.empty())
        {
            OutString(aOut, s->tracks[track].url);
            return;
        }
        const auto full = std::filesystem::u8path(s->folder) / std::filesystem::u8path(s->tracks[track].file);
        OutString(aOut, Utf8(full));
        return;
    }
    OutString(aOut, std::string());
}

// Seconds, from the file's headers: the event table row's duration, which the station schedules
// its next track against.
void RadioXL_StationTrackDuration(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, float* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    int32_t track = -1;
    RED4ext::GetParameter(aFrame, &index);
    RED4ext::GetParameter(aFrame, &track);
    ++aFrame->code;
    const Station* s = At(index);
    if (aOut)
    {
        *aOut = (s && track >= 0 && track < static_cast<int32_t>(s->tracks.size()))
                    ? s->tracks[track].duration
                    : 0.0f;
    }
}

// The value a localization row is INDEXED by. A row whose primaryKey is 0 resolves for nothing.
void RadioXL_StationKeyHash(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, uint64_t* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::GetParameter(aFrame, &index);
    ++aFrame->code;
    const Station* s = At(index);
    if (aOut)
    {
        *aOut = s ? Fnv1a32(StationKey(s->name)) : 0;
    }
}

void RadioXL_StationTrackKeyHash(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, uint64_t* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    int32_t track = -1;
    RED4ext::GetParameter(aFrame, &index);
    RED4ext::GetParameter(aFrame, &track);
    ++aFrame->code;
    if (!aOut)
    {
        return;
    }
    const Station* s = At(index);
    *aOut = (s && track >= 0 && track < static_cast<int32_t>(s->tracks.size()))
                ? Fnv1a32(TrackKey(*s, track))
                : 0;
}

// The 64-bit width of the same key. The game keeps its localization rows sorted by primaryKey and
// finds one by binary search, and a key is registered under both widths so either resolves.
void RadioXL_StationKeyHash64(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, uint64_t* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::GetParameter(aFrame, &index);
    ++aFrame->code;
    const Station* s = At(index);
    if (aOut)
    {
        *aOut = s ? Fnv1a64(StationKey(s->name)) : 0;
    }
}

void RadioXL_StationTrackKeyHash64(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, uint64_t* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    int32_t track = -1;
    RED4ext::GetParameter(aFrame, &index);
    RED4ext::GetParameter(aFrame, &track);
    ++aFrame->code;
    if (!aOut)
    {
        return;
    }
    const Station* s = At(index);
    *aOut = (s && track >= 0 && track < static_cast<int32_t>(s->tracks.size()))
                ? Fnv1a64(TrackKey(*s, track))
                : 0;
}

// A station ident goes into the station's blips, which the engine schedules between songs itself.
void RadioXL_StationTrackIsIdent(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, bool* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    int32_t track = -1;
    RED4ext::GetParameter(aFrame, &index);
    RED4ext::GetParameter(aFrame, &track);
    ++aFrame->code;
    const Station* s = At(index);
    if (aOut)
    {
        *aOut = s && track >= 0 && track < static_cast<int32_t>(s->tracks.size()) && s->tracks[track].ident;
    }
}

void RadioXL_StationTrackTitle(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CString* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    int32_t track = -1;
    RED4ext::GetParameter(aFrame, &index);
    RED4ext::GetParameter(aFrame, &track);
    ++aFrame->code;
    const Station* s = At(index);
    OutString(aOut, (s && track >= 0 && track < static_cast<int32_t>(s->tracks.size()))
                        ? s->tracks[track].title
                        : std::string());
}

// --- the script API's reads ------------------------------------------------------------------

// A station's frequency by its ERadioStationList value, vanilla or custom. -1 when unknown.
void RadioXL_Frequency(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, float* aOut, const RED4ext::rtti::IType*)
{
    int32_t station = -1;
    RED4ext::GetParameter(aFrame, &station);
    ++aFrame->code;
    if (!aOut)
    {
        return;
    }
    if (station >= 0 && station < VanillaCount())
    {
        *aOut = kVanillaFrequency[station];
        return;
    }
    const bool custom = station >= 0 && static_cast<size_t>(station) < g_slotOf.size();
    const Station* s = custom ? At(g_slotOf[station]) : nullptr;
    *aOut = s ? s->frequency : -1.0f;
}

// A custom station's ERadioStationList value, -1 past the last. Custom stations skip the enum
// values the game keeps for the police scanner and Kurtz, so this is the only way to the value.
void RadioXL_SlotEnum(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, int32_t* aOut, const RED4ext::rtti::IType*)
{
    int32_t slot = -1;
    RED4ext::GetParameter(aFrame, &slot);
    ++aFrame->code;
    if (aOut)
    {
        const bool known = g_patched && slot >= 0 && static_cast<size_t>(slot) < g_enumOf.size();
        *aOut = known ? g_enumOf[slot] : -1;
    }
}

// The custom station an ERadioStationList value belongs to, -1 for a vanilla or reserved one.
void RadioXL_EnumSlot(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, int32_t* aOut, const RED4ext::rtti::IType*)
{
    int32_t station = -1;
    RED4ext::GetParameter(aFrame, &station);
    ++aFrame->code;
    if (aOut)
    {
        const bool known = g_patched && station >= 0 && static_cast<size_t>(station) < g_slotOf.size();
        *aOut = known ? g_slotOf[station] : -1;
    }
}

// One past the highest ERadioStationList value a station has: the bound of a loop over enum values,
// which is larger than the dial when a reserved slot sits inside it.
void RadioXL_EnumEnd(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, int32_t* aOut, const RED4ext::rtti::IType*)
{
    ++aFrame->code;
    if (aOut)
    {
        *aOut = g_patched ? g_enumEnd : VanillaCount();
    }
}

// How many stations the game itself has: enum values 0 to this minus one are vanilla.
void RadioXL_VanillaCount(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, int32_t* aOut, const RED4ext::rtti::IType*)
{
    ++aFrame->code;
    if (aOut)
    {
        *aOut = VanillaCount();
    }
}

// The folder the station's manifest sits in, which is the station mod's own name for it.
void RadioXL_StationSource(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CString* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::GetParameter(aFrame, &index);
    ++aFrame->code;
    const Station* s = At(index);
    OutString(aOut, s ? Utf8(std::filesystem::u8path(s->folder).filename()) : std::string());
}

void RadioXL_StationDescription(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CString* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::CString language;
    RED4ext::GetParameter(aFrame, &index);
    RED4ext::GetParameter(aFrame, &language);
    ++aFrame->code;
    const Station* s = At(index);
    OutString(aOut, s ? radioxl::Description(*s, language.c_str()) : std::string());
}

void RadioXL_StationExtension(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, RED4ext::CString* aOut, const RED4ext::rtti::IType*)
{
    int32_t index = -1;
    RED4ext::CString mod;
    RED4ext::GetParameter(aFrame, &index);
    RED4ext::GetParameter(aFrame, &mod);
    ++aFrame->code;
    const Station* s = At(index);
    OutString(aOut, s ? radioxl::Extension(*s, mod.c_str()) : std::string());
}

// Seconds since the station's current slot began, from the engine's own station clock, vanilla
// stations included. Negative when the station is not in the manager or the read faulted.
void RadioXL_StationPosition(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, float* aOut, const RED4ext::rtti::IType*)
{
    RED4ext::CName station;
    RED4ext::GetParameter(aFrame, &station);
    ++aFrame->code;
    float seconds = -1.0f;
    if (!radioxl::clock::SafeReadClock(station.hash, &seconds))
    {
        seconds = -1.0f;
    }
    if (aOut)
    {
        *aOut = seconds;
    }
}

// A CName built from a string carries the hash but not the string, so anything that prints or
// resolves it by text sees nothing. Registering the pair costs nothing and makes logs readable.
void PoolNames()
{
    for (const auto& station : g_stations)
    {
        RED4ext::CNamePool::Add(station.name.c_str());
        RED4ext::CNamePool::Add(StationKey(station.name).c_str());
        for (size_t i = 0; i < station.tracks.size(); ++i)
        {
            RED4ext::CNamePool::Add(TrackEvent(station, i).c_str());
            RED4ext::CNamePool::Add(TrackKey(station, i).c_str());
            RED4ext::CNamePool::Add(LegacyTrackEvent(station, i).c_str());
        }
    }
}

// A switch that lives in Wwise's mix: the "Mute the radio when..." switches 0 combat music, 1 police music,
// 2 voices, 3 megabuilding music and 4 menus. `mute` true is the game's own behaviour.
void RadioXL_SetMixSwitch(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, bool* aOut, const RED4ext::rtti::IType*)
{
    int32_t which = -1;
    bool mute = true;
    RED4ext::GetParameter(aFrame, &which);
    RED4ext::GetParameter(aFrame, &mute);
    ++aFrame->code;
    radioxl::mix::Set(which, mute);
    if (which == radioxl::mix::kVoices)
    {
        radioxl::eq::SetVoicesDuck(mute);
    }
    if (aOut)
        *aOut = radioxl::mix::g_ready;
}

// Script says the pause menu is opening or has closed, ahead of the audio pause it causes.
void RadioXL_SetPauseMenuOpen(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, bool* aOut, const RED4ext::rtti::IType*)
{
    bool open = false;
    RED4ext::GetParameter(aFrame, &open);
    ++aFrame->code;
    radioxl::mix::SetPauseMenuOpen(open);
    if (aOut)
        *aOut = radioxl::mix::g_ready;
}

// The player radio's boost above the game's own level, in dB (0 to 12).
void RadioXL_SetMixBoost(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, bool* aOut, const RED4ext::rtti::IType*)
{
    float db = 0.0f;
    RED4ext::GetParameter(aFrame, &db);
    ++aFrame->code;
    radioxl::mix::SetBoost(db);
    if (aOut)
        *aOut = radioxl::mix::g_ready && radioxl::mix::g_busSetAkProp;
}

// The player radio's equaliser on or off (the game's own sound).
void RadioXL_SetEqEnabled(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, bool* aOut, const RED4ext::rtti::IType*)
{
    bool on = true;
    RED4ext::GetParameter(aFrame, &on);
    ++aFrame->code;
    radioxl::eq::SetEnabled(on);
    if (aOut)
        *aOut = radioxl::eq::g_setBusEffect != nullptr;
}

// One equaliser band's gain in dB (0 to 8, 63 Hz to 16 kHz; 0 dB = flat).
void RadioXL_SetEqBand(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, bool* aOut, const RED4ext::rtti::IType*)
{
    int32_t band = -1;
    float db = 0.0f;
    RED4ext::GetParameter(aFrame, &band);
    RED4ext::GetParameter(aFrame, &db);
    ++aFrame->code;
    radioxl::eq::SetBand(band, db);
    if (aOut)
        *aOut = radioxl::eq::g_setRtpc != nullptr;
}

// A processing stage's threshold (which 0) or output gain (which 1) in dB; stages as RadioXL_SetProcessing.
void RadioXL_SetProcessingValue(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, bool* aOut, const RED4ext::rtti::IType*)
{
    int32_t stage = -1;
    int32_t which = -1;
    float db = 0.0f;
    RED4ext::GetParameter(aFrame, &stage);
    RED4ext::GetParameter(aFrame, &which);
    RED4ext::GetParameter(aFrame, &db);
    ++aFrame->code;
    radioxl::eq::SetProcessingValue(stage, which, db);
    if (aOut)
        *aOut = radioxl::eq::g_setRtpc != nullptr;
}

// A processing stage on or off: 0 the AGC, 1 the peak compressor, 2 the limiter. Off is the game's own sound.
void RadioXL_SetProcessing(RED4ext::IScriptable*, RED4ext::CStackFrame* aFrame, bool* aOut, const RED4ext::rtti::IType*)
{
    int32_t stage = -1;
    bool on = false;
    RED4ext::GetParameter(aFrame, &stage);
    RED4ext::GetParameter(aFrame, &on);
    ++aFrame->code;
    radioxl::eq::SetStage(stage, on);
    if (aOut)
        *aOut = radioxl::eq::g_setBusEffect != nullptr;
}

bool MixUpdate(RED4ext::CGameApplication*)
{
    radioxl::mix::Tick();
    radioxl::mix::ReleaseHeldMount();
    radioxl::eq::Tick();
    radioxl::turndown::Tick();
    return false;
}

void RegisterNatives()
{
    PoolNames();

    auto* rtti = RED4ext::CRTTISystem::Get();

    // Each native has its own return type, so registration goes through a template rather than a
    // table of void pointers - CGlobalFunction::Create deduces the signature from the function.
    const auto reg = [rtti](const char* aName, auto aFn, const char* aReturn, int aParams)
    {
        const std::string full = std::string("RadioXL.") + aName;
        auto* fn = RED4ext::CGlobalFunction::Create(full.c_str(), aName, aFn);
        fn->flags.isNative = true;
        if (aParams >= 1)
        {
            fn->AddParam("Int32", "index");
        }
        if (aParams >= 2)
        {
            fn->AddParam("Int32", "track");
        }
        fn->SetReturnType(aReturn);
        rtti->RegisterFunction(fn);
    };

    reg("RadioXL_StationCount", &RadioXL_StationCount, "Int32", 0);
    reg("RadioXL_SegmentNext", &RadioXL_SegmentNext, "Bool", 0);
    reg("RadioXL_SegmentStation", &RadioXL_SegmentStation, "CName", 0);
    reg("RadioXL_SegmentKind", &RadioXL_SegmentKind, "Int32", 0);
    reg("RadioXL_SegmentScene", &RadioXL_SegmentScene, "String", 0);
    reg("RadioXL_SegmentEntry", &RadioXL_SegmentEntry, "CName", 0);
    reg("RadioXL_ShardSlot", &RadioXL_ShardSlot, "Int32", 0);
    reg("RadioXL_SlotEnum", &RadioXL_SlotEnum, "Int32", 1);
    reg("RadioXL_EnumSlot", &RadioXL_EnumSlot, "Int32", 1);
    reg("RadioXL_EnumEnd", &RadioXL_EnumEnd, "Int32", 0);
    reg("RadioXL_VanillaCount", &RadioXL_VanillaCount, "Int32", 0);
    reg("RadioXL_DialPosition", &RadioXL_DialPosition, "Int32", 1);
    reg("RadioXL_DialStation", &RadioXL_DialStation, "Int32", 1);
    reg("RadioXL_StationName", &RadioXL_StationName, "CName", 1);
    reg("RadioXL_StationKey", &RadioXL_StationKey, "CName", 1);
    reg("RadioXL_StationDisplayName", &RadioXL_StationDisplayName, "String", 1);
    reg("RadioXL_StationIcon", &RadioXL_StationIcon, "String", 1);
    reg("RadioXL_StationAtlas", &RadioXL_StationAtlas, "String", 1);
    reg("RadioXL_StationNews", &RadioXL_StationNews, "Bool", 1);
    reg("RadioXL_StationGain", &RadioXL_StationGain, "Float", 1);
    reg("RadioXL_StationTrackGain", &RadioXL_StationTrackGain, "Float", 2);
    reg("RadioXL_EqPresetCount", &RadioXL_EqPresetCount, "Int32", 0);
    reg("RadioXL_EqPresetName", &RadioXL_EqPresetName, "String", 1);
    reg("RadioXL_EqPresetBand", &RadioXL_EqPresetBand, "Float", 2);
    reg("RadioXL_StationTrackCount", &RadioXL_StationTrackCount, "Int32", 1);
    reg("RadioXL_StationTrack", &RadioXL_StationTrack, "CName", 2);
    reg("RadioXL_StationTrackKey", &RadioXL_StationTrackKey, "CName", 2);
    reg("RadioXL_StationTrackLegacy", &RadioXL_StationTrackLegacy, "CName", 2);
    reg("RadioXL_StationTrackFile", &RadioXL_StationTrackFile, "String", 2);
    reg("RadioXL_StationTrackTitle", &RadioXL_StationTrackTitle, "String", 2);
    reg("RadioXL_StationTrackIsIdent", &RadioXL_StationTrackIsIdent, "Bool", 2);
    reg("RadioXL_StationTrackDuration", &RadioXL_StationTrackDuration, "Float", 2);
    reg("RadioXL_StationKeyHash", &RadioXL_StationKeyHash, "Uint64", 1);
    reg("RadioXL_StationTrackKeyHash", &RadioXL_StationTrackKeyHash, "Uint64", 2);
    reg("RadioXL_StationKeyHash64", &RadioXL_StationKeyHash64, "Uint64", 1);
    reg("RadioXL_StationTrackKeyHash64", &RadioXL_StationTrackKeyHash64, "Uint64", 2);
    reg("RadioXL_StationSource", &RadioXL_StationSource, "String", 1);
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_Frequency", "RadioXL_Frequency", &RadioXL_Frequency);
        fn->flags.isNative = true;
        fn->AddParam("Int32", "station");
        fn->SetReturnType("Float");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_StationDescription", "RadioXL_StationDescription",
                                                    &RadioXL_StationDescription);
        fn->flags.isNative = true;
        fn->AddParam("Int32", "index");
        fn->AddParam("String", "language");
        fn->SetReturnType("String");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_StationExtension", "RadioXL_StationExtension",
                                                    &RadioXL_StationExtension);
        fn->flags.isNative = true;
        fn->AddParam("Int32", "index");
        fn->AddParam("String", "mod");
        fn->SetReturnType("String");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_StationPosition", "RadioXL_StationPosition",
                                                    &RadioXL_StationPosition);
        fn->flags.isNative = true;
        fn->AddParam("CName", "station");
        fn->SetReturnType("Float");
        rtti->RegisterFunction(fn);
    }

    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_StationShardsOnly", "RadioXL_StationShardsOnly",
                                                    &RadioXL_StationShardsOnly);
        fn->flags.isNative = true;
        fn->AddParam("CName", "station");
        fn->SetReturnType("Bool");
        rtti->RegisterFunction(fn);
    }

    // The schedule natives take station and track NAMES, not roster indices: the song keys ask
    // about vanilla stations as often as custom ones.
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_StationRemaining", "RadioXL_StationRemaining",
                                                    &RadioXL_StationRemaining);
        fn->flags.isNative = true;
        fn->AddParam("CName", "station");
        fn->SetReturnType("array:CName");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_StationTracks", "RadioXL_StationTracks",
                                                    &RadioXL_StationTracks);
        fn->flags.isNative = true;
        fn->AddParam("CName", "station");
        fn->SetReturnType("array:CName");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_SetMixSwitch", "RadioXL_SetMixSwitch",
                                                    &RadioXL_SetMixSwitch);
        fn->flags.isNative = true;
        fn->AddParam("Int32", "which");
        fn->AddParam("Bool", "mute");
        fn->SetReturnType("Bool");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_SetEqEnabled", "RadioXL_SetEqEnabled",
                                                    &RadioXL_SetEqEnabled);
        fn->flags.isNative = true;
        fn->AddParam("Bool", "on");
        fn->SetReturnType("Bool");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_SetPauseMenuOpen", "RadioXL_SetPauseMenuOpen",
                                                    &RadioXL_SetPauseMenuOpen);
        fn->flags.isNative = true;
        fn->AddParam("Bool", "open");
        fn->SetReturnType("Bool");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_SetProcessingValue", "RadioXL_SetProcessingValue",
                                                    &RadioXL_SetProcessingValue);
        fn->flags.isNative = true;
        fn->AddParam("Int32", "stage");
        fn->AddParam("Int32", "which");
        fn->AddParam("Float", "db");
        fn->SetReturnType("Bool");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_SetProcessing", "RadioXL_SetProcessing",
                                                    &RadioXL_SetProcessing);
        fn->flags.isNative = true;
        fn->AddParam("Int32", "stage");
        fn->AddParam("Bool", "on");
        fn->SetReturnType("Bool");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_SetText", "RadioXL_SetText", &RadioXL_SetText);
        fn->flags.isNative = true;
        fn->AddParam("String", "key");
        fn->AddParam("String", "text");
        fn->SetReturnType("Bool");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_SavePreset", "RadioXL_SavePreset",
                                                    &RadioXL_SavePreset);
        fn->flags.isNative = true;
        fn->AddParam("String", "name");
        fn->AddParam("array:Int32", "bands");
        fn->SetReturnType("Int32");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_SetEqBand", "RadioXL_SetEqBand",
                                                    &RadioXL_SetEqBand);
        fn->flags.isNative = true;
        fn->AddParam("Int32", "band");
        fn->AddParam("Float", "db");
        fn->SetReturnType("Bool");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_SetMixBoost", "RadioXL_SetMixBoost",
                                                    &RadioXL_SetMixBoost);
        fn->flags.isNative = true;
        fn->AddParam("Float", "db");
        fn->SetReturnType("Bool");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_StationConsume", "RadioXL_StationConsume",
                                                    &RadioXL_StationConsume);
        fn->flags.isNative = true;
        fn->AddParam("CName", "station");
        fn->AddParam("CName", "track");
        fn->AddParam("Bool", "countPick");
        fn->AddParam("Bool", "refill");
        fn->SetReturnType("Int32");
        rtti->RegisterFunction(fn);
    }
    {
        auto* fn = RED4ext::CGlobalFunction::Create("RadioXL.RadioXL_StationSetRemaining", "RadioXL_StationSetRemaining",
                                                    &RadioXL_StationSetRemaining);
        fn->flags.isNative = true;
        fn->AddParam("CName", "station");
        fn->AddParam("array:CName", "tracks");
        fn->SetReturnType("Int32");
        rtti->RegisterFunction(fn);
    }
}
} // namespace

// The running game's file version, which RED4ext compares with the one a plugin declares.
RED4ext::v1::FileVer GameFileVersion()
{
    const HMODULE image = GetModuleHandleW(nullptr);
    const HRSRC found = FindResourceW(image, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(16));  // RT_VERSION
    const HGLOBAL loaded = found ? LoadResource(image, found) : nullptr;
    const auto* data = loaded ? static_cast<const uint8_t*>(LockResource(loaded)) : nullptr;
    const size_t size = found ? SizeofResource(image, found) : 0;
    for (size_t i = 0; data && i + sizeof(VS_FIXEDFILEINFO) <= size; i += sizeof(DWORD))
    {
        VS_FIXEDFILEINFO info;
        std::memcpy(&info, data + i, sizeof(info));
        if (info.dwSignature == 0xFEEF04BD)
        {
            return RED4EXT_V1_FILEVER(HIWORD(info.dwFileVersionMS), LOWORD(info.dwFileVersionMS),
                                      HIWORD(info.dwFileVersionLS), LOWORD(info.dwFileVersionLS));
        }
    }
    return RED4EXT_V1_FILEVER(0, 0, 0, 0);
}

RED4EXT_C_EXPORT void RED4EXT_CALL Query(RED4ext::v1::PluginInfo* aInfo)
{
    aInfo->name = L"RadioXL";
    aInfo->author = L"Spuddeh";
    aInfo->version = RED4EXT_V1_SEMVER(1, 2, 0);
    // RED4ext loads a plugin only on the exact version it declares, and this one supports two: 2.5 is
    // declared on 2.5, and 2.51 everywhere else, so any other game still refuses it.
    const RED4ext::v1::FileVer game = GameFileVersion();
    const RED4ext::v1::FileVer v250 = RED4EXT_V1_RUNTIME_VERSION_2_50;
    const bool is250 = game.major == v250.major && game.minor == v250.minor && game.build == v250.build &&
                       game.revision == v250.revision;
    aInfo->runtime = is250 ? v250 : RED4EXT_V1_RUNTIME_VERSION_2_51;
    aInfo->sdk = RED4EXT_V1_SDK_VERSION_CURRENT;
}

RED4EXT_C_EXPORT uint32_t RED4EXT_CALL Supports()
{
    return RED4EXT_API_VERSION_1;
}

RED4EXT_C_EXPORT bool RED4EXT_CALL Main(RED4ext::v1::PluginHandle aHandle,
                                        RED4ext::v1::EMainReason aReason, const RED4ext::v1::Sdk* aSdk)
{
    if (aReason == RED4ext::v1::EMainReason::Load)
    {
        g_sdk = aSdk;
        g_handle = aHandle;

        LoadManifests();
        AddShardSlot();
        radioxl::text::g_log = &Log;
        radioxl::text::Hook(&ResolveByHash, aSdk, aHandle);
        PatchRoster();
        radioxl::segments::g_log = &Log;
        radioxl::segments::Hook(&ResolveByHash, &AllocateNear, &WriteBytes, aSdk, aHandle);
        if (g_patched)
        {
            // A car switched on with no station picks from its whole startup list, not only the
            // entries the game's own buffer holds.
            radioxl::startup::g_log = &Log;
            if (radioxl::g_build->inlinedRoster)
            {
                radioxl::startup::Install251(&ResolveByHash, &AllocateNear, &WriteBytes);
            }
            else if (g_receiverOn)
            {
                radioxl::startup::Install(g_receiverOn, &AllocateNear, &WriteBytes);
            }
        }
        // The equaliser and the mix switches act on the player radio whichever station plays, so they
        // need an identified build and no custom station. They reach the bank's curves through the
        // broadcaster's curve loader hook.
        if (radioxl::g_build)
        {
            // Custom stations broadcast past 255, where nothing else does. If the broadcaster cannot
            // be widened they keep the game's own formula for their channels.
            radioxl::broadcast::g_log = &Log;
            if (radioxl::broadcast::Widen(&ResolveByHash, &WriteBytes, aSdk, aHandle))
            {
                radioxl::mix::g_log = &Log;
                radioxl::eq::g_log = &Log;
                radioxl::eq::Init(&ResolveByHash);
                if (radioxl::mix::Init(&ResolveByHash))
                {
                    radioxl::broadcast::g_mixMatch = &radioxl::mix::Match;
                    radioxl::broadcast::g_mixPoints = &radioxl::mix::Points;
                    radioxl::broadcast::g_mixRemember = &radioxl::mix::Remember;
                    radioxl::mix::g_onSpeaking = &radioxl::eq::SetSpeaking;
                    radioxl::turndown::g_log = &Log;
                    radioxl::turndown::Init(&ResolveByHash);
                    radioxl::broadcast::g_collect = &radioxl::turndown::Collect;
                    static RED4ext::v1::GameState mixState{.OnEnter = nullptr, .OnUpdate = MixUpdate, .OnExit = nullptr};
                    aSdk->gameStates->Add(aHandle, RED4ext::EGameStateType::Running, &mixState);
                    radioxl::mix::HookRadioUpdate(&ResolveByHash, aSdk, aHandle);
                    radioxl::mix::HookSetRtpc(&ResolveByHash, aSdk, aHandle);
                }
                if (g_patched)
                {
                    std::vector<int> ids;
                    for (const int32_t e : g_enumOf)
                    {
                        ids.push_back(e + 8);
                    }
                    radioxl::channels::Init(ids, static_cast<int>(radioxl::broadcast::kChannels), &Log);
                    radioxl::channels::Patch(&ResolveByHash, &AllocateNear, &WriteBytes);
                }
            }
            else
            {
                Log("channels: custom stations keep the game's formula channels, which other sounds may share");
            }
        }
        // The engine names a station's current track by the 32-bit hash its localization row is
        // indexed by, so that is the key the clock matches on.
        radioxl::clock::Start(aSdk, aHandle, g_stations, &TrackEvent,
                              [](const Station& s, size_t i) { return static_cast<uint64_t>(Fnv1a32(TrackKey(s, i))); });

        RED4ext::CRTTISystem::Get()->AddRegisterCallback(&RegisterNatives);
    }
    return true;
}
