import java.util.List;

/** Inspect the combat resources reached through the actual packaged encounter. */
class CheckCombat extends CheckVariant {
    static Object mode(Object spawn, String weapon) {
        var modes = list(spawn, "ComponentResources").stream()
                .filter(r -> deref(r).getType().name().equals("RangedWeaponModeResource"))
                .filter(r -> weapon.equals(field(r, "WeaponIdentifier"))).toList();
        require(modes.size() == 1, "Expected one " + weapon + " on the spawn");
        return modes.getFirst();
    }

    static Object projectile(Object mode) {
        var magazine = field(mode, "MagazineResource");
        return field(field(magazine, "DefaultAmmoResource"), "ProjectileResource");
    }

    static Object partCopy(Object catalogue, String partName, String stockDescription, String phrase) {
        var matches = list(catalogue, "RobotParts").stream().filter(r ->
                list(field(r, "Name"), "Texts").getFirst().equals(partName)).toList();
        require(matches.size() == 1, "Missing " + partName + " in variant Notebook");
        var text = field(matches.getFirst(), "Description");
        require(!id(text).equals(stockDescription) && ((String)list(text, "Texts").getFirst()).contains(phrase),
                "Missing variant description for " + partName);
        return matches.getFirst();
    }

    static void verifyBlast(Object explosion, String element, float amount, String secondaryType) {
        var settings = list(explosion, "DamageSettings");
        require(settings.size() == 2 && id(field(settings.getFirst(), "DamageTypeResource")).equals(element)
                && ((Number)field(settings.getFirst(), "DamageAmount")).floatValue() == amount
                && id(field(settings.get(1), "DamageTypeResource")).equals(secondaryType), "Wrong blast damage");
    }

    static void verifyPool(Object bolt, boolean frost) {
        var components = list(bolt, "EntityComponentResources");
        String legacy = frost ? "4475:303" : "3441:4837";
        require(components.stream().noneMatch(ref -> id(ref).equals(legacy)), "Projectile retains old elemental pool");
        var programs = components.stream()
                .filter(ref -> deref(ref).getType().name().equals("NodeGraphComponentResource"))
                .map(ref -> field(ref, "OverrideGraphProgramResource"))
                .filter(ref -> ref != null && id(field(ref, "GraphProgramResource")).equals("2312:72")).toList();
        require(programs.size() == 1, "Expected native elemental pool on projectile impact");
        var overrides = list(programs.getFirst(), "VariableOverrides");
        require(overrides.size() == 1, "Expected one elemental ground entity override");
        var entity = field(overrides.getFirst(), "Object");
        var pool = list(entity, "EntityComponentResources");
        var areas = list(find(pool, "DamageAreaComponentResource"), "DamageAreas");
        require(areas.size() == 1, "Unexpected ground effect areas");
        var area = field(areas.getFirst(), "DamageArea");
        var damage = list(area, "DamageSettings");
        require(damage.size() == 1 && list(area, "InitialHitDamageSettings").isEmpty()
                && field(area, "LifeTime").equals(5.0f) && field(area, "Interval").equals(0.5f)
                && field(damage.getFirst(), "DamageAmount").equals(frost ? 15f : 10f)
                && id(field(damage.getFirst(), "DamageTypeResource")).equals(frost ? "2:150" : "2:123"),
                "Wrong lingering elemental damage");
        var fx = find(pool, "EffectComponentResource");
        require(id(field(fx, "ParticleResource")).equals(frost ? "36035:0" : "29730:0")
                && id(field(fx, "LightResource")).equals(frost ? "32282:0" : "27796:0")
                && id(field(fx, "SoundResource")).equals(frost ? "51224:0" : "35146:0"), "Wrong elemental ground effect");
    }

