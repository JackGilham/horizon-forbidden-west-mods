import java.nio.file.Path;
import java.util.*;
import sh.adelessfox.odradek.rtti.data.TypedObject;

/** Read the actual per-piece hit lookup. A destructibility tag alone can
 *  refer to several parts, and destruction and tear use different graphs. */
public class ReadLoadouts extends ReadParts {
    ReadLoadouts(Path targets) throws Exception { super(targets); }

    private static String type(Object ref) { return ref == null ? "-" : object(ref).getType().name(); }
    private static String key(Object row, String field) { return uuid((TypedObject)get(row, field)); }

    private void tears(Object hit) {
        var parts = get(hit, "PartsContainer");
        if (parts == null) return;
        var owners = new HashMap<String,List<String>>();
        for (var map : list(parts, "DestructToReactionPart"))
            owners.computeIfAbsent(key(map, "Value"), k -> new ArrayList<>()).add(key(map, "Key"));
        var attached = new HashMap<String,Set<String>>();
        for (var map : list(hit, "SeriesPerPart")) {
            for (var series : list(map, "Value"))
                attached.computeIfAbsent(uuid((TypedObject)series), k -> new TreeSet<>())
                        .addAll(owners.getOrDefault(key(map, "Key"), List.of()));
        }
        for (var series : list(hit, "ConvertedAdditionalSeries")) {
            if (series == null || !attached.containsKey(uid(series))) continue;
            var damage = list(series, "ReactOnDamageTypeResources");
            if (damage.size() != 1 || damage.getFirst() == null || !id(damage.getFirst()).toString().equals("2:35") ||
                    get(series, "ReactOnDamageTypeGroup") != null || list(series, "HitReactions").size() != 1) continue;
            var reaction = list(series, "HitReactions").getFirst();
            // Leave separate debris emitters entirely in the host's control.
            if ((boolean)get(reaction, "SpawnDestructibilityDebris")) continue;
            var program = get(reaction, "OverrideGraphProgram");
            if (program == null) continue;
            var graph = get(program, "GraphProgramResource");
            var entries = list(graph, "EntryPoints");
            if (entries.size() != 1) continue;
            var inputs = list(get(entries.getFirst(), "InputParameters"), "Parameters").stream()
                    .map(v -> get(v, "Name").toString()).toList();
            var fields = new ArrayList<String>();
            for (var item : list(program, "VariableOverrides")) {
                if (type(item).equals("NodeGraphObjectVariableOverride"))
                    fields.add(key(item, "VariableUUID") + "=" + type(get(item, "Object")));
            }
            for (var part : attached.get(uid(series)))
                row("T", part, uid(hit), uid(series), uid(program), id(graph), uid(graph),
                        String.join(",", inputs), String.join(",", fields));
        }
    }

    @Override void read(TypedObject setup) {
        row("S", uid(setup));
        for (var ref : list(setup, "ComponentResources")) {
            if (type(ref).equals("HitReactionComponentResource")) tears(ref);
            if (!type(ref).equals("RangedWeaponModeResource")) continue;
            var ejector = get(ref, "EjectorResource");
            String damage = "-";
            if (type(ejector).equals("BulletEjectorResource")) {
                var settings = get(ejector, "DamageSettings");
                if (type(settings).equals("DamageSettings")) damage = uid(settings);
            } else if (type(ejector).equals("BeamEjectorResource")) {
                var settings = list(ejector, "InitialHitDamageSettings");
                if (settings.size() == 1 && type(settings.getFirst()).equals("DamageSettings")) damage = uid(settings.getFirst());
            }
            row("W", get(ref, "WeaponIdentifier"), uid(ref), type(ejector), damage);
        }
    }

    public static void main(String[] args) throws Exception {
        new ReadLoadouts(Path.of(args[3])).extract(Path.of(args[0]), args[1].equals("stock") ? null : Path.of(args[1]), Path.of(args[2]));
    }
}
