// The patches are the same as the ones in the standalone trainer
// (src/CactusPie.Palworld.DisableBuildingRestrictions/Modules).

#include "Patches.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    using namespace Patches;

    // A single byte of game code that is swapped when a patch is toggled.
    struct ByteEdit
    {
        size_t Offset;
        uint8_t OriginalByte;
        uint8_t PatchedByte;
    };

    // An AoB pattern of the unmodified game code and the bytes to swap inside every match of it.
    struct BytePatch
    {
        const char* Pattern;
        std::vector<ByteEdit> Edits;
    };

    struct Target
    {
        const BytePatch* Patch;
        uint8_t* Address;
    };

    struct Module
    {
        const char* Name;
        std::vector<BytePatch> BytePatches;

        // Only valid once the state is Disabled or Enabled
        std::vector<Target> Targets;
    };

    BytePatch At(const char* pattern, size_t offset, uint8_t originalByte, uint8_t patchedByte)
    {
        return BytePatch{pattern, {ByteEdit{offset, originalByte, patchedByte}}};
    }

    constexpr const char* HotkeyNames[Count] = {"F5", "F6", "F7", "F8", "F9", "F10", "F11"};

    std::vector<Module> CreateModules()
    {
        std::vector<Module> modules(Count);

        modules[SurfaceAngle] = Module{
            "Any Surface Angle",
            {
                // comisd surfaceUp,cos(maxAngle); jae -> valid, else FailedNotInstallBySurface (0x2D).
                // jae -> jmp accepts surfaces of any angle, e.g. the steep ground under the water on a shoreline.
                // The check exists in the placement preview and in the shared surface check, both are patched.
                At("66 0F 2F F1 73 ?? 0F B6 4E 40 B2 2D", 4, 0x73, 0xEB),
                // comiss surfaceUp,cos(maxSlope); jae -> valid, else FailedTooSteepSlopeAngle (0x2E). jae -> jmp.
                At("0F 2F F0 73 ?? B2 2E 0F B6 4F 40 E8", 3, 0x73, 0xEB),
            }};

        modules[NoSnapping] = Module{
            "No Snapping",
            {
                // test bl,bl (install checker flag +2B1); je -> the strategy's own placement (vtable+2D8), which snaps,
                // otherwise the shared free placement (vtable+2E0).
                // je -> jo, which is never taken after a test, so every build object uses the free placement.
                At("74 ?? 4C 89 74 24 20 41 FF 92", 0, 0x74, 0x70),
            }};

        modules[OverlappingBases] = Module{
            "Overlapping Bases",
            {
                // comisd distance,radius; ja -> skip FailedTooNearOtherBaseCampArea (0x0A).
                // ja -> jmp never reports another base camp as too close.
                At("77 ?? B2 0A 41 0F B6 CE E8", 0, 0x77, 0xEB),
            }};

        modules[OverlappingBuildings] = Module{
            "Overlapping Buildings",
            {
                // Placement preview: cmp overlaps.Num(),0; je -> skip FailOverlap (0x1E). je -> jmp.
                At("74 ?? B2 1E 0F B6 4F 40 E8", 0, 0x74, 0xEB),
                // Placement preview: test sweep bBlockingHit; je -> skip FailedIntersectOtherObject (0x1F). je -> jmp.
                At("74 ?? 48 8B 9B A8 02 00 00 B2 1F", 0, 0x74, 0xEB),
                // Install validation: test overlapping,al; je -> skip, else result = FailOverlap (0x1E). je -> jmp.
                At("84 C0 74 ?? 40 B6 1E EB", 2, 0x74, 0xEB),
                // Install validation: test overlapping,al; mov ecx,FailOverlap (0x1E); cmovne result,ecx.
                // cmovne -> cmovo, which never moves after a test.
                At("84 C0 40 0F B6 F6 B9 1E 00 00 00 0F 45 F1", 12, 0x45, 0x40),
            }};

        modules[WaterBuilding] = Module{
            "Water Building",
            {
                // Placement preview: test dil,dil (hit actor is tagged "Background"); jne -> valid surface.
                // jne -> jno, which is always taken after a test, so "Fluid" and other surfaces are accepted too.
                // The check exists in two install strategies, both are patched.
                At("0F 85 ?? ?? ?? ?? 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 0F 84", 1, 0x85, 0x81),
                // Install validation: test r14b,r14b (on background); jne -> valid. jne -> jno, always taken after a test.
                At("45 84 F6 0F 85 ?? ?? ?? ?? 48 8D 4D ?? E8 ?? ?? ?? ?? 48 8B D8", 4, 0x85, 0x81),
                // Install validation: test al,al; je -> skip, else compare the location with the water surface height.
                // je -> jmp skips the water check. The other install strategy does the same check right after
                // the "on background" check above, which already skips it.
                At("84 C0 74 ?? 48 8B CF E8 ?? ?? ?? ?? 48 85 C0 74 ?? F3 0F 10 88 54 08 00 00", 2, 0x74, 0xEB),
            }};

        modules[MidAirBuilding] = Module{
            "Mid Air Building",
            {
                // Placement preview: test bBlockingHit,1; je -> FailedNotInstallOnBackground.
                // je -> jo, which is never taken after a test. The check exists in two install strategies, both are patched.
                At("0F 84 ?? ?? ?? ?? 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 0F 84", 1, 0x84, 0x80),
                // Install validation: switch on the floating state; every floating case -> FailedServerValidationFloating (0x3B).
                // The two "je floating" become jo (never taken) and the "je valid" becomes jno (always taken).
                BytePatch{
                    "84 C0 74 ?? 83 E9 01 74 ?? 83 E9 01 74 ?? 83 F9 01 0F 84",
                    {ByteEdit{7, 0x74, 0x70}, ByteEdit{12, 0x74, 0x70}, ByteEdit{18, 0x84, 0x81}}},
                // Placement preview: test supported,al; jne -> skip FailLackSupportedLevel (0x1B). jne -> jmp.
                At("84 C0 75 ?? 48 8B 9E A8 02 00 00 B2 1B", 2, 0x75, 0xEB),
                // Placement preview (walls etc.): test connected,al; jne -> skip FailNotConnectToOther (0x1C). jne -> jmp.
                At("84 C0 75 ?? B2 1C 48 8B CB", 2, 0x75, 0xEB),
                // Connectivity update: SupportedLevel = Calc(); test eax,eax; jg -> keep, else ConnectivityCollapse dispose.
                // jg -> jmp, so unsupported buildings no longer fall down after being placed.
                At("89 43 28 85 C0 7F ?? 48 63 DE", 5, 0x7F, 0xEB),
            }};

        modules[CloseToPalbox] = Module{
            "Building Close To Palbox",
            {
                // test al,al (inside a limit volume); je -> skip FailedInLimitVolume (0x04). je -> jmp.
                At("74 ?? B2 04 48 8B ?? A8 02 00 00 0F B6", 0, 0x74, 0xEB),
            }};

        return modules;
    }

    // A parsed AoB pattern. Wildcard ("??") bytes have a mask of 0.
    struct Signature
    {
        std::vector<uint8_t> Bytes;
        std::vector<uint8_t> Mask;
    };

    Signature Parse(const char* pattern)
    {
        Signature signature;
        const char* cursor = pattern;

        while (*cursor != '\0')
        {
            if (*cursor == ' ')
            {
                ++cursor;
                continue;
            }

            if (cursor[0] == '?')
            {
                signature.Bytes.push_back(0);
                signature.Mask.push_back(0);
                cursor += cursor[1] == '?' ? 2 : 1;
                continue;
            }

            char hex[3] = {cursor[0], cursor[1], '\0'};
            signature.Bytes.push_back(static_cast<uint8_t>(std::strtoul(hex, nullptr, 16)));
            signature.Mask.push_back(0xFF);
            cursor += 2;
        }

        return signature;
    }

    // Same pattern with every edit replaced by its patched byte, used to find code that is already patched.
    Signature ParsePatched(const BytePatch& patch)
    {
        Signature signature = Parse(patch.Pattern);

        for (const ByteEdit& edit : patch.Edits)
        {
            signature.Bytes[edit.Offset] = edit.PatchedByte;
            signature.Mask[edit.Offset] = 0xFF;
        }

        return signature;
    }

    struct Region
    {
        uint8_t* Start;
        size_t Size;
    };

    // Committed, executable, readable memory of the game executable (Palworld-Win64-Shipping.exe).
    std::vector<Region> GetExecutableRegions()
    {
        std::vector<Region> regions;

        auto* base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        auto* dosHeader = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
        auto* ntHeaders = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dosHeader->e_lfanew);
        uint8_t* end = base + ntHeaders->OptionalHeader.SizeOfImage;

        constexpr DWORD executable = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
        constexpr DWORD readable = PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;

        uint8_t* address = base;
        MEMORY_BASIC_INFORMATION info{};

        while (address < end && VirtualQuery(address, &info, sizeof(info)) == sizeof(info))
        {
            auto* regionStart = static_cast<uint8_t*>(info.BaseAddress);
            uint8_t* regionEnd = regionStart + info.RegionSize;

            if (info.State == MEM_COMMIT && (info.Protect & executable) != 0 && (info.Protect & readable) != 0 &&
                (info.Protect & PAGE_GUARD) == 0)
            {
                uint8_t* start = regionStart < base ? base : regionStart;
                uint8_t* stop = regionEnd > end ? end : regionEnd;
                regions.push_back(Region{start, static_cast<size_t>(stop - start)});
            }

            address = regionEnd;
        }

        return regions;
    }

    std::vector<uint8_t*> Scan(const std::vector<Region>& regions, const Signature& signature)
    {
        std::vector<uint8_t*> matches;
        const size_t length = signature.Bytes.size();

        // Every pattern starts with a fixed byte, so memchr can skip ahead to the candidates.
        const uint8_t first = signature.Bytes[0];

        for (const Region& region : regions)
        {
            if (region.Size < length)
            {
                continue;
            }

            uint8_t* cursor = region.Start;
            uint8_t* last = region.Start + region.Size - length;

            while (cursor <= last)
            {
                auto* candidate = static_cast<uint8_t*>(std::memchr(cursor, first, static_cast<size_t>(last - cursor) + 1));

                if (candidate == nullptr)
                {
                    break;
                }

                bool matched = true;

                for (size_t i = 1; i < length; ++i)
                {
                    if ((candidate[i] & signature.Mask[i]) != signature.Bytes[i])
                    {
                        matched = false;
                        break;
                    }
                }

                if (matched)
                {
                    matches.push_back(candidate);
                }

                cursor = candidate + 1;
            }
        }

        return matches;
    }

    void WriteCodeByte(uint8_t* address, uint8_t value)
    {
        if (*address == value)
        {
            return;
        }

        DWORD oldProtect = 0;

        if (!VirtualProtect(address, 1, PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            return;
        }

        *address = value;

        VirtualProtect(address, 1, oldProtect, &oldProtect);
        FlushInstructionCache(GetCurrentProcess(), address, 1);
    }

    void Apply(Module& module, bool enabled)
    {
        for (const Target& target : module.Targets)
        {
            for (const ByteEdit& edit : target.Patch->Edits)
            {
                WriteCodeByte(target.Address + edit.Offset, enabled ? edit.PatchedByte : edit.OriginalByte);
            }
        }
    }

    // Client rules: a toggle needs every one of its patterns, so a game update cannot leave it half working.
    // Server rules: one is enough, as the server build may lack the client's placement preview code.
    std::atomic<bool> RequireAllPatterns{true};

    // Scans for every pattern of the module and describes the result in the report.
    // Returns false if the module cannot be used under the current rules.
    bool FindTargets(Module& module, const std::vector<Region>& regions, bool& isAlreadyPatched, std::string& report)
    {
        size_t found = 0;

        report += module.Name;
        report += "\n";

        for (const BytePatch& patch : module.BytePatches)
        {
            std::vector<uint8_t*> addresses = Scan(regions, Parse(patch.Pattern));
            const char* kind = "original";

            if (addresses.empty())
            {
                addresses = Scan(regions, ParsePatched(patch));
                isAlreadyPatched |= !addresses.empty();
                kind = "already patched";
            }

            char line[256];
            if (addresses.empty())
            {
                snprintf(line, sizeof(line), "  NOT FOUND  %s\n", patch.Pattern);
            }
            else
            {
                snprintf(line, sizeof(line), "  found %zu (%s)  %s\n", addresses.size(), kind, patch.Pattern);
                ++found;
            }
            report += line;

            for (uint8_t* address : addresses)
            {
                module.Targets.push_back(Target{&patch, address});
            }
        }

        bool isUsable = RequireAllPatterns ? found == module.BytePatches.size() : found > 0;

        if (!isUsable)
        {
            module.Targets.clear();
        }

        return isUsable;
    }

    // Written next to this DLL, so Scripts/main.lua can show it in the UE4SS log
    void WriteReport(const std::string& report)
    {
        HMODULE self = nullptr;
        wchar_t path[MAX_PATH]{};

        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&WriteReport), &self) ||
            GetModuleFileNameW(self, path, MAX_PATH) == 0)
        {
            return;
        }

        std::wstring reportPath(path);
        reportPath = reportPath.substr(0, reportPath.find_last_of(L"\\/") + 1) + L"scan.log";

        HANDLE file = CreateFileW(reportPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL, nullptr);

        if (file == INVALID_HANDLE_VALUE)
        {
            return;
        }

        DWORD written = 0;
        WriteFile(file, report.data(), static_cast<DWORD>(report.size()), &written, nullptr);
        CloseHandle(file);
    }

    // Guards Modules and every write to game code
    std::mutex Mutex;
    std::vector<Module> Modules;

    // Published for GetState, which must not wait for the mutex
    std::atomic<State> States[Count];
}

