/** Verify the native Acid rendering reached from both Widemaw spray modes. */
class CheckWidemawEffects extends CheckCombat {
    static void verify(Object spawn) {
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
            require(parts.size() == 8 && trails.size() == 1, "Unexpected mud spray component layout");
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
}
