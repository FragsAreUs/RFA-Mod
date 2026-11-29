using System.Text;
using RfaFormats.Guerrilla;

namespace RfaFormats.Interface;

/// <summary>
/// Guerrilla's own fonts for its screens, under names of their own so Armageddon's fonts of the same names stay
/// Armageddon's (2026-11-28, the user: every Guerrilla screen in Guerrilla's fonts). A font is three files and a
/// borderless texture: <c>&lt;font&gt;.vf3_pc</c> (VFNT: its letters, naming its texture "&lt;font&gt;.peg" at 0x28 and
/// the borderless one "&lt;font&gt;_nobdr.tga" at 0x68, 64-byte fields), <c>&lt;font&gt;.cvbm_pc</c> / <c>.gvbm_pc</c>
/// (its texture: a GEKV version 10 header and its picture's name after the entries, then the data) and
/// <c>&lt;font&gt;_nobdr.cvbm_pc</c> / <c>.gvbm_pc</c>. The .vf3_pc is written as <see cref="Prefix"/> + its name, its
/// textures under a short name of their own (<see cref="TextureName"/>: a texture's picture name has at most 23
/// characters), the names inside them too; guerrilla_hud loads and names them (rfg_font_body, rfg_font_header), and the HUD part points the
/// documents' texts at them (<see cref="OwnName"/>). Guerrilla's font_numbers and font_hudsmall are Armageddon's byte
/// for byte, so they're left as the game's.
/// </summary>
public static class GuerrillaFonts
{
    public const string Prefix = "rfg_";

    /// <summary>The fonts brought, by Guerrilla's name.</summary>
    public static readonly string[] Fonts = ["font_body", "font_header"];

    /// <summary>
    /// The name a Guerrilla screen's text in <paramref name="font"/> uses now: ours for a font brought, else the same.
    /// font_latin_numbers and font_header_latin_numbers are names Guerrilla gives its font_body and font_header
    /// (guerrilla_hud gives them ours), so they stay as they are.
    /// </summary>
    public static string OwnName(string font) =>
        Fonts.Contains(font, StringComparer.OrdinalIgnoreCase) ? Prefix + font.ToLowerInvariant() : font;

    /// <summary>Whether a text in <paramref name="font"/> is drawn in one of Guerrilla's own fonts here.</summary>
    public static bool IsGuerrillas(string font) =>
        font.StartsWith(Prefix, StringComparison.OrdinalIgnoreCase) ||
        font.Equals("font_latin_numbers", StringComparison.OrdinalIgnoreCase) ||
        font.Equals("font_header_latin_numbers", StringComparison.OrdinalIgnoreCase);

    /// <summary>
    /// The most characters a font texture's picture name may have: every one of Armageddon's is 23 or fewer
    /// (font_japanese_nobdr.tga, font_subtitle_nobdr.tga, ...), and a font whose borderless texture was named
    /// rfg_font_header_nobdr.tga (25) loaded but drew nothing (2026-11-28: the activity stamp's COMPLETE gone), while
    /// rfg_font_body_nobdr.tga (23) drew: a 24-byte name in the game's bitmaps. So the textures have short names of
    /// their own (<see cref="TextureName"/>); the fonts keep theirs.
    /// </summary>
    public const int MostPictureName = 23;

    /// <summary>Our name for a font's textures: rfg_fbody, rfg_fheader (their pictures .tga and _nobdr.tga).</summary>
    public static string TextureName(string font) => Prefix + "f" + font["font_".Length..];

