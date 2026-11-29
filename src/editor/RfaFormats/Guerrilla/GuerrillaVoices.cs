using System.Text;

namespace RfaFormats.Guerrilla;

/// <summary>
/// Red Faction: Guerrilla's voices: a persona's lines (rfg_voice_personas.xtbl names each persona's file) as waves, for
/// building them into banks of Armageddon's kind. So far the kiosks' persona (KIOSK) uses it; the PA speakers'
/// (ADDRESS), the handbook's and the people's personas are the same kind.
///
/// Read from the player's own copy of Guerrilla, all checked on the KIOSK persona's 141 lines:
/// - personas.vpp_pc, <c>&lt;PERSONA&gt;.rfgvpx.str2_pc</c>: a container of <c>&lt;persona&gt;.rfgvp_pc</c> and
///   <c>&lt;persona&gt;.vfdvp_pc</c>.
/// - rfgvp_pc ("0JXo", version 3, the persona's name in 64 bytes from +8): at +0x48 the lines' count, a second
///   count, 0, the lines' table's place, the second table's place, the end. A line: 12 bytes, its key (Guerrilla's
///   CRC-32 of its name in lower case: <see cref="GuerrillaSounds.Crc"/>), the cue it plays (u16, a number in the
///   vfdvp_pc), 0xFFFF, and 1.
/// - vfdvp_pc ("VFDPPC  ", version 1, the cues' count u16 at +0xA): 48 bytes a cue from +0x10, laid out as
///   foley.aud_pc's: its key, a name's place, its category's, sound bank's and wave bank's CRCs (+8, +12, +16), its
///   volume (a gain, +20), its cue in the XACT sound bank (u16, +24), its rank (+26), its distances' number (+27,
///   foley_settings.xtbl's Min_Max_Distances), how many at once (+28), its loop count (+30), its channels (+31).
/// - voices_r.vpp_pc: the XACT sound banks (<c>.xsb_pc</c>, "SDBK" version 44, as sounds_r.vpp_pc's: a voice's cue is a
///   simple one, a sound of one wave) and wave banks (<c>.xwb_pc</c>, "WBND" version 44: MS-ADPCM, mono, about 32 kHz).
/// </summary>
public sealed class GuerrillaVoices
{
    /// <summary>One of the persona's lines, as Guerrilla plays it.</summary>
    /// <param name="Volume">The cue's gain.</param>
    /// <param name="SoundDb">The XACT sound's own volume, in dB.</param>
    public sealed record Line(string Name, float Volume, float SoundDb, int Rank, int DistanceIndex, string WaveBank, int Wave);

    public string Persona { get; }

    readonly Packfile voices;
    readonly Dictionary<uint, int> cueOfLine = [];
    readonly Dictionary<uint, int> variationsOfLine = [];
    readonly List<(uint SoundBankCrc, float Volume, int Index, int Rank, int DistanceIndex)> cues = [];
    readonly Dictionary<uint, string> soundBankNames = [];
    readonly Dictionary<string, (byte[] Data, string[] WaveBanks)> soundBanks = new(StringComparer.OrdinalIgnoreCase);
    readonly Dictionary<string, byte[]> waveBanks = new(StringComparer.OrdinalIgnoreCase);
    readonly Dictionary<uint, int> firstVariationOfLine = [];
    readonly List<uint> subtitleKeyOfVariation = [];
    readonly List<uint> cueKeyOfVariation = [];          // a variation's cue, by the cue's key (the vfdvp_pc cue's +0)
    readonly Dictionary<uint, int> cueOfKey = [];         // a cue's key → its place in the vfdvp_pc
    readonly Dictionary<uint, string> subtitles = [];

