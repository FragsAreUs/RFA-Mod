using System.Globalization;
using System.Numerics;
using RfaFormats.Tables;
using RfaFormats.Zones;

namespace RfaFormats.Guerrilla;

/// <summary>
/// Red Faction: Guerrilla's cover: the places its people take cover at, for guerrilla_cover (the cover part of
/// rfa_guerrilla.dll). Armageddon deleted the class (cover_node), its search and its actions, so the world build writes
/// the nodes into a list of its own (mods\guerrilla_world\built\cover_nodes.txt), and Guerrilla's cover on parked
/// vehicles into another (vehicle_cover.txt).
///
/// A zone's Cover_Node (23,237 in Guerrilla's 102 zones: 22,708 under an rfg_mover, 421 under a general_mover, 108
/// under nothing) has its place (just_pos) and covernode_data, 16 bytes, as cover_node::serialize (RM 0xAA6000) reads
/// it: a version (1), its heading (a float, radians: the node's matrix is make_ry(−heading), so its forward is
/// (sin h, 0, cos h)), its arcs in degrees (+8 def_left, +9 def_right, +10 off_left, +11 off_right; the loader keeps
/// each offensive angle within its defensive one), its flags (+12: 1 crouch, 2 fire left, 4 fire right, 8 fire popup,
/// read only with crouch), three bytes unused. The loader then moves the place 0.17 m along the node's forward.
/// A node under a building goes with it (cover_dyn_process_destruction_event RM 0xA62640), so each line names its
/// parent's handle as placed by the world build (GuerrillaMovers: Guerrilla's, unless taken).
///
/// vehicle_cover.xtbl (23 chassis by their mesh's file name, up to 10 nodes each): an offset in the vehicle's frame, the
/// node's facing (forwards, backwards, to the left, to the right) and the same arcs and flags.
/// </summary>
public static class GuerrillaCover
{
    public const string NodesFile = "cover_nodes.txt", VehiclesFile = "vehicle_cover.txt";
    const string VehicleTable = "vehicle_cover.xtbl";
    const float LoaderShift = 0.17f;  // cover_node::serialize: the place moved along the node's forward
    static readonly CultureInfo C = CultureInfo.InvariantCulture;
    static readonly uint CoverNode = NameHashes.ClassHash("Cover_Node");

    public sealed class Counts
    {
        public int Nodes, UnderMovers, Free, ParentNotPlaced, Unreadable;
    }

    /// <summary>The first lines of cover_nodes.txt (its format).</summary>
    public static IEnumerable<string> NodesHeader() =>
    [
        "# Guerrilla's cover nodes, for guerrilla_cover (written by editor\\GuerrillaBuilder.exe with the world)",
        "# node<TAB>its handle<TAB>its parent as placed (- for none)<TAB>x y z (moved 0.17 m along its forward)<TAB>heading (radians; forward = (sin h, 0, cos h))" +
            "<TAB>def left<TAB>def right<TAB>off left<TAB>off right (degrees)<TAB>flags (1 crouch, 2 fire left, 4 fire right, 8 fire popup)",
    ];

    /// <summary>
    /// One zone's cover nodes as lines of cover_nodes.txt. <paramref name="placedHandle"/> gives a Guerrilla object's handle
    /// as the world build placed it (its movers), or null when it wasn't placed: a node whose parent wasn't placed is left out.
    /// </summary>
    public static List<string> NodeLines(IReadOnlyDictionary<uint, GuerrillaZoneObject> zone, Func<uint, uint?> placedHandle, Counts counts)
    {
        var lines = new List<string>();
        foreach (var node in zone.Values.Where(o => o.ClassHash == CoverNode).OrderBy(o => o.Handle))
        {
            byte[]? at = node.Value("just_pos"), data = node.Value("covernode_data");
            if (at is not { Length: >= 12 } || data is not { Length: >= 13 } || BitConverter.ToUInt32(data, 0) != 1) { counts.Unreadable++; continue; }
            string parent = "-";
            if (node.Parent != 0xFFFFFFFF)
            {
                if (placedHandle(node.Parent) is not { } placed) { counts.ParentNotPlaced++; continue; }
                parent = placed.ToString("X8");
                counts.UnderMovers++;
            }
            else counts.Free++;
            float heading = BitConverter.ToSingle(data, 4);
            var forward = new Vector3(MathF.Sin(heading), 0, MathF.Cos(heading));
            var place = new Vector3(BitConverter.ToSingle(at, 0), BitConverter.ToSingle(at, 4), BitConverter.ToSingle(at, 8)) + forward * LoaderShift;
            int defLeft = data[8], defRight = data[9], offLeft = Math.Min(data[10], data[8]), offRight = Math.Min(data[11], data[9]);
            int flags = data[12] & 0x0F;
            if ((flags & 1) == 0) flags &= ~8;  // the popup is read only with crouch
            lines.Add(string.Join('\t', "node", node.Handle.ToString("X8"), parent, F(place.X), F(place.Y), F(place.Z), heading.ToString("0.#####", C),
                                  defLeft, defRight, offLeft, offRight, flags));
            counts.Nodes++;
        }
        return lines;
    }

