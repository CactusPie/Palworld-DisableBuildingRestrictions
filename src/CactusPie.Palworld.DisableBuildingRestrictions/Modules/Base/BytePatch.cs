using System;
using System.Collections.Generic;
using System.Linq;

namespace CactusPie.Palworld.DisableBuildingRestrictions.Modules.Base;

/// <summary>
/// A single byte of game code that is swapped when a patch is toggled.
/// </summary>
/// <param name="Offset">Offset of the byte from the start of the pattern.</param>
/// <param name="OriginalByte">Game byte, written back when the module is disabled.</param>
/// <param name="PatchedByte">Byte written when the module is enabled.</param>
public sealed record ByteEdit(int Offset, byte OriginalByte, byte PatchedByte)
{
    public override string ToString()
    {
        return $"+{Offset}: {OriginalByte:X2} -> {PatchedByte:X2}";
    }
}

/// <summary>
/// A patch of game code: an AoB pattern and the bytes to swap inside every match of it.
/// </summary>
public sealed class BytePatch
{
    public BytePatch(string pattern, params ByteEdit[] edits)
    {
        Pattern = pattern;
        Edits = edits;
    }

    /// <summary>
    /// AoB pattern of the unmodified game code.
    /// </summary>
    public string Pattern { get; }

    /// <summary>
    /// Bytes to swap, relative to the start of <see cref="Pattern"/>.
    /// </summary>
    public IReadOnlyList<ByteEdit> Edits { get; }

    /// <summary>
    /// AoB pattern of the same code after it has been patched, used to find code that is already patched.
    /// </summary>
    public string PatchedPattern
    {
        get
        {
            string[] tokens = Pattern.Split(' ', StringSplitOptions.RemoveEmptyEntries);

            foreach (ByteEdit edit in Edits)
            {
                tokens[edit.Offset] = edit.PatchedByte.ToString("X2");
            }

            return string.Join(' ', tokens);
        }
    }

    /// <summary>
    /// A patch that replaces one byte at <paramref name="offset"/> of <paramref name="pattern"/>.
    /// </summary>
    public static BytePatch At(string pattern, int offset, byte originalByte, byte patchedByte)
    {
        return new BytePatch(pattern, new ByteEdit(offset, originalByte, patchedByte));
    }

    public override string ToString()
    {
        return $"{Pattern} ({string.Join(", ", Edits.Select(edit => edit.ToString()))})";
    }
}
