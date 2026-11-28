using System.Text;
using RfaFormats.Zones;

namespace RfaFormats.Guerrilla;

/// <summary>
/// Red Faction: Guerrilla's destructible objects in a zone (rfg_mover: buildings and what breaks in
/// pieces; general_mover: loose props) as Armageddon's zone objects, attached to one another and
/// linked as in Guerrilla's zone. Each is written as Volition's tools wrote Armageddon's own movers:
/// the schema's obj_chunk_ref with its model's destruction data, every property in the order the
/// tools used for its class (all of Armageddon's 58,754 rfg_movers and 22,872 general_movers have
/// the same order, with the ones they lack left out). The values:
///   - Guerrilla's: the chunk file (always the .cchk_pc name; a few of Guerrilla's say
///     .rfgchunk_pc), uid, placement (oP), mtype or gm_flags, box, number, handle (already starting
///     with the zone's place), the header's 0x10 (streaming_fixed: the game keeps the object among
///     Havok's fixed ones; both games' tools set it on movers attached to nothing), world_anchors
///     (the pieces held to the ground: the same list of u16 piece numbers in both games; an
///     rfg_mover with them also has an 8-byte anchor_data, zeros, as Armageddon's do),
///     game_destroyed_pct (how much of a building must fall for it to count as destroyed: the
///     campaign's targets), building_type (Bridge, Communications, Force_Field: flags both games
///     have), display_name (the name scripts find an object by, e.g. TRGT_EDF_PILLBOX: Armageddon's
///     object loader reads it from any object, as Guerrilla's does), Guerrilla's Props name where
///     Armageddon's table has it (it holds most of Guerrilla's), and the gameplay_props entry with
///     Guerrilla's settings (see <see cref="GuerrillaGameplay"/>)
///   - the schema's defaults: Props and gameplay_props otherwise ("Default"), and the switches
///     Armageddon added (no_magnet_gun, suppress_salvage, no_repair, ignore_shape_cutters,
///     mp_unimportant: all off)
///   - lod_props: the draw distance of its gameplay entry's LOD class (see <see cref="GuerrillaLod"/>),
///     else "None" (never switched off)
///   - the destruction checksum as Guerrilla's zone has it. Both games, as an object streams in, compare
///     it with its chunk file's (the header's 0x24): the same, and they trust the zone's saved state (its
///     world_anchors are the pieces held to the ground; the anchors aren't looked for again); different,
///     and they throw that state away (Guerrilla's rfg_mover::release_anchor_points) and anchor the pieces
///     touching the ground. Guerrilla's zones have their files' own, but for the 0105smokestack_a towers in
///     terr01_04_10, whose world_anchors were saved for an older version of the file and name pieces up
///     to 50 m up the stack: with their checksum made the file's own (as before 2026-11-11) the game held
///     the stack by them, and it hung in the air with its base gone. Left stale, the game anchors them by
///     contact as Guerrilla does, but Armageddon shows "out of date anchor data" for each; so where we have a
///     correction (<see cref="GuerrillaAnchorFixes"/>: what the game itself works out by contact for them)
///     those objects get its world_anchors and links, ours, and the file's own checksum: the zone resaved.
/// Guerrilla's chunk_flags (dynamic_link, world_anchor) aren't written: Armageddon's chunk flags are
/// other ones (casts_shadows, regenerate, ...), so it would read them as none, and it finds the links
/// and anchors in their own lists.
///
/// The destruction links differ in where they are kept. Guerrilla's are in the objects:
/// "dynamic_links" holds each link that names the object, 20 bytes a link (two u16 piece numbers,
/// flags, the two objects' handles, a number). Armageddon's are in the zone's extra block, 40 bytes a
/// link (the same five, then 0xFFFFFFFF twice before and after the number, and last the link's own
/// number), and "dynamic_links" lists the numbers of the links that name the object, then a 0 (u16
/// each). Links to objects not placed are left out, and attachments to them undone.
/// </summary>
public static class GuerrillaMovers
{
    const int GuerrillaLinkSize = 20;
    const uint None = 0xFFFFFFFF;
    const ushort StreamingFixed = 0x10;