    /// <summary>vehicle_cover.txt from Guerrilla's vehicle_cover.xtbl: a chassis line, then its nodes.</summary>
    public static List<string> VehicleLines(Packfile guerrillaTables, out int chassis, out int nodes)
    {
        chassis = nodes = 0;
        var lines = new List<string>
        {
            "# Guerrilla's cover on parked vehicles (vehicle_cover.xtbl), for guerrilla_cover (written by editor\\GuerrillaBuilder.exe with the world)",
            "# chassis<TAB>name<TAB>mesh (Guerrilla's vehicle mesh file)[<TAB>each vehicles.xtbl entry with that mesh]",
            "# node<TAB>offset x y z (the vehicle's frame)<TAB>facing (forwards, backwards, left, right)<TAB>def left<TAB>def right<TAB>off left<TAB>off right<TAB>" +
                "flags (1 crouch, 2 fire left, 4 fire right, 8 fire popup)",
        };
        if (guerrillaTables.Find(VehicleTable) is not { } entry) return lines;
        // The vehicles that wear each mesh (vehicles.xtbl's Mesh_Name), by which guerrilla_cover knows a parked car.
        var vehiclesOf = new Dictionary<string, List<string>>(StringComparer.OrdinalIgnoreCase);
        if (guerrillaTables.Find("vehicles.xtbl") is { } vehicles)
            foreach (var v in XtblFile.FromBytes(guerrillaTables.Read(vehicles)).Entries)
                if (v.Element("Mesh_Name")?.ValueOf("Filename")?.Trim() is { Length: > 0 } wears && v.ValueOf("Name")?.Trim() is { Length: > 0 } vehicleName)
                {
                    if (!vehiclesOf.TryGetValue(wears, out var names)) vehiclesOf[wears] = names = [];
                    names.Add(vehicleName);
                }
        foreach (var c in XtblFile.FromBytes(guerrillaTables.Read(entry)).Entries)
        {
            string? mesh = c.ValueOf("Mesh_Name")?.Trim();
            if (string.IsNullOrEmpty(mesh)) continue;
            lines.Add(string.Join('\t', ["chassis", c.ValueOf("Name")?.Trim() ?? "", mesh, .. vehiclesOf.GetValueOrDefault(mesh) ?? []]));
            chassis++;
            foreach (var n in c.Element("Cover_Nodes")?.ElementsNamed("Cover_Node") ?? [])
            {
                var offset = n.Element("Offset");
                var info = n.Element("Node_Info");
                string facing = (n.ValueOf("Orientation")?.Trim().ToLowerInvariant()) switch
                {
                    "backwards" => "backwards", "to the left" => "left", "to the right" => "right", _ => "forwards",
                };
                bool Flag(string name) => (info?.ValueOf(name)?.Trim() ?? "").Equals("True", StringComparison.OrdinalIgnoreCase);
                int Angle(string name) => int.TryParse(info?.ValueOf(name)?.Trim(), NumberStyles.Integer, C, out int a) ? Math.Clamp(a, 0, 180) : 90;
                int defLeft = Angle("Def_Left"), defRight = Angle("Def_Right");
                int flags = (Flag("Crouching") ? 1 : 0) | (Flag("Fire_Left") ? 2 : 0) | (Flag("Fire_Right") ? 4 : 0) | (Flag("Fire_Popup") ? 8 : 0);
                if ((flags & 1) == 0) flags &= ~8;
                lines.Add(string.Join('\t', "node", F(Float(offset?.ValueOf("X"))), F(Float(offset?.ValueOf("Y"))), F(Float(offset?.ValueOf("Z"))), facing,
                                      defLeft, defRight, Math.Min(Angle("Off_Left"), defLeft), Math.Min(Angle("Off_Right"), defRight), flags));
                nodes++;
            }
        }
        return lines;
    }

    static float Float(string? text) => float.TryParse(text?.Trim(), NumberStyles.Float, C, out float f) ? f : 0;
    static string F(float f) => f.ToString("0.###", C);
}
