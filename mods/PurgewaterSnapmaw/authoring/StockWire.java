import java.io.BufferedOutputStream;
import java.io.IOException;
import java.io.PrintWriter;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashMap;
import java.util.Iterator;
import java.util.Map;
import sh.adelessfox.odradek.game.Game;
import sh.adelessfox.odradek.game.decima.DecimaGame;
import sh.adelessfox.odradek.game.decima.DecimaHash;
import sh.adelessfox.odradek.game.decima.StreamingGraph;
import sh.adelessfox.odradek.game.hfw.rtti.HFW;
import sh.adelessfox.odradek.game.hfw.rtti.HFWTypeFactory;
import sh.adelessfox.odradek.game.hfw.rtti.HFWTypeReader;
import sh.adelessfox.odradek.rtti.ClassTypeInfo;
import sh.adelessfox.odradek.rtti.ContainerTypeInfo;
import sh.adelessfox.odradek.rtti.PointerTypeInfo;
import sh.adelessfox.odradek.rtti.factory.TypeFactory;
import wtf.reversed.toolbox.io.BinaryReader;
import wtf.reversed.toolbox.io.BoolFormat;

/** Records the serialized boundaries, reference slots and native array allocation
 * counts while Odradek reads the unmodified Steam resources. */
public class StockWire extends HFWTypeReader {
    private final Map<String, String> hashes = new HashMap<>();
    private StreamingGraph.Group group;
    private Iterator<StreamingGraph.Link> edges;
    private PrintWriter index;
    private int owner, linkCount, locatorCount;
    private long objectStart;

    @Override
    protected Object readPointer(PointerTypeInfo type, BinaryReader input, TypeFactory types) throws IOException {
        if (!input.readBool(BoolFormat.BYTE)) return null;
        String kind = type.pointerType();
        if (kind.equals("UUIDRef")) {
            input.skip(16);
            return null;
        }
        var edge = edges.next();
        int target = kind.equals("StreamingRef") ? -1 : group.id();
        if (edge.group().isPresent()) {
            int operand = edge.group().getAsInt();
            target = kind.equals("StreamingRef") ? operand : group.subGroups().get(operand).id();
        }
        index.printf("R %d %d %d %d %s %d%n", owner, linkCount++, target, edge.index(),
                kind, input.position() - objectStart - 1);
        return null;
    }

    @Override
    protected Object readContainer(ContainerTypeInfo type, BinaryReader input, TypeFactory types) throws IOException {
        long start = input.position();
        int count = input.readInt();
        input.position(start);
        if (count > 0 && type.containerType().equals("Array")) {
            String name = type.itemType().name();
            String hash = hashes.computeIfAbsent(name, n -> Long.toHexString(DecimaHash.murmur3().hash("00000001_" + n).asLong()));
            index.printf("A %d %s %s %d %d%n", owner, hash, name, count, start - objectStart);
        }
        return super.readContainer(type, input, types);
    }

    @Override
    protected void fillCompound(ClassTypeInfo type, BinaryReader input, TypeFactory types, Object value) throws IOException {
        super.fillCompound(type, input, types, value);
        if (value instanceof HFW.StreamingDataSource source && source.isValid()) locatorCount++;
    }

    private void export(DecimaGame game, TypeFactory types, Path directory, int id) throws IOException {
        var graph = game.streamingGraph();
        group = graph.group(id);
        edges = group.links();
        linkCount = locatorCount = owner = 0;
        long outputOffset = 0;
        try (var records = new PrintWriter(Files.newBufferedWriter(directory.resolve(id + ".wire")));
             var raw = new BufferedOutputStream(Files.newOutputStream(directory.resolve(id + ".raw")))) {
            index = records;
            for (var span : group.spans()) {
                var data = game.readFile(graph.files().get(span.fileIndex()), span.offset(), span.length());
                raw.write(data.toArray());
                var input = BinaryReader.wrap(data);
                while (input.remaining() > 0) {
                    var type = group.types().get(owner);
                    int firstLink = linkCount, firstLocator = locatorCount;
                    objectStart = input.position();
                    var value = read(type, input, types);
                    String objectId = "-";
                    for (var attribute : type.serializedAttrs()) {
                        if (!attribute.name().equals("ObjectUUID")) continue;
                        var uuid = (sh.adelessfox.odradek.rtti.data.TypedObject)type.get(attribute, value);
                        byte[] bytes = new byte[16];
                        for (var part : uuid.getType().serializedAttrs()) {
                            int slot = Integer.parseInt(part.name().substring(4));
                            bytes[slot] = ((Number)uuid.getType().get(part, uuid)).byteValue();
                        }
                        objectId = java.util.HexFormat.of().formatHex(bytes);
                        break;
                    }
                    records.printf("O %d %s %d %d %d %d %d %s%n", owner++, type.name(),
                            outputOffset + objectStart, input.position() - objectStart,
                            firstLink, linkCount - firstLink, locatorCount - firstLocator, objectId);
                }
                outputOffset += span.length();
            }
            if (owner != group.types().size() || locatorCount != group.locators().size() || records.checkError())
                throw new IOException("Incomplete stock group " + id);
        }
    }

    public static void main(String[] args) throws Exception {
        var directory = Path.of(args[1]);
        Files.createDirectories(directory);
        try (var game = (DecimaGame)Game.load(Path.of(args[0]))) {
            var reader = new StockWire();
            var types = new HFWTypeFactory();
            for (int i = 2; i < args.length; i++) reader.export(game, types, directory, Integer.parseInt(args[i]));
        }
    }
}
