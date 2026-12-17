// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: When a DJ line, a news bulletin, an ad or a station ident starts, on any station.
//              `RadioStation::PlayAnnouncement` leaves a scene and its entry on the station, and
//              two engine functions are hooked (2.51 has the first inside the station's update): `DoPlayAnnouncement` starts that scene (its one
//              caller, `TryPlayRequestedSound`, runs a request once) and `PlayBlip` runs every
//              frame of an ident, starting one when the station has none. Each start is queued; `Segments.reds` drains the queue and sends
//              `RadioXL/SegmentStarted`.
// File Version: 1.0.0
// ======================================================================================
//
// **A scene reaches the engine as a path hash**, so the kind comes from the announcement scenes
// `base\media\radio\radio_content.questphase` uses, each hashed at load. Stanley's `radio_00_news`
// carries his greetings and chat beside the news; there the entry decides: `in_time_*` and
// `in_fluff_*` are DJ talk, every other entry is news.

#pragma once

#include <Windows.h>

#include <RED4ext/RED4ext.hpp>

#include "Build.hpp"
#include "Sites251.hpp"

#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace radioxl::segments
{

enum Kind : int32_t
{
    kDj = 0,
    kNews = 1,
    kAd = 2,
    kIdent = 3,
    kByEntry = 4,  // only in the scene table: decided by the entry
};

struct Scene
{
    const char* path;
    Kind kind;
};

constexpr Scene kScenes[] = {
    {R"(base\media\fluff\scenes\n54_news\n54_news_10_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\n54_news\n54_news_1_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\n54_news\n54_news_2_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\n54_news\n54_news_3_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\n54_news\n54_news_4_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\n54_news\n54_news_5_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\n54_news\n54_news_6_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\n54_news\n54_news_7_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\n54_news\n54_news_9_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\wns_news\wns_news_01_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\wns_news\wns_news_02_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\wns_news\wns_news_03_ardio.scene)", kNews},
    {R"(base\media\fluff\scenes\wns_news\wns_news_04_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\wns_news\wns_news_05_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\wns_news\wns_news_06_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\wns_news\wns_news_07_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\wns_news\wns_news_08_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\wns_news\wns_news_09_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\wns_news\wns_news_10_radio.scene)", kNews},
    {R"(base\media\fluff\scenes\ybimb\ybimb_1_radio.scene)", kAd},
    {R"(base\media\fluff\scenes\ybimb\ybimb_2_radio.scene)", kAd},
    {R"(base\media\fluff\scenes\ybimb\ybimb_3.scene)", kAd},
    {R"(base\media\fluff\scenes\ybimb\ybimb_4.scene)", kAd},
    {R"(base\media\fluff\scenes\ybimb\ybimb_5.scene)", kAd},
    {R"(base\media\fluff\scenes\ybimb\ybimb_6.scene)", kAd},
    {R"(base\media\radio\scenes\radio_00_news.scene)", kByEntry},
    {R"(base\media\radio\scenes\radio_01_conspiracy.scene)", kDj},
    {R"(base\media\radio\scenes\radio_growl.scene)", kDj},
    {R"(ep1\media\fluff\scenes\ep1_ybimp.scene)", kAd},
    {R"(ep1\media\radio\scenes\ep1_radio_03_kurt.scene)", kDj},
    {R"(ep1\media\radio\scenes\ep1_radio_04_mike.scene)", kDj},
    {R"(ep1\media\radio\scenes\ep1_radio_05_news.scene)", kNews},
    {R"(ep1\media\radio\scenes\ep1_radio_06_n54.scene)", kNews},
    {R"(ep1\media\radio\scenes\ep1_radio_07_wns.scene)", kNews},
    {R"(ep1\quest\main_quests\q306\scenes\q306_tv_bit.scene)", kNews},
};

// 2.5: audio::RadioStation::DoPlayAnnouncement() 0xa8a6b4, PlayBlip() 0x274ad84.
constexpr uint32_t kHashDoPlayAnnouncement = 2913079657;
constexpr uint32_t kHashPlayBlip = 70520146;
constexpr uint8_t kDoPlayAnnouncementLead[] = {0x40, 0x53, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xD9};
constexpr uint8_t kPlayBlipLead251[] = {0x40, 0x55, 0x56, 0x41, 0x54, 0x41, 0x57};
constexpr uint8_t kPlayBlipLead[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18, 0x48, 0x89, 0x70, 0x20};

constexpr size_t kVtblGetName = 0x70;  // the station's name, as Clock.hpp reads it
constexpr size_t kQueuedScene = 0x1f8;  // PlayAnnouncement (0xa8a53c) leaves the scene here ...
constexpr size_t kQueuedEntry = 0x200;  // ... and its entry here
constexpr size_t kCurrentBlip = 0x178;  // the ident playing, its event name; 0 until PlayBlip picks one
constexpr size_t kQueueLimit = 256;

using StationFn = void (*)(void*);
using GetNameFn = void (*)(void*, uint64_t*);

struct Start
{
    uint64_t station;
    Kind kind;
    int32_t scene;   // index into kScenes, -1 for a scene not in it
    uint64_t entry;  // the entry CName, or the ident's event
};

inline StationFn g_origDoPlayAnnouncement = nullptr;
inline StationFn g_origPlayBlip = nullptr;
inline uint64_t g_sceneHash[sizeof(kScenes) / sizeof(kScenes[0])] = {};
inline std::mutex g_lock;
inline std::deque<Start> g_queue;
inline Start g_current{};
inline void (*g_log)(const std::string&) = nullptr;

inline void Log(const std::string& aText)
{
    if (g_log)
    {
        g_log("segments: " + aText);
    }
}

// FNV-1a 64 of the lower-case path, which is what a res::ResourcePath holds.
inline uint64_t PathHash(const char* aPath)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (const char* p = aPath; *p; ++p)
    {
        char c = *p;
        if (c >= 'A' && c <= 'Z')
        {
            c = static_cast<char>(c - 'A' + 'a');
        }
        if (c == '/')
        {
            c = '\\';
        }
        h ^= static_cast<uint8_t>(c);
        h *= 0x100000001b3ull;
    }
    return h;
}