    /// <summary>The order Volition's tools wrote each class's properties in (those an object lacks left out).</summary>
    static readonly string[] RfgMoverOrder =
    [
        "no_magnet_gun", "dest_checksum", "chunk_name", "game_destroyed_pct", "world_anchors", "oP", "gameplay_props", "building_type", "uid",
        "suppress_salvage", "no_repair", "mtype", "dynamic_links", "ignore_shape_cutters", "mp_unimportant", "lod_props", "anchor_data", "Props",
    ];
    static readonly string[] GeneralMoverOrder =
    [
        "no_magnet_gun", "dest_checksum", "chunk_name", "world_anchors", "gameplay_props", "oP", "building_type", "uid",
        "suppress_salvage", "no_repair", "dynamic_links", "ignore_shape_cutters", "gm_flags", "mp_unimportant", "lod_props", "Props",
    ];

    /// <summary>
    /// The placed objects whose zone checksum isn't their chunk file's (their saved anchor data is stale: the game
    /// throws it away and warns), each with its correction (see <see cref="GuerrillaAnchorFixes"/>) or null.
    /// </summary>
    public static List<(GuerrillaZoneObject Object, GuerrillaAnchorFixes.Fix? Fix)> StaleAnchorData(IReadOnlyList<GuerrillaZoneObject> placed, Func<string, uint> checksumOf)
    {
        var stale = new List<(GuerrillaZoneObject, GuerrillaAnchorFixes.Fix?)>();
        foreach (var o in placed)
        {
            if (o.Value("dest_checksum") is not { Length: 4 } own) continue;
            string chunk = Path.GetFileNameWithoutExtension(o.Text("chunk_name") ?? "");
            uint zoneSum = BitConverter.ToUInt32(own), fileSum = checksumOf(chunk);
            if (zoneSum != fileSum) stale.Add((o, GuerrillaAnchorFixes.For(chunk, zoneSum, fileSum, o.Handle)));
        }
        return stale;
    }

