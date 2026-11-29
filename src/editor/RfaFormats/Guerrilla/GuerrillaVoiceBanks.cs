using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;
using RfaFormats.Tables;

namespace RfaFormats.Guerrilla;

/// <summary>
/// Red Faction: Guerrilla's people's voices for the guerrilla_voices mod: the personas its free roam uses, each a bank
/// of Armageddon's kind, and the mod's table of who speaks which lines by which rules.
///
/// - **Personas** (rfg_voice_personas.xtbl; character.xtbl gives each character a list, and an NPC takes one): those
///   of Guerrilla's characters (multiplayer's left out) named as free roam's are, <see cref="FreeRoamPersona"/>:
///   the colonists of each district (GMM/GMF Parker, GDM/GDF Dust, GOM/GOF Oasis, GEM/GEF Eos), the EDF (EGM, ETM,
///   EEM), the Marauders (MSM) and Mason (PCM).
/// - **Lines** (rfg_voice_lines.xtbl): those of free roam's categories, <see cref="Categories"/>: Voice Foley (pain,
///   death, panic, ...), Combat, Ambient, Extra Special (checkpoints, restricted areas, ...) and Vehicle, and the
///   activities' (Activity, step 12c), also spoken by the radio personas <see cref="ActivityPersonas"/>. Missions'
///   lines come with them.
/// - **Radio lines** (flags Guerilla_Radio_Far, _Local, _PC_Radio): 2D on the dialogue bus; the far radio's band baked
///   into the wave (<see cref="RadioBand"/>). Radio and subtitled lines get an event per variation (RFGV_P_L_N), which
///   the mod plays in turn, with `var` rows (each variation's length and subtitle key) and mods\guerrilla_voices\
///   subtitles.txt (KEY, a tab, the English text from the persona's le_strings).
/// - **A line** of a persona: its variations (<see cref="GuerrillaVoices.Variations"/>) as sounds in a sequence
///   container that plays them in turn (Guerrilla's get_next_valid_variation), 3D at the speaker with the line's
///   distances (its fade on the game's distance, as all our 3D sounds) on Armageddon's bus for spoken lines; its event
///   RFGV_ + persona + _ + line. One variation is the sound alone.
/// - **The bank:** one for every persona (rfgv_voices), Wwise ADPCM, every sound streamed from the media file, loaded
///   at boot: Armageddon's bank list holds 300 banks at most (<see cref="GuerrillaSoundBanks.GameBankLimit"/>), and
///   its own and our others' take 299. Its events (5.4 MB) need Wwise's default pool at 20 MB (guerrilla_world;
///   the user's OK, 2026-11-15).
/// - **The table** (mods\guerrilla_voices\voices.txt), lines of words:
///   <c>persona NAME TYPE BANK BANK_ID</c> (TYPE: Guerilla, EDF or Marauder, Guerrilla's spelling);
///   <c>has PERSONA LINE VARIATIONS</c>;
///   <c>rule LINE TYPE LOCAL_COOLDOWN_MS GLOBAL_COOLDOWN_MS CHANCE MIN_DELAY_MS MAX_DELAY_MS PRIORITY</c>;
///   <c>character NAME PERSONA...</c> (its free-roam personas);
///   rules end with the line's FLAGS (Guerrilla's names joined by ':'), `has` rows of lines played by variation end
///   with "each", and <c>var PERSONA LINE N LENGTH_MS SUBTITLE_KEY</c> (hex, 0 none) gives each of their variations.
/// </summary>
public static class GuerrillaVoiceBanks
{
    /// <summary>The sound part's name (its list in mods\guerrilla_world\: voices_sound_banks.txt), its banks' prefix, the mod and its table.</summary>
    public const string Part = "voices", BankPrefix = "rfgv_", ModName = "guerrilla_voices", TableFile = "voices.txt", SubtitleFile = "subtitles.txt";

