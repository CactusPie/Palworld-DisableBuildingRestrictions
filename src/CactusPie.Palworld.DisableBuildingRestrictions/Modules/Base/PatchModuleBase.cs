using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using Memory;

namespace CactusPie.Palworld.DisableBuildingRestrictions.Modules.Base;

/// <summary>
/// A module that toggles one or more <see cref="BytePatch"/>es. Every match of every pattern is patched.
/// </summary>
public abstract class PatchModuleBase : ModuleBase
{
    private readonly IReadOnlyList<BytePatch> _patches;

    private IReadOnlyList<(BytePatch Patch, long Address)>? _targets;

    private long _minAddress;

    private long _maxAddress;

    protected PatchModuleBase(Window mainWindow, params BytePatch[] patches) : base(mainWindow)
    {
        _patches = patches;
    }

    public override async Task<bool> TryInitialize(Mem gameMemory)
    {
        GameMemory = gameMemory;

        _minAddress = GameMemory.MProc.MainModule.BaseAddress.ToInt64();
        _maxAddress = _minAddress + GameMemory.MProc.MainModule.ModuleMemorySize;

        var targets = new List<(BytePatch Patch, long Address)>();
        var isAlreadyPatched = false;

        foreach (BytePatch patch in _patches)
        {
            IReadOnlyList<long> addresses = await Scan(patch.Pattern).ConfigureAwait(false);

            if (addresses.Count == 0)
            {
                addresses = await Scan(patch.PatchedPattern).ConfigureAwait(false);
                isAlreadyPatched |= addresses.Count != 0;
            }

            if (addresses.Count == 0)
            {
                return false;
            }

            targets.AddRange(addresses.Select(address => (patch, address)));
        }

        _targets = targets;
        IsEnabled = isAlreadyPatched;

        if (isAlreadyPatched)
        {
            // Make sure every site is patched, in case only some of them were
            Apply(true);
        }

        EnableHotkey();

        return true;
    }

    protected override void Toggle()
    {
        IsEnabled = !IsEnabled;
        Apply(IsEnabled);
        OnStateChanged();
    }

    private void Apply(bool enabled)
    {
        foreach ((BytePatch patch, long address) in _targets!)
        {
            foreach (ByteEdit edit in patch.Edits)
            {
                byte value = enabled ? edit.PatchedByte : edit.OriginalByte;
                GameMemory!.WriteBytes((address + edit.Offset).ToString("X"), new[] { value });
            }
        }
    }

    private async Task<IReadOnlyList<long>> Scan(string pattern)
    {
        IEnumerable<long>? addresses = await GameMemory!
            .AoBScan(_minAddress, _maxAddress, pattern, false, true)
            .ConfigureAwait(false);

        return addresses?.Where(address => address != 0).ToList() ?? new List<long>();
    }
}
