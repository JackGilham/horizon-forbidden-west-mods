import java.lang.reflect.Method;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import sh.adelessfox.odradek.game.decima.StreamingGraph;

/** Follow the spawn's override, belly LODs and streamed color through the packaged game data. */
class CheckWidemawSurface extends CheckVariant {
    private static final int FLUID_COLOR = 0x25b6a73a;
    private static final List<Integer> WATER = List.of(0x3e0a3d71, 0x3e8a3d71, 0x3f0a3d71, 0x3f0a3d71);
    private static final List<Integer> ACID = List.of(0x3e958106, 0x3f2f9db2, 0x3dac0831, 0x3dac0831);
    private static final int COLOR_SLOT = 0x3f34c2e6;
    private static final int COMPANION_SLOT = 0x2c1af9bf;
    private static final int NORMAL_SLOT = 0x6412e7d6;
    private static final String COLOR_HASH = "bfc3ad9f7c1a5c9988662eaf6ab695af";
    private static final int[] MIP_CHECKSUMS = {
            0xad6fbfa7, 0xed3ea8bf, 0x10304375, 0x9fca13f9, 0xe28b8726, 0x95c03639,
            0x3b4e6c59, 0x41cf9518, 0x8b1c6597, 0xb824427a, 0x60233af4, 0xe0222409
    };

    private static void color(Object binding, int name, List<Integer> expected) {
        require(field(binding, "BindingNameHash").equals(name) && field(binding, "VariableIDHash").equals(FLUID_COLOR)
                && field(binding, "VariableType").toString().equals("Float3"), "Wrong Widemaw fluid color binding");
        for (int i = 0; i < expected.size(); i++)
            require(field(binding, "VariableData" + i).equals(expected.get(i)), "Wrong Widemaw fluid color channel");
    }

    private static Object texture(Object row, int slot, int swizzle, int packed) {
        require(field(row, "BindingNameHash").equals(slot) && field(row, "BindingSwizzleNameHash").equals(swizzle)
                && field(row, "SamplerNameHash").equals(0) && field(row, "PackedData").equals(packed),
                "Wrong Widemaw texture binding " + Integer.toHexString(slot));
        return field(row, "TextureResource");
    }

    private static Object override(Object spawn, boolean apex) {
        var parts = list(spawn, "ComponentResources");
        var shaders = parts.stream().filter(c -> deref(c).getType().name().equals("ShaderOverridesComponentResource")).toList();
        require(shaders.size() == 1, "Expected one Widemaw shader component");
        var component = shaders.getFirst();
        var destruction = find(parts, "DestructibilityResource");
        require(parts.indexOf(component) == parts.indexOf(destruction) + 1, "Wrong Widemaw shader component order");
        var rows = list(component, "ShaderOverrides");
        require(rows.size() == 1 && (apex ? id(component).equals("19567:0") && id(rows.getFirst()).equals("19567:24")
                : id(component).startsWith("78566:") && id(rows.getFirst()).startsWith("78566:")),
                "Unexpected Widemaw shader override owner");
        return field(rows.getFirst(), "ShaderOverrides");
    }

