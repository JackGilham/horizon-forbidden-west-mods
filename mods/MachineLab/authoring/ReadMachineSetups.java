import java.io.IOException;
import java.io.PrintWriter;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.*;
import java.util.regex.Pattern;
import sh.adelessfox.odradek.game.decima.*;
import sh.adelessfox.odradek.game.hfw.rtti.*;
import sh.adelessfox.odradek.game.hfw.rtti.data.ref.*;
import sh.adelessfox.odradek.rtti.PointerTypeInfo;
import sh.adelessfox.odradek.rtti.data.TypedObject;
import sh.adelessfox.odradek.rtti.factory.TypeFactory;
import wtf.reversed.toolbox.collect.Bytes;
import wtf.reversed.toolbox.io.BinaryReader;
import wtf.reversed.toolbox.io.BoolFormat;

/** Read concrete setups and their exact reference edges directly from the installed Decima graph.
 * Uses the Odradek runtime and the same reader as the machine variant authoring tools. */
public class ReadMachineSetups extends HFWTypeReader {
    private static final Pattern VARIANT_ASSET = Pattern.compile("cache:package/pws[0-9]+/([^/]+)");
    private final TypeFactory types = new HFWTypeFactory();
    private final Set<Integer> readGroups = new HashSet<>();
    private final Set<Integer> neededText = new TreeSet<>();
    private final Set<Integer> descriptions = new TreeSet<>();
    private final Set<Integer> setupGroups = new TreeSet<>();
    private final Map<Integer, HFW.StreamingGroupData> groups = new HashMap<>();
    private StreamingGraph graph;
    private HFW.StreamingGraphResource image;
    private StreamingGraph.Group current;
    private Iterator<StreamingGraph.Link> links;
    private PrintWriter output;
    private Method readBytes;
    private Object storage;