    static void verifyClawLabel(Object spawn, Object catalogue) {
        var weapon = partCopy(catalogue, "Frost Launcher", "1:17422", "Frost bolts");
        var scannable = field(weapon, "PartScannableBase");
        require(!id(scannable).equals("1:9795")
                && id(field(scannable, "LocalizerResource")).equals(id(field(weapon, "Name"))),
                "Wrong Frost Launcher scannable label");
        var focus = find(list(spawn, "ComponentResources"), "FocusTargetComponentResource");
        var scans = new java.util.ArrayList<Object>(list(focus, "ConditionalScannedInfo"));
        scans.add(field(focus, "DefaultScannedInfo"));
        for (var scan : scans) {
            var scannables = list(scan, "ScannableCategories").stream()
                    .flatMap(category -> list(category, "ScannableObject").stream()).map(CheckVariant::id).toList();
            require(scannables.contains(id(scannable)) && !scannables.contains("1:9795"),
                    "Focus still points to the ordinary Lightning Gun");
        }
    }

    static void verifyFrostBolt(Object bolt, boolean homing) {
        var components = list(bolt, "EntityComponentResources");
        require(id(find(components, "ThrowableMoverResource")).equals(homing ? "4475:517" : "4475:701")
                && id(find(components, "GrenadeTriggerComponentResource")).equals("4475:442"), "Wrong claw bolt motion");
        var trail = field(bolt, "TrailEffectComponent");
        require(id(field(trail, "ParticleResource")).equals("58538:0")
                && id(field(trail, "LightResource")).equals("42062:0"), "Wrong Frost trail");
        var explosion = field(bolt, "ExplosionResource");
        verifyBlast(explosion, "2:150", homing ? 150f : 50f, "2:34");
        var impact = find(list(explosion, "EntityComponentResources"), "EffectComponentResource");
        var light = field(impact, "LightResource");
        require(id(field(impact, "ParticleResource")).equals("43403:0")
                && id(field(impact, "SoundResource")).equals("38105:0")
                && (homing ? light != null && id(light).equals("40166:0") : light == null), "Wrong Frost impact");
        verifyPool(bolt, true);
    }

    static void verify(String name, Object spawn, Object catalogue) {
        switch (name) {
            case "Acid Widemaw" -> {
                var shot = projectile(mode(spawn, "mud_spray"));
                require(id(shot).equals(id(projectile(mode(spawn, "mud_spray_ow")))), "Mud spray projectiles differ");
                require(id(find(list(shot, "EntityComponentResources"), "ThrowableMoverResource")).equals("3441:1486"),
                        "Changed mud volley motion");
                var explosion = field(shot, "ExplosionResource");
                verifyBlast(explosion, "2:123", 38f, "2:222");
                var impact = list(explosion, "EntityComponentResources");
                require(impact.size() == 2 && id(field(impact.getFirst(), "ParticleResource")).equals("43461:0")
                        && id(field(impact.getFirst(), "SoundResource")).equals("36242:0")
                        && id(impact.get(1)).equals("3441:6281"), "Wrong Acid splash or mud effect");
                verifyPool(shot, false);
                partCopy(catalogue, "Purgewater Sac", "1:13506", "corrosive volleys");
            }
            case "Frost Shell-Walker" -> {
                var volley = projectile(mode(spawn, "Plasma_Shot_Volley"));
                require(id(volley).equals(id(projectile(mode(spawn, "Moving_Plasma_Shot_Volley")))),
                        "Moving and stationary volleys differ");
                verifyFrostBolt(volley, false);
                verifyFrostBolt(projectile(mode(spawn, "Plasma_Shot_Homing")), true);
                verifyClawLabel(spawn, catalogue);
                partCopy(catalogue, "Power Generator", "1:16772", "weapon claw and shield");
            }
            case "Shock Ravager" -> {
                var ejector = field(mode(spawn, "gun_turret"), "EjectorResource");
                var damage = field(ejector, "DamageSettings");
                require(deref(ejector).getType().name().equals("BulletEjectorResource")
                        && id(field(ejector, "BulletTracerSettings")).equals("3895:2282")
                        && id(field(damage, "DamageTypeResource")).equals("2:140")
                        && id(field(damage, "DamageOverDistance")).equals("3895:1640")
                        && id(mode(spawn, "electric_ground_blast")).equals("3895:1"), "Wrong mounted Shock cannon");
                partCopy(catalogue, "Ravager Cannon", "1:16294", "mounted cannon fires rapid Shock");
            }
            default -> throw new IllegalArgumentException("Unknown combat variant " + name);
        }
    }
}