    static void verify(Object spawn, Object stockSpawn, Object apexSpawn, Object stockSet, StreamingGraph graph,
                       Object storage, Method read, String privatePath) throws Exception {
        var stock = list(stockSpawn, "ComponentResources");
        require(stock.stream().noneMatch(c -> deref(c).getType().name().equals("ShaderOverridesComponentResource")),
                "Standard Widemaw acquired a shader override");
        var apex = list(override(apexSpawn, true), "ShaderTextureOverrides");
        require(apex.size() == 12 && id(texture(apex.get(4), COLOR_SLOT, 0x13b12c32, 966)).equals("19567:7")
                && id(texture(apex.get(5), COMPANION_SLOT, 0x07df1229, 961)).equals("19567:9"),
                "Apex Widemaw lost its retail belly bindings");
        var settings = override(spawn, false);
        var slots = list(settings, "ShaderTextureOverrides");
        var inputs = list(settings, "ShaderVariableOverrides");
        require(field(settings, "PrimitiveIndex").equals(-1) && slots.size() == 2 && inputs.size() == 1,
                "Unexpected Acid Widemaw shader selector or textures");
        color(inputs.getFirst(), FLUID_COLOR, ACID);
        var set = texture(slots.get(0), COLOR_SLOT, 0x13b12c32, 966);
        var companion = texture(slots.get(1), COMPANION_SLOT, 0x07df1229, 961);
        var entries = list(set, "Entries");
        var originals = list(stockSet, "Entries");
        require(id(set).startsWith("78566:") && id(companion).startsWith("78566:") && entries.size() == 2 && originals.size() == 2
                && id(field(entries.get(1), "Texture")).equals(id(companion))
                && !id(field(entries.get(0), "Texture")).equals(id(companion))
                && id(field(originals.get(0), "Texture")).equals("3441:4722") && id(field(originals.get(1), "Texture")).equals("3441:181")
                && id(field(set, "Preset")).equals(id(field(stockSet, "Preset"))), "Wrong Widemaw texture set");
        require(graph.group(78566).locators().size() == 1 && graph.group(78566).locators().getFirst().offset() == 262144,
                "Expected one texture stream in the private Widemaw group");
        require(field(field(set, "StreamingDataSource"), "Channel").equals(field(field(stockSet, "StreamingDataSource"), "Channel")),
                "Changed Widemaw texture channel");
        var original = CheckSacSurface.readAtlasStream(stockSet, graph, storage, read, "cache:package/package.40.13.core.stream", 3441);
        var painted = CheckSacSurface.readAtlasStream(set, graph, storage, read, privatePath, 78566);
        for (int i = 0; i < 2; i++) {
            for (String name : List.of("PackingInfo", "TextureType", "ColorSpace", "CompressMethod", "CreateMipMaps"))
                require(field(entries.get(i), name).equals(field(originals.get(i), name)), "Changed Widemaw texture entry " + name);
            CheckSacSurface.checkPlane(field(entries.get(i), "Texture"), field(originals.get(i), "Texture"),
                    id(set), "3441:179", i == 0 ? MIP_CHECKSUMS : null, i == 0 ? COLOR_HASH : null, painted, original);
        }
        require(id(find(stock, "DestructibilityResource")).equals(id(find(list(spawn, "ComponentResources"), "DestructibilityResource"))),
                "Changed stock Widemaw destructible geometry");
        checkMaterials(spawn);
    }

    private static void checkMaterials(Object spawn) {
        var destruction = find(list(spawn, "ComponentResources"), "DestructibilityResource");
        var visited = new HashSet<String>();
        var matches = new HashSet<String>();
        var parts = list(destruction, "ConvertedParts");
        var sac = parts.stream().filter(p -> id(p).equals("24314:120")).findFirst().orElseThrow();
        var states = list(sac, "AllAvailableStates");
        require(id(field(sac, "InitialState")).equals("24314:1020") && states.size() == 2 && states.stream().allMatch(s ->
                id(field(field(s, "ModelPartResource"), "MeshResource")).equals("3441:123")), "Changed intact or damaged belly geometry");
        for (var part : parts) {
            for (var state : list(part, "AllAvailableStates")) {
                var model = field(state, "ModelPartResource");
                var lod = model == null ? null : field(model, "MeshResource");
                if (lod == null || !visited.add(id(lod))) continue;
                for (var row : list(lod, "RuntimeMeshes")) {
                    var mesh = field(row, "Mesh");
                    for (var group : list(mesh, "ShadingGroups")) {
                        var effect = field(group, "RenderEffect");
                        var bindings = list(effect, "TechniqueSets").stream().flatMap(s -> list(s, "RenderTechniques").stream())
                                .flatMap(t -> list(t, "VariableBindings").stream()).filter(v -> field(v, "VariableIDHash").equals(FLUID_COLOR)).toList();
                        if (bindings.isEmpty()) continue;
                        require(id(lod).equals("3441:123") && id(mesh).startsWith("3441:"), "Acid color reaches another Widemaw part");
                        bindings.forEach(v -> color(v, 0x249f1e74, WATER));
                        var found = new HashSet<Integer>();
                        var textures = list(effect, "TechniqueSets").stream().flatMap(s -> list(s, "RenderTechniques").stream())
                                .flatMap(t -> list(t, "TextureBindings").stream()).toList();
                        for (var binding : textures) {
                            int slot = (int)field(binding, "BindingNameHash");
                            switch (slot) {
                                case COLOR_SLOT -> require(id(texture(binding, slot, 0x13b12c32, 966)).equals("3441:179"), "Wrong belly color");
                                case COMPANION_SLOT -> require(id(texture(binding, slot, 0x07df1229, 961)).equals("3441:181"), "Wrong belly mask");
                                case NORMAL_SLOT -> require(id(texture(binding, slot, 0x654b064f, 961)).equals("3441:182"), "Wrong belly normal");
                                default -> { continue; }
                            }
                            found.add(slot);
                        }
                        require(found.size() == 3, "Missing a stock belly binding on " + id(effect));
                        matches.add(id(effect));
                    }
                }
            }
        }
        require(matches.equals(Set.of("3441:3252", "3441:3410", "3441:6497", "3441:5994", "3441:2707",
                "3441:4537", "3441:6181")), "Missing a native Widemaw belly material");
    }
}
