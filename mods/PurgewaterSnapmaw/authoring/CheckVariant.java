import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HexFormat;
import java.util.List;
import sh.adelessfox.odradek.game.decima.DecimaGame;
import sh.adelessfox.odradek.game.decima.ObjectWithIdHolder;
import sh.adelessfox.odradek.game.decima.StreamingGraph;
import sh.adelessfox.odradek.game.hfw.rtti.HFW;
import sh.adelessfox.odradek.game.hfw.rtti.HFWTypeFactory;
import sh.adelessfox.odradek.game.hfw.rtti.HFWTypeReader;
import sh.adelessfox.odradek.rtti.data.TypedObject;
import sh.adelessfox.odradek.rtti.factory.TypeFactory;
import wtf.reversed.toolbox.collect.Bytes;
import wtf.reversed.toolbox.io.BinaryReader;

/**
 * Read the private cache emitted by the packaged DLL against the installed stock game.
 * With PowerShell in this source directory, set $runtime to Odradek's bundled runtime and
 * $classes to an existing temporary class directory. Set $game to the HFW installation
 * and $staging to the directory containing the private graph, links, core and texture stream.
 * Use a JDK 25 or 26 javac.
 * <pre>
 * $modules = @('--add-modules=odradek.game.hfw','--add-exports=odradek.game.hfw/sh.adelessfox.odradek.game.hfw.rtti=ALL-UNNAMED')
 * $checks = (Get-ChildItem Check*.java).FullName
 * javac -Xlint:all -Werror --system $runtime -source 25 -target 25 @modules -d $classes @checks
 * &amp; "$runtime/bin/java.exe" -Xmx3g --enable-preview --enable-native-access=odradek.core --add-opens=java.base/sun.nio.ch=wtf.reversed.toolbox --add-exports=odradek.game.hfw/sh.adelessfox.odradek.game.hfw.storage=ALL-UNNAMED @modules -cp $classes CheckVariant $game $staging
 * </pre>
 */
public class CheckVariant {
    static final int STOCK_GROUP_ONE_COUNT = 84_610;
    static final int STOCK_GROUP_ONE_LENGTH = 94_429_721;
    record FieldCase(String name, String stock, int site, int point, int stockGroup, int stockIndex,
                     int family, List<String> stockEntries) {}
    static final List<FieldCase> FIELD_VARIANTS = List.of(
            new FieldCase("Shock Grazer", "Grazer", 79235, 10, 40928, 2, 36, List.of("1:6366")),
            new FieldCase("Fire Lancehorn", "Lancehorn", 81805, 13, 37708, 2, 101, List.of("1:9358")),
            new FieldCase("Acid Widemaw", "Widemaw", 78566, 8, 34891, 2, 90, List.of("1:9059", "1:7142")),
            new FieldCase("Frost Shell-Walker", "Shell-Walker", 77567, 77, 77567, 2, 55, List.of("1:4952", "1:5354")),
            new FieldCase("Shock Ravager", "Ravager", 90227, 2, 43345, 1, 77, List.of("1:8035", "1:9417")));

    static TypedObject deref(Object o) {
        return o instanceof ObjectWithIdHolder<?> ref ? (TypedObject)ref.get() : (TypedObject)o;
    }
    static Object field(Object o, String name) {
        var value = deref(o);
        for (var member : value.getType().serializedAttrs())
            if (member.name().equals(name)) return value.getType().get(member, value);
        throw new IllegalArgumentException("No " + name + " on " + value.getType().name());
    }
    static String id(Object ref) { return ((ObjectWithIdHolder<?>)ref).objectId().toString(); }
    static List<?> list(Object o, String name) { return (List<?>)field(o, name); }
    static String name(Object o) { return (String)list(field(o, "LocalizedName"), "Texts").getFirst(); }
    static void require(boolean pass, String message) { if (!pass) throw new IllegalStateException(message); }
    static Object find(List<?> refs, String type) {
        return refs.stream().filter(x -> deref(x).getType().name().equals(type)).findFirst().orElseThrow();
    }