inline uint64_t StationName(void* aStation)
{
    uint64_t name = 0;
    const auto vtbl = *reinterpret_cast<uintptr_t*>(aStation);
    const auto getName = *reinterpret_cast<GetNameFn*>(vtbl + kVtblGetName);
    getName(aStation, &name);
    return name;
}

inline void Push(const Start& aStart)
{
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_queue.size() >= kQueueLimit)
    {
        g_queue.pop_front();
    }
    g_queue.push_back(aStart);
}

inline Kind EntryKind(uint64_t aEntry)
{
    const char* text = RED4ext::CName(aEntry).ToString();
    if (!text)
    {
        return kNews;
    }
    return std::strncmp(text, "in_time_", 8) == 0 || std::strncmp(text, "in_fluff_", 9) == 0 ? kDj : kNews;
}

// Records the announcement a station is about to play.
inline void AnnouncementStarts(void* aStation)
{
    const uint64_t scene = *reinterpret_cast<uint64_t*>(static_cast<uint8_t*>(aStation) + kQueuedScene);
    const uint64_t entry = *reinterpret_cast<uint64_t*>(static_cast<uint8_t*>(aStation) + kQueuedEntry);
    Start s{StationName(aStation), kDj, -1, entry};
    for (size_t i = 0; i < sizeof(kScenes) / sizeof(kScenes[0]); ++i)
    {
        if (g_sceneHash[i] == scene)
        {
            s.scene = static_cast<int32_t>(i);
            s.kind = kScenes[i].kind == kByEntry ? EntryKind(entry) : kScenes[i].kind;
            break;
        }
    }
    Push(s);
}

inline void DoPlayAnnouncement(void* aStation)
{
    AnnouncementStarts(aStation);
    g_origDoPlayAnnouncement(aStation);
}

inline void PlayBlip(void* aStation)
{
    auto* blip = reinterpret_cast<uint64_t*>(static_cast<uint8_t*>(aStation) + kCurrentBlip);
    const bool starts = *blip == 0;
    g_origPlayBlip(aStation);
    if (starts && *blip != 0)
    {
        Push(Start{StationName(aStation), kIdent, -1, *blip});
    }
}

// Takes the oldest start into `g_current`; false when none is waiting.
inline bool Next()
{
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_queue.empty())
    {
        return false;
    }
    g_current = g_queue.front();
    g_queue.pop_front();
    return true;
}

inline bool AttachOne(uintptr_t (*aResolve)(uint32_t), const RED4ext::v1::Sdk* aSdk, RED4ext::v1::PluginHandle aHandle,
                      uint32_t aHash, const uint8_t* aLead, size_t aLeadLen, void* aDetour, void** aOrig,
                      const char* aWhat)
{
    auto* fn = reinterpret_cast<uint8_t*>(aResolve(aHash));
    if (!fn || std::memcmp(fn, aLead, aLeadLen) != 0)
    {
        Log(std::string("byte check FAILED at ") + aWhat + " - no segment events");
        return false;
    }
    if (!aSdk->hooking->Attach(aHandle, fn, aDetour, aOrig))
    {
        Log(std::string("could not hook ") + aWhat + " - no segment events");
        return false;
    }
    return true;
}

using AllocateFn = void* (*)(uintptr_t, size_t);
using WriteFn = bool (*)(void*, const void*, size_t);