    /// <summary>Writes each font's files from Guerrilla's interface.vpp_pc into the HUD part's folder. Returns the report's line.</summary>
    public static string Build(Packfile guerrillaInterface, string overridesFolder)
    {
        int files = 0;
        foreach (string font in Fonts)
        {
            string ours = TextureName(font);
            byte[] letters = Read(guerrillaInterface, font + ".vf3_pc");
            Rename(letters, 0x28, font + ".peg", ours + ".peg");
            Rename(letters, 0x68, font + "_nobdr.tga", ours + "_nobdr.tga");
            Write(overridesFolder, Prefix + font + ".vf3_pc", letters);
            foreach (string suffix in new[] { "", "_nobdr" })
            {
                byte[] header = RenamedTexture(Read(guerrillaInterface, font + suffix + ".cvbm_pc"), font + suffix + ".tga", ours + suffix + ".tga");
                Write(overridesFolder, ours + suffix + ".cvbm_pc", header);
                Write(overridesFolder, ours + suffix + ".gvbm_pc", Read(guerrillaInterface, font + suffix + ".gvbm_pc"));
                // The first build's (2026-11-28 16:xx) textures, named after the font: not read any more.
                foreach (string extension in new[] { ".cvbm_pc", ".gvbm_pc" }) OverrideLayout.Delete(overridesFolder, Prefix + font + suffix + extension);
            }
            files += 5;
        }
        return $"Guerrilla's fonts: {string.Join(", ", Fonts)} as {string.Join(", ", Fonts.Select(f => Prefix + f))} " +
               $"(their textures {string.Join(", ", Fonts.Select(TextureName))}; {files} files)";
    }

    /// <summary>Changes the name in a .vf3_pc's 64-byte field at <paramref name="at"/> from Guerrilla's to ours.</summary>
    static void Rename(byte[] letters, int at, string expected, string ours)
    {
        const int Field = 64;
        if (letters.Length < at + Field || BitConverter.ToUInt32(letters, 0) != 0x544E4656 /* VFNT */)
            throw new InvalidDataException($"Guerrilla's {expected}'s font file isn't as expected (no VFNT header)");
        string name = Encoding.Latin1.GetString(letters, at, Field).Split('\0')[0];
        if (!name.Equals(expected, StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException($"Guerrilla's font file names {name} at 0x{at:X}, not {expected}");
        if (ours.Length > MostPictureName) throw new InvalidDataException($"{ours} is longer than a font's texture name may be ({MostPictureName})");
        Array.Clear(letters, at, Field);
        Encoding.Latin1.GetBytes(ours).CopyTo(letters, at);
    }

    /// <summary>A font texture's header (GEKV version 10) with its one picture's name ours, and the header's size made its own.</summary>
    static byte[] RenamedTexture(byte[] header, string expected, string ourName)
    {
        const int EntriesAt = 0x18, EntrySize = 0x30;
        if (header.Length < EntriesAt || BitConverter.ToUInt32(header, 0) != 0x564B4547 /* GEKV */ || BitConverter.ToUInt16(header, 4) != 10)
            throw new InvalidDataException($"Guerrilla's {expected}'s texture isn't a version 10 texture");
        int entries = BitConverter.ToUInt16(header, 0x14);
        int namesAt = EntriesAt + EntrySize * entries;
        string[] names = Encoding.Latin1.GetString(header, namesAt, header.Length - namesAt).TrimEnd('\0').Split('\0');
        if (entries != 1 || names.Length != 1 || !names[0].Equals(expected, StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException($"Guerrilla's font texture holds {string.Join(", ", names)}, not just {expected}");
        if (ourName.Length > MostPictureName) throw new InvalidDataException($"{ourName} is longer than a font's texture name may be ({MostPictureName})");
        byte[] name = Encoding.Latin1.GetBytes(ourName + "\0");
        byte[] ours = new byte[namesAt + name.Length];
        Array.Copy(header, ours, namesAt);
        name.CopyTo(ours, namesAt);
        BitConverter.TryWriteBytes(ours.AsSpan(8, 4), (uint)ours.Length);  // the header's own size
        return ours;
    }

    static byte[] Read(Packfile archive, string file) =>
        archive.Read(archive.Find(file) ?? throw new FileNotFoundException($"Guerrilla's {archive.Name} has no {file}"));

    static void Write(string overridesFolder, string name, byte[] bytes)
    {
        string path = OverrideLayout.NewFile(overridesFolder, OverrideLayout.Hud, name);
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllBytes(path, bytes);
    }
}