    /// <summary>The line categories built (rfg_voice_lines.xtbl's _Editor Category, after "Entries:"): free roam's and the activities'.</summary>
    public static readonly string[] Categories = ["Voice Foley", "Combat", "Ambient", "Extra Special", "Vehicle", "Activity"];

    /// <summary>
    /// The activities' radio and briefing personas, built with their Activity lines (step 12c): OFFCAM (Guerrilla's
    /// radio persona, shown under the speaker's name by the HUD), ACTIVE (the replies), DRIVER (area defense's Kepler),
    /// DAN (demolitions master's briefing), TIMED (Guerrilla Express's Samanya) and JORGE (riding shotgun).
    /// </summary>
    public static readonly string[] ActivityPersonas = ["OFFCAM", "ACTIVE", "DRIVER", "DAN", "TIMED", "JORGE"];

    /// <summary>A line's flags (its Types entry's Flags, Guerrilla's names joined by ':') that play it over the radio: 2D, no speaker.</summary>
    public static bool IsRadio(string flags) =>
        flags.Contains("Guerilla_Radio_Far", StringComparison.OrdinalIgnoreCase) || flags.Contains("Guerilla_Radio_Local", StringComparison.OrdinalIgnoreCase) ||
        flags.Contains("Guerilla_PC_Radio", StringComparison.OrdinalIgnoreCase);

    /// <summary>
    /// A line played one variation at a time by the mod (its own event per variation, RFGV_persona_line_N), so that it
    /// knows which one plays: radio lines and subtitled ones (the subtitle is the variation's).
    /// </summary>
    public static bool ByVariation(string flags) => IsRadio(flags) || flags.Contains("Subtitles", StringComparison.OrdinalIgnoreCase);

    /// <summary>Free roam's personas: the districts' colonists, the EDF's, the Marauders' and Mason's.</summary>
    public static readonly Regex FreeRoamPersona = new(@"^(G[MDOE][MF]|E[GTE]M|MSM|PCM)\d\d$", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);

    /// <summary>The mod's folder, beside the world's (mods\guerrilla_world\).</summary>
    public static string Folder(string worldModFolder) => Path.Combine(Path.GetDirectoryName(Path.GetFullPath(worldModFolder))!, ModName);

    /// <summary>What <see cref="Write"/> wrote, deleted: the table and the banks (their files, rows and list).</summary>
    public static IEnumerable<string> Remove(string game, string overrides, string worldModFolder)
    {
        foreach (string file in new[] { TableFile, SubtitleFile })
        {
            string table = Path.Combine(Folder(worldModFolder), file);
            if (!File.Exists(table)) continue;
            File.Delete(table);
            yield return $"Deleted {table}";
        }
        foreach (string line in GuerrillaSoundBanks.Remove(game, overrides, worldModFolder, Part)) yield return line;
    }