    /// <summary>The movers as Armageddon's objects (handles not in <paramref name="taken"/>, which gains theirs), and the extra block's links for them.</summary>
    /// <param name="placed">The movers to place, in the zone's order (written in it, but each parent before its children).</param>
    /// <param name="all">Every object of their Guerrilla zone, by handle (to follow attachments through).</param>
    /// <param name="schema">The game's schema (obj_chunk_ref's defaults and building types).</param>
    /// <param name="propsOf">The level_objects entry for one of Guerrilla's Props names (Guerrilla's own, added: see <see cref="GuerrillaEffectTables"/>; or Armageddon's of that name), or null for the default.</param>
    /// <param name="gameplayPropsOf">The gameplay_properties entry with the settings of one of Guerrilla's names (see <see cref="GuerrillaGameplay"/>), or null.</param>
    /// <param name="lodPropsOf">The lod_properties entry for the LOD class of one of Guerrilla's gameplay_props names (see <see cref="GuerrillaLod"/>), or null for none.</param>
    /// <param name="checksumOf">A chunk file's destruction checksum (its header's 0x24), by its name without extension.</param>
    /// <param name="placedHandles">Filled, if given, with each placed mover's handle by its Guerrilla handle (the cover nodes under them: GuerrillaCover).</param>
    public static (List<ZoneObject> Objects, byte[] Links) Convert(IReadOnlyList<GuerrillaZoneObject> placed, IReadOnlyDictionary<uint, GuerrillaZoneObject> all,
        ZoneSchema schema, Func<string, string?> propsOf, Func<string, string?> gameplayPropsOf, Func<string, string?> lodPropsOf, Func<string, uint> checksumOf,
        ISet<uint> taken, IDictionary<uint, uint>? placedHandles = null)
    {
        // Handles: Guerrilla's, unless taken.
        var handleOf = new Dictionary<uint, uint>();
        foreach (var o in placed)
        {
            uint handle = o.Handle;
            while (!taken.Add(handle)) handle = (handle & 0xFFFF0000) | ((handle + 1) & 0xFFFF);
            handleOf[o.Handle] = handle;
            if (placedHandles != null) placedHandles[o.Handle] = handle;
        }

        // The objects whose stale anchor data has a correction of ours (see GuerrillaAnchorFixes): their zone
        // checksum isn't their file's, and the correction was made for both.
        var fixOf = new Dictionary<uint, GuerrillaAnchorFixes.Fix>();
        foreach (var (o, fix) in StaleAnchorData(placed, checksumOf))
            if (fix != null) fixOf[o.Handle] = fix;

        // The links between placed objects, each once, numbered in the order they are first named. A stale
        // link naming a corrected object keeps its number (so every other link keeps its own) but is named
        // by neither object: its place goes to the first of the correction's links.
        var links = new List<byte[]>();
        var linkNumber = new Dictionary<string, int>();
        var linksOf = placed.ToDictionary(o => o.Handle, _ => new List<int>());
        var freed = new List<int>();
        byte[] NewLink(int n)
        {
            var link = new byte[ZoneFile.DestructionLinkSize];
            Array.Fill(link, (byte)0xFF, 16, 8);
            Array.Fill(link, (byte)0xFF, 28, 8);
            BitConverter.TryWriteBytes(link.AsSpan(36), n);  // its own number
            return link;
        }
        foreach (var o in placed)
        {
            if (o.Value("dynamic_links") is not { } list) continue;
            for (int at = 0; at + GuerrillaLinkSize <= list.Length; at += GuerrillaLinkSize)
            {
                uint a = BitConverter.ToUInt32(list, at + 8), b = BitConverter.ToUInt32(list, at + 12);
                if (!handleOf.ContainsKey(a) || !handleOf.ContainsKey(b)) continue;
                string key = System.Convert.ToHexString(list, at, GuerrillaLinkSize);
                if (!linkNumber.TryGetValue(key, out int n))
                {
                    n = links.Count;
                    linkNumber[key] = n;
                    var link = NewLink(n);
                    Array.Copy(list, at, link, 0, 8);                       // the two pieces, flags
                    BitConverter.TryWriteBytes(link.AsSpan(8), handleOf[a]);
                    BitConverter.TryWriteBytes(link.AsSpan(12), handleOf[b]);
                    Array.Copy(list, at + 16, link, 24, 4);                 // the number
                    links.Add(link);
                    if (fixOf.ContainsKey(a) || fixOf.ContainsKey(b))
                    {
                        freed.Add(n);
                        continue;
                    }
                    linksOf[a].Add(n);
                    if (b != a) linksOf[b].Add(n);
                }
            }
        }
        // The corrections' links, between corrected objects both placed, in the order the game made them: in the
        // freed places first, then after the rest.
        int nextFreed = 0;
        foreach (var fix in fixOf.Values.Distinct())
            foreach (var l in fix.Links)
            {
                if (!fixOf.ContainsKey(l.A) || !fixOf.ContainsKey(l.B)) continue;
                int n = nextFreed < freed.Count ? freed[nextFreed++] : links.Count;
                var link = NewLink(n);
                BitConverter.TryWriteBytes(link.AsSpan(0), l.PieceA);
                BitConverter.TryWriteBytes(link.AsSpan(2), l.PieceB);
                BitConverter.TryWriteBytes(link.AsSpan(4), l.DepthA);       // the depths from the ground, as the flags hold them
                BitConverter.TryWriteBytes(link.AsSpan(6), l.DepthB);
                BitConverter.TryWriteBytes(link.AsSpan(8), handleOf[l.A]);
                BitConverter.TryWriteBytes(link.AsSpan(12), handleOf[l.B]);
                BitConverter.TryWriteBytes(link.AsSpan(24), l.Area);
                if (n == links.Count) links.Add(link);
                else links[n] = link;
                linksOf[l.A].Add(n);
                if (l.B != l.A) linksOf[l.B].Add(n);
            }
        if (nextFreed < freed.Count)
            throw new InvalidDataException($"{freed.Count - nextFreed} stale links' places left unused: the correction of their objects has fewer links than they had");

        // Attachments: to a placed parent only; its placed children in the order of Guerrilla's chain
        // (first child, then each one's sibling), any the chain misses after them.
        uint ParentOf(GuerrillaZoneObject o) => handleOf.ContainsKey(o.Parent) ? o.Parent : None;
        var childrenOf = new Dictionary<uint, List<uint>>();
        foreach (var o in placed)
        {
            var kids = new List<uint>();
            uint c = o.Child;
            for (int steps = 0; c != None && steps <= all.Count && all.TryGetValue(c, out var child); steps++, c = child.Sibling)
                if (handleOf.ContainsKey(c) && child.Parent == o.Handle) kids.Add(c);
            childrenOf[o.Handle] = kids;
        }
        foreach (var o in placed)
        {
            uint parent = ParentOf(o);
            if (parent != None && !childrenOf[parent].Contains(o.Handle)) childrenOf[parent].Add(o.Handle);
        }
        var nextSibling = new Dictionary<uint, uint>();
        foreach (var kids in childrenOf.Values)
            for (int i = 0; i + 1 < kids.Count; i++) nextSibling[kids[i]] = kids[i + 1];

        // Written each parent before its children. Armageddon makes a zone's objects about 500 at a
        // time and ties each one to its parent as it adds it, finding the parent only among those
        // made so far; Guerrilla's files mostly list children first, and its general_movers late, so
        // pipes on a substation or reactor core lost their parent ("Invalidating parent handle ...").
        var indexOf = new Dictionary<uint, int>();
        for (int i = 0; i < placed.Count; i++) indexOf.TryAdd(placed[i].Handle, i);
        var order = new List<GuerrillaZoneObject>();
        var visited = new HashSet<int>();
        void Visit(int i)
        {
            if (!visited.Add(i)) return;
            if (ParentOf(placed[i]) is var parent && parent != None && indexOf.TryGetValue(parent, out int p)) Visit(p);
            order.Add(placed[i]);
        }
        for (int i = 0; i < placed.Count; i++) Visit(i);

        var chunkRef = schema.Class("obj_chunk_ref") ?? throw new InvalidDataException("the schema has no obj_chunk_ref");
        byte[] Default(string name) => chunkRef.Property(name)?.DefaultValue() ?? throw new InvalidDataException($"the schema has no default for {name}");
        var buildingTypes = new HashSet<string>(chunkRef.Property("building_type")?.FlagNames ?? [], StringComparer.OrdinalIgnoreCase);
        uint rfgMover = NameHashes.ClassHash("rfg_mover");
        var objects = new List<ZoneObject>();
        foreach (var o in order)
        {
            string chunk = Path.GetFileNameWithoutExtension(o.Text("chunk_name") ?? "");
            var fixedBy = fixOf.GetValueOrDefault(o.Handle);
            byte[]? anchors = fixedBy == null ? o.Value("world_anchors")
                            : fixedBy.Anchors.TryGetValue(o.Handle, out var held) ? [.. held.SelectMany(BitConverter.GetBytes)] : null;
            byte[]? linkList = null;
            if (linksOf[o.Handle] is { Count: > 0 } mine)
            {
                linkList = new byte[(mine.Count + 1) * 2];
                for (int i = 0; i < mine.Count; i++) BitConverter.TryWriteBytes(linkList.AsSpan(i * 2), (ushort)mine[i]);
            }
            string[] types = [.. SchemaProperty.FlagsIn(o.Text("building_type")).Where(buildingTypes.Contains)];
            byte[]? Value(string name) => name switch
            {
                "chunk_name" => Text(chunk + ".cchk_pc"),
                // Guerrilla's own, stale or not (see the class's description); the file's where it has none, or where
                // its stale anchor data is corrected (GuerrillaAnchorFixes).
                "dest_checksum" => fixedBy == null && o.Value("dest_checksum") is { Length: 4 } own ? own : BitConverter.GetBytes(checksumOf(chunk)),
                "oP" => o.Value("oP") is { Length: 48 } placement ? placement : Unturned((o.BoundsMin + o.BoundsMax) / 2),
                "uid" or "mtype" or "gm_flags" => o.Value(name) is { Length: 4 } v ? v : new byte[4],
                // (Left out at the schema's default, -1: the game's own.)
                "game_destroyed_pct" => o.Value(name) is { Length: 4 } pct && BitConverter.ToSingle(pct) >= 0 ? pct : null,
                "world_anchors" => anchors,
                "anchor_data" => anchors == null ? null : new byte[8],
                "dynamic_links" => linkList,
                "Props" => Text(o.Text("Props") is { } props ? propsOf(props) : null) ?? Default("Props"),
                "gameplay_props" => Text(o.Text("gameplay_props") is { } g ? gameplayPropsOf(g) : null) ?? Default("gameplay_props"),
                // (Left out with none, as the tools did.)
                "building_type" => types.Length > 0 ? Text(SchemaProperty.FlagsText(types)) : null,
                // The draw distance: Guerrilla's object takes its gameplay entry's LOD class; one
                // with none is never switched off (Armageddon's None).
                "lod_props" => Text(o.Text("gameplay_props") is { } g ? lodPropsOf(g) : null) ?? Text(GuerrillaLod.Never),
                _ => Default(name),  // Armageddon's switches
            };
            var properties = new List<NewProperty>();
            foreach (string name in o.ClassHash == rfgMover ? RfgMoverOrder : GeneralMoverOrder)
                if (Value(name) is { } value) properties.Add(new NewProperty(TypeOf(name), NameHashes.PropertyHash(name), value));
            // Armageddon's tools never named a mover; the game finds properties by name, so it goes last.
            if (o.Text("display_name") is { Length: > 0 } displayName)
                properties.Add(new NewProperty(ZoneProperty.TextType, NameHashes.PropertyHash("display_name"), Text(displayName)!));

            var obj = ZoneObject.Create(o.ClassHash, handleOf[o.Handle], o.Number, o.BoundsMin, o.BoundsMax, properties, (ushort)(o.Flags & StreamingFixed));
            uint parent = ParentOf(o);
            obj.Parent = parent == None ? None : handleOf[parent];
            obj.Sibling = nextSibling.TryGetValue(o.Handle, out uint s) ? handleOf[s] : None;
            obj.Child = childrenOf.TryGetValue(o.Handle, out var kids) && kids.Count > 0 ? handleOf[kids[0]] : None;
            objects.Add(obj);
        }
        return (objects, [.. links.SelectMany(l => l)]);
    }

