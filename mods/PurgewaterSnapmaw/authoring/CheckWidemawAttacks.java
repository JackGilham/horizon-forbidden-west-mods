import java.util.ArrayDeque;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import sh.adelessfox.odradek.game.decima.ObjectWithIdHolder;
import sh.adelessfox.odradek.rtti.data.TypedObject;

/** Walk the shipped attack links, including named object constants selected during combat. */
final class CheckWidemawAttacks extends CheckVariant {
    private static final Set<String> TYPES = Set.of(
            "RangedWeaponModeResource", "MeleeWeaponModeResource", "MeleeWeaponModeDamageEvent",
            "MagazineResource", "EntityProjectileAmmoResource", "ThrowableResource", "ExplosionResource",
            "NodeConstantsResource", "GraphProgramResource", "NodeGraphComponentResource", "ExecuteNodeGraphAction",
            "EntityResource", "EntityComponentSetResource", "OverrideGraphProgramResource", "NodeGraphObjectVariableOverride",
            "DamageSettings", "DamageClampSettings", "DamageAreaResource", "DamageAreaHelperResource", "DamageAreaComponentResource",
            "MeleeDamageComponentResource", "MeleeDamageShapeResource", "GraphControlAttackEventComponentResource",
            "GrabbedEntityComponentResource", "FiringSequenceGraphEvent", "AnimatedFiringSequenceStage", "AnimatedFiringSequenceResource",
            "EffectComponentResource");

    private static void links(Object value, ArrayDeque<Object> output) {
        if (value instanceof ObjectWithIdHolder<?>) output.add(value);
        else if (value instanceof List<?> items) items.forEach(item -> links(item, output));
        else if (value instanceof TypedObject object)
            for (var attr : object.getType().serializedAttrs()) links(object.getType().get(attr, object), output);
    }

    static Map<String, Object> walk(List<?> roots) {
        var found = new HashMap<String, Object>();
        var queue = new ArrayDeque<Object>(roots);
        while (!queue.isEmpty()) {
            Object next = queue.remove();
            String key = id(next);
            if (!key.startsWith("3441:") && !key.startsWith("78566:")) continue;
            if (found.containsKey(key)) continue;
            var object = deref(next);
            if (!TYPES.contains(object.getType().name())) continue;
            found.put(key, next);
            links(object, queue);
        }
        return found;
    }

    static void verify(Object spawn, Object stock) {
        Object mode = CheckCombat.mode(spawn, "mud_spray");
        var spray = walk(List.of(mode));
        var ammo = spray.values().stream().filter(r -> deref(r).getType().name().equals("EntityProjectileAmmoResource")).toList();
        require(ammo.size() == 2 && ammo.stream().allMatch(r -> id(r).startsWith("78566:"))
                && ammo.stream().map(r -> id(field(r, "ProjectileResource"))).collect(java.util.stream.Collectors.toSet())
                        .equals(Set.of(id(CheckCombat.projectile(mode)), "3441:6525")),
                "Mud spray selector lost the Acid shot or its physical fallback");
        var stockAttacks = walk(list(stock, "ComponentResources"));
        var attacks = walk(list(spawn, "ComponentResources"));
        for (String type : List.of("DamageSettings", "DamageClampSettings")) {
            int water = 0, acid = 0;
            for (var entry : stockAttacks.values()) {
                if (!deref(entry).getType().name().equals(type)) continue;
                var direct = new ArrayDeque<Object>();
                links(deref(entry), direct);
                if (direct.stream().anyMatch(r -> id(r).equals("2:166"))) water++;
            }
            for (var entry : attacks.values()) {
                if (!deref(entry).getType().name().equals(type)) continue;
                var direct = new ArrayDeque<Object>();
                links(deref(entry), direct);
                require(direct.stream().noneMatch(r -> id(r).equals("2:166")),
                        "Purgewater remains on outgoing Widemaw " + type + " " + id(entry));
                if (id(entry).startsWith("78566:") && direct.stream().anyMatch(r -> id(r).equals("2:123"))) acid++;
            }
            require(water >= 8 && acid >= 8, "Missing Widemaw attack comparison for " + type);
        }
        for (var weapon : List.of("mud_spray", "mud_spray_ow", "vacuum_ball")) {
            var branch = walk(List.of(CheckCombat.mode(spawn, weapon)));
            require(branch.values().stream().anyMatch(r -> deref(r).getType().name().equals("DamageSettings")
                    && id(field(r, "DamageTypeResource")).equals("2:123")), "No Acid damage in " + weapon);
        }
    }
}
