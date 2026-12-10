import java.util.ArrayDeque;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import sh.adelessfox.odradek.game.decima.ObjectWithIdHolder;
import sh.adelessfox.odradek.rtti.data.TypedObject;

/** Follow the packaged loadout to the active element, detachable model and collectable item. */
public class CheckCanisters extends CheckVariant {
    private record Expected(int count, String item, String mesh, String focus, String scannable,
                            String nameText, String description, String damage, String tag) {}

    private static final Map<String, Expected> CASES = Map.of(
            "Shock Grazer", new Expected(4, "1:78", "10036:0", "16393:0", "1:3940", "1:2579",
                    "1:3941", "2:140", "0a04c415e13045db9da2d1f859bf86d1"),
            "Fire Lancehorn", new Expected(2, "1:165", "13324:0", "22008:0", "1:4399", "1:2587",
                    "1:3946", "2:139", "10b68bcb58624e8a81636f575d8ddf7f"));

    private static void enqueue(Object value, String prefix, ArrayDeque<Object> next) {
        if (value instanceof ObjectWithIdHolder<?> ref) {
            if (id(ref).startsWith(prefix)) next.add(ref);
        } else if (value instanceof List<?> items) {
            for (Object item : items) enqueue(item, prefix, next);
        } else if (value instanceof TypedObject object) {
            for (var attribute : object.getType().serializedAttrs()) {
                enqueue(object.getType().get(attribute, object), prefix, next);
            }
        }
    }

    private static List<Object> reachable(Object spawn) {
        String prefix = id(spawn).split(":", 2)[0] + ":";
        var next = new ArrayDeque<Object>();
        var seen = new HashMap<String, Object>();
        next.add(spawn);
        while (!next.isEmpty()) {
            Object ref = next.removeFirst();
            if (seen.putIfAbsent(id(ref), ref) == null) enqueue(deref(ref), prefix, next);
        }
        return List.copyOf(seen.values());
    }

    private static List<Object> all(List<?> refs, String type) {
        return refs.stream().filter(x -> deref(x).getType().name().equals(type)).map(x -> (Object)x).toList();
    }

    private static boolean containsRef(List<?> refs, Object target) {
        return refs.stream().anyMatch(ref -> id(ref).equals(id(target)));
    }

    private static void checkFuses(List<Object> reachable, Object part, boolean shock) {
        for (String graph : List.of("396:12", "396:16")) {
            List<Object> programs = all(reachable, "OverrideGraphProgramResource").stream()
                    .filter(p -> id(field(p, "GraphProgramResource")).equals(graph))
                    .filter(p -> all(list(p, "VariableOverrides"), "NodeGraphObjectVariableOverride").stream()
                            .anyMatch(input -> id(field(input, "Object")).equals(id(part)))).toList();
            require(programs.size() == 1, "Missing or duplicate canister fuse " + graph + " on " + id(part));
            var program = field(programs.getFirst(), "GraphProgramResource");
            if (graph.equals("396:16")) {
                var state = field(part, "InitialState");
                require(list(state, "HitReactions").stream().anyMatch(hit -> {
                    var override = field(hit, "HitOverrideProgram");
                    return override != null && id(override).equals(id(programs.getFirst()))
                            && id(field(hit, "ReactOnDamageTypeGroup")).equals("3474:0");
                }), "The matching part's hit reaction does not drive its fuse");
                // These slots are paired by the compiled 1.5.80.0 canister hit evaluator.
                // Its tag and incoming damage checks select the element sent to MsgStartFuse.
                var inputs = list(field(field(program, "ExposedDataResource"), "Parameters"), "DefaultSoftLinkedObjects");
                require(id(inputs.get(shock ? 1 : 11)).equals(shock ? "396:37" : "396:35")
                        && id(inputs.get(shock ? 14 : 7)).equals(shock ? "2:407" : "2:406")
                        && field(inputs.get(shock ? 18 : 16), "Name").equals(shock ? "Shock" : "Fire"),
                        "Wrong matching-arrow canister trigger");
            } else {
                require(list(program, "EventFunctionIndexMap").stream().anyMatch(row -> {
                    Object virtual = field(field(row, "EventRTTI"), "VirtualResource");
                    return virtual != null && id(virtual).equals("32527:0");
                }), "Missing native MsgStartFuse receiver");
            }
        }
    }