    static Object privateComponent(List<?> components, String type) {
        var matches = components.stream().filter(ref -> id(ref).startsWith("87605:")
                && deref(ref).getType().name().equals(type)).toList();
        require(matches.size() == 1, "Expected one private " + type);
        return matches.getFirst();
    }
    static String uuid(Object object) {
        return uuidField(object, "ObjectUUID");
    }
    static String uuidField(Object object, String fieldName) {
        Object value = field(object, fieldName);
        byte[] bytes = new byte[16];
        for (int i = 0; i < bytes.length; i++) bytes[i] = ((Number)field(value, "Data" + i)).byteValue();
        return HexFormat.of().formatHex(bytes);
    }
    static void verifyFieldVariants(Object reader, StreamingGraph graph, List<TypedObject> families,
                                    Object storage, Method read, String widemawStream) throws Exception {
        var identities = new java.util.HashSet<String>();
        for (var test : FIELD_VARIANTS) {
            var site = readGroup(reader, test.site());
            var point = site.get(test.point());
            var spawn = field(point, "SpawnSetup");
            require(id(spawn).startsWith(test.site() + ":") && deref(spawn).getType().name().equals("SpawnSetup")
                    && field(spawn, "MaxHealth").equals(-1), "Expected direct regular-health spawn for " + test.name());
            if (point.getType().name().equals("SpawnpointGame")) {
                require(field(point, "AutoSpawn").equals(true) && field(point, "SpawnCondition") == null,
                        "Conditional machine point for " + test.name());
            } else {
                require(point.getType().name().equals("AIBehaviorGroupMember") && ((Number)field(field(point, "Amount"), "Min")).intValue() >= 1,
                        "Expected a populated herd for " + test.name());
            }
            var parts = list(spawn, "ComponentResources");
            var collect = find(parts, "CollectableRobotComponentResource");
            var entry = list(collect, "CollectableRobots").getFirst();
            var focus = find(parts, "FocusTargetComponentResource");
            require(identities.add(uuid(focus)) && identities.add(uuid(entry)) && name(entry).equals(test.name()),
                    "Wrong or shared variant identity for " + test.name());
            var fact = field(entry, "IsUnlockedFact");
            require(identities.add(uuid(fact)) && Boolean.TRUE.equals(field(fact, "Persistent")), "Reused or transient unlock fact");
            var allScans = new java.util.ArrayList<Object>(list(focus, "ConditionalScannedInfo"));
            allScans.add(field(focus, "DefaultScannedInfo"));
            for (Object scan : allScans)
                require(list(field(scan, "ScannedTitle"), "Texts").getFirst().equals(test.name()), "Wrong Focus title for " + test.name());
            var siblings = list(families.get(test.family()), "Collectables");
            var expected = new java.util.ArrayList<>(test.stockEntries());
            expected.add(id(entry));
            var original = siblings.getFirst();
            require(siblings.stream().map(CheckVariant::id).toList().equals(expected) && name(original).equals(test.stock())
                    && !id(field(original, "IsUnlockedFact")).equals(id(fact)), "Notebook registration for " + test.name());
            require(graph.group(test.site()).locators().size() == (test.name().equals("Acid Widemaw") ? 1 : 0),
                    "Unexpected stream ownership at " + test.name() + " site");
            var stockSite = test.stockGroup() == test.site() ? site : readGroup(reader, test.stockGroup());
            if (test.name().equals("Frost Shell-Walker"))
                CheckShellWalkerCargo.verify(spawn, stockSite.get(test.stockIndex()));
            if (test.name().equals("Acid Widemaw")) {
                CheckWidemawEffects.verify(spawn, stockSite.get(test.stockIndex()));
                CheckWidemawBoulder.verify(spawn);
                CheckWidemawSurface.verify(spawn, stockSite.get(test.stockIndex()), stockSite.get(4),
                        readGroup(reader, 3441).get(179), graph, storage, read, widemawStream);
                CheckWidemawMesh.verify(spawn, stockSite.get(test.stockIndex()), stockSite.get(4),
                        graph, storage, read, readGroup(reader, 22436).get(0));
                CheckWidemawSac.verify(spawn, entry, stockSite.get(test.stockIndex()), original);
                CheckWidemawAttacks.verify(spawn, stockSite.get(test.stockIndex()));
            }
            CheckAffinities.verify(test.name(), spawn, entry, original, stockSite.get(test.stockIndex()));
            if (test.name().equals("Shock Grazer") || test.name().equals("Fire Lancehorn")) CheckCanisters.verify(test.name(), spawn, entry);
            else CheckCombat.verify(test.name(), spawn, entry);
            System.out.println("Verified " + test.name() + " at " + test.site() + ":" + test.point()
                    + ", including Focus, independent Notebook registration and gameplay resources.");
        }
    }
    static void verifyGullet(Object spawn, String expectedSeries, String expectedSelfDamage, String expectedBlastType, Object stockIdle) {
        var graphs = list(spawn, "ComponentResources").stream()
                .filter(c -> deref(c).getType().name().equals("NodeGraphComponentResource"))
                .map(c -> field(c, "OverrideGraphProgramResource"))
                .filter(g -> g != null && id(field(g, "GraphProgramResource")).equals("3788:158")).toList();
        require(graphs.size() == 1, "Missing or duplicate Snapmaw gullet graph");
        var inputs = new java.util.HashMap<String, Object>();
        for (Object input : list(graphs.getFirst(), "VariableOverrides")) {
            require(inputs.put(uuidField(input, "VariableUUID"), field(input, "Object")) == null, "Duplicate gullet input");
        }
        require(id(inputs.get("60b490577a3e4b5db1a7f86b93c8c0cc")).equals(expectedSeries), "Wrong gullet owner reaction");
        require(id(inputs.get("4cdffa838f794d56bcf1191dff661983")).equals(expectedSelfDamage), "Changed gullet self damage");
        var idle = inputs.get("c4338525678b46989c2efe625cce04c7");
        if (expectedSeries.equals("42986:0")) {
            require(id(idle).startsWith("87605:") && uuid(idle).equals("efe03fb936945cdb89ce168bf880f061"),
                    "Missing variant gullet idle");
            require(field(idle, "AttachToJointID").equals(field(stockIdle, "AttachToJointID"))
                    && field(idle, "SoundResource") == null && field(idle, "LightResource") == null
                    && Boolean.FALSE.equals(field(idle, "AutoDestroy")), "Changed idle attachment or lifetime");
            var particle = field(idle, "ParticleResource");
            var systems = list(particle, "ParticleSystemResources");
            require(id(particle).startsWith("87605:") && systems.size() == 1, "Unexpected gullet particle layers");
            var system = systems.getFirst();
            require(id(system).startsWith("87605:") && uuid(system).equals("e62af9877d5e57e5b62b998d44d40eac")
                    && referenceIds(system, "Emitters").equals(List.of("16027:1016"))
                    && id(field(system, "RenderEffectResource")).equals("54201:15")
                    && id(field(field(system, "ModifierSettings"), "ColorGradient")).equals("54201:13"),
                    "Wrong idle emitter, particle material or gradient");
        } else {
            require(id(idle).equals(expectedSeries.equals("36464:0") ? "16027:1308" : "35638:1382"),
                    "Changed stock gullet idle");
        }
        Object blast = inputs.get("26b12c71b869496fbfc0ae5c658ef7bc");
        require(id(field(list(blast, "DamageSettings").getFirst(), "DamageTypeResource")).equals(expectedBlastType),
                "Wrong gullet blast element");
    }
    static List<String> referenceIds(Object o, String fieldName) {
        return list(o, fieldName).stream().map(CheckVariant::id).toList();
    }
    static void verifyStockSac(List<TypedObject> site, List<?> components, Object normal) {
        var forbidden = List.of("LodMeshResource", "RegularSkinnedMeshResource", "ShadingGroup");
        require(site.stream().noneMatch(o -> forbidden.contains(o.getType().name())), "Private sac renderer present");
        var materials = site.stream().filter(o -> o.getType().name().equals("RenderEffectResource")).toList();
        require(materials.size() == 1 && uuid(materials.getFirst()).equals("511b6bbbb60c58aa8dbdc54e9a279792"),
                "Unexpected private material outside the mortar trail");
        var destruct = privateComponent(components, "DestructibilityResource");
        var original = find(list(normal, "ComponentResources"), "DestructibilityResource");
        require(referenceIds(destruct, "PartMeshResources").equals(referenceIds(original, "PartMeshResources")),
                "Part mesh list differs from the stock Snapmaw");
        var sac = privateComponent(list(destruct, "ConvertedParts"), "DestructibilityPart");
        var states = list(sac, "AllAvailableStates");
        require(states.size() == 2, "Unexpected sac state count");
        for (var state : states)
            require(id(field(field(state, "ModelPartResource"), "MeshResource")).equals("3788:99"), "Sac mesh differs from stock");
    }
    static Object verifySiteSpawns(List<TypedObject> site) {
        var points = site.stream().filter(o -> o.getType().name().equals("SpawnpointGame")).toList();
        require(points.stream().map(CheckVariant::uuid).toList().equals(List.of(
                "1a82306d7a164ffaa96477f0e96383da", "1cf02a626f9f4a489aec50242ef96dd5",
                "414b5f281e29459fb437d160f78d4733")), "Unexpected site spawnpoints");
        for (var point : points) {
            require(Boolean.TRUE.equals(field(point, "AutoSpawn")) && field(point, "SpawnCondition") == null,
                    "Expected an automatic, unconditional site spawnpoint");
            require(id(field(point, "SpawnSetup")).equals("87605:33"), "Site point does not select the Purgewater loadout");
        }
        var spawn = field(points.getFirst(), "SpawnSetup");
        require(deref(spawn).getType().name().equals("SpawnSetup") && field(spawn, "MaxHealth").equals(-1),
                "Expected a concrete, regular-health loadout");
        return spawn;
    }
    @SuppressWarnings("unchecked")
    static List<TypedObject> readGroup(Object reader, int id) throws ReflectiveOperationException {
        var result = reader.getClass().getMethod("readGroup", int.class, boolean.class).invoke(reader, id, true);
        return (List<TypedObject>)result.getClass().getMethod("objects").invoke(result);
    }

