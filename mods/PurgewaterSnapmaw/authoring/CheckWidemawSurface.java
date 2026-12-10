import java.util.HashSet;
import java.util.List;
import java.util.Set;

/** Verify the packaged fluid override and the scope of its semantic on the live model's part definitions. */
class CheckWidemawSurface extends CheckVariant {
    private static final int FLUID_COLOR = 0x25b6a73a;
    private static final List<Integer> WATER = List.of(0x3e0a3d71, 0x3e8a3d71, 0x3f0a3d71, 0x3f0a3d71);
    private static final List<Integer> ACID = List.of(0x3e958106, 0x3f2f9db2, 0x3dac0831, 0x3dac0831);

    private static void color(Object binding, int name, List<Integer> expected) {
        require(field(binding, "BindingNameHash").equals(name) && field(binding, "VariableIDHash").equals(FLUID_COLOR)
                && field(binding, "VariableType").toString().equals("Float3"), "Wrong Widemaw fluid color binding");
        for (int i = 0; i < expected.size(); i++)
            require(field(binding, "VariableData" + i).equals(expected.get(i)), "Wrong Widemaw fluid color channel");
    }

    static void verify(Object spawn, Object stockSpawn) {
        var stock = list(stockSpawn, "ComponentResources");
        require(stock.stream().noneMatch(c -> deref(c).getType().name().equals("ShaderOverridesComponentResource")),
                "Standard Widemaw acquired a shader override");
        var components = list(spawn, "ComponentResources").stream()
                .filter(c -> deref(c).getType().name().equals("ShaderOverridesComponentResource")).toList();
        require(components.size() == 1 && id(components.getFirst()).startsWith("78566:"), "Missing private Widemaw shader component");
        var resources = list(components.getFirst(), "ShaderOverrides");
        require(resources.size() == 1 && id(resources.getFirst()).startsWith("78566:"), "Unexpected Widemaw shader overrides");
        var override = field(resources.getFirst(), "ShaderOverrides");
        var inputs = list(override, "ShaderVariableOverrides");
        require(field(override, "PrimitiveIndex").equals(-1) && list(override, "ShaderTextureOverrides").isEmpty()
                && inputs.size() == 1, "Unexpected Widemaw shader selector or textures");
        color(inputs.getFirst(), FLUID_COLOR, ACID);

        var destruction = find(list(spawn, "ComponentResources"), "DestructibilityResource");
        var visited = new HashSet<String>();
        var matches = new HashSet<String>();
        for (var part : list(destruction, "ConvertedParts")) {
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
                        matches.add(id(effect));
                    }
                }
            }
        }
        require(matches.equals(Set.of("3441:3252", "3441:3410", "3441:6497", "3441:5994", "3441:2707",
                "3441:4537", "3441:6181")), "Missing a native Widemaw belly material");
    }
}
