using System.Globalization;
using RfaFormats.Zones;

namespace RfaFormats.Guerrilla;

/// <summary>
/// Guerrilla's riding shotgun ("Collateral Damage": activity_vehicle_rail_data, rows je_rs_01-07), for the
/// guerrilla_campaign mod: <c>mods\guerrilla_world\riding_shotgun.txt</c>. Its managed layers are written as the other
/// activities' (see <see cref="GuerrillaActivityLayers"/>: the rail's patrol and navpoints, je_rs_02's guards, je_rs_07's
/// vehicle spawn nodes, the VRail Spawn dummy); listed here for the campaign, by its layer set (the row's name):
///   - rail &lt;set&gt; &lt;patrol&gt; &lt;dummy&gt; &lt;the dummy's op: x y z, then right, up, forward&gt;: the rail (an object_patrol of
///     the layer: activity_vehicle_rail_data::activity_start takes the node's patrol, find_patrol) and the VRail Spawn
///     dummy where its driver and car are made (Armageddon keeps the dummy type, as type 8);
///   - point &lt;navpoint&gt; x y z &lt;speed limit&gt;: the rail's navpoints from patrol_start, each to its first link not yet
///     passed (its last node is the drop-off: get_last_patrol_node_pos), with each one's speed limit (navpoint_data
///     version 3, +0x10; 0 none).
/// The layers' roadblock nodes (je_rs_03's 9, je_rs_06's 10, je_rs_07's one no script spawns) are in roadblocks.txt with
/// every activity's (<see cref="GuerrillaActivityLayers.RoadblockList"/>).
/// </summary>
public static class GuerrillaRidingShotgun
{
    public const string Prefix = "je_rs_";
    public const string ListFile = "riding_shotgun.txt";

    const uint None = 0xFFFFFFFF;
    static readonly uint Patrol = NameHashes.ClassHash("object_patrol"), Navpoint = NameHashes.ClassHash("Navpoint"),
                         Dummy = NameHashes.ClassHash("object_dummy");
    const string RailSpawn = "VRail Spawn";

    /// <summary>Whether an activity (its row, its layer set's name) is one of Guerrilla's riding shotguns.</summary>
    public static bool IsRidingShotgun(string activity) => activity.StartsWith(Prefix, StringComparison.OrdinalIgnoreCase);

    static string F(float value) => value.ToString("0.####", CultureInfo.InvariantCulture);

    static string Op(GuerrillaZoneObject o)
    {
        if (o.Value("op") is { Length: >= 48 } op) return string.Join(' ', Enumerable.Range(0, 12).Select(i => F(BitConverter.ToSingle(op, i * 4))));
        var middle = (o.BoundsMin + o.BoundsMax) / 2;
        return $"{F(middle.X)} {F(middle.Y)} {F(middle.Z)} 1 0 0 0 1 0 0 0 1";
    }

    /// <summary>A set's lines (see the class's notes), or none with a problem to log.</summary>
    public static List<string> Lines(GuerrillaActivityLayers.LayerSet set, out string? problem)
    {
        problem = null;
        var objects = set.Layers.SelectMany(l => l.Objects).GroupBy(o => o.Handle).ToDictionary(g => g.Key, g => g.First());
        var patrol = objects.Values.FirstOrDefault(o => o.ClassHash == Patrol);
        var dummy = objects.Values.FirstOrDefault(o => o.ClassHash == Dummy && string.Equals(o.Text("dummy_type")?.Trim(), RailSpawn, StringComparison.OrdinalIgnoreCase));
        if (patrol == null) { problem = $"{set.Name}: no patrol"; return []; }
        if (dummy == null) { problem = $"{set.Name}: no VRail Spawn dummy"; return []; }
        var lines = new List<string> { $"rail {set.Name} {patrol.Handle:X8} {dummy.Handle:X8} {Op(dummy)}" };
        var passed = new HashSet<uint>();
        uint at = patrol.Value("patrol_start") is { Length: >= 4 } start ? BitConverter.ToUInt32(start) : None;
        var culture = CultureInfo.InvariantCulture;
        while (at != None && passed.Add(at) && objects.TryGetValue(at, out var navpoint) && navpoint.ClassHash == Navpoint &&
               navpoint.Value("just_pos") is { Length: >= 12 } pos)
        {
            var data = navpoint.Value("navpoint_data");
            float speed = data is { Length: >= 0x14 } ? BitConverter.ToSingle(data, 0x10) : 0f;
            lines.Add(string.Format(culture, "point {0:X8} {1:0.###} {2:0.###} {3:0.###} {4:0.##}", at, BitConverter.ToSingle(pos, 0), BitConverter.ToSingle(pos, 4),
                                    BitConverter.ToSingle(pos, 8), speed));
            var links = navpoint.Value("obj_links") is { } l ? Enumerable.Range(0, l.Length / 4).Select(i => BitConverter.ToUInt32(l, i * 4)) : [];
            at = links.FirstOrDefault(h => !passed.Contains(h) && objects.TryGetValue(h, out var next) && next.ClassHash == Navpoint, None);
        }
        if (lines.Count < 3) { problem = $"{set.Name}: its patrol reaches {lines.Count - 1} navpoints"; return []; }
        return lines;
    }

    /// <summary>The file's head: what each line is.</summary>
    public static readonly string[] Head =
    [
        "; Guerrilla's riding shotguns, for the guerrilla_campaign mod (written by editor\\GuerrillaBuilder.exe with the world). op: x y z, then right, up, forward.",
        "; rail <set> <patrol> <VRail Spawn dummy> <its op>, then point <navpoint> x y z <speed limit> along the rail (the last: the drop-off)",
    ];
}
