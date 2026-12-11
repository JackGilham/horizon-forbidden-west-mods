import java.lang.reflect.Method;
import java.nio.ByteBuffer;
import java.util.List;
import java.util.Objects;
import sh.adelessfox.odradek.game.decima.StreamingGraph;
import wtf.reversed.toolbox.collect.Bytes;
import wtf.reversed.toolbox.collect.Shorts;

/** Compare the packaged Acid belly's resident draw data with the retail Widemaw at each distance. */
class CheckWidemawMesh extends CheckVariant {
    private static final String STOCK_LOD = "3441:123";
    private static final int[] EFFECTS = {3252, 3410, 6497, 5994, 2707, 4537, 6181};
    private static final int[] FLUID = {0x3e958106, 0x3f2f9db2, 0x3dac0831, 0x3dac0831};

    private static void privateRef(Object ref) {
        require(id(ref).startsWith("78566:"), "Expected a private Acid Widemaw resource, got " + id(ref));
    }

    private static void same(Object actual, Object stock, String... names) {
        for (String name : names)
            require(Objects.equals(field(actual, name), field(stock, name)), "Changed retail Widemaw field " + name);
    }

    private static Object single(Object obj, String fieldName) {
        var items = list(obj, fieldName);
        require(items.size() == 1, "Expected one " + fieldName + " on " + deref(obj).getType().name());
        return items.getFirst();
    }

    private static void sameIndices(Object actual, Object stock, String name) {
        var indices = (Shorts)field(actual, name);
        var original = (Shorts)field(stock, name);
        require(indices.length() == original.length(), "Changed Widemaw skin index count");
        for (int i = 0; i < indices.length(); i++)
            require(indices.get(i) == original.get(i), "Changed Widemaw skin joint in " + name);
    }

    private static Object belly(Object spawn, String expected) {
        var destruction = find(list(spawn, "ComponentResources"), "DestructibilityResource");
        return list(destruction, "ConvertedParts").stream().filter(p -> id(p).equals(expected)).findFirst().orElseThrow();
    }

    private static Object meshOf(Object state) {
        return field(field(state, "ModelPartResource"), "MeshResource");
    }

    private static void verifyReactions(Object spawn, Object stockSpawn, Object part, Object stockPart) {
        var hit = find(list(spawn, "ComponentResources"), "HitReactionComponentResource");
        var stockHit = find(list(stockSpawn, "ComponentResources"), "HitReactionComponentResource");
        var container = field(hit, "PartsContainer");
        var stockContainer = field(stockHit, "PartsContainer");
        privateRef(hit);
        var series = seriesFor(hit, container, part);
        var stockSeries = seriesFor(stockHit, stockContainer, stockPart);
        require(series.equals(stockSeries) && !series.isEmpty(), "Changed Acid belly hit-reaction series");
        for (String name : List.of("ConvertedParts", "DestructToReactionPart"))
            require(list(container, name).size() == list(stockContainer, name).size(), "Missing Widemaw hit parts in " + name);
        require(list(hit, "SeriesPerPart").size() == list(stockHit, "SeriesPerPart").size(), "Missing Widemaw reaction lookup");
    }

    private static List<?> seriesFor(Object hit, Object container, Object part) {
        var owners = list(container, "ConvertedParts").stream().filter(reaction ->
                list(reaction, "ConvertedParts").stream().anyMatch(p -> id(p).equals(id(part)))).toList();
        require(owners.size() == 1, "Missing unique reaction owner for " + id(part));
        var reaction = owners.getFirst();
        if (id(part).startsWith("78566:")) privateRef(reaction);
        var partKey = field(part, "ObjectUUID");
        var reactionKey = field(reaction, "ObjectUUID");
        require(list(container, "DestructToReactionPart").stream().filter(row -> field(row, "Key").equals(partKey)
                && field(row, "Value").equals(reactionKey)).count() == 1, "Stale belly reaction map for " + id(part));
        var rows = list(hit, "SeriesPerPart").stream().filter(row -> field(row, "Key").equals(reactionKey)).toList();
        require(rows.size() == 1, "Missing belly series lookup for " + id(reaction));
        return list(rows.getFirst(), "Value");
    }

    private static ByteBuffer stockBuffers(Object mesh, StreamingGraph graph, Object storage, Method read) throws Exception {
        var source = field(mesh, "StreamingDataSource");
        long locator = ((Number)field(source, "Locator")).longValue();
        int length = (int)field(source, "Length");
        if (locator == 0) {
            require(length == 0, "Missing retail geometry locator");
            return ByteBuffer.allocate(0);
        }
        int file = (int)(locator & 0xffffff);
        long start = locator >>> 24;
        require(graph.group(3441).locators().stream().anyMatch(row -> row.fileIndex() == file && row.offset() == start),
                "Widemaw mesh lost ownership of its source stream");
        return readSpan(read, storage, graph.files().get(file), start + (int)field(source, "Offset"), length).asBuffer();
    }