    @Override
    protected Object readPointer(PointerTypeInfo type, BinaryReader in, TypeFactory factory) throws IOException {
        if (!in.readBool(BoolFormat.BYTE)) return null;
        String kind = type.pointerType();
        if (kind.equals("UUIDRef")) {
            in.skip(16);
            return null;
        }
        var edge = links.next();
        if (kind.equals("StreamingRef")) {
            return edge.group().isPresent() ? new StreamingRef<>(new ObjectId(edge.group().getAsInt(), edge.index())) : null;
        }
        int group = edge.group().isPresent() ? current.subGroups().get(edge.group().getAsInt()).id() : current.id();
        var id = new ObjectId(group, edge.index());
        return switch (kind) {
            case "Ref" -> new Ref<>(id, null);
            case "cptr" -> new CPtr<>(id, null);
            case "WeakPtr" -> new WeakPtr<>(id, null);
            default -> throw new IllegalArgumentException(kind);
        };
    }
    static Object field(TypedObject object, String key) {
        for (var attr : object.getType().serializedAttrs()) {
            if (attr.name().equals(key)) return object.getType().get(attr, object);
        }
        throw new IllegalStateException(object.getType().name() + " missing " + key);
    }
    static String uuid(TypedObject value) {
        byte[] bytes = new byte[16];
        for (var attr : value.getType().serializedAttrs()) {
            int i = Integer.parseInt(attr.name().substring(4));
            bytes[i] = ((Number)value.getType().get(attr, value)).byteValue();
        }
        return HexFormat.of().formatHex(bytes);
    }
    static ObjectId id(Object ref) { return ((ObjectIdHolder)ref).objectId(); }
    private String type(ObjectId id) { return graph.group(id.groupId()).types().get(id.objectIndex()).name(); }
    private void emit(Object... fields) {
        output.println(String.join("\t", Arrays.stream(fields).map(Object::toString).toList()));
    }
    private String label(TypedObject object) {
        Object ref = field(object, "LocalizedName");
        if (ref == null) return "-";
        neededText.add(id(ref).groupId());
        return id(ref).toString();
    }
    private List<ObjectId> refs(TypedObject object, String name) {
        return ((List<?>)field(object, name)).stream().filter(Objects::nonNull).map(ReadMachineSetups::id).toList();
    }
    private void record(ObjectId id, TypedObject object) {
        switch (object.getType().name()) {
            case "SpawnSetup" -> {
                var components = refs(object, "ComponentResources");
                var machines = components.stream()
                        .filter(r -> type(r).equals("CollectableRobotComponentResource")).toList();
                for (var machine : machines) {
                    setupGroups.add(id.groupId());
                    var names = components.stream().filter(r -> type(r).equals("CharacterDescriptionComponentResource")).toList();
                    for (var name : names) descriptions.add(name.groupId());
                    emit("S", id, uuid((TypedObject)field(object,"ObjectUUID")), machine, field(object,"MaxHealth"),
                            field(object,"Invulnerable"), ((List<?>)field(object,"SpawnSetupHierarchy")).size(),
                            field(object,"GraphProgramResource") != null, names.isEmpty() ? "-" : names.getLast());
                }
            }
            case "SpawnSetupGroup" -> {
                if (!current.roots().contains(id.objectIndex())) break;
                for (var link : (List<?>)field(object, "SpawnSetupList")) {
                    Object child = field((TypedObject)link, "SpawnSetup");
                    if (child != null && type(id(child)).equals("SpawnSetup")) emit("W", id, id(child));
                }
            }
            case "CollectableRobotComponentResource" -> {
                for (var robot : refs(object, "CollectableRobots")) emit("C", id, robot);
            }
            case "CollectableRobot" -> emit("B", id, label(object));
            case "CharacterDescriptionComponentResource" -> emit("D", id, label(object));
            case "CollectableTypeContainer" -> {
                Object gr = field(object, "CollectableRobotGroup");
                if (gr != null) for (var robot : refs(object, "Collectables"))
                    if (type(robot).equals("CollectableRobot")) emit("F", id(gr), robot);
            }
            case "CollectableRobotGroupResource" -> emit("G", id, label(object));
            case "LocalizedTextResource" -> {
                var texts = (List<?>)field(object, "Texts");
                if (!texts.isEmpty()) {
                    // Machine names are single-line. Multi-line Notebook prose is irrelevant.
                    String text = texts.getFirst().toString();
                    if (text.length() < 120 && text.indexOf('\n') < 0 && text.indexOf('\r') < 0 && text.indexOf('\t') < 0)
                        emit("L", id, text);
                }
            }
        }
    }
    private void decode(StreamingGraph.Group group) throws Exception {
        if (!readGroups.add(group.id())) return;
        current = group;
        links = group.links();
        int index = 0;
        for (var span : group.spans()) {
            String file = graph.files().get(span.fileIndex() & 0x3fffffff);
            Bytes bytes = (Bytes)readBytes.invoke(storage, file, Integer.toUnsignedLong(span.offset()), (long)span.length());
            try (var input = BinaryReader.wrap(bytes)) {
                while (input.remaining() > 0) {
                    var type = group.types().get(index);
                    var object = read(type, input, types);
                    record(new ObjectId(group.id(), index++), (TypedObject)object);
                }
            }
        }
        if (index != group.types().size()) throw new IllegalStateException("Object count mismatch in group " + group.id());
    }
    private void emitRoots() {
        // Most setups have a root in their own group, often the setup itself.
        // A few mission setups live in a dependent group. Walk upwards until
        // each branch reaches a streamable root and emit only those edges.
        var pending = new ArrayDeque<>(setupGroups);
        var visited = new HashSet<Integer>();
        while (!pending.isEmpty()) {
            int id = pending.remove();
            if (!visited.add(id)) continue;
            var group = graph.group(id);
            var row = groups.get(id);
            if (group.roots().isEmpty()) {
                for (var parent : group.superGroups()) {
                    emit("P", id, parent.id());
                    pending.add(parent.id());
                }
            } else for (int i = 0; i < group.roots().size(); i++) {
                int index = group.roots().get(i);
                emit("R", new ObjectId(id, index), uuid(image.rootUUIDs().get(row.rootStart() + i)), group.types().get(index).name());
            }
        }
    }
    final void extract(Path game, Path cache, Path path) throws Exception {
        boolean privateGraph = cache != null;
        Path packageDir = game.resolve("LocalCacheWinGame/package");
        Path file = privateGraph ? cache.resolve("field_graph.core") : packageDir.resolve("streaming_graph.core");
        var provider = (DecimaGame)Proxy.newProxyInstance(getClass().getClassLoader(), new Class<?>[]{DecimaGame.class}, (p,m,a) -> {
            if (!m.getName().equals("resolvePath")) throw new UnsupportedOperationException(m.getName());
            String resource = (String)a[0];
            if (privateGraph) {
                var asset = VARIANT_ASSET.matcher(resource);
                if (asset.matches()) return cache.resolve(asset.group(1));
            }
            if (!resource.startsWith("cache:")) throw new IllegalArgumentException(resource);
            return game.resolve("LocalCacheWinGame").resolve(resource.substring(6));
        });
        String pkg = "sh.adelessfox.odradek.game.hfw.storage.";
        var st = Class.forName(pkg+"StreamingGraphStorage");
        try (var data = BinaryReader.open(file);
             var storageHandle = (AutoCloseable)st.getConstructor(DecimaGame.class).newInstance(provider);
             var out = new PrintWriter(Files.newBufferedWriter(path))) {
            output = out;
            storage = storageHandle;
            readBytes = st.getMethod("read",String.class,long.class,long.class);
            image = (HFW.StreamingGraphResource)new HFWTypeReader().readObject(data, types);
            for (var r : image.groups()) groups.put(r.groupID(), r);
            var mount = st.getMethod("mount", String.class);
            for (String f : image.files()) if (Files.isRegularFile(provider.resolvePath(f))) mount.invoke(storage, f);
            graph = (StreamingGraph)Class.forName(pkg+"StreamingGraphImpl").getConstructor(HFW.StreamingGraphResource.class, st, TypeFactory.class)
                    .newInstance(image, storage, types);
            scan(graph, storageHandle, types, out);
            if (out.checkError()) throw new IOException("Incomplete catalogue export");
        }
    }