    GuerrillaVoices(string persona, Packfile voices, byte[] lines, byte[] cueFile, byte[]? strings)
    {
        Persona = persona;
        this.voices = voices;
        if (Encoding.ASCII.GetString(lines, 0, 4) != "0JXo") throw new InvalidDataException($"{persona}'s rfgvp_pc isn't a persona's line list");
        int count = BitConverter.ToInt32(lines, 0x48), at = BitConverter.ToInt32(lines, 0x54);
        for (int i = 0; i < count; i++)
        {
            uint key = BitConverter.ToUInt32(lines, at + 12 * i);
            cueOfLine[key] = BitConverter.ToUInt16(lines, at + 12 * i + 4);
            variationsOfLine[key] = Math.Max(1, BitConverter.ToInt32(lines, at + 12 * i + 8));
            firstVariationOfLine[key] = BitConverter.ToUInt16(lines, at + 12 * i + 4);
        }
        // The variations' table (its count +0x4C, its place +0x58): 12 bytes each, a cue's CRC, the subtitle's key
        // (a key in the persona's le_strings) and its lip sync (0xFFFF none). Checked on OFFCAM and GMM01.
        int variationCount = BitConverter.ToInt32(lines, 0x4C), variationsAt = BitConverter.ToInt32(lines, 0x58);
        if (variationCount > 0 && variationsAt > 0 && variationsAt + 12L * variationCount <= lines.Length)
            for (int i = 0; i < variationCount; i++)
            {
                cueKeyOfVariation.Add(BitConverter.ToUInt32(lines, variationsAt + 12 * i));
                subtitleKeyOfVariation.Add(BitConverter.ToUInt32(lines, variationsAt + 12 * i + 4));
            }
        // le_strings: magic 0xA84C7F73, version 2 (u16), the count (u16 at +6); entries from +10, each its key, its
        // length in bytes (u16) and its UTF-16 text, the next entry on a 4-byte boundary of the file.
        if (strings != null && strings.Length >= 10 && BitConverter.ToUInt32(strings, 0) == 0xA84C7F73)
        {
            int stringCount = BitConverter.ToUInt16(strings, 6), pos = 10;
            for (int i = 0; i < stringCount && pos + 6 <= strings.Length; i++)
            {
                uint key = BitConverter.ToUInt32(strings, pos);
                int length = BitConverter.ToUInt16(strings, pos + 4);
                if (pos + 6 + length > strings.Length) break;
                subtitles[key] = Encoding.Unicode.GetString(strings, pos + 6, length).TrimEnd('\0');
                pos = (pos + 6 + length + 3) & ~3;
            }
        }
        if (Encoding.ASCII.GetString(cueFile, 0, 8) != "VFDPPC  ") throw new InvalidDataException($"{persona}'s vfdvp_pc isn't a persona's cue list");
        int cueCount = BitConverter.ToUInt16(cueFile, 0x0A);
        for (int i = 0; i < cueCount; i++)
        {
            int o = 0x10 + 48 * i;
            cueOfKey.TryAdd(BitConverter.ToUInt32(cueFile, o), i);
            cues.Add((BitConverter.ToUInt32(cueFile, o + 12), BitConverter.ToSingle(cueFile, o + 20), BitConverter.ToUInt16(cueFile, o + 24), cueFile[o + 26], cueFile[o + 27]));
        }
        foreach (var entry in voices.Entries.Where(e => e.Name.EndsWith(".xsb_pc", StringComparison.OrdinalIgnoreCase)))
        {
            string name = entry.Name[..^".xsb_pc".Length];
            soundBankNames[GuerrillaSounds.Crc(name.ToLowerInvariant())] = name;
        }
    }

