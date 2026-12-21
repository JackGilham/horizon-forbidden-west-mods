import java.io.PrintWriter;
import java.nio.file.Path;
import java.util.*;
import java.util.stream.Collectors;
import sh.adelessfox.odradek.game.hfw.storage.StreamingObjectReader;
import sh.adelessfox.odradek.rtti.factory.TypeFactory;
import sh.adelessfox.odradek.game.decima.*;
import sh.adelessfox.odradek.game.hfw.rtti.HFW;
import sh.adelessfox.odradek.rtti.data.TypedObject;

/** Export the game's item costs, including alternate recipes and merchant services. */
public class ReadMaterials extends ReadMachineSetups {
    private static final Set<String> TYPES = Set.of("CraftableItemSettings", "CraftableItemComponentResource",
            "ItemUpgradeDefinition", "WeaponUpgradeDefinition", "MerchantServiceTradingDefinition", "TradableItemSettings",
            "TradableItemComponentResource", "InventoryItemResource", "TransactionItemRequirement",
            "TransactionTagRequirement");
    private final Map<Integer, Integer> starts = new HashMap<>();
    private StreamingGraph graph;
    private HFW.StreamingGraphResource image;
    private PrintWriter out;

    @Override
    void scan(StreamingGraph source, Object handle, TypeFactory factory, PrintWriter output) throws Exception {
        var reader = StreamingObjectReader.class.getConstructor(handle.getClass(), StreamingGraph.class, TypeFactory.class)
                .newInstance(handle, source, factory);
        graph = source;
        out = output;
        image = (HFW.StreamingGraphResource)graph.resource();
        for (var group : image.groups()) starts.put(group.groupID(), group.rootStart());
        for (var group : graph.groups()) {
            if (group.types().stream().noneMatch(t -> TYPES.contains(t.name()))) continue;
            var values = reader.readGroup(group.id(), true).objects();
            for (int i = 0; i < values.size(); ++i) read(new ObjectId(group.id(), i), values.get(i));
        }
    }

    private static TypedObject object(Object value) {
        return (TypedObject)(value instanceof ObjectWithIdHolder<?> ref ? ref.get() : value);
    }
    private static Object valueOf(Object value, String name) {
        return ReadMachineSetups.field(object(value), name);
    }
    private static String objectUuid(Object value) {
        return ReadMachineSetups.uuid((TypedObject)valueOf(value, "ObjectUUID"));
    }
    private static String text(Object ref) {
        if (ref == null) return "";
        var texts = (List<?>)valueOf(ref, "Texts");
        return texts.isEmpty() ? "" : texts.getFirst().toString().replaceAll("[\\t\\r\\n]", " ");
    }
    private String root(ObjectId id) {
        var group = graph.group(id.groupId());
        int index = group.roots().indexOf(id.objectIndex());
        return index < 0 ? "-" : ReadMachineSetups.uuid(image.rootUUIDs().get(starts.get(group.id()) + index));
    }
    private void row(Object... fields) {
        out.println(Arrays.stream(fields).map(String::valueOf).collect(Collectors.joining("\t")));
    }
    private void requirements(String source, Object container) {
        if (container == null) return;
        for (Object ref : (List<?>)valueOf(container, "Requirements")) {
            var cost = object(ref);
            String type = cost.getType().name();
            Object item = switch (type) {
                case "TransactionItemRequirement" -> valueOf(cost, "InventoryItemResource");
                case "TransactionTagRequirement" -> valueOf(cost, "Tag");
                default -> throw new IllegalStateException("Unexpected cost " + type);
            };
            row("C", source, type, objectUuid(cost), objectUuid(item), valueOf(cost, "Amount"));
        }
    }
    private void read(ObjectId id, TypedObject value) {
        String type = value.getType().name();
        switch (type) {
            case "InventoryItemResource" -> {
                var tags = ((List<?>)valueOf(value, "InventoryItemTags")).stream()
                        .map(ReadMaterials::objectUuid).collect(Collectors.joining(","));
                Object entity = valueOf(value, "EntityResourceStreamingRef");
                row("I", id, objectUuid(value), root(id), entity == null ? "-" : root(ReadMachineSetups.id(entity)),
                        valueOf(value, "Category"), valueOf(value, "IsStackable"), valueOf(value, "Quest") != null,
                        tags, text(valueOf(value, "ItemName")), text(valueOf(value, "ItemShortName")));
            }
            case "TransactionItemRequirement", "TransactionTagRequirement" -> row("R", objectUuid(value));
            case "ItemUpgradeDefinition", "WeaponUpgradeDefinition", "MerchantServiceTradingDefinition" ->
                    requirements(type, valueOf(value, "Requirements"));
            case "CraftableItemSettings", "CraftableItemComponentResource",
                 "TradableItemSettings", "TradableItemComponentResource" -> {
                String key = type.startsWith("Craft") ? "Ingredients" : "Requirements";
                requirements(type, valueOf(value, key));
                requirements(type, valueOf(value, "Default" + key));
                for (var variant : (List<?>)valueOf(value, "Conditional" + key))
                    requirements(type, valueOf(variant, "TransactionRequirements"));
            }
        }
    }
    public static void main(String[] args) throws Exception {
        new ReadMaterials().extract(Path.of(args[0]), null, Path.of(args[1]));
    }
}