    /// <summary>Builds the personas' banks and the mod's table (see the class). Returns what to log.</summary>
    /// <param name="guerrillaTables">Guerrilla's misc.vpp_pc (its tables).</param>
    public static IEnumerable<string> Write(Packfile guerrillaTables, string guerrillaCache, string game, string overrides, string worldModFolder)
    {
        XtblFile? Table(string name) => guerrillaTables.Find(name) is { } index ? XtblFile.FromBytes(guerrillaTables.Read(index)) : null;
        var personaTable = Table("rfg_voice_personas.xtbl");
        var lineTable = Table("rfg_voice_lines.xtbl");
        var characterTable = Table("character.xtbl");
        if (personaTable == null || lineTable == null || characterTable == null)
        {
            yield return "Guerrilla's misc.vpp_pc lacks rfg_voice_personas.xtbl, rfg_voice_lines.xtbl or character.xtbl: no voices built";
            yield break;
        }

        // The personas' types.
        var typeOf = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        foreach (var p in personaTable.Entries)
            if (p.ValueOf("Name")?.Trim() is { Length: > 0 } name) typeOf[name] = p.ValueOf("Persona_Type")?.Trim() ?? "Guerilla";

        // Free roam's lines and their rules per persona type.
        var lines = new List<string>();
        var rules = new List<string>();
        var flagsOf = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);  // "line|type" → its Flags
        var activityLines = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var line in lineTable.Entries)
        {
            string category = line.Element("_Editor")?.ValueOf("Category")?.Trim() ?? "";
            if (category.StartsWith("Entries:", StringComparison.OrdinalIgnoreCase)) category = category["Entries:".Length..];
            if (!Categories.Contains(category, StringComparer.OrdinalIgnoreCase) || line.ValueOf("Name")?.Trim() is not { Length: > 0 } name) continue;
            lines.Add(name);
            if (category.Equals("Activity", StringComparison.OrdinalIgnoreCase)) activityLines.Add(name);
            foreach (var type in line.Element("Types")?.ElementsNamed("Entry") ?? [])
            {
                static int Number(string? text) => int.TryParse(new string((text ?? "").Trim().TakeWhile(c => char.IsDigit(c) || c == '-').ToArray()),
                                                               NumberStyles.Integer, CultureInfo.InvariantCulture, out int n) ? n : 0;
                string personaType = type.ValueOf("Persona_Type")?.Trim() ?? "Guerilla";
                string flags = type.ValueOf("Flags")?.Trim() is { Length: > 0 } f ? f.Replace(' ', '_') : "No_Flags";
                flagsOf[$"{name}|{personaType}"] = flags;
                rules.Add(string.Create(CultureInfo.InvariantCulture,
                    $"rule {name} {personaType} {Number(type.ValueOf("Local_Cooldown"))} {Number(type.ValueOf("Global_Cooldown"))} " +
                    $"{Number(type.ValueOf("Play_Chance"))} {Number(type.ValueOf("Default_Min_Delay"))} {Number(type.ValueOf("Default_Max_Delay"))} " +
                    $"{Number(type.ValueOf("Default_Priority"))} {flags}"));
            }
        }

        // The characters' free-roam personas, and so the personas to build.
        var characters = new List<string>();
        var personas = new SortedSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var c in characterTable.Entries)
        {
            string name = c.ValueOf("Name")?.Trim() ?? "";
            if (name.Length == 0 || name.StartsWith("MP_", StringComparison.OrdinalIgnoreCase)) continue;
            var own = (c.Element("Personas")?.ElementsNamed("Persona") ?? []).Select(p => p.Value.Trim())
                .Where(p => FreeRoamPersona.IsMatch(p) && typeOf.ContainsKey(p)).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
            if (own.Count == 0) continue;
            characters.Add($"character {name} {string.Join(' ', own)}");
            personas.UnionWith(own);
        }
        // The activities' radio and briefing personas (no character names them: the activities speak through them).
        personas.UnionWith(ActivityPersonas.Where(typeOf.ContainsKey));

        // Room in Armageddon's bank list (GuerrillaSoundBanks.GameBankLimit): every other row stays, ours come on top.
        int listed = GuerrillaSoundBanks.BankRows(game, worldModFolder, BankPrefix);
        if (listed + 1 > GuerrillaSoundBanks.GameBankLimit)
        {
            foreach (string line in Remove(game, overrides, worldModFolder)) yield return line;
            yield return $"no voices built: their bank would make {listed + 1} of the {GuerrillaSoundBanks.GameBankLimit} sound banks Armageddon can " +
                         $"list ({listed} listed already), and past that the game loads no sound at all";
            yield break;
        }
        var banks = new GuerrillaSoundBanks(guerrillaCache, guerrillaTables, Part, BankPrefix) { Adpcm = true };
        var bank = banks.Bank("voices");
        var mixers = new Dictionary<uint, (uint Id, List<uint> Children)>();  // by attenuation
        var table = new List<string>();
        var problems = new List<string>();
        var variationRows = new List<string>();
        var subtitleText = new SortedDictionary<uint, string>();
        int lineCount = 0, waves = 0, radioLines = 0;
        double seconds = 0;
        foreach (string persona in personas)
        {
            GuerrillaVoices? voices;
            try { voices = GuerrillaVoices.Open(guerrillaCache, persona); }
            catch (InvalidDataException e) { problems.Add($"{persona}: {e.Message}"); continue; }
            if (voices == null) { problems.Add($"{persona}: not in Guerrilla's personas.vpp_pc / voices_r.vpp_pc"); continue; }
            var has = new List<string>();
            bool activityPersona = ActivityPersonas.Contains(persona, StringComparer.OrdinalIgnoreCase);
            foreach (string line in lines)
            {
                if (activityPersona && !activityLines.Contains(line)) continue;  // the radio personas: their activity lines alone
                string flags = flagsOf.GetValueOrDefault($"{line}|{typeOf[persona]}") ?? "No_Flags";
                bool radio = IsRadio(flags), far = flags.Contains("Guerilla_Radio_Far", StringComparison.OrdinalIgnoreCase);
                bool byVariation = ByVariation(flags);
                IReadOnlyList<GuerrillaVoices.Line> variations;
                var sounds = new List<(uint Medium, float Volume, int Ms)>();
                try
                {
                    variations = voices.Variations(line);
                    foreach (var v in variations)
                    {
                        var wave = voices.ReadWave(v);
                        // The far radio's sound (Guerilla_Radio_Far): neither engine filters live, so it is baked in
                        // (the user's choice, 2026-11-28): a telephone band, a little driven.
                        if (far) wave = RadioBand(wave);
                        double waveSeconds = (double)wave.Samples.Length / wave.Channels / wave.Rate;
                        seconds += waveSeconds;
                        sounds.Add((bank.Medium(wave), GuerrillaSoundBanks.Db(v.Volume) + v.SoundDb, (int)Math.Round(waveSeconds * 1000)));
                    }
                }
                catch (Exception e) when (e is InvalidDataException or NotSupportedException) { problems.Add($"{persona} {line}: {e.Message}"); continue; }
                if (sounds.Count == 0) continue;
                string key = $"{persona}:{line}";
                // The line hangs from its distances' mixer, which places it in 3D and fades it (one curve on the
                // game's distance for all the lines of those distances, not one each: see WwiseBankWriter.Mixer). A
                // radio line hangs from the 2D mixer: the radio is heard where the player is, at its own volume.
                uint attenuation = radio ? 0 : banks.StreamedAttenuation(bank, variations[0].DistanceIndex);  // Re-Mars-tered's double fade (streamed voices)
                if (!mixers.TryGetValue(attenuation, out var mixer))
                    mixers[attenuation] = mixer = (bank.ObjectId("mixer:" + attenuation.ToString("X8")), []);
                var own = new WwiseBankWriter.Settings
                {
                    Priority = GuerrillaSoundBanks.Priority(variations[0].Rank, false), OwnPriority = true, EndsWhenQuiet = !radio,
                };
                if (byVariation)
                {
                    // One event per variation: the mod plays them in turn (Guerrilla's get_next_valid_variation) and
                    // knows which plays, for its subtitle and its length.
                    var keys = voices.SubtitleKeys(line);
                    for (int i = 0; i < sounds.Count; i++)
                    {
                        var settings = new WwiseBankWriter.Settings
                        {
                            Volume = sounds[i].Volume, Priority = own.Priority, OwnPriority = true, EndsWhenQuiet = own.EndsWhenQuiet,
                        };
                        uint one = bank.Sound($"{key}#{i}", sounds[i].Medium, false, settings, mixer.Id);
                        mixer.Children.Add(one);
                        bank.Event(EventName(persona, line, i), bank.Play($"{key}#{i}", one));
                        uint subtitle = i < keys.Count ? keys[i] : 0;
                        if (subtitle != 0 && voices.Subtitle(subtitle) is { Length: > 0 } text)
                            subtitleText[subtitle] = text.Replace("\r", " ").Replace("\n", " ").Replace("\t", " ");
                        else subtitle = 0;
                        variationRows.Add(string.Create(CultureInfo.InvariantCulture, $"var {persona} {line} {i} {sounds[i].Ms} {subtitle:X8}"));
                    }
                    has.Add($"has {persona} {line} {sounds.Count} each");
                    lineCount++;
                    waves += sounds.Count;
                    if (radio) radioLines++;
                    continue;
                }
                uint played;
                if (sounds.Count == 1)
                {
                    own.Volume = sounds[0].Volume;
                    played = bank.Sound(key, sounds[0].Medium, false, own, mixer.Id);
                }
                else
                {
                    uint sequence = bank.ObjectId("sequence:" + key);
                    var children = sounds.Select((m, i) => bank.Sound($"{key}~{i}", m.Medium, false, new WwiseBankWriter.Settings { Volume = m.Volume }, sequence)).ToList();
                    played = bank.Sequence(key, children, own, mixer.Id);
                }
                mixer.Children.Add(played);
                bank.Event(EventName(persona, line), bank.Play(key, played));
                has.Add($"has {persona} {line} {sounds.Count}");
                lineCount++;
                waves += sounds.Count;
            }
            table.Add($"persona {persona} {typeOf[persona]} {bank.Name} {WwiseBankWriter.Id(bank.Name)}");
            table.AddRange(has);
        }
        // The mixers, after their children: 3D on Armageddon's bus for spoken lines, each with its distances' fade;
        // the radio's (attenuation 0) 2D on the same bus (it ducks the guns as Armageddon's dialogue does).
        foreach (var (attenuation, mixer) in mixers)
            bank.Mixer(attenuation.ToString("X8"), mixer.Children, new WwiseBankWriter.Settings(),
                       new WwiseBankWriter.Output(GuerrillaKiosks.DialogueBus, attenuation, attenuation != 0));
        table.AddRange(rules);
        table.AddRange(characters);
        table.AddRange(variationRows);
        string folder = Folder(worldModFolder);
        Directory.CreateDirectory(folder);
        File.WriteAllLines(Path.Combine(folder, TableFile), table, new UTF8Encoding(false));
        // The subtitles (English, from the personas' le_strings): KEY<tab>text, a line each.
        File.WriteAllLines(Path.Combine(folder, SubtitleFile),
                           subtitleText.OrderBy(s => s.Key).Select(s => $"{s.Key:X8}\t{s.Value}"), new UTF8Encoding(false));
        foreach (string line in banks.Write(game, overrides, worldModFolder)) yield return "sounds: " + line;

        // What it costs: the media on disk, the banks Wwise holds while loaded.
        long Size(string file) => OverrideLayout.Find(overrides, file) is { } path ? new FileInfo(path).Length : 0;
        var built = banks.Banks.ToList();
        long media = built.Sum(b => Size(b.Name + "_media.bnk_pc")), events = built.Sum(b => Size(b.Name + ".bnk_pc"));
        var check = built.Aggregate((Worst: double.MaxValue, Sum: 0d, Count: 0), (a, b) =>
            (Math.Min(a.Worst, b.AdpcmCheck.Worst), a.Sum + b.AdpcmCheck.Sum, a.Count + b.AdpcmCheck.Count));
        string average = (check.Sum / Math.Max(1, check.Count)).ToString("0.#", CultureInfo.InvariantCulture);
        string worst = (check.Count > 0 ? check.Worst : 0).ToString("0.#", CultureInfo.InvariantCulture);
        yield return
            $"{personas.Count} personas (named by {characters.Count} characters), {lineCount} of their lines from {lines.Count} free-roam and activity lines ({radioLines} over the radio, " +
            $"{variationRows.Count} variations played one by one, {subtitleText.Count} subtitles in {SubtitleFile}), " +
            $"{waves} variations, {(int)Math.Round(seconds / 60)} min; media {media / 1048576} MB (Wwise ADPCM, streamed), events " +
            $"{events / 1024} KB in {bank.Name}, loaded at boot; decoded again the " +
            $"waves are {average} dB from Guerrilla's on average, the worst {worst} dB; " +
            $"mods\\{ModName}\\{TableFile}: {table.Count} lines ({rules.Count} rules)" +
            (problems.Count > 0 ? $"; left out: {string.Join("; ", problems.Take(12))}{(problems.Count > 12 ? $" and {problems.Count - 12} more" : "")}" : "") +
            (banks.Log.Count > 0 ? $" ({string.Join("; ", banks.Log.Distinct())})" : "");
    }

    /// <summary>A persona's line's event: RFGV_ + persona + _ + line, in capitals (the mod hashes the same name).</summary>
    public static string EventName(string persona, string line) => $"RFGV_{persona}_{line}".ToUpperInvariant();

    /// <summary>One variation's event of a line played by variation (<see cref="ByVariation"/>): RFGV_persona_line_N, N from 0.</summary>
    public static string EventName(string persona, string line, int variation) =>
        string.Create(CultureInfo.InvariantCulture, $"RFGV_{persona}_{line}_{variation}").ToUpperInvariant();

    /// <summary>
    /// Guerrilla's far radio (Guerilla_Radio_Far) baked into a wave: a telephone band (two second-order high-passes at
    /// 300 Hz, two low-passes at 3,400 Hz: 24 dB an octave each side), driven a little into a soft clip, and brought
    /// back to the wave's own peak. The wave gets a name of its own (its bank + "~radio"), so its medium is its own.
    /// </summary>
    public static GuerrillaSounds.Wave RadioBand(GuerrillaSounds.Wave wave)
    {
        int channels = Math.Max(1, wave.Channels);
        var output = new short[wave.Samples.Length];
        int peakIn = 1;
        foreach (short s in wave.Samples) peakIn = Math.Max(peakIn, Math.Abs((int)s));
        var filtered = new double[wave.Samples.Length];
        double peakOut = 1e-9;
        for (int c = 0; c < channels; c++)
        {
            var stages = new[]
            {
                Biquad.HighPass(300, wave.Rate), Biquad.HighPass(300, wave.Rate), Biquad.LowPass(3400, wave.Rate), Biquad.LowPass(3400, wave.Rate),
            };
            for (int i = c; i < wave.Samples.Length; i += channels)
            {
                double x = wave.Samples[i] / 32768.0;
                foreach (var stage in stages) x = stage.Next(x);
                x = Math.Tanh(x * 2.0);  // the drive
                filtered[i] = x;
                peakOut = Math.Max(peakOut, Math.Abs(x));
            }
        }
        double gain = peakIn / 32768.0 / peakOut;
        for (int i = 0; i < output.Length; i++) output[i] = (short)Math.Clamp(Math.Round(filtered[i] * gain * 32767), short.MinValue, short.MaxValue);
        return wave with { Bank = wave.Bank + "~radio", Samples = output };
    }

    /// <summary>A second-order filter (RBJ's cookbook), Q 0.707.</summary>
    sealed class Biquad(double b0, double b1, double b2, double a1, double a2)
    {
        double x1, x2, y1, y2;

        public static Biquad LowPass(double hz, int rate) => Make(hz, rate, false);
        public static Biquad HighPass(double hz, int rate) => Make(hz, rate, true);

        static Biquad Make(double hz, int rate, bool high)
        {
            double w = 2 * Math.PI * Math.Min(hz, rate * 0.45) / rate, cos = Math.Cos(w), alpha = Math.Sin(w) / (2 * 0.7071);
            double a0 = 1 + alpha;
            double b0 = high ? (1 + cos) / 2 : (1 - cos) / 2, b1 = high ? -(1 + cos) : 1 - cos;
            return new Biquad(b0 / a0, b1 / a0, b0 / a0, -2 * cos / a0, (1 - alpha) / a0);
        }

        public double Next(double x)
        {
            double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
    }
}