    /// <summary>A persona of Guerrilla's (its name in rfg_voice_personas.xtbl: KIOSK, ADDRESS, ...), or null if its files aren't there.</summary>
    public static GuerrillaVoices? Open(string guerrillaCache, string persona)
    {
        string personas = Path.Combine(guerrillaCache, "personas.vpp_pc"), voicesFile = Path.Combine(guerrillaCache, "voices_r.vpp_pc");
        if (!File.Exists(personas) || !File.Exists(voicesFile)) return null;
        var archive = Packfile.Open(personas);
        if (archive.Find(persona.ToUpperInvariant() + ".rfgvpx.str2_pc") is not { } entry) return null;
        var container = archive.OpenContainer(entry);
        string lower = persona.ToLowerInvariant();
        if (container.Find(lower + ".rfgvp_pc") is not { } lines || container.Find(lower + ".vfdvp_pc") is not { } cueFile) return null;
        byte[]? strings = container.Find(lower + ".le_strings") is { } text ? container.Read(text) : null;
        return new GuerrillaVoices(persona, Packfile.Open(voicesFile), container.Read(lines), container.Read(cueFile), strings);
    }

    /// <summary>The persona's line of this name (its first variation), or null if it has none.</summary>
    public Line? Find(string lineName)
    {
        if (!cueOfLine.TryGetValue(GuerrillaSounds.Crc(lineName.ToLowerInvariant()), out int first) || first < 0) return null;
        int cue = CueOfVariation(first);
        return cue >= 0 && cue < cues.Count ? LineOfCue(lineName, cue) : null;
    }

    /// <summary>
    /// Every variation of the persona's line of this name, in Guerrilla's order (a line's record: its first variation
    /// and how many follow it, +4 and +8; Guerrilla's get_next_valid_variation plays them in turn); empty if it has none.
    /// A variation names its cue by the cue's key (the variations' table +0, the vfdvp_pc cue's +0): the cue at the
    /// variation's own number is another line's in most personas (GMM08: 223 of its 379; until 2026-11-28 the build
    /// took that one, and lines played another's recording).
    /// </summary>
    public IReadOnlyList<Line> Variations(string lineName)
    {
        uint key = GuerrillaSounds.Crc(lineName.ToLowerInvariant());
        if (!cueOfLine.TryGetValue(key, out int first) || first < 0) return [];
        int count = variationsOfLine.GetValueOrDefault(key, 1);
        return [.. Enumerable.Range(first, count).Select(CueOfVariation).Where(c => c >= 0 && c < cues.Count).Select(c => LineOfCue(lineName, c))];
    }

    /// <summary>The cue of a variation (by its key; by its number where the persona's file has no variations' table).</summary>
    int CueOfVariation(int variation)
    {
        if (variation < cueKeyOfVariation.Count)
            return cueOfKey.TryGetValue(cueKeyOfVariation[variation], out int cue) ? cue : -1;
        return variation;
    }

    /// <summary>
    /// The subtitle keys of the line's variations, in the order of <see cref="Variations"/> (0 where a variation has
    /// none); empty if the persona hasn't the line.
    /// </summary>
    public IReadOnlyList<uint> SubtitleKeys(string lineName)
    {
        uint key = GuerrillaSounds.Crc(lineName.ToLowerInvariant());
        if (!firstVariationOfLine.TryGetValue(key, out int first)) return [];
        int count = variationsOfLine.GetValueOrDefault(key, 1);
        return [.. Enumerable.Range(first, count).Select(v => v < subtitleKeyOfVariation.Count ? subtitleKeyOfVariation[v] : 0u)];
    }

    /// <summary>A subtitle's text (English, from the persona's le_strings), or null.</summary>
    public string? Subtitle(uint key) => subtitles.TryGetValue(key, out string? text) ? text : null;

