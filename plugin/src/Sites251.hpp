// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: Where game 2.51 reads the station roster, the label table and their length.
// File Version: 1.2.0
// ======================================================================================
//
// Every site is an offset inside a function RED4ext resolves by hash. 2.51 has no separate name -> index
// or index -> name function: each caller holds its own loop or read, so every one is listed. A direct
// branch never lands inside a range listed here.

#pragma once

#include <cstddef>
#include <cstdint>

namespace radioxl::sites251
{

constexpr uint32_t kInit = 1637816450;
constexpr uint32_t kAnnouncement = 2113936565;
constexpr uint32_t kPlaySong = 2091323364;
constexpr uint32_t kPlayBlip = 70520146;
constexpr uint32_t kRequestA = 4131392729;
constexpr uint32_t kRequestB = 1374426100;
constexpr uint32_t kRequestC = 3062830569;
constexpr uint32_t kRequestD = 2240680041;
constexpr uint32_t kVehicleLoad = 821564187;
constexpr uint32_t kVehicleName = 123802200;
constexpr uint32_t kReceiverName = 2041320625;
constexpr uint32_t kReceiverEnable = 1795889442;
constexpr uint32_t kVehicleSet = 4148435735;
constexpr uint32_t kHandover = 1585323804;
constexpr uint32_t kRadioportLabel = 131147224;
constexpr uint32_t kVehicleLabel = 3348571454;
constexpr uint32_t kReceiverLabel = 356981688;

constexpr uint32_t kActiveCount = 4165408652;    // the radio manager's count of stations playing
constexpr uint32_t kStationByName = 4221769413;  // the radio manager's station for a name
constexpr uint32_t kStationUpdate = 4145220833;  // audio::RadioStation::Update, holding DoPlayAnnouncement
constexpr uint32_t kAnnouncementCallee = 3344181312;

// A `cmp <reg>, imm8` with the vanilla count, or one less where `last` is set, and the rel8 jump after it.
struct Bound
{
    const char* name;
    uint32_t function;
    size_t offset;
    uint8_t cmp[3];  // without its imm8
    uint8_t cmpLen;
    uint8_t jcc;
    bool last;
};

constexpr Bound kBounds[] = {
    {"Init search", kInit, 0xfb, {0x83, 0xF9}, 2, 0x72, false},
    {"announcement search", kAnnouncement, 0x13b, {0x83, 0xF9}, 2, 0x72, false},
    {"song search", kPlaySong, 0xe3, {0x83, 0xF9}, 2, 0x72, false},
    {"ident search", kPlayBlip, 0xfb, {0x83, 0xF9}, 2, 0x72, false},
    {"request A search", kRequestA, 0x101, {0x83, 0xFD}, 2, 0x72, false},
    {"request B search 1", kRequestB, 0x10d, {0x41, 0x83, 0xFB}, 3, 0x72, false},
    {"request B search 2", kRequestB, 0x143, {0x41, 0x83, 0xF8}, 3, 0x72, false},
    {"request C search", kRequestC, 0x4b, {0x83, 0xF8}, 2, 0x72, false},
    {"request D search", kRequestD, 0x21b, {0x83, 0xFD}, 2, 0x72, false},
    {"car load search", kVehicleLoad, 0x7b, {0x83, 0xF8}, 2, 0x72, false},
    {"car load", kVehicleLoad, 0x82, {0x83, 0xF8}, 2, 0x73, false},
    {"hand-over search", kHandover, 0xb3, {0x83, 0xFF}, 2, 0x72, false},
    {"hand-over", kHandover, 0xba, {0x83, 0xFF}, 2, 0x73, false},
    {"turn-on pick search", kReceiverEnable, 0x31b, {0x83, 0xF9}, 2, 0x72, false},
    {"car set station", kVehicleSet, 0x8a, {0x83, 0xFB}, 2, 0x72, false},
    {"car name", kVehicleName, 0xe6, {0x83, 0xFA}, 2, 0x77, true},
    {"receiver name", kReceiverName, 0x5f, {0x83, 0xF8}, 2, 0x77, true},
    {"turn-on name", kReceiverEnable, 0x4f0, {0x83, 0xF8}, 2, 0x77, true},
    {"set station name", kVehicleSet, 0x116, {0x83, 0xFB}, 2, 0x77, true},
    {"Radioport label", kRadioportLabel, 0x6f, {0x83, 0xF9}, 2, 0x77, true},
    {"car label", kVehicleLabel, 0x31, {0x83, 0xF9}, 2, 0x77, true},
    {"receiver label", kReceiverLabel, 0x162, {0x83, 0xF9}, 2, 0x77, true},
};

// A `lea <reg>, [rip+disp32]` of one of the two tables.
struct Load
{
    uint32_t function;
    size_t offset;
    uint8_t lea[3];
    bool labels;
};

constexpr Load kLoads[] = {
    {kInit, 0xe4, {0x48, 0x8D, 0x15}, false},
    {kAnnouncement, 0x122, {0x48, 0x8D, 0x15}, false},
    {kPlaySong, 0xd1, {0x48, 0x8D, 0x15}, false},
    {kPlayBlip, 0xe3, {0x48, 0x8D, 0x15}, false},
    {kRequestA, 0xef, {0x48, 0x8D, 0x05}, false},
    {kRequestB, 0xde, {0x4C, 0x8D, 0x0D}, false},
    {kRequestC, 0x37, {0x48, 0x8D, 0x15}, false},
    {kRequestD, 0x207, {0x48, 0x8D, 0x05}, false},
    {kVehicleLoad, 0x67, {0x48, 0x8D, 0x0D}, false},
    {kHandover, 0xa1, {0x48, 0x8D, 0x05}, false},
    {kReceiverEnable, 0x291, {0x48, 0x8D, 0x1D}, false},
    {kVehicleName, 0xed, {0x48, 0x8D, 0x15}, false},
    {kReceiverName, 0x66, {0x48, 0x8D, 0x05}, false},
    {kReceiverEnable, 0x4f8, {0x48, 0x8D, 0x05}, false},
    {kVehicleLabel, 0x38, {0x48, 0x8D, 0x0D}, true},
    {kReceiverLabel, 0x167, {0x48, 0x8D, 0x1D}, true},
};

// A read of one of the two tables as `[image base + index*8 + disp32]`; the disp32 follows `op`.
struct BaseRead
{
    uint32_t function;
    size_t offset;
    uint8_t op[4];
    bool labels;
};

constexpr BaseRead kBaseReads[] = {
    {kVehicleSet, 0x11d, {0x48, 0x8B, 0xB4, 0xF2}, false},
    {kRadioportLabel, 0x74, {0x49, 0x8B, 0x9C, 0xCE}, true},
};

// The label readers take the index modulo the vanilla count. The division is erased: ecx holds the index
// before it and is only written by its last `sub`.
struct Modulo
{
    uint32_t function;
    size_t offset;
    size_t len;
    uint8_t bytes[15];
};

constexpr Modulo kModulos[] = {
    // The Radioport's has a live `inc qword [rdi]` between the two runs.
    {kRadioportLabel, 0x5d, 5, {0xB8, 0x89, 0x88, 0x88, 0x88}},
    {kRadioportLabel, 0x65, 10, {0xF7, 0xE1, 0xC1, 0xEA, 0x03, 0x6B, 0xC2, 0x0F, 0x2B, 0xC8}},
    {kVehicleLabel, 0x22, 15, {0xB8, 0x89, 0x88, 0x88, 0x88, 0xF7, 0xE1, 0xC1, 0xEA, 0x03, 0x6B, 0xC2, 0x0F, 0x2B, 0xC8}},
    {kReceiverLabel, 0x153, 15, {0xB8, 0x89, 0x88, 0x88, 0x88, 0xF7, 0xE1, 0xC1, 0xEA, 0x03, 0x6B, 0xC2, 0x0F, 0x2B, 0xC8}},
};

// --- the receiver's turn-on block, offsets inside kReceiverEnable ---------------------------------
// cmp dword [r12+0xc], count; lea rbx, [roster]; mov rcx, rdx; jb rel32
constexpr size_t kOnCmp = 0x81;
constexpr uint8_t kCmpStation[] = {0x41, 0x83, 0x7C, 0x24, 0x0C};
constexpr size_t kOnLea = 0x87;
constexpr uint8_t kLeaRbx[] = {0x48, 0x8D, 0x1D};
constexpr size_t kOnMov = 0x8E;
constexpr uint8_t kMovRcxRdx[] = {0x48, 0x8B, 0xCA};
// cmp dword [r12+0xc], count; mov r13, [rsp+0xc8]; jae rel32
constexpr size_t kPickCmp = 0x343;
constexpr uint8_t kRestoreR13[] = {0x4C, 0x8B, 0xAC, 0x24, 0xC8, 0x00, 0x00, 0x00};

// The car's own list, rax its names and ecx their count, before the copy into the stack array.
constexpr size_t kStartHook = 0x110;
constexpr uint8_t kStartHookBytes[] = {0x89, 0x55, 0x2F, 0x48, 0x8D, 0x0C, 0xC8};
constexpr size_t kStartEngine = 0x149;  // mov rax, [rip+rel32]; mov r13, [rax+0xc8]
constexpr uint8_t kStartAudio[] = {0x4C, 0x8B, 0xA8, 0xC8, 0x00, 0x00, 0x00};
constexpr size_t kStartPicked = 0x2F4;  // the picked name in rax: cmp rax, [rip+rel32]
constexpr uint8_t kStartPickedBytes[] = {0x48, 0x3B, 0x05};

// The radio manager's station limit, and a station's "playing" byte.
constexpr size_t kLimitMode = 0x27c;
constexpr size_t kLimitFlag = 0x27d;
constexpr size_t kStationPlaying = 0x21b;

// --- the next-station step, offsets inside kVehicleSet ---------------------------------------------
constexpr size_t kStepFrom = 0x95;  // mov eax, [r14+0xc]; cmp eax, 14; ja: a jump table over the dial
constexpr uint8_t kStepBytes[] = {0x41, 0x8B, 0x46, 0x0C, 0x83, 0xF8, 0x0E, 0x77};
constexpr size_t kStepLen = 9;
constexpr size_t kStepTo = 0x10E;   // mov [r14+0xc], ebx
constexpr uint8_t kStepToBytes[] = {0x41, 0x89, 0x5E, 0x0C};

// --- the announcement, inside kStationUpdate with the station in rsi --------------------------------
constexpr size_t kAnnouncementCall = 0x138;

} // namespace radioxl::sites251
