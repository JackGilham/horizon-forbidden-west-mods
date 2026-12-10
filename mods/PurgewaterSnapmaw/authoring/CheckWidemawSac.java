import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/** Walk the sac's destruction event, conditional loot slot and both scan paths. */
class CheckWidemawSac extends CheckVariant {
    private static Object program(Object spawn) {
        return list(spawn, "ComponentResources").stream()
                .filter(c -> deref(c).getType().name().equals("NodeGraphComponentResource"))
                .map(c -> field(c, "GraphProgramResource"))
                .filter(p -> p != null && ((Number)field(p, "StorageHash")).longValue() == 18335861)
                .reduce((a, b) -> { throw new IllegalStateException("Duplicate sac event"); }).orElseThrow();
    }

    private static List<?> inputs(Object program) {
        return list(field(field(program, "ExposedDataResource"), "Parameters"), "DefaultSoftLinkedObjects");
    }

    private static List<?> lootSlots(Object spawn) {
        var loot = find(list(spawn, "ComponentResources"), "LootComponentResource");
        return list(loot, "LootSlots");
    }

    private static boolean hasDrop(List<?> items, String material) {
        return items.stream().anyMatch(item -> id(field(item, "ItemResource")).equals(material)
                && field(item, "Chance").equals(100f));
    }

    private static void collectItems(Object data, Set<String> items) {
        switch (deref(data).getType().name()) {
            case "LootData" -> list(data, "LootItems").forEach(child -> collectItems(child, items));
            case "LootItem" -> items.add(id(field(data, "InventoryItemResource")));
            default -> throw new IllegalStateException("Unexpected Widemaw loot data at " + id(data));
        }
    }

    private static List<?> roll(Object data, float weight, int count, boolean unique, int childCount) {
        var children = list(data, "LootItems");
        require(field(data, "Probability").equals(weight) && ((Number)field(data, "RollCount")).intValue() == count
                && field(data, "ItemsShouldBeUnique").equals(unique) && field(data, "DataSettings") == null
                && children.size() == childCount, "Widemaw body roll changed at " + id(data));
        return children;
    }

    private static void verifyLoot(List<?> slots, Object entry, String material, String otherMaterial) {
        require(slots.size() == 24, "Unexpected Widemaw loot slot count");
        for (int i = 0; i < slots.size(); i++) {
            var items = new HashSet<String>();
            list(slots.get(i), "LootData").forEach(data -> collectItems(data, items));
            require(!items.contains(otherMaterial) && items.contains(material) == (i == 1 || i == 7),
                    "Unexpected crafting fluid in Widemaw loot slot " + i);
        }
        var body = slots.get(1);
        require(field(body, "Settings") == null && Boolean.FALSE.equals(field(body, "ExcludeFromBodyLoot"))
                && list(body, "LootData").size() == 1, "Expected an unconditional body fluid roll");
        var root = roll(list(body, "LootData").getFirst(), 1f, 1, true, 1);
        var branches = roll(root.getFirst(), 1f, 1, true, 2);
        var one = roll(branches.get(0), 80f, 1, false, 1).getFirst();
        var two = roll(branches.get(1), 20f, 2, false, 1).getFirst();
        require(id(one).equals(id(two)) && id(field(one, "InventoryItemResource")).equals(material)
                && ((Number)field(one, "Amount")).intValue() == 1 && field(one, "Probability").equals(1f)
                && field(one, "DataSettings") == null, "Wrong body material or quantity");
        var slot = slots.get(7);
        var item = list(slot, "LootData").getFirst();
        var settings = field(slot, "Settings");
        var condition = list(settings, "ConditionalSettings").getFirst();
        require(id(settings).equals("3441:4183") && field(settings, "DefaultRollChance").equals(0f)
                && id(condition).equals("3441:6977") && field(condition, "RollChance").equals(1f)
                && ((Number)field(item, "Amount")).intValue() == 3
                && id(field(item, "InventoryItemResource")).equals(material), "Incorrect intact belly-sac loot");
        var table = list(entry, "LootItemsPerDestructibilityTagMap").stream()
                .filter(row -> uuidField(row, "Key").equals("fe72f728e983451f8e25f55d9692f23c"))
                .findFirst().orElseThrow();
        require(hasDrop(list(table, "Value"), material) && hasDrop(list(entry, "LootItemsForBody"), material),
                "Notebook sac and body yields do not match gameplay");
    }

    static void verify(Object spawn, Object entry, Object stockSpawn, Object stockEntry) {
        var modified = program(spawn);
        var stock = program(stockSpawn);
        require(id(stock).equals("3441:3334") && !id(stock).equals(id(modified))
                && referenceIds(modified, "RequiredVirtualTypes").equals(referenceIds(stock, "RequiredVirtualTypes")),
                "Wrong Widemaw part-destruction program");
        var variantInputs = inputs(modified);
        var stockInputs = inputs(stock);
        require(variantInputs.size() == 17 && stockInputs.size() == 17
                && id(stockInputs.get(10)).equals("3441:1055") && id(stockInputs.get(11)).equals("42986:0")
                && id(variantInputs.get(11)).equals("1:910"), "Incorrect sac owner status");
        for (int i = 0; i < stockInputs.size(); i++) {
            if (i != 10 && i != 11) require(id(stockInputs.get(i)).equals(id(variantInputs.get(i))),
                    "Non-elemental belly-sac input changed at " + i);
        }
        var blast = variantInputs.get(10);
        var damage = list(blast, "DamageSettings");
        require(id(field(damage.getFirst(), "DamageTypeResource")).equals("2:123")
                && id(field(list(stockInputs.get(10), "DamageSettings").getFirst(), "DamageTypeResource")).equals("2:166")
                && field(damage.getFirst(), "DamageAmount").equals(100f) && id(damage.get(1)).equals("27297:0")
                && id(field(blast, "TargetingSettings")).equals("3441:2073"), "Wrong Widemaw sac blast");
        var fx = find(list(blast, "EntityComponentResources"), "EffectComponentResource");
        require(id(field(fx, "ParticleResource")).equals("43461:0") && id(field(fx, "SoundResource")).equals("36242:0"),
                "Missing native Acid impact");
        var slots = lootSlots(spawn);
        var stockSlots = lootSlots(stockSpawn);
        verifyLoot(slots, entry, "1:163", "1:173");
        verifyLoot(stockSlots, stockEntry, "1:173", "1:163");
        for (int i = 0; i < slots.size(); i++) {
            require(id(slots.get(i)).equals(id(stockSlots.get(i))) == (i != 1 && i != 7),
                    "Unexpected Widemaw loot slot replacement at " + i);
        }
        var part = CheckCombat.partCopy(entry, "Acid Sac", "1:13506", "Metalbite");
        var scannable = field(part, "PartScannableBase");
        require(id(field(scannable, "LocalizerResource")).equals(id(field(part, "Name")))
                && Boolean.TRUE.equals(field(scannable, "IsExploding"))
                && Boolean.TRUE.equals(field(scannable, "ValueableResourcesWhileIntact")), "Wrong sac scan behavior");
        var focus = find(list(spawn, "ComponentResources"), "FocusTargetComponentResource");
        var scans = new ArrayList<Object>(list(focus, "ConditionalScannedInfo"));
        scans.add(field(focus, "DefaultScannedInfo"));
        for (var scan : scans) {
            var objects = list(scan, "ScannableCategories").stream().flatMap(c -> list(c, "ScannableObject").stream())
                    .map(CheckVariant::id).toList();
            require(objects.contains(id(scannable)) && !objects.contains("1:9503"), "Focus still labels the Purgewater Sac");
        }
    }
}