    static void verifyNativeLayout(HFW.StreamingGraphResource image, long payloadLength, String privatePayload) {
        int fileIndex = image.files().indexOf(privatePayload);
        var groups = image.groups().stream()
                .filter(g -> g.spanCount() > 0 && image.spanTable().get(g.spanStart()).fileIndexAndIsPatch() == fileIndex).toList();
        var expected = new java.util.HashSet<>(List.of(1, 51179, 87605));
        for (var variant : FIELD_VARIANTS) expected.add(variant.site());
        require(expected.size() == 8 && groups.size() == expected.size()
                && groups.stream().map(HFW.StreamingGroupData::groupID).allMatch(expected::contains), "Unexpected set of edited groups");
        for (var group : groups) {
            require(group.spanCount() == 1, "Native layout violation in group " + group.groupID()
                    + ": expected one private span, found " + group.spanCount());
            var span = image.spanTable().get(group.spanStart());
            require(fileIndex >= 0 && span.fileIndexAndIsPatch() == fileIndex,
                    "Group " + group.groupID() + " must use one unflagged span in " + privatePayload);
            require(span.length() > 0 && span.length() == group.groupSize() && span.offset() >= 0
                    && (long)span.offset() + span.length() <= payloadLength, "Invalid private span bounds");
            for (var other : groups) {
                if (other.groupID() >= group.groupID()) continue;
                var previous = image.spanTable().get(other.spanStart());
                require((long)span.offset() + span.length() <= previous.offset()
                        || (long)previous.offset() + previous.length() <= span.offset(), "Private group spans overlap");
            }
        }
        // Match the native queue in Steam 1.5.80.0. A different order here would
        // feed different object bytes even if a table-order reader accepts them.
        for (var group : image.groups()) {
            for (int i = 1; i < group.spanCount(); i++) {
                int index = group.spanStart() + i;
                var previous = image.spanTable().get(index - 1);
                var current = image.spanTable().get(index);
                int a = previous.fileIndexAndIsPatch(), b = current.fileIndexAndIsPatch();
                int order = Integer.compare(a >> 31, b >> 31);
                if (order == 0) order = Integer.compare(a & 0x3fffffff, b & 0x3fffffff);
                if (order == 0) order = Integer.compare(previous.offset(), current.offset());
                if (order > 0) throw new IllegalStateException("Native span order differs in group " + group.groupID());
            }
        }
    }

