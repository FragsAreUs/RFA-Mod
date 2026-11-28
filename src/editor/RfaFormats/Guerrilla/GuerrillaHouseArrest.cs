using System.Globalization;
using System.Numerics;
using RfaFormats.Zones;

namespace RfaFormats.Guerrilla;

/// <summary>
/// Guerrilla's house arrests (activity_house_arrest, rows je_ha_01-15), for the guerrilla_campaign mod:
/// <c>mods\guerrilla_world\house_arrest.txt</c>. Their managed layers are written as the other activities' (see
/// <see cref="GuerrillaActivityLayers"/>: the guards' squad nodes, patrols, navpoints and guard posts, the vehicle and
/// turret spawn nodes); what Armageddon has no class for is listed here, by its layer set (the row's name):
///   - hostage &lt;set&gt; &lt;node&gt; &lt;parent&gt; &lt;group&gt; &lt;spawn chance&gt; &lt;op: x y z, then right, up, forward&gt;: an
///     object_npc_spawn_node of the "Hostages" group (activity_house_arrest::parse_activity_objects RM 0x783180 takes
///     every npc spawn node whose group starts "Hostages": is_hostage_group 0xA1C6E0; spawn_group_human.xtbl's Jayde,
///     Olga, Torvald, Jake and Jackson); its parent is the house (an rfg_mover of the zone);
///   - body &lt;set&gt; &lt;node&gt; &lt;parent&gt; &lt;group&gt; &lt;spawn chance&gt; &lt;op&gt;: any other npc spawn node (je_ha_14's dead
///     civilian, dead_body set);
///   - guards &lt;set&gt; &lt;squad node&gt;: the house's guards (squad_node_list: a squad node of the layer with a parent and a
///     spawn chance above 0), which house arrest flags, counts and takes away; the others the layer spawns alone;
///   - area &lt;set&gt; &lt;restricted area&gt;: the layer's restricted areas, which activity_initialize enables
///     (enable_restricted_areas 0x798330) and clean_house disables (they are in the campaign's restricted_areas.txt,
///     disabled, with the set's name for their zone);
///   - roadblock &lt;set&gt; &lt;node&gt; &lt;roadblock_type&gt; &lt;its flag (0/1)&gt; &lt;op&gt;: the layer's roadblock nodes, which the first
///     freeing spawns (do_spawn_post 0x7987D0, je_ha_04 and 05);
/// and from the zones, each row's start object (object_activity_spawn: activity_type is the row), where its informant
/// stands (informant_spawn RM 0x7B20B0):
///   - informant &lt;set&gt; &lt;start&gt; &lt;civilian squad&gt; &lt;guerrilla squad or -&gt; &lt;marauder squad&gt; &lt;op&gt; &lt;action node type or
///     -&gt; &lt;its op, or 12 zeros&gt;: civilian_squad_1, or guerilla_squad_1 where a safehouse is within 35 m of it
///     (near_safehouse 0x782220; "-" where none is: no squad of it is built), marauder_squad_1 for a Marauder player,
///     each its zone's district version; the first action node under it (house_arrest_get_action_node 0x76D800:
///     AMBIENT_ACTION orders at it, else WAIT at the start).
/// The layers' smoker action nodes (je_ha_10's three, with no squad under them: for passing walkers) aren't listed.
/// </summary>
public static class GuerrillaHouseArrest
{
    public const string Prefix = "je_ha_";
    public const string ListFile = "house_arrest.txt";

    /// <summary>Guerrilla's near_safehouse reach (0x782220): a guerrilla informant within it of a safehouse.</summary>
    const float SafehouseReach = 35f;
    const string CivilianSquad = "civilian_squad_1", GuerrillaSquad = "guerilla_squad_1", MarauderSquad = "marauder_squad_1";
    const string HostageGroup = "Hostages";
    const uint None = 0xFFFFFFFF;