    /// <summary>
    /// The properties of a new mover standing on its own (no attachments, links or world anchors):
    /// an rfg_mover (<paramref name="rfgMover"/>) or a general_mover showing object
    /// <paramref name="uid"/> of chunk file <paramref name="chunk"/> (without extension) at a place,
    /// unturned, in the order Volition's tools wrote them, with the schema's defaults (Props,
    /// gameplay_props, Armageddon's switches), the chunk file's destruction checksum and no LOD
    /// switching (lod_props None). For the level editor's "any chunk": a mover the game's levels
    /// don't have to copy.
    /// </summary>
    public static List<NewProperty> NewMover(ZoneSchema schema, bool rfgMover, string chunk, uint checksum, uint uid, System.Numerics.Vector3 at)
    {
        var chunkRef = schema.Class("obj_chunk_ref") ?? throw new InvalidDataException("the schema has no obj_chunk_ref");
        byte[]? Default(string name) => chunkRef.Property(name)?.DefaultValue();
        byte[]? Value(string name) => name switch
        {
            "chunk_name" => Text(chunk + ".cchk_pc"),
            "dest_checksum" => BitConverter.GetBytes(checksum),
            "oP" => Unturned(at),
            "uid" => BitConverter.GetBytes(uid),
            "mtype" or "gm_flags" => new byte[4],
            "game_destroyed_pct" or "world_anchors" or "anchor_data" or "dynamic_links" or "building_type" => null,
            "lod_props" => Text(GuerrillaLod.Never),
            _ => Default(name),
        };
        var properties = new List<NewProperty>();
        foreach (string name in rfgMover ? RfgMoverOrder : GeneralMoverOrder)
            if (Value(name) is { } value) properties.Add(new NewProperty(TypeOf(name), NameHashes.PropertyHash(name), value));
        return properties;
    }

