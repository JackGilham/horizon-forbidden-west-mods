import java.util.ArrayList;
import java.util.List;

/** Verify the renderers actually reached from the spawn's attacks and animation events. */
class CheckWidemawEffects extends CheckCombat {
    static void verify(Object spawn, Object stock) {
        verifyAnimationCues(spawn, stock);
        var ejector = field(mode(spawn, "mud_spray"), "EjectorResource");
        var program = field(ejector, "EjectGraphProgram");
        var constants = field(program, "ExposedDataResource");
        var effects = list(field(constants, "Parameters"), "DefaultSoftLinkedObjects");
        require(id(ejector).startsWith("78566:") && id(program).startsWith("78566:")
                && id(constants).startsWith("78566:") && effects.size() == 6
                && id(effects.get(0)).equals("3441:201") && id(effects.get(1)).equals("6790:0")
                && id(effects.get(2)).equals("3441:1323") && id(effects.get(4)).equals("3441:816")
                && id(effects.get(5)).equals("3441:328"), "Changed Widemaw ejection branches or facts");
        var cue = effects.get(3);
        var chargeParticles = field(cue, "ParticleResource");
        require(id(cue).startsWith("78566:") && id(chargeParticles).equals("57996:0")
                && CheckMortar.renderedSystems(chargeParticles) == 2 && id(field(cue, "LightResource")).equals("42863:0"),
                "Missing native Acid ejection particles or light");
        for (String weapon : java.util.List.of("mud_spray", "mud_spray_ow")) {
            var shot = projectile(mode(spawn, weapon));
            var parts = list(shot, "EntityComponentResources");
            var trails = parts.stream().filter(part ->
                    deref(part).getType().name().equals("ProjectileTrailComponentResource")).toList();
            var coating = parts.stream().filter(p -> deref(p).getType().name().equals("EffectComponentResource")).toList();
            require(parts.size() == 7 && trails.size() == 1 && coating.size() == 1
                    && id(field(coating.getFirst(), "ParticleResource")).equals("57996:0")
                    && id(find(parts, "StaticModelResource")).equals("3441:6253"), "Wrong mud spray coating or collision model");
            var trail = trails.getFirst();
            var particles = field(trail, "ParticleResource");
            require(id(trail).startsWith("78566:") && id(particles).equals("35139:0")
                    && field(particles, "IsSingleShot").equals(false)
                    && CheckMortar.renderedSystems(particles) == 3
                    && field(trail, "LifeTime").equals(0f) && field(trail, "DestroyOnExplode").equals(true),
                    "Missing the native Acid Bomb flight trail");
            var impact = list(field(shot, "ExplosionResource"), "EntityComponentResources");
            require(impact.size() == 1 && id(field(impact.getFirst(), "ParticleResource")).equals("43461:0")
                    && id(field(impact.getFirst(), "SoundResource")).equals("36242:0")
                    && CheckMortar.renderedSystems(field(impact.getFirst(), "ParticleResource")) > 0,
                    "Expected one visible Acid Bellowback splash");
        }
    }

    private static void verifyAnimationCues(Object spawn, Object stock) {
        var original = CheckWidemawAttacks.walk(list(stock, "ComponentResources"));
        var changed = CheckWidemawAttacks.walk(list(spawn, "ComponentResources"));
        for (String water : List.of("3441:231", "3441:945", "3441:1451", "3441:296",
                                    "3441:1253", "3441:1051", "3441:714", "3441:3842")) {
            require(original.containsKey(water) && !changed.containsKey(water), "Stock water cue still reachable " + water);
        }
        // Match the rock and water sound pair or the dry and overcharged shot
        // in the same retail selector. Start and stop must use one component.
        var pairedBlasts = new ArrayList<String>();
        for (var parent : changed.values()) {
            if (deref(parent).getType().name().equals("EffectComponentResource")) {
                var particles = field(parent, "ParticleResource");
                if (particles != null && id(particles).equals("57996:0"))
                    require(field(parent, "ParticlesLoseOwnershipOnDie").equals(false), "Orphaned continuous Acid emitter");
            }
            if (!deref(parent).getType().name().equals("NodeConstantsResource")) continue;
            var inputs = list(field(parent, "Parameters"), "DefaultSoftLinkedObjects");
            var ids = inputs.stream().map(CheckVariant::id).toList();
            int dry = ids.indexOf("3441:263");
            if (dry >= 0 && ids.contains("3441:304")) {
                var infused = inputs.get(dry + 1);
                require(id(field(infused, "ParticleResource")).equals("57996:0")
                        && id(field(infused, "LightResource")).equals("42863:0"), "Missing Acid on infused mud blast");
                pairedBlasts.add(id(infused));
            }
        }
        require(pairedBlasts.size() == 2 && pairedBlasts.get(0).equals(pairedBlasts.get(1)),
                "Mud blast start and stop must address the same Acid effect");
        for (String physical : List.of("3441:228", "3441:462", "3441:263", "3441:304"))
            require(changed.containsKey(physical), "Lost a dry or overcharged Widemaw cue " + physical);
    }
}
