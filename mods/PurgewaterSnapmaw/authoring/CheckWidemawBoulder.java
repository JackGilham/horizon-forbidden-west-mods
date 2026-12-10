import java.util.List;
import sh.adelessfox.odradek.game.hfw.rtti.HFW;

/** Read the held, ejected and interrupted variants of the retail rock attack. */
final class CheckWidemawBoulder extends CheckCombat {
    static List<?> constants(Object program) {
        return list(field(field(program, "ExposedDataResource"), "Parameters"), "DefaultSoftLinkedObjects");
    }

    static String uuidReference(Object entity) {
        return "<uuid ref to " + ((HFW.GGUUID)field(entity, "ObjectUUID")).toDisplayString() + ">";
    }

    static Object acidFlight(List<?> components) {
        var cue = find(components, "EffectComponentResource");
        var particles = field(cue, "ParticleResource");
        require(id(particles).equals("57996:0") && field(particles, "IsSingleShot").equals(false)
                && CheckMortar.renderedSystems(particles) == 2 && field(cue, "ParticlePreDelay").equals(0f)
                && field(cue, "ParticlesLoseOwnershipOnDie").equals(false), "Rock lost its owned Acid flight effect");
        return cue;
    }

    static void acidImpact(Object blast, float amount, int componentCount, String secondary) {
        var cues = list(blast, "EntityComponentResources");
        var render = cues.stream().filter(c -> field(c, "ParticleResource") != null).toList();
        var sounds = cues.stream().filter(c -> field(c, "SoundResource") != null).toList();
        var damage = list(blast, "DamageSettings");
        require(cues.size() == componentCount && render.size() == 1 && sounds.size() == 1
                && id(field(render.getFirst(), "ParticleResource")).equals("43461:0")
                && id(field(render.getFirst(), "LightResource")).equals("41528:0")
                && id(field(sounds.getFirst(), "SoundResource")).equals("36242:0")
                && damage.size() == (secondary == null ? 1 : 2) && field(damage.getFirst(), "DamageAmount").equals(amount)
                && id(field(damage.getFirst(), "DamageTypeResource")).equals("2:123")
                && (secondary == null || id(damage.get(1)).equals(secondary)),
                "Wrong Acid rock splash, light, sound or damage");
    }

    static void verify(Object spawn) {
        var weapon = mode(spawn, "vacuum_ball");
        var ball = projectile(weapon);
        var stages = list(field(weapon, "AnimatedFiringSequence"), "AllStages");
        var start = field(list(stages.getFirst(), "Events").getFirst(), "StartGraphProgram");
        var end = field(list(stages.getLast(), "Events").getLast(), "StartGraphProgram");
        var objects = constants(start);
        var ordinary = objects.get(6);
        require(id(start).equals(id(end)) && id(objects.get(5)).equals(id(ball))
                && id(objects.get(4)).equals("3441:233") && id(objects.get(1)).equals("3441:119")
                && id(objects.get(2)).equals("3441:191") && id(objects.get(3)).equals("6790:0"),
                "Rock charge and release must select the same two rocks and mouth joint");
        var parts = list(ball, "EntityComponentResources");
        var physicalParts = list(ordinary, "EntityComponentResources");
        require(id(find(parts, "StaticModelResource")).equals("3441:3092")
                && id(find(physicalParts, "StaticModelResource")).equals("3441:3092")
                && id(find(parts, "ThrowableMoverResource")).equals("3441:930")
                && id(find(parts, "DestructibilityResource")).equals("3441:2053"),
                "Changed main rock shape, motion or hit detection");
        var heldCue = acidFlight(parts);
        var ejected = list(list(find(parts, "GrabbedEntityComponentResource"), "EjectedResources").getFirst(),
                "ComponentResources");
        require(id(acidFlight(ejected)).equals(id(heldCue)), "Held and airborne rocks use different coatings");
        var ordinaryEjected = list(list(find(physicalParts, "GrabbedEntityComponentResource"),
                "EjectedResources").getFirst(), "ComponentResources");
        require(id(find(ordinaryEjected, "EffectComponentResource")).equals("3441:4811"),
                "Changed physical rock flight effect");

        var collision = constants(field(find(ejected, "NodeGraphComponentResource"), "GraphProgramResource"));
        acidImpact(collision.get(1), 100f, 1, "3441:1089");
        require(id(collision.get(2)).equals("3441:487") && id(collision.get(3)).startsWith("78566:"),
                "Lost physical impact or elemental pool branch");
        var mouth = parts.stream().filter(c -> deref(c).getType().name().equals("NodeGraphComponentResource")
                && field(c, "GraphProgramResource") != null).toList();
        require(mouth.size() == 1, "Expected interrupted rock charge graph");
        acidImpact(constants(field(mouth.getFirst(), "GraphProgramResource")).getFirst(), 100f, 1, null);

        var tracking = field(field(objects.get(7), "GraphProgramResource"), "ExposedDataResource");
        require(list(field(tracking, "Parameters"), "DefaultUUIDRefs").stream().map(Object::toString).toList()
                .equals(List.of(uuidReference(ball), uuidReference(ordinary))), "Firing graph tracks different rocks");
        var tails = list(spawn, "ComponentResources").stream()
                .filter(c -> deref(c).getType().name().equals("MeleeWeaponModeResource"))
                .filter(c -> List.of("tail_chase_360", "tail_chase_180").contains(field(c, "WeaponIdentifier"))).toList();
        require(tails.size() == 2, "Missing Widemaw tail-chase mode");
        for (var tail : tails) {
            var eruption = list(tail, "DamageEvents").stream()
                    .filter(e -> "DirtExplosion".equals(field(e, "AnimationEvent"))).findFirst().orElseThrow();
            var choices = constants(field(eruption, "StartDamageGraphProgram"));
            require(id(choices.get(2)).equals("3441:1190"), "Changed the ordinary dirt eruption");
            acidImpact(choices.get(3), 68f, 2, "3441:1005");
            var small = choices.get(7);
            var smallParts = list(small, "EntityComponentResources");
            acidFlight(smallParts);
            var model = list(find(smallParts, "StaticModelResource"), "ModelPartResources").getFirst();
            require(field(model, "MeshResource") == null && id(field(model, "PhysicsResource")).equals("3441:4476")
                    && id(find(smallParts, "ThrowableMoverResource")).equals("3441:6254"),
                    "Secondary Acid glob needs its own native collision");
            var ignored = list(find(smallParts, "IgnoreCollisionWithEntitiesComponentResource"), "EntityResourcesToIgnore");
            require(ignored.stream().map(Object::toString).toList().equals(List.of(
                    uuidReference(ball), uuidReference(small), uuidReference(ordinary))), "Stale rock collision UUIDs");
        }
    }
}