// 2.51 has DoPlayAnnouncement inside the station's update, where its first call is replaced by one to a
// stub: it keeps the call's four argument registers, reports the station in rsi and goes on to the target.
inline bool HookAnnouncement251(uint8_t* aCall, uintptr_t aTarget, AllocateFn aAllocate, WriteFn aWrite)
{
    // push rcx; push rdx; push r8; push r9; sub rsp,0x28; mov rcx,rsi; mov rax,AnnouncementStarts; call rax;
    // add rsp,0x28; pop r9; pop r8; pop rdx; pop rcx; mov rax,target; jmp rax
    std::vector<uint8_t> stub = {0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0xCE, 0x48, 0xB8};
    const auto push64 = [&stub](uint64_t aValue)
    {
        const auto* p = reinterpret_cast<const uint8_t*>(&aValue);
        stub.insert(stub.end(), p, p + sizeof(aValue));
    };
    push64(reinterpret_cast<uint64_t>(&AnnouncementStarts));
    stub.insert(stub.end(), {0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x28, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59, 0x48, 0xB8});
    push64(aTarget);
    stub.insert(stub.end(), {0xFF, 0xE0});

    auto* code = static_cast<uint8_t*>(aAllocate(reinterpret_cast<uintptr_t>(aCall), stub.size()));
    if (!code)
    {
        return false;
    }
    std::memcpy(code, stub.data(), stub.size());
    const int64_t d = reinterpret_cast<int64_t>(code) - reinterpret_cast<int64_t>(aCall + 5);
    DWORD old = 0;
    if (d > INT32_MAX || d < INT32_MIN || !VirtualProtect(code, stub.size(), PAGE_EXECUTE_READ, &old))
    {
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), code, stub.size());
    const int32_t rel = static_cast<int32_t>(d);
    return aWrite(aCall + 1, &rel, sizeof(rel));
}

// Both or neither: a start missing one of the kinds would read as a station that never has it.
inline bool Hook(uintptr_t (*aResolve)(uint32_t), AllocateFn aAllocate, WriteFn aWrite, const RED4ext::v1::Sdk* aSdk, RED4ext::v1::PluginHandle aHandle)
{
    for (size_t i = 0; i < sizeof(kScenes) / sizeof(kScenes[0]); ++i)
    {
        g_sceneHash[i] = PathHash(kScenes[i].path);
    }
    const std::string hooked = "hooked: announcements and idents on every station, " +
                               std::to_string(sizeof(kScenes) / sizeof(kScenes[0])) + " announcement scenes known";
    if (g_build && g_build->inlinedRoster)
    {
        auto* update = reinterpret_cast<uint8_t*>(aResolve(sites251::kStationUpdate));
        const uintptr_t target = aResolve(sites251::kAnnouncementCallee);
        uint8_t* const call = update ? update + sites251::kAnnouncementCall : nullptr;
        int32_t rel = 0;
        if (call)
        {
            std::memcpy(&rel, call + 1, sizeof(rel));
        }
        if (!call || !target || call[0] != 0xE8 || reinterpret_cast<uintptr_t>(call + 5) + rel != target)
        {
            Log("byte check FAILED at the announcement call - no segment events");
            return false;
        }
        if (!AttachOne(aResolve, aSdk, aHandle, kHashPlayBlip, kPlayBlipLead251, sizeof(kPlayBlipLead251),
                       reinterpret_cast<void*>(&PlayBlip), reinterpret_cast<void**>(&g_origPlayBlip), "PlayBlip"))
        {
            return false;
        }
        if (!HookAnnouncement251(call, target, aAllocate, aWrite))
        {
            Log("could not hook the announcement call - idents only");
            return false;
        }
        Log(hooked);
        return true;
    }
    auto* b = reinterpret_cast<uint8_t*>(aResolve(kHashDoPlayAnnouncement));
    auto* c = reinterpret_cast<uint8_t*>(aResolve(kHashPlayBlip));
    if (!b || !c || std::memcmp(b, kDoPlayAnnouncementLead, sizeof(kDoPlayAnnouncementLead)) != 0 ||
        std::memcmp(c, kPlayBlipLead, sizeof(kPlayBlipLead)) != 0)
    {
        Log("byte check FAILED at the announcement or blip functions - no segment events");
        return false;
    }
    const bool ok =
        AttachOne(aResolve, aSdk, aHandle, kHashDoPlayAnnouncement, kDoPlayAnnouncementLead,
                  sizeof(kDoPlayAnnouncementLead), reinterpret_cast<void*>(&DoPlayAnnouncement),
                  reinterpret_cast<void**>(&g_origDoPlayAnnouncement), "DoPlayAnnouncement") &&
        AttachOne(aResolve, aSdk, aHandle, kHashPlayBlip, kPlayBlipLead, sizeof(kPlayBlipLead),
                  reinterpret_cast<void*>(&PlayBlip), reinterpret_cast<void**>(&g_origPlayBlip), "PlayBlip");
    if (ok)
    {
        Log(hooked);
    }
    return ok;
}

}  // namespace radioxl::segments