    static readonly uint NpcSpawnNode = NameHashes.ClassHash("object_npc_spawn_node"), RestrictedArea = NameHashes.ClassHash("object_restricted_area"),
                         RoadblockNode = NameHashes.ClassHash("object_roadblock_node"), SquadNode = NameHashes.ClassHash("object_squad_spawn_node"),
                         ActivitySpawn = NameHashes.ClassHash("object_activity_spawn"), Safehouse = NameHashes.ClassHash("object_safehouse"),
                         ActionNode = NameHashes.ClassHash("object_action_node");
    /// <summary>A roadblock node's own flag (Guerrilla's property 0x4830AA58: set on je_ha_05's two, clear on je_ha_04's).</summary>
    const uint RoadblockFlag = 0x4830AA58;

    /// <summary>Whether an activity (its row, its layer set's name) is one of Guerrilla's house arrests.</summary>
    public static bool IsHouseArrest(string activity) => activity.StartsWith(Prefix, StringComparison.OrdinalIgnoreCase);

    static string F(float value) => value.ToString("0.####", CultureInfo.InvariantCulture);

    /// <summary>An object's op (place, then its 3 × 3 turn: 12 numbers), or its box's middle and no turn.</summary>
    static string Op(GuerrillaZoneObject o)
    {
        if (o.Value("op") is { Length: >= 48 } op) return string.Join(' ', Enumerable.Range(0, 12).Select(i => F(BitConverter.ToSingle(op, i * 4))));
        var middle = (o.BoundsMin + o.BoundsMax) / 2;
        return $"{F(middle.X)} {F(middle.Y)} {F(middle.Z)} 1 0 0 0 1 0 0 0 1";
    }

    static Vector3 PlaceOf(GuerrillaZoneObject o) =>
        o.Value("op") is { Length: >= 12 } op ? new(BitConverter.ToSingle(op, 0), BitConverter.ToSingle(op, 4), BitConverter.ToSingle(op, 8)) : (o.BoundsMin + o.BoundsMax) / 2;

    static float Number(GuerrillaZoneObject o, string name, float fallback) => o.Value(name) is { Length: >= 4 } v ? BitConverter.ToSingle(v, 0) : fallback;

    /// <summary>The lines for one house arrest's layer set (see the class's notes), and what each kind counted.</summary>
    public static List<string> LayerLines(GuerrillaActivityLayers.LayerSet set, out (int Hostages, int Bodies, int Guards, int Areas, int Roadblocks) counts)
    {
        counts = default;
        var lines = new List<string>();
        foreach (var layer in set.Layers)
            foreach (var o in layer.Objects)
            {
                if (o.ClassHash == NpcSpawnNode)
                {
                    string group = o.Text("spawn_set")?.Trim() ?? "";
                    bool hostage = group.StartsWith(HostageGroup, StringComparison.OrdinalIgnoreCase);
                    lines.Add($"{(hostage ? "hostage" : "body")} {set.Name} {o.Handle:X8} {o.Parent:X8} {group.Replace(' ', '_')} {F(Number(o, "spawn_prob", 1f))} {Op(o)}");
                    if (hostage) counts.Hostages++;
                    else counts.Bodies++;
                }
                else if (o.ClassHash == SquadNode && o.Parent != None && Number(o, "spawn_prob", 1f) > 0f)
                {
                    lines.Add($"guards {set.Name} {o.Handle:X8}");
                    counts.Guards++;
                }
                else if (o.ClassHash == RestrictedArea && (o.Value("yellow_polygon")?.Length ?? 0) >= 24)
                {
                    lines.Add($"area {set.Name} {o.Handle:X8}");
                    counts.Areas++;
                }
                else if (o.ClassHash == RoadblockNode)
                {
                    bool flag = o.Properties.TryGetValue(RoadblockFlag, out var p) && p.Value.Any(b => b != 0);
                    lines.Add($"roadblock {set.Name} {o.Handle:X8} {(o.Text("roadblock_type")?.Trim() ?? "").Replace(' ', '_')} {(flag ? 1 : 0)} {Op(o)}");
                    counts.Roadblocks++;
                }
            }
        return lines;
    }