    Line LineOfCue(string lineName, int cue)
    {
        var (bankCrc, volume, index, rank, distance) = cues[cue];
        if (!soundBankNames.TryGetValue(bankCrc, out string? soundBank)) throw new InvalidDataException($"{lineName}: its sound bank isn't in voices_r.vpp_pc");
        var (data, banks) = SoundBank(soundBank);
        // A simple cue (5 bytes from +34's place: flags, its sound's place); a sound of one wave: flags, category (2),
        // volume, pitch (2), priority, size (2), then the wave (u16) and its wave bank's number.
        int simple = BitConverter.ToUInt16(data, 19);
        if (index >= simple) throw new NotSupportedException($"{lineName}: cue {index} of {soundBank} isn't a simple one (not read yet)");
        int sound = BitConverter.ToInt32(data, BitConverter.ToInt32(data, 34) + 5 * index + 1);
        if ((data[sound] & 1) != 0) throw new NotSupportedException($"{lineName}: cue {index} of {soundBank} has tracks (not read yet)");
        int wave = BitConverter.ToUInt16(data, sound + 9), bank = data[sound + 11];
        return new Line(lineName, volume, GuerrillaSounds.XactDecibels(data[sound + 3]), rank, distance, banks[bank], wave);
    }

    (byte[] Data, string[] WaveBanks) SoundBank(string name)
    {
        if (soundBanks.TryGetValue(name, out var found)) return found;
        var data = voices.Read(voices.Find(name + ".xsb_pc") ?? throw new InvalidDataException($"no {name}.xsb_pc in voices_r.vpp_pc"));
        if (Encoding.ASCII.GetString(data, 0, 4) != "SDBK") throw new InvalidDataException($"{name}.xsb_pc isn't a sound bank");
        int at = BitConverter.ToInt32(data, 58);
        var banks = Enumerable.Range(0, data[27]).Select(i => Encoding.ASCII.GetString(data, at + 64 * i, 64).Split('\0')[0]).ToArray();
        return soundBanks[name] = (data, banks);
    }

    /// <summary>
    /// A line's wave, decoded to 16-bit samples (from the wave bank's entry: flags and length, format, where its data
    /// is and how long, its loop: as sounds_r.vpp_pc's; a format: tag (2 MS-ADPCM, 0 PCM), channels, rate, block).
    /// </summary>
    public GuerrillaSounds.Wave ReadWave(Line line)
    {
        if (!waveBanks.TryGetValue(line.WaveBank, out var b))
            waveBanks[line.WaveBank] = b = voices.Read(voices.Find(line.WaveBank + ".xwb_pc") ?? throw new InvalidDataException($"no {line.WaveBank}.xwb_pc in voices_r.vpp_pc"));
        if (Encoding.ASCII.GetString(b, 0, 4) != "WBND") throw new InvalidDataException($"{line.WaveBank}.xwb_pc isn't a wave bank");
        int data = BitConverter.ToInt32(b, 12), entries = BitConverter.ToInt32(b, 20), waves = BitConverter.ToInt32(b, 12 + 8 * 4);
        int count = BitConverter.ToInt32(b, data + 4), entrySize = BitConverter.ToInt32(b, data + 72);
        if (line.Wave < 0 || line.Wave >= count) throw new InvalidDataException($"{line.WaveBank} has no wave {line.Wave}");
        int e = entries + entrySize * line.Wave;
        uint format = BitConverter.ToUInt32(b, e + 4);
        int offset = BitConverter.ToInt32(b, e + 8), length = BitConverter.ToInt32(b, e + 12);
        int tag = (int)(format & 3), channels = (int)((format >> 2) & 7), rate = (int)((format >> 5) & 0x3FFFF), block = (int)((format >> 23) & 0xFF);
        short[] samples;
        if (tag == 2) samples = MsAdpcm.Decode(b.AsSpan(waves + offset, length), channels, (block + 22) * channels);
        else if (tag == 0 && (format >> 31) != 0)
        {
            samples = new short[length / 2];
            for (int i = 0; i < samples.Length; i++) samples[i] = BitConverter.ToInt16(b, waves + offset + 2 * i);
        }
        else throw new NotSupportedException($"{line.WaveBank} wave {line.Wave}: format {tag} (only 16-bit PCM and MS-ADPCM read)");
        return new GuerrillaSounds.Wave(line.WaveBank, line.Wave, samples, channels, rate, false);
    }
}
