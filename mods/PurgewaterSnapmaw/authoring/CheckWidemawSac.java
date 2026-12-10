import java.util.ArrayList;
import java.util.List;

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

    private static Object sacLoot(Object spawn) {
        var loot = find(list(spawn, "ComponentResources"), "LootComponentResource");
        return list(loot, "LootSlots").stream()
                .filter(slot -> field(slot, "Settings") != null && id(field(slot, "Settings")).equals("3441:4183"))
                .reduce((a, b) -> { throw new IllegalStateException("Duplicate sac loot slot"); }).orElseThrow();
    }

    private static boolean hasDrop(List<?> items, String material) {
        return items.stream().anyMatch(item -> id(field(item, "ItemResource")).equals(material)
                && field(item, "Chance").equals(100f));
    }

    private static void verifyLoot(Object spawn, Object entry, String material) {
        var slot = sacLoot(spawn);
        var item = list(slot, "LootData").getFirst();
        var condition = list(field(slot, "Settings"), "ConditionalSettings").getFirst();
        require(id(condition).equals("3441:6977") && field(condition, "RollChance").equals(1f)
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
        verifyLoot(spawn, entry, "1:163");
        verifyLoot(stockSpawn, stockEntry, "1:173");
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