    /// <summary>A zone file (with no links of its own) with these links as its extra block.</summary>
    public static byte[] WithLinks(byte[] zone, byte[] links)
    {
        if (BitConverter.ToInt32(zone, 0x18) != 0) throw new InvalidOperationException("the zone has links of its own");
        byte[] result = [.. zone, .. links];
        BitConverter.TryWriteBytes(result.AsSpan(0x18), links.Length);
        return result;
    }

    /// <summary>A property's type in zone files: text, a list (of u16s), or a value.</summary>
    static int TypeOf(string name) => name switch
    {
        "chunk_name" or "Props" or "gameplay_props" or "lod_props" or "building_type" => ZoneProperty.TextType,
        "world_anchors" or "anchor_data" or "dynamic_links" => ZoneProperty.ListType,
        _ => ZoneProperty.ValueType,
    };

    /// <summary>Text as zone files store it (then a NUL), or null for none.</summary>
    static byte[]? Text(string? text) => text == null ? null : [.. Encoding.Latin1.GetBytes(text), 0];

    /// <summary>A placement (oP) at a point, unturned.</summary>
    static byte[] Unturned(System.Numerics.Vector3 at) =>
        [.. new[] { at.X, at.Y, at.Z, 1, 0, 0, 0, 1, 0, 0, 0, 1 }.SelectMany(BitConverter.GetBytes)];
}
