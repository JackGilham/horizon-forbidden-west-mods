import java.io.PrintWriter;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.*;
import java.util.stream.Collectors;
import sh.adelessfox.odradek.game.decima.*;
import sh.adelessfox.odradek.game.hfw.storage.StreamingObjectReader;
import sh.adelessfox.odradek.rtti.data.TypedObject;
import sh.adelessfox.odradek.rtti.factory.TypeFactory;

/** Join the Notebook names to physical pieces of each exact Machine Lab setup. */
public class ReadParts extends ReadMachineSetups {
    private final List<String> targets;
    private PrintWriter out;

    ReadParts(Path path) throws Exception {
        targets = Files.readAllLines(path);
    }
    static TypedObject object(Object value) {
        return (TypedObject)(value instanceof ObjectWithIdHolder<?> ref ? ref.get() : value);
    }
    static Object get(Object ref, String key) { return field(object(ref), key); }
    static List<?> list(Object ref, String key) { return (List<?>)get(ref, key); }
    static String uid(Object ref) { return uuid((TypedObject)get(ref, "ObjectUUID")); }
    private static boolean same(Object a, Object b) { return b != null && id(a).equals(id(b)); }
    private static String label(Object ref) {
        return list(get(ref, "Name"), "Texts").getFirst().toString().strip();
    }
    void row(Object... fields) {
        out.println(Arrays.stream(fields).map(String::valueOf).collect(Collectors.joining("\t")));
    }
    void read(TypedObject setup) {
        Object resource = null, book = null, rig = null, armor = null;
        Object controller = null, override = null;
        var seats = new HashSet<Object>();
        boolean mountUse = false;
        for (var ref : list(setup, "ComponentResources")) {
            if (ref == null) continue;
            switch (object(ref).getType().name()) {
                case "DestructibilityResource" -> resource = ref;
                case "DestructibleArmorComponentResource" -> armor = get(ref, "ArmoredDestructibilityPartTag");
                case "CollectableRobotComponentResource" -> book = list(ref, "CollectableRobots").getFirst();
                case "SkinnedModelResource" -> rig = ref;
                case "HackableComponentResource" -> override = ref;
                case "MountUseLocationsComponentResource" -> mountUse = true;
                case "MountableComponentResource" -> {
                    if (get(ref, "MounterComponentResource") != null && !list(ref, "MountModes").isEmpty()
                            && !list(ref, "DismountModes").isEmpty() && !list(ref, "MounterAnimationInfo").isEmpty())
                        seats.add(get(ref, "MountableID"));
                }
                case "RiddenMountControllerComponentResource" -> controller = ref;
            }
        }
        boolean ride = controller != null && mountUse && override != null && book != null &&
                !(boolean)get(book, "IsNeverHackable") && seats.contains(get(controller, "RiderMountableID")) &&
                get(controller, "MountRiderComponentResource") != null && get(controller, "DismountInputAction") != null &&
                !list(controller, "MountStates").isEmpty();
        row("S", uid(setup), resource == null ? "-" : uid(resource), ride ? uid(controller) : "-",
                ride ? uid(override) : "-");
        if (resource == null) return;
        var joints = new HashMap<Object,String>();
        if (rig != null) for (var joint : list(get(rig, "Skeleton"), "Joints"))
            joints.put(get(joint, "JointID"), get(joint, "Name").toString());
        var helpers = new HashMap<Object,String>();
        if (rig != null) for (var container : list(rig, "Helpers")) {
            if (container == null) continue;
            for (var helper : list(container, "Helpers")) {
                Object key = get(helper, "ID");
                joints.put(key, joints.getOrDefault(get(get(helper, "Link"), "Joint"), "-"));
                helpers.put(key, get(helper, "Name").toString());
            }
        }
        var weapons = new HashSet<Object>();
        var names = new HashMap<Object,String>();
        if (book != null) for (var entry : list(book, "RobotParts")) {
            Object scan = get(entry, "PartScannableBase");
            if (scan == null || !object(scan).getType().name().equals("FocusScannableObject")) continue;
            Object tag = get(scan, "DestructibilityPartTag");
            if (tag == null) continue;
            names.put(tag, label(entry));
            if ((boolean)get(scan, "IsEnablingAttack")) weapons.add(tag);
        }
        for (var part : list(resource, "ConvertedParts")) {
            if (part == null || same(part, get(resource, "DefaultDamagePart")) ||
                    same(part, get(resource, "MainPhysicsPart"))) continue;
            Object state = get(part, "InitialState");
            Object model = state == null ? null : get(state, "ModelPartResource");
            if (model == null || get(model, "MeshResource") == null) continue;
            var titles = list(part, "DestructibilityPartTags").stream().map(names::get)
                    .filter(Objects::nonNull).distinct().collect(Collectors.joining("|"));
            var protectors = list(part, "ProtectedByDestructibilityParts").stream()
                    .map(ReadParts::uid).collect(Collectors.joining(","));
            var joint = get(part, "AttachToJointID");
            Object mesh = get(model, "MeshResource");
            int packed = ((Number)get(get(mesh, "MeshHierarchyInfo"), "PackedData")).intValue();
            boolean rigid = (packed & 0x8000) == 0 && get(model, "BoneBoundingBoxes") == null &&
                    object(mesh).getType().name().equals("LodMeshResource") &&
                    get(model, "PartMotionType").toString().equals("Keyframed") &&
                    get(model, "PhysicsResource") != null &&
                    object(get(model, "PhysicsResource")).getType().name().equals("PhysicsCollisionResource") &&
                    get(model, "EnvironmentInteractionTargets") == null && get(model, "AttachToJointID") == null &&
                    get(model, "HelperNode").toString().isEmpty();
            row("P", uid(part), get(part, "Enabled"), get(part, "IsEnabledFact") != null,
                    joints.getOrDefault(joint, "-"), titles, protectors, get(model,"PhysicsResource") != null,
                    get(state,"ActivateAction") != null || get(state,"ActivateGraphProgram") != null ||
                    get(state,"ActivateOverrideGraphProgram") != null, list(part, "DestructibilityPartTags").stream().anyMatch(weapons::contains),
                    helpers.getOrDefault(joint, "-"),
                    armor != null && list(part, "DestructibilityPartTags").contains(armor),
                    joint, uid(mesh), uid(model), rigid, book != null && rig != null);
        }
    }
    @Override
    void scan(StreamingGraph source, Object handle, TypeFactory factory, PrintWriter output) throws Exception {
        out = output;
        var reader = StreamingObjectReader.class.getConstructor(handle.getClass(), StreamingGraph.class, TypeFactory.class)
                .newInstance(handle, source, factory);
        for (String line : targets) {
            var fields = line.split(" ");
            var setup = reader.readGroup(Integer.parseInt(fields[0]), true).objects().get(Integer.parseInt(fields[1]));
            if (!setup.getType().name().equals("SpawnSetup") || !uid(setup).equals(fields[2]))
                throw new IllegalStateException("Setup mismatch for " + line);
            read(setup);
        }
    }
    public static void main(String[] args) throws Exception {
        new ReadParts(Path.of(args[3])).extract(Path.of(args[0]), args[1].equals("stock") ? null : Path.of(args[1]), Path.of(args[2]));
    }
}