    /// <summary>
    /// Each built house arrest's informant (see the class's notes), from the zones' start objects (Guerrilla's main
    /// zones, by zone), with the squads they name (our names: <paramref name="squadsOf"/> for the start's zone), for the
    /// world build's placed squads.
    /// </summary>
    public static List<string> InformantLines(IReadOnlyDictionary<(int, int), Dictionary<uint, GuerrillaZoneObject>> zones, IReadOnlySet<string> sets,
                                              Func<(int, int), Func<string, string>> squadsOf, out SortedSet<string> squads)
    {
        squads = new SortedSet<string>(StringComparer.OrdinalIgnoreCase);
        var lines = new List<string>();
        var safehouses = zones.Values.SelectMany(z => z.Values).Where(o => o.ClassHash == Safehouse).Select(PlaceOf).ToList();
        var written = new HashSet<uint>();
        foreach (var (zone, objects) in zones.OrderBy(z => z.Key))
            foreach (var start in objects.Values.Where(o => o.ClassHash == ActivitySpawn))
            {
                string row = start.Text("activity_type")?.Trim() ?? "";
                if (!IsHouseArrest(row) || !sets.Contains(row) || !written.Add(start.Handle)) continue;
                var at = PlaceOf(start);
                var forZone = squadsOf(zone);
                string civilian = forZone(CivilianSquad), marauder = forZone(MarauderSquad);
                string guerrilla = safehouses.Any(s => Vector3.Distance(s, at) <= SafehouseReach) ? forZone(GuerrillaSquad) : "-";
                squads.Add(civilian);
                squads.Add(marauder);
                if (guerrilla != "-") squads.Add(guerrilla);
                // The first action node under it, by its children's chain (Guerrilla's order).
                GuerrillaZoneObject? action = null;
                for (uint h = start.Child; h != None && objects.TryGetValue(h, out var child); h = child.Sibling)
                    if (child.ClassHash == ActionNode)
                    {
                        action = child;
                        break;
                    }
                string actionPart = action != null ? $"{(action.Text("animation_type")?.Trim() ?? "-").Replace(' ', '_')} {Op(action)}" : "- " + string.Join(' ', Enumerable.Repeat("0", 12));
                lines.Add($"informant {row} {start.Handle:X8} {civilian} {guerrilla} {marauder} {Op(start)} {actionPart}");
            }
        return lines;
    }

    /// <summary>
    /// The human groups the house arrests' npc spawn nodes name (spawn_group_human.xtbl, Guerrilla's: Hostages, Default
    /// Civilian), a line each: group &lt;name, spaces as _&gt; &lt;its characters&gt;. The campaign makes one of them that the
    /// game has loaded (srm_pick_loaded_human_info RM 0xB583E0).
    /// </summary>
    public static List<string> GroupLines(IEnumerable<GuerrillaActivityLayers.LayerSet> sets, IReadOnlyDictionary<string, List<string>> groups)
    {
        var named = new SortedSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var set in sets.Where(s => IsHouseArrest(s.Name)))
            foreach (var o in set.Layers.SelectMany(l => l.Objects).Where(o => o.ClassHash == NpcSpawnNode))
                if (o.Text("spawn_set")?.Trim() is { Length: > 0 } group) named.Add(group);
        return named.Where(groups.ContainsKey).Select(g => $"group {g.Replace(' ', '_')} {string.Join(' ', groups[g])}").ToList();
    }

    /// <summary>The file's head: what each line is.</summary>
    public static readonly string[] Head =
    [
        "; Guerrilla's house arrests, for the guerrilla_campaign mod (written by editor\\GuerrillaBuilder.exe with the world). op: x y z, then right, up, forward.",
        "; hostage <set> <node> <parent> <group> <spawn chance> <op>; body <same>: an npc spawn node of another group (a dead body)",
        "; guards <set> <squad node>; area <set> <restricted area>; roadblock <set> <node> <roadblock_type> <flag> <op>",
        "; informant <set> <start> <civilian squad> <guerrilla squad or -> <marauder squad> <op> <first action node's type or -> <its op>",
        "; group <human group, spaces as _> <its characters>",
    ];
}