    void scan(StreamingGraph source, Object handle, TypeFactory factory, PrintWriter out) throws Exception {
        var components = new HashSet<Integer>();
        var candidateGroups = new TreeSet<Integer>();
        for (var group : graph.groups()) {
            for (var type : group.types()) {
                switch (type.name()) {
                    case "CollectableRobotComponentResource" -> { components.add(group.id()); candidateGroups.add(group.id()); }
                    case "CollectableRobot", "CollectableRobotGroupResource", "CollectableTypeContainer" -> candidateGroups.add(group.id());
                }
            }
        }
        for (int group : components) {
            for (var parent : graph.group(group).superGroups())
                if (parent.types().stream().anyMatch(t -> t.name().equals("SpawnSetup"))) candidateGroups.add(parent.id());
        }
        for (int group : candidateGroups) decode(graph.group(group));
        for (int group : new ArrayList<>(descriptions)) decode(graph.group(group));
        for (int group : new ArrayList<>(neededText)) decode(graph.group(group));
        emitRoots();
        System.out.println("Read " + readGroups.size() + " retail resource groups");
    }
    public static void main(String[] args) throws Exception {
        if (args.length != 3) throw new IllegalArgumentException("Expected game, stock or 0.2.3 cache, and output TSV");
        new ReadMachineSetups().extract(Path.of(args[0]), args[1].equals("stock") ? null : Path.of(args[1]), Path.of(args[2]));
    }
}