    public static void verify(String name, Object spawn, Object catalogue) {
        var expected = CASES.get(name);
        require(expected != null, "Unknown canister verification case " + name);
        var privateRefs = reachable(spawn);
        var components = list(spawn, "ComponentResources");
        var destruct = find(components, "DestructibilityResource");
        var notebook = list(catalogue, "RobotParts").stream()
                .filter(part -> id(field(part, "PartScannableBase")).equals(expected.scannable())).findFirst().orElseThrow();
        var scanPart = field(notebook, "PartScannableBase");
        require(id(field(notebook, "Name")).equals(expected.nameText())
                && id(field(notebook, "Description")).equals(expected.description())
                && id(field(scanPart, "ChainReactionDamageType")).equals(expected.damage()), "Incorrect Notebook canister");
        var tag = field(scanPart, "DestructibilityPartTag");
        var slots = list(destruct, "ConvertedParts").stream()
                .filter(part -> list(part, "DestructibilityPartTags").contains(tag)).toList();
        require(slots.size() == expected.count() && list(destruct, "PartMeshResources").stream()
                .anyMatch(mesh -> id(mesh).equals(expected.mesh())), "Missing active canister slots or mesh");
        for (var part : slots) {
            var model = field(field(part, "InitialState"), "ModelPartResource");
            require(id(field(model, "MeshResource")).equals(expected.mesh())
                    && field(model, "PhysicsResource") != null && field(part, "AttachToJointID") != null,
                    "Missing attached native canister mesh, collision or mounting joint");
            checkFuses(privateRefs, part, name.equals("Shock Grazer"));
        }
        // The hit system looks up both the part and its tear reaction through inline UUID maps.
        var hit = find(components, "HitReactionComponentResource");
        var hitParts = field(hit, "PartsContainer");
        for (var part : slots) {
            var reaction = list(hitParts, "ConvertedParts").stream()
                    .filter(row -> containsRef(list(row, "ConvertedParts"), part)).findFirst().orElseThrow();
            require(list(hitParts, "DestructToReactionPart").stream().anyMatch(row ->
                    field(row, "Key").equals(field(part, "ObjectUUID"))
                    && field(row, "Value").equals(field(reaction, "ObjectUUID"))), "Stale canister reaction lookup");
            require(list(hit, "SeriesPerPart").stream().anyMatch(row -> field(row, "Key").equals(field(reaction, "ObjectUUID"))),
                    "Stale canister series lookup");
        }
        var series = all(privateRefs, "HitReactionSeriesResource");
        require(series.size() == expected.count() && series.stream().allMatch(s ->
                list(hit, "KnownSeriesUUIDs").contains(field(s, "ObjectUUID")) && list(hit, "SeriesPerPart").stream()
                        .anyMatch(row -> list(row, "Value").contains(field(s, "ObjectUUID")))), "Stale tear-series UUID");

        var loose = all(privateRefs, "EntityResource");
        require(loose.size() == expected.count(), "Wrong detached canister count");
        for (var entity : loose) {
            var parts = list(entity, "EntityComponentResources");
            var model = find(parts, "StaticModelResource");
            require(list(model, "ModelPartResources").stream()
                    .anyMatch(part -> id(field(part, "MeshResource")).equals(expected.mesh())), "Wrong detached canister mesh");
            require(id(find(parts, "FocusTargetComponentResource")).equals(expected.focus())
                    && list(find(parts, "DestructibilityResource"), "ConvertedParts").stream()
                    .anyMatch(part -> list(part, "DestructibilityPartTags").contains(tag)), "Wrong detached Focus or fuse tag");
        }
        var pickups = all(privateRefs, "PickUpComponentResource");
        require(pickups.size() == expected.count() && pickups.stream().allMatch(pickup ->
                id(field(pickup, "InventoryItemResource")).equals(expected.item()) && field(pickup, "Amount").equals(1)),
                "Wrong detached canister collection");
        var loot = all(privateRefs, "LootItem");
        require(loot.size() == 1 && id(field(loot.getFirst(), "InventoryItemResource")).equals(expected.item()),
                "Wrong canister loot item");
        var carrying = list(find(components, "LootComponentResource"), "LootSlots").stream().filter(slot ->
                containsRef(list(slot, "LootData"), loot.getFirst())).toList();
        require(carrying.size() == expected.count(), "Wrong number of machine loot slots");
        var table = list(catalogue, "LootItemsPerDestructibilityTagMap").stream()
                .filter(row -> uuidField(row, "Key").equals(expected.tag())).findFirst().orElseThrow();
        require(list(table, "Value").size() == 1 && id(field(list(table, "Value").getFirst(), "ItemResource")).equals(expected.item()),
                "Wrong Notebook component loot");
    }
}
