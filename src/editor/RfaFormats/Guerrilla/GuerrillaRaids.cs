using System.Globalization;
using RfaFormats.Zones;

namespace RfaFormats.Guerrilla;

/// <summary>
/// Guerrilla's raids (activity_raid_data: EDF Assault, the defensive raids je_rd_NN; Guerrilla Raid, the offensive raids
/// je_ro_NN), for the guerrilla_campaign mod: <c>mods\guerrilla_world\raids.txt</c>. Their managed layers are written as
/// the other activities' (see <see cref="GuerrillaActivityLayers"/>: the bounding boxes, squad spawn nodes, guard nodes,
/// patrols, turrets, vehicle spawn nodes and dummies as Armageddon's objects, by Guerrilla's handles); listed here for the
/// raid's own code (activity_raid_data::activity_initialize RM 0x7B66B0 reads them from the layer), by the layer set's name:
///   - box &lt;set&gt; &lt;handle&gt; x y z hx hy hz: a bounding box's middle and half its size (find_default_bbox takes the
///     largest; the script's set_raid_regions names the sides' three; find_defend_object the nearest to a spawn region);
///   - region &lt;set&gt; &lt;handle&gt; &lt;team&gt; &lt;vehicle_only&gt; &lt;npc_only&gt; x y z: a spawn region and whose squads it takes
///     (find_spawn_region 0x798CE0);
///   - squad &lt;set&gt; &lt;handle&gt; &lt;parent&gt; &lt;raid_spawn&gt; &lt;hands_off_raid_squad&gt; &lt;spawn_prob&gt; &lt;squad_def, spaces as _&gt;:
///     a squad spawn node (supliment_squad_list 0x7995F0: spawn_prob &gt; 0, no parent and not hands-off: one of the raid's
///     squads; the others the raid's spawn_node_list);
///   - demolition &lt;set&gt; &lt;handle&gt; &lt;op: x y z, then right, up, forward&gt;: a Demolition dummy, where a charge goes off
///     (the demolition points, 0x7838C0).
/// </summary>
public static class GuerrillaRaids
{
    public const string DefensivePrefix = "je_rd_", OffensivePrefix = "je_ro_";
    public const string ListFile = "raids.txt";

    static readonly uint Box = NameHashes.ClassHash("object_bounding_box"), Region = NameHashes.ClassHash("object_spawn_region"),
                         SquadNode = NameHashes.ClassHash("object_squad_spawn_node"), Dummy = NameHashes.ClassHash("object_dummy");

    /// <summary>Whether an activity (its layer set's name) is one of Guerrilla's raids.</summary>
    public static bool IsRaid(string activity) =>
        activity.StartsWith(DefensivePrefix, StringComparison.OrdinalIgnoreCase) || activity.StartsWith(OffensivePrefix, StringComparison.OrdinalIgnoreCase);

    static string F(float value) => value.ToString("0.###", CultureInfo.InvariantCulture);
    static bool Flag(GuerrillaZoneObject o, string name) => o.Value(name) is { Length: > 0 } v && v[0] != 0;
    static float Number(GuerrillaZoneObject o, string name, float fallback) => o.Value(name) is { Length: >= 4 } v ? BitConverter.ToSingle(v, 0) : fallback;

    static string Op(GuerrillaZoneObject o)
    {
        if (o.Value("op") is { Length: >= 48 } op) return string.Join(' ', Enumerable.Range(0, 12).Select(i => F(BitConverter.ToSingle(op, i * 4))));
        var middle = (o.BoundsMin + o.BoundsMax) / 2;
        return $"{F(middle.X)} {F(middle.Y)} {F(middle.Z)} 1 0 0 0 1 0 0 0 1";
    }

    /// <summary>A set's lines (see the class's notes), and what it holds for the log.</summary>
    public static List<string> Lines(GuerrillaActivityLayers.LayerSet set, out (int Boxes, int Regions, int Squads, int Demolitions) counted)
    {
        var lines = new List<string> { $"raid {set.Name}" };
        int boxes = 0, regions = 0, squads = 0, demolitions = 0;
        foreach (var o in set.Layers.SelectMany(l => l.Objects).GroupBy(o => o.Handle).Select(g => g.First()))
        {
            var middle = (o.BoundsMin + o.BoundsMax) / 2;
            var half = (o.BoundsMax - o.BoundsMin) / 2;
            if (o.ClassHash == Box)
            {
                lines.Add($"box {set.Name} {o.Handle:X8} {F(middle.X)} {F(middle.Y)} {F(middle.Z)} {F(half.X)} {F(half.Y)} {F(half.Z)}");
                ++boxes;
            }
            else if (o.ClassHash == Region)
            {
                string team = (o.Text("team")?.Trim() ?? "").Replace(' ', '_');
                lines.Add($"region {set.Name} {o.Handle:X8} {(team.Length > 0 ? team : "-")} {(Flag(o, "vehicle_only") ? 1 : 0)} {(Flag(o, "npc_only") ? 1 : 0)} " +
                          $"{F(middle.X)} {F(middle.Y)} {F(middle.Z)}");
                ++regions;
            }
            else if (o.ClassHash == SquadNode)
            {
                string squad = (o.Text("squad_def")?.Trim() ?? "").Replace(' ', '_');
                lines.Add($"squad {set.Name} {o.Handle:X8} {o.Parent:X8} {(Flag(o, "raid_spawn") ? 1 : 0)} {(Flag(o, "hands_off_raid_squad") ? 1 : 0)} " +
                          $"{F(Number(o, "spawn_prob", 1f))} {(squad.Length > 0 ? squad : "-")}");
                ++squads;
            }
            else if (o.ClassHash == Dummy && string.Equals(o.Text("dummy_type")?.Trim(), "Demolition", StringComparison.OrdinalIgnoreCase))
            {
                lines.Add($"demolition {set.Name} {o.Handle:X8} {Op(o)}");
                ++demolitions;
            }
        }
        counted = (boxes, regions, squads, demolitions);
        return lines;
    }

    /// <summary>The file's head: what each line is.</summary>
    public static readonly string[] Head =
    [
        "; Guerrilla's raids, for the guerrilla_campaign mod (written by editor\\GuerrillaBuilder.exe with the world). op: x y z, then right, up, forward.",
        "; raid <set>; box <set> <handle> x y z hx hy hz; region <set> <handle> <team> <vehicle_only> <npc_only> x y z;",
        "; squad <set> <handle> <parent> <raid_spawn> <hands_off_raid_squad> <spawn_prob> <squad_def>; demolition <set> <handle> <op>",
    ];
}
