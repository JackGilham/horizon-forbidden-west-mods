import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;

/** Compare the installed ordinary machine with the rules reached from its packaged variant. */
class CheckAffinities extends CheckVariant {
    static final String ACID = "2:123", FIRE = "2:139", SHOCK = "2:140";
    static final String FROST = "2:150", PLASMA = "2:162", WATER = "2:166";
    static final Map<String, String> ELEMENT_FACTS = Map.of(
            ACID, "9632:6", FIRE, "9632:3", SHOCK, "9632:0", FROST, "9632:4", PLASMA, "9632:7", WATER, "9632:5");

    enum Tier {
        WEAK(1.25f, 1.5f, "9632:2"), VERY_WEAK(1.5f, 2f, "9632:1"),
        RESIST(0.5f, 0.75f, "9632:9"), STRONGLY_RESIST(0.2f, 0.5f, "9632:10");

        final float damage, severity;
        final String fact;
        Tier(float damage, float severity, String fact) {
            this.damage = damage;
            this.severity = severity;
            this.fact = fact;
        }
    }

    record Expected(int level, Map<String, Tier> stock, Map<String, Tier> variant, String original, String replacement) {}

    static Expected expected(String name) {
        return switch (name) {
            case "Shock Grazer" -> new Expected(8,
                    Map.of(SHOCK, Tier.WEAK, ACID, Tier.RESIST), Map.of(ACID, Tier.WEAK, SHOCK, Tier.RESIST),
                    "into biofuel.", "into biofuel. It carries Sparkers on its back.");
            case "Fire Lancehorn" -> new Expected(13,
                    Map.of(FIRE, Tier.VERY_WEAK, FROST, Tier.RESIST), Map.of(FROST, Tier.VERY_WEAK, FIRE, Tier.RESIST),
                    "into useable materials.", "into useable materials. Its rear canisters carry Blaze.");
            case "Acid Widemaw" -> new Expected(15,
                    Map.of(WATER, Tier.VERY_WEAK, ACID, Tier.RESIST, FROST, Tier.RESIST, FIRE, Tier.RESIST, SHOCK, Tier.RESIST, PLASMA, Tier.RESIST),
                    Map.of(WATER, Tier.VERY_WEAK, ACID, Tier.STRONGLY_RESIST, FROST, Tier.RESIST, FIRE, Tier.RESIST, PLASMA, Tier.RESIST),
                    "a variety of dangerous attacks", "a variety of dangerous attacks, including sprays of corrosive mud");
            case "Frost Shell-Walker" -> new Expected(18,
                    Map.of(ACID, Tier.VERY_WEAK, SHOCK, Tier.RESIST, FIRE, Tier.RESIST),
                    Map.of(ACID, Tier.VERY_WEAK, SHOCK, Tier.RESIST, FROST, Tier.RESIST), "firing Shock attacks", "firing Frost attacks");
            case "Shock Ravager" -> new Expected(20,
                    Map.of(ACID, Tier.WEAK, WATER, Tier.VERY_WEAK, SHOCK, Tier.RESIST, FROST, Tier.STRONGLY_RESIST),
                    Map.of(ACID, Tier.WEAK, WATER, Tier.VERY_WEAK, SHOCK, Tier.STRONGLY_RESIST),
                    "melee and ranged attacks", "melee attacks and Shock cannon");
            case "Purgewater Snapmaw" -> new Expected(20,
                    Map.of(FIRE, Tier.WEAK, SHOCK, Tier.WEAK, FROST, Tier.RESIST, WATER, Tier.RESIST),
                    Map.of(FIRE, Tier.WEAK, SHOCK, Tier.WEAK, WATER, Tier.STRONGLY_RESIST),
                    "elemental materials", "Purgewater");
            default -> throw new IllegalArgumentException("Unknown machine " + name);
        };
    }

    static Set<String> ids(Object owner, String array) {
        var rows = list(owner, array);
        var result = new HashSet<String>();
        for (var row : rows) require(result.add(id(row)), "Duplicate " + array + " entry");
        return result;
    }

    static void verifyBody(Object body, Set<String> weak, Set<String> strong) {
        require(field(body, "VulnerableToAllDamage").equals(false) && field(body, "ResistantToAllDamage").equals(false)
                && ids(body, "Vulnerabilities").equals(weak) && ids(body, "Resistances").equals(strong),
                "Wrong incoming elemental display on " + id(body));
    }