    private static void compareBuffer(ByteBuffer stockStream, Object sourceArray, Object sourceBytes,
                                      Object privateBytes, int count, int stride) {
        ByteBuffer expected;
        if ((boolean)field(sourceArray, "IsStreaming")) {
            int start = Math.ceilDiv(stockStream.position(), stride) * stride;
            int length = Math.multiplyExact(count, stride);
            expected = stockStream.slice(start, length);
            stockStream.position(start + length);
        } else {
            expected = ((Bytes)sourceBytes).asBuffer();
        }
        require(expected.remaining() == count * stride && privateBytes instanceof Bytes resident
                && expected.mismatch(resident.asBuffer()) == -1, "Resident Widemaw draw buffer differs from retail");
    }

    private static void verifyPrimitive(Object primitive, Object stock, ByteBuffer stream) {
        privateRef(primitive);
        same(primitive, stock, "Flags", "BoundingBox", "StartIndex", "EndIndex", "Hash");
        var vertices = field(primitive, "VertexArray");
        var originalVertices = field(stock, "VertexArray");
        privateRef(vertices);
        same(vertices, originalVertices, "Count");
        require(field(vertices, "IsStreaming").equals(false), "Acid belly vertices still request a stream");
        var vertexRows = list(vertices, "Streams");
        var stockRows = list(originalVertices, "Streams");
        require(vertexRows.size() == stockRows.size() && !stockRows.isEmpty(), "Changed vertex stream count");
        for (int i = 0; i < vertexRows.size(); i++) {
            var row = vertexRows.get(i);
            var original = stockRows.get(i);
            same(row, original, "Stride", "Elements", "Flags", "Hash");
            compareBuffer(stream, originalVertices, field(original, "Data"), field(row, "Data"),
                    (int)field(vertices, "Count"), ((Number)field(row, "Stride")).intValue());
        }
        var indices = field(primitive, "IndexArray");
        var originalIndices = field(stock, "IndexArray");
        privateRef(indices);
        same(indices, originalIndices, "Count", "Format", "Flags", "Checksum");
        require(field(indices, "IsStreaming").equals(false) && field(indices, "Format").toString().equals("Index16"),
                "Unexpected private Widemaw index format or ownership");
        compareBuffer(stream, originalIndices, field(originalIndices, "Data"), field(indices, "Data"), (int)field(indices, "Count"), 2);
        require(!stream.hasRemaining(), "Unconsumed retail Widemaw geometry");
    }

    private static void verifyEffect(Object mesh, Object stock, int lod, Object atlas, Object companion) {
        var group = single(mesh, "ShadingGroups");
        var effect = field(group, "RenderEffect");
        var source = field(single(stock, "ShadingGroups"), "RenderEffect");
        privateRef(group);
        privateRef(effect);
        require(id(source).equals("3441:" + EFFECTS[lod]), "Wrong retail Widemaw material at LOD " + lod);
        var passes = list(single(effect, "TechniqueSets"), "RenderTechniques");
        var oldPasses = list(single(source, "TechniqueSets"), "RenderTechniques");
        require(passes.size() == oldPasses.size(), "Missing Acid sac draw passes");
        int count = 0;
        for (int i = 0; i < passes.size(); i++) {
            var pass = passes.get(i);
            var original = oldPasses.get(i);
            require(id(field(pass, "Shader")).equals(id(field(original, "Shader"))), "Changed compiled Widemaw shader");
            var vars = list(pass, "VariableBindings");
            var oldVars = list(original, "VariableBindings");
            require(vars.size() == oldVars.size(), "Missing Acid sac material variables");
            for (int j = 0; j < vars.size(); j++) {
                var row = vars.get(j);
                var old = oldVars.get(j);
                same(row, old, "VariableIDHash", "BindingNameHash", "VariableType", "VarBindingHandle");
                if (field(row, "VariableIDHash").equals(0x25b6a73a)) {
                    require(field(row, "BindingNameHash").equals(0x249f1e74), "Incorrect compiled fluid slot");
                    for (int c = 0; c < FLUID.length; c++)
                        require(field(row, "VariableData" + c).equals(FLUID[c]), "Missing baked Metalbite color");
                    count++;
                } else same(row, old, "VariableData0", "VariableData1", "VariableData2", "VariableData3");
            }
            var textures = list(pass, "TextureBindings");
            var oldTextures = list(original, "TextureBindings");
            require(textures.size() == oldTextures.size(), "Changed Widemaw texture binding count");
            for (int j = 0; j < textures.size(); j++) {
                var row = textures.get(j);
                var old = oldTextures.get(j);
                same(row, old, "BindingNameHash", "BindingSwizzleNameHash", "SamplerNameHash", "PackedData", "TextureBindingHandle", "SwizzleBindingHandle");
                String expected = switch (id(field(old, "TextureResource"))) {
                    case "3441:179" -> id(atlas);
                    case "3441:181" -> id(companion);
                    default -> id(field(old, "TextureResource"));
                };
                require(id(field(row, "TextureResource")).equals(expected), "Wrong direct Acid belly texture");
            }
        }
        require(count == 5, "Missing material color at LOD " + lod);
    }