    static Bytes readSpan(Method read, Object storage, String file, long offset, long length) throws ReflectiveOperationException {
        return (Bytes)read.invoke(storage, file, offset, length);
    }

    static HFW.StreamingGroupData startupRow(HFW.StreamingGraphResource graph) {
        return graph.groups().stream().filter(row -> row.groupID() == 1).findFirst().orElseThrow();
    }

    static void verifyStartupGroup(StreamingGraph graph, Method read, Object storage,
                                   HFW.StreamingGraphResource stock, String privatePayload) throws Exception {
        var group = graph.group(1);
        var span = group.spans().getFirst();
        var types = group.types();
        require(span.length() > STOCK_GROUP_ONE_LENGTH && types.size() > STOCK_GROUP_ONE_COUNT, "Missing group 1 additions");
        var original = startupRow(stock);
        var modified = (HFW.StreamingGraphResource)graph.resource();
        require(original.typeCount() == STOCK_GROUP_ONE_COUNT && original.spanCount() == 1
                && original.groupSize() == STOCK_GROUP_ONE_LENGTH, "Unexpected stock group 1 layout");
        // The first five 32-bit words describe the uncompressed 16-bit type-index table.
        try (var oldTypes = BinaryReader.wrap(stock.typeTableData());
             var newTypes = BinaryReader.wrap(modified.typeTableData())) {
            oldTypes.position(20L + 2L * original.typeStart());
            newTypes.position(20L + 2L * startupRow(modified).typeStart());
            for (int i = 0; i < STOCK_GROUP_ONE_COUNT; i++) {
                if (stock.typeHashes().get(oldTypes.readUnsignedShort()) != modified.typeHashes().get(newTypes.readUnsignedShort()))
                    throw new IllegalStateException("Stock group 1 type differs at object " + i);
            }
        }
        // Byte-for-byte comparison covers every serialized UUID as well as its object's fields.
        var stockSpan = stock.spanTable().get(original.spanStart());
        var stockFile = stock.files().get(stockSpan.fileIndexAndIsPatch());
        for (int offset = 0; offset < STOCK_GROUP_ONE_LENGTH; offset += 1 << 20) {
            int size = Math.min(1 << 20, STOCK_GROUP_ONE_LENGTH - offset);
            var before = readSpan(read, storage, stockFile, (long)stockSpan.offset() + offset, size).asBuffer();
            var after = readSpan(read, storage, privatePayload, (long)span.offset() + offset, size).asBuffer();
            int mismatch = before.mismatch(after);
            if (mismatch >= 0) throw new IllegalStateException("Stock group 1 bytes differ at offset " + (offset + mismatch));
        }
        require(types.get(0).name().equals("Texture") && types.get(196).name().equals("Texture")
                && readSpan(read, storage, privatePayload, span.offset(), 16).toHexString(HexFormat.of()).equals("95b7f8cd7cd741e4b48ba50670c9c592")
                && readSpan(read, storage, privatePayload, (long)span.offset() + 3_503_841, 16).toHexString(HexFormat.of()).equals(
                        "1402969965ea3670910b64f359846808"), "Stock startup texture identities differ");
    }

