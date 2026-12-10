import java.util.List;
import java.util.Objects;

/** Check the airborne effect independently of the muzzle, impact, pool and throat effects. */
class CheckMortar extends CheckVariant {
    static Object projectile(Object spawn, String element) {
        Object mode = CheckCombat.mode(spawn, "ice_mortar");
        require(id(field(mode, "EjectorResource")).equals("16027:823")
                && referenceIds(mode, "EjectLocations").equals(List.of("3788:151")), "Changed Snapmaw mortar launch");
        Object magazine = field(mode, "MagazineResource");
        Object ammo = field(magazine, "DefaultAmmoResource");
        require(id(field(ammo, "FirstPhysicsCollisionResource")).equals("3788:116")
                && id(field(ammo, "ExitVelocityCurve")).equals("3788:159")
                && field(ammo, "GravityFactorOverride").equals(1f) && field(ammo, "InitialOffsetAngle").equals(2f)
                && field(ammo, "ClampArcHeight").equals(0f), "Changed Snapmaw projectile trajectory");
        Object projectile = field(ammo, "ProjectileResource");
        var components = list(projectile, "EntityComponentResources");
        require(id(find(components, "ThrowableMoverResource")).equals("3788:127")
                && id(find(components, "GrenadeTriggerComponentResource")).equals("3788:126")
                && id(find(components, "ThrowableWaterDistanceThresholdComponentResource")).equals("3788:112")
                && id(field(projectile, "FlySoundResource")).equals("16027:1257")
                && field(projectile, "RemoveTrailOnDestroy").equals(true), "Changed Snapmaw projectile motion or lifetime");
        var model = find(components, "StaticModelResource");
        var modelParts = list(model, "ModelPartResources");
        require(id(model).equals("3788:130") && modelParts.size() == 1 && field(modelParts.getFirst(), "MeshResource") == null,
                "Unexpected Snapmaw mortar model");
        Object blast = field(projectile, "ExplosionResource");
        var damage = list(blast, "DamageSettings");
        require(damage.size() == 2 && id(field(damage.getFirst(), "DamageTypeResource")).equals(element)
                && id(field(damage.getFirst(), "DamageOverDistance")).equals("16027:802")
                && field(damage.getFirst(), "DamageAmount").equals(0f) && id(damage.get(1)).equals("3788:132"),
                "Wrong Snapmaw mortar damage or stock falloff");
        var effect = field(projectile, "TrailEffectComponent");
        require(effect != null && list(blast, "EntityComponentResources").stream().noneMatch(ref -> id(ref).equals(id(effect))),
                "Missing airborne mortar effect or reused impact effect");
        return projectile;
    }

    static long renderedSystems(Object particle) {
        return list(particle, "ParticleSystemResources").stream().filter(system ->
                field(field(system, "IsEnabled"), "Value").equals(true)
                && field(system, "RenderEffectResource") != null
                && ((Number)field(system, "AvailableRenderTechniqueMask")).intValue() != 0
                && !list(system, "Emitters").isEmpty()).count();
    }

    static void verify(Object spawn, Object normal, Object retailBomb) {
        Object stockProjectile = projectile(normal, "2:150");
        Object ordinary = field(stockProjectile, "TrailEffectComponent");
        Object frost = field(ordinary, "ParticleResource");
        require(id(ordinary).equals("16027:1596") && id(frost).equals("58538:0")
                && list(frost, "ParticleSystemResources").size() == 7 && renderedSystems(frost) == 3
                && id(field(ordinary, "LightResource")).equals("42062:0"), "Ordinary Frost mortar trail differs from stock");
        var shell = projectile(spawn, "2:166");
        var stockParts = list(stockProjectile, "EntityComponentResources");
        var parts = list(shell, "EntityComponentResources");
        require(stockParts.size() == 7 && parts.size() == 8 && id(stockParts.get(2)).equals("16027:1027")
                && id(parts.get(2)).startsWith("87605:") && deref(parts.get(2)).getType().name().equals("NodeGraphComponentResource"),
                "Changed mortar component layout");
        for (int i : List.of(0, 1, 3, 4, 5, 6)) require(id(parts.get(i)).equals(id(stockParts.get(i))), "Changed mortar component " + i);
        var bombParts = list(retailBomb, "EntityComponentResources");
        var donor = find(bombParts, "ProjectileTrailComponentResource");
        var trail = parts.get(7);
        require(id(donor).equals("51316:6") && id(trail).startsWith("87605:")
                && deref(trail).getType().name().equals("ProjectileTrailComponentResource"), "Missing Purgewater bomb trail");
        for (String fieldName : List.of("HelperNodeName", "LifeTime", "DestroyOnContact", "DestroyOnStick",
                "DestroyOnStickIgnored", "DestroyOnExplode")) {
            require(Objects.equals(field(trail, fieldName), field(donor, fieldName)), "Changed native trail field " + fieldName);
        }
        var link = field(trail, "OrientationHelperLink");
        var originalLink = field(donor, "OrientationHelperLink");
        require(field(link, "Joint") == null && field(originalLink, "Joint") == null, "Unexpected mortar trail joint");
        for (String column : List.of("Col0", "Col1", "Col2", "Col3"))
            require(field(field(link, "Offset"), column).equals(field(field(originalLink, "Offset"), column)), "Trail attachment transform");
        var particles = field(trail, "ParticleResource");
        require(id(particles).equals("54201:0") && id(field(donor, "ParticleResource")).equals(id(particles))
                && field(particles, "IsSingleShot").equals(false) && list(particles, "ParticleSystemResources").size() == 4
                && renderedSystems(particles) == 3, "Missing the three rendered native water-trail layers");
        var glint = field(shell, "TrailEffectComponent");
        var originalGlint = find(bombParts, "EffectComponentResource");
        require(id(originalGlint).equals("51316:8") && id(field(glint, "ParticleResource")).equals("2267:0")
                && id(field(originalGlint, "ParticleResource")).equals("2267:0")
                && field(field(glint, "LightResource"), "Intensity").equals(100f)
                && renderedSystems(field(glint, "ParticleResource")) == 0, "Changed supplementary mortar light effect");
    }
}