namespace Patches
{
    const char* GetName(int index)
    {
        static const std::vector<Module> names = CreateModules();
        return names[index].Name;
    }

    const char* GetHotkeyName(int index)
    {
        return HotkeyNames[index];
    }

    void UseServerRules()
    {
        RequireAllPatterns = false;
    }

    void EnsureInitialized()
    {
        std::lock_guard lock(Mutex);

        if (!Modules.empty())
        {
            return;
        }

        Modules = CreateModules();
        std::vector<Region> regions = GetExecutableRegions();
        State states[Count];

        wchar_t exePath[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        const wchar_t* exeName = wcsrchr(exePath, L'\\');
        char header[160];
        snprintf(header, sizeof(header), "Scan of %ls (%s rules: a toggle needs %s of its patterns)\n",
            exeName != nullptr ? exeName + 1 : exePath, RequireAllPatterns ? "client" : "server",
            RequireAllPatterns ? "all" : "at least one");
        std::string report = header;

        for (int index = 0; index < Count; ++index)
        {
            Module& module = Modules[index];
            bool isAlreadyPatched = false;

            if (!FindTargets(module, regions, isAlreadyPatched, report))
            {
                states[index] = State::Unavailable;
                continue;
            }

            if (isAlreadyPatched)
            {
                // Patched by an earlier load of the mod or by the standalone trainer.
                // Make sure every site is patched, in case only some of them were.
                Apply(module, true);
            }

            states[index] = isAlreadyPatched ? State::Enabled : State::Disabled;
        }

        WriteReport(report);

        // Published only once the scan is done, so a click in the overlay never waits for the scan
        for (int index = 0; index < Count; ++index)
        {
            States[index] = states[index];
        }
    }

    State GetState(int index)
    {
        return States[index].load();
    }

    State Toggle(int index)
    {
        std::lock_guard lock(Mutex);

        State state = States[index].load();

        if (state != State::Disabled && state != State::Enabled)
        {
            return state;
        }

        bool enable = state == State::Disabled;
        Apply(Modules[index], enable);

        state = enable ? State::Enabled : State::Disabled;
        States[index] = state;

        return state;
    }
}