    public static void main(String[] args) throws Exception {
        if (args.length != 2) throw new IllegalArgumentException("Expected game directory and DLL output directory");
        var game = Path.of(args[0]);
        var staging = Path.of(args[1]);
        verify(game, staging.resolve("field_graph.core"), staging.resolve("links.stream"), staging.resolve("package.00.00.core"));
    }

    static void verify(Path gameDir, Path graphFile, Path linksFile, Path payload) throws Exception {
        String prefix = "cache:package/pws15/";
        String privateLinks = prefix + "links.stream", privatePayload = prefix + "package.00.00.core";
        String privateTextureStream = prefix + "package.40.00.core.stream";
        String widemawStream = prefix + "package.40.01.core.stream";
        var types = new HFWTypeFactory();
        var provider = (DecimaGame)Proxy.newProxyInstance(CheckVariant.class.getClassLoader(),
                new Class<?>[]{DecimaGame.class}, (p, m, a) -> {
                    if (!m.getName().equals("resolvePath")) throw new UnsupportedOperationException(m.getName());
                    String path = (String)a[0];
                    if (path.equals(privateLinks)) return linksFile;
                    if (path.equals(privatePayload)) return payload;
                    if (path.equals(privateTextureStream)) return payload.resolveSibling("package.40.00.core.stream");
                    if (path.equals(widemawStream)) return payload.resolveSibling("package.40.01.core.stream");
                    if (!path.startsWith("cache:")) throw new IllegalArgumentException(path);
                    return gameDir.resolve("LocalCacheWinGame").resolve(path.substring(6));
                });
        // Storage uses Java 25 preview bytecode. Resolve the three storage classes at
        // runtime so a JDK 26 compiler can target the bundled Java 25 image as well.
        String packageName = "sh.adelessfox.odradek.game.hfw.storage.";
        var storageType = Class.forName(packageName + "StreamingGraphStorage");
        var graphType = Class.forName(packageName + "StreamingGraphImpl");
        var readerType = Class.forName(packageName + "StreamingObjectReader");
        try (var file = BinaryReader.open(graphFile);
             var storage = (AutoCloseable)storageType.getConstructor(DecimaGame.class).newInstance(provider)) {
            var image = (HFW.StreamingGraphResource)new HFWTypeReader().readObject(file, types);
            try (var archive = BinaryReader.open(payload)) {
                archive.position(16);
                verifyNativeLayout(image, archive.readLong(), privatePayload);
            }
            require(image.files().get(Math.toIntExact(image.linkTableID())).equals(privateLinks)
                    && image.linkTableSize() == Files.size(linksFile), "Private link table path or length differs");
            require(image.files().size() == image.packFileOffsets().size()
                    && image.files().size() == image.packFileLengths().size(), "Inconsistent pack filename/offset/size rows");
            var mount = storageType.getMethod("mount", String.class);
            for (String path : image.files()) {
                if (Files.isRegularFile(provider.resolvePath(path))) mount.invoke(storage, path);
            }
            var graph = (StreamingGraph)graphType.getConstructor(HFW.StreamingGraphResource.class, storageType, TypeFactory.class)
                    .newInstance(image, storage, types);
            try (var stockFile = BinaryReader.open(provider.resolvePath("cache:package/streaming_graph.core"))) {
                var stock = (HFW.StreamingGraphResource)new HFWTypeReader().readObject(stockFile, types);
                verifyStartupGroup(graph, storageType.getMethod("read", String.class, long.class, long.class), storage, stock, privatePayload);
            }
            var reader = readerType.getConstructor(storageType, StreamingGraph.class, TypeFactory.class)
                    .newInstance(storage, graph, types);
            var site = readGroup(reader, 87605);
            var spawn = verifySiteSpawns(site);
            var parts = list(spawn, "ComponentResources");
            Object entry = list(find(parts, "CollectableRobotComponentResource"), "CollectableRobots").getFirst();
            require(name(entry).equals("Purgewater Snapmaw"), "Independent scanned machine");
            require((Boolean)field(field(entry, "IsUnlockedFact"), "Persistent"), "Persistent variant fact");
            require(!id(field(entry, "IsUnlockedFact")).equals("1:5550"), "Stock fact alias");
            var focus = find(parts, "FocusTargetComponentResource");
            require(uuid(focus).equals("c66f3504499d5d988387a410dd6768ea")
                    && uuid(entry).equals("a42e7f46763351b9b6b943bdbb2172a1"), "Live diagnostic identities");
            for (Object scan : List.of(field(focus, "DefaultScannedInfo"), list(focus, "ConditionalScannedInfo").getFirst())) {
                require(list(field(scan, "ScannedTitle"), "Texts").getFirst().equals(name(entry)), "Scan title mismatch");
            }
            var stockSpawns = readGroup(reader, 25968);
            Object normal = stockSpawns.get(2);
            require(field(normal, "MaxHealth").equals(-1) && field(stockSpawns.get(4), "MaxHealth").equals(-1),
                    "Global Snapmaw health changed");
            verifyStockSac(site, parts, normal);
            CheckSacSurface.verify(spawn, normal, stockSpawns.get(4), readGroup(reader, 837).get(0),
                    graph, storage, storageType.getMethod("read", String.class, long.class, long.class), privateTextureStream);
            require(graph.group(87605).locators().size() == 1, "Expected one texture stream owned by the gullet atlas");
            var stockIdle = readGroup(reader, 16027).get(1308);
            verifyGullet(spawn, "42986:0", "46272:0", "2:166", stockIdle);
            verifyGullet(normal, "36464:0", "46272:0", "2:150", stockIdle);
            verifyGullet(stockSpawns.get(4), "1:910", "41383:0", "2:123", stockIdle);
            var control = list(find(list(normal, "ComponentResources"), "CollectableRobotComponentResource"), "CollectableRobots").getFirst();
            require(name(control).equals("Snapmaw"), "Ordinary identity");
            CheckAffinities.verify("Purgewater Snapmaw", spawn, entry, control, normal);
            CheckMortar.verify(spawn, normal, readGroup(reader, 51316).get(32));
            Object mode = privateComponent(parts, "RangedWeaponModeResource");
            Object ammo = field(field(mode, "MagazineResource"), "DefaultAmmoResource");
            Object explosive = field(ammo, "ProjectileResource");
            Object blast = field(explosive, "ExplosionResource");
            require(id(field(list(blast, "DamageSettings").getFirst(), "DamageTypeResource")).equals("2:166"), "Mortar element");
            Object graphComponent = privateComponent(list(explosive, "EntityComponentResources"), "NodeGraphComponentResource");
            Object overrides = field(graphComponent, "OverrideGraphProgramResource");
            Object pool = field(list(overrides, "VariableOverrides").getFirst(), "Object");
            Object areaComponent = privateComponent(list(pool, "EntityComponentResources"), "DamageAreaComponentResource");
            Object area = field(list(areaComponent, "DamageAreas").getFirst(), "DamageArea");
            require(id(field(list(area, "DamageSettings").getFirst(), "DamageTypeResource")).equals("2:166")
                    && field(area, "LifeTime").equals(5f) && field(area, "Interval").equals(0.5f), "Lingering Purgewater");
            var families = readGroup(reader, 51179);
            verifyFieldVariants(reader, graph, families, storage,
                    storageType.getMethod("read", String.class, long.class, long.class), widemawStream);
            var family = families.get(58);
            var entries = list(family, "Collectables");
            require(entries.size() == 3 && name(entries.get(0)).equals("Snapmaw") && name(entries.get(1)).equals("Apex Snapmaw")
                    && id(entries.get(2)).equals(id(entry)), "Notebook family");
            System.out.println("Verified three direct regular-health Purgewater spawns, stock sac meshes, "
                    + "one native span per edited group, all 84,610 stock group 1 types and serialized objects, "
                    + "the two startup texture identities, the variant's blue gullet atlas at eight LODs and single-layer throat idle, stock standard and Apex visuals, "
                    + "Purgewater/Frost/Acid gullet reactions and blasts, original self damage, live diagnostic identities, "
                    + "both Focus titles, mortar, five-second pool and the independent Notebook entry.");
        }
    }
}