    static void verifyRules(String name, Object spawn, Object catalogue, Map<String, Tier> tiers, int level) {
        var components = list(spawn, "ComponentResources");
        var actual = new HashMap<String, Tier>();
        for (var component : components) {
            if (!deref(component).getType().name().equals("DamageModifierComponentResource")
                    || !list(component, "DestructibilityPartTags").isEmpty()) continue;
            var filter = field(component, "DamageTypeFilter");
            var types = list(filter, "DamageTypeResources");
            require(types.size() == 1 && field(filter, "DamageTypeGroup") == null && field(filter, "FilterType").toString().equals("Include"),
                    "Non-elemental body modifier on " + name);
            String element = id(types.getFirst());
            Tier tier = tiers.get(element);
            require(tier != null && actual.put(element, tier) == null && !((boolean)field(component, "MakeInvulnerable"))
                    && field(component, "CoreDamageTakenModifier").equals(-1f) && field(component, "DamageTakenModifier").equals(tier.damage)
                    && field(component, "SeverityModifier").equals(tier.severity) && id(field(component, "Fact")).equals(ELEMENT_FACTS.get(element))
                    && id(field(component, "FactValue")).equals(tier.fact), "Wrong incoming combat modifier on " + name + " " + element);
        }
        require(actual.equals(tiers), "Missing combat modifier on " + name);
        var weak = new HashSet<String>();
        var strong = new HashSet<String>();
        tiers.forEach((element, tier) -> (tier.damage > 1f ? weak : strong).add(element));
        var bodyParts = list(catalogue, "RobotParts").stream()
                .filter(part -> deref(field(part, "PartScannableBase")).getType().name().equals("FocusScannableBody")).toList();
        require(bodyParts.size() == 1, "Expected one Notebook body on " + name);
        var body = field(bodyParts.getFirst(), "PartScannableBase");
        verifyBody(body, weak, strong);
        var focus = find(components, "FocusTargetComponentResource");
        require(id(field(field(focus, "DefaultScannedInfo"), "ScannableBody")).equals(id(body)), "Focus and Notebook disagree on " + name);
        var alternate = list(focus, "ConditionalScannedInfo");
        require(alternate.size() == 1, "Missing conditional scan on " + name);
        var condition = field(alternate.getFirst(), "ConditionResource");
        require(id(field(condition, "BooleanFact")).equals("6790:0") && field(condition, "IsInverted").equals(false),
                "Changed alternate Focus condition on " + name);
        verifyBody(field(alternate.getFirst(), "ScannableBody"), name.equals("Acid Widemaw") ? Set.of() : weak, Set.of());
        require(field(catalogue, "Level").equals(level) && field(find(components, "CharacterDescriptionComponentResource"), "Level").equals(level),
                "Wrong machine or Notebook level on " + name);
    }

    static void verify(String name, Object spawn, Object catalogue, Object stockCatalogue, Object stockSpawn) {
        var test = expected(name);
        verifyRules(name, stockSpawn, stockCatalogue, test.stock(), test.level());
        verifyRules(name, spawn, catalogue, test.variant(), test.level());
        var originalParts = list(stockSpawn, "ComponentResources");
        var privateParts = list(spawn, "ComponentResources");
        require(id(find(originalParts, "InitialFactsComponentResource")).equals(id(find(privateParts, "InitialFactsComponentResource")))
                && list(stockSpawn, "Facts").isEmpty() && list(spawn, "Facts").isEmpty(), "Changed initial machine facts for " + name);
        var tagged = originalParts.stream().filter(ref -> deref(ref).getType().name().equals("DamageModifierComponentResource")
                && !list(ref, "DestructibilityPartTags").isEmpty()).map(CheckVariant::id).toList();
        var retained = privateParts.stream().filter(ref -> deref(ref).getType().name().equals("DamageModifierComponentResource")
                && !list(ref, "DestructibilityPartTags").isEmpty()).map(CheckVariant::id).toList();
        require(tagged.equals(retained), "Changed part-specific damage modifiers for " + name);
        String original = (String)list(field(stockCatalogue, "LocalizedDescription"), "Texts").getFirst();
        var description = list(field(catalogue, "LocalizedDescription"), "Texts");
        String expectedText = original.replace(test.original(), test.replacement());
        require(!original.equals(expectedText) && description.size() == 26 && description.stream().allMatch(expectedText::equals),
                "Variant description deviates from its ordinary Notebook entry for " + name);
    }
}