    static void verify(Object spawn, Object stockSpawn, Object apexSpawn, StreamingGraph graph, Object storage,
                       Method read, Object residentMesh) throws Exception {
        var stockPart = belly(stockSpawn, "24314:120");
        var originalLod = meshOf(field(stockPart, "InitialState"));
        for (var control : List.of(stockPart, belly(apexSpawn, "51199:166")))
            require(list(control, "AllAvailableStates").size() == 2 && list(control, "AllAvailableStates").stream()
                    .allMatch(s -> id(meshOf(s)).equals(STOCK_LOD)), "Changed retail or Apex sac geometry");
        var destruction = find(list(spawn, "ComponentResources"), "DestructibilityResource");
        privateRef(destruction);
        var stockDestruction = find(list(stockSpawn, "ComponentResources"), "DestructibilityResource");
        int slot = referenceIds(stockDestruction, "ConvertedParts").indexOf(id(stockPart));
        var parts = list(destruction, "ConvertedParts");
        require(slot >= 0 && parts.size() == list(stockDestruction, "ConvertedParts").size(), "Missing Acid Widemaw parts");
        var part = parts.get(slot);
        privateRef(part);
        same(part, stockPart, "AttachToJointID", "DestructibilityPartTags", "Health");
        verifyReactions(spawn, stockSpawn, part, stockPart);
        var lod = meshOf(field(part, "InitialState"));
        privateRef(lod);
        var states = list(part, "AllAvailableStates");
        require(states.size() == 2 && states.stream().allMatch(s -> id(meshOf(s)).equals(id(lod))), "Damaged sac lost resident mesh");
        for (var state : states) {
            privateRef(state);
            privateRef(field(state, "ModelPartResource"));
        }
        var registered = list(destruction, "PartMeshResources").stream().map(CheckVariant::id).toList();
        require(registered.contains(id(lod)) && !registered.contains(STOCK_LOD), "Preloaded Acid belly differs from active mesh");
        same(lod, originalLod, "MeshHierarchyInfo", "LowDetailFirstLodIndex", "MaxDistance");
        var controls = list(originalLod, "RuntimeMeshes");
        var actual = list(lod, "RuntimeMeshes");
        require(actual.size() == EFFECTS.length && actual.size() == controls.size(), "Wrong Acid sac LOD count");
        var override = single(find(list(spawn, "ComponentResources"), "ShaderOverridesComponentResource"), "ShaderOverrides");
        var slots = list(field(override, "ShaderOverrides"), "ShaderTextureOverrides");
        var atlas = field(slots.get(0), "TextureResource");
        var companion = field(slots.get(1), "TextureResource");
        privateRef(atlas);
        privateRef(companion);
        var residentSource = field(residentMesh, "StreamingDataSource");
        require(field(residentSource, "Locator").equals(0L) && field(residentSource, "Length").equals(0),
                "Retail resident mesh unexpectedly has a geometry stream");
        for (int i = 0; i < actual.size(); i++) {
            same(actual.get(i), controls.get(i), "Flags", "Distance");
            var mesh = field(actual.get(i), "Mesh");
            var stock = field(controls.get(i), "Mesh");
            privateRef(mesh);
            require(deref(mesh).getType().name().equals(deref(stock).getType().name()), "Changed Acid belly mesh type");
            same(mesh, stock, "MeshHierarchyInfo", "DrawFlags", "CullInfo", "StaticData");
            same(field(mesh, "StreamingDataSource"), residentSource, "Locator", "Channel", "Offset", "Length");
            if (i < 5) {
                require(id(field(mesh, "Skeleton")).equals("879:0"), "Changed Widemaw skeleton");
                same(mesh, stock, "DeformerType", "PositionBoundsScale", "PositionBoundsOffset");
                for (String skin : List.of("SkinInfo", "SkinnedMeshJointBindings", "SkinnedMeshBoneBoundingBoxes"))
                    privateRef(field(mesh, skin));
                same(field(mesh, "SkinInfo"), field(stock, "SkinInfo"), "Parts", "BlendTargetDeforms");
                var joints = field(mesh, "SkinnedMeshJointBindings");
                var stockJoints = field(stock, "SkinnedMeshJointBindings");
                same(joints, stockJoints, "InverseBindMatrices");
                sameIndices(joints, stockJoints, "JointIndexList");
                var bounds = field(mesh, "SkinnedMeshBoneBoundingBoxes");
                var stockBounds = field(stock, "SkinnedMeshBoneBoundingBoxes");
                same(bounds, stockBounds, "BoneBoundingBoxes", "UsesIndices", "Initialized");
                sameIndices(bounds, stockBounds, "Indices");
            }
            verifyPrimitive(single(mesh, "Primitives"), single(stock, "Primitives"), stockBuffers(stock, graph, storage, read));
            verifyEffect(mesh, stock, i, atlas, companion);
        }
    }
}
