import java.awt.Color;
import java.awt.Graphics2D;
import java.awt.geom.Path2D;
import java.awt.image.BufferedImage;
import java.awt.image.DataBufferByte;
import java.io.BufferedInputStream;
import java.io.BufferedOutputStream;
import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.File;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.channels.FileChannel;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.util.Arrays;
import java.util.BitSet;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import sh.adelessfox.odradek.game.Converter;
import sh.adelessfox.odradek.game.Game;
import sh.adelessfox.odradek.game.hfw.game.HFWGame;
import sh.adelessfox.odradek.game.hfw.rtti.HFW;
import sh.adelessfox.odradek.game.hfw.rtti.HFWTypeFactory;
import sh.adelessfox.odradek.game.hfw.rtti.HFWTypeReader;
import sh.adelessfox.odradek.io.DirectStorageReader;
import sh.adelessfox.odradek.texture.TextureSet;
import wtf.reversed.toolbox.collect.Bytes;
import wtf.reversed.toolbox.io.BinaryReader;

/** Export the retail sac albedo and texel ownership masks for paint_sac.py. */
public class ExtractSacAtlas extends CheckVariant {
    private static final Set<String> WIDEMAW_COLOR = Set.of("3441:179", "3441:4722");

    static boolean usesAtlas(Object effect, boolean widemaw) {
        return list(effect, "TechniqueSets").stream().flatMap(s -> list(s, "RenderTechniques").stream())
                .flatMap(t -> list(t, "TextureBindings").stream()).anyMatch(b -> {
                    var texture = field(b, "TextureResource");
                    if (texture == null) return false;
                    return widemaw ? WIDEMAW_COLOR.contains(id(texture))
                            : field(b, "BindingNameHash").equals(0x22b75ba0) && id(texture).equals("837:0");
                });
    }

    static ByteBuffer buffer(ByteBuffer stream, Object array, Object embedded, int count, int stride) {
        if (!((boolean)field(array, "IsStreaming"))) return ((Bytes)embedded).asBuffer().order(ByteOrder.LITTLE_ENDIAN);
        int start = Math.ceilDiv(stream.position(), stride) * stride;
        int length = Math.multiplyExact(count, stride);
        stream.position(start + length);
        return stream.slice(start, length).order(ByteOrder.LITTLE_ENDIAN);
    }

    static float[] coordinates(ByteBuffer stream, Object vertices) {
        int count = (int)field(vertices, "Count");
        float[] uv = null;
        for (var row : list(vertices, "Streams")) {
            int stride = ((Number)field(row, "Stride")).intValue();
            var source = buffer(stream, vertices, field(row, "Data"), count, stride);
            for (var attr : list(row, "Elements")) {
                if (!field(attr, "Element").toString().equals("UV0")) continue;
                require(uv == null && ((Number)field(attr, "SlotsUsed")).intValue() == 2, "Ambiguous UV0");
                uv = new float[count * 2];
                int offset = ((Number)field(attr, "Offset")).intValue();
                String type = field(attr, "StorageType").toString();
                for (int i = 0; i < count; i++) {
                    for (int dim = 0; dim < 2; dim++) {
                        int address = i * stride + offset;
                        uv[2 * i + dim] = switch (type) {
                            case "HalfFloat" -> Float.float16ToFloat(source.getShort(address + 2 * dim));
                            case "Float" -> source.getFloat(address + 4 * dim);
                            case "SignedShortNormalized" -> Math.max(-1f, source.getShort(address + 2 * dim) / 32767f);
                            case "UnsignedShortNormalized" -> Short.toUnsignedInt(source.getShort(address + 2 * dim)) / 65535f;
                            default -> throw new IllegalStateException("Unexpected sac UV format " + type);
                        };
                    }
                }
            }
        }
        require(uv != null, "Missing UV0");
        return uv;
    }

    static void exportUVs(HFWGame game, Object mesh, DataOutputStream output, boolean sac) throws IOException {
        var stream = game.readDataSource((HFW.StreamingDataSource)field(mesh, "StreamingDataSource")).asBuffer();
        for (var primitive : list(mesh, "Primitives")) {
            float[] uv = coordinates(stream, field(primitive, "VertexArray"));
            var array = field(primitive, "IndexArray");
            int width = switch (field(array, "Format").toString()) {
                case "Index16" -> 2;
                case "Index32" -> 4;
                default -> throw new IllegalStateException("Unexpected triangle index format");
            };
            var data = buffer(stream, array, field(array, "Data"), (int)field(array, "Count"), width);
            int start = (int)field(primitive, "StartIndex"), end = (int)field(primitive, "EndIndex");
            require((end - start) % 3 == 0, "Incomplete triangle");
            output.writeBoolean(sac);
            output.writeInt(uv.length);
            for (float v : uv) output.writeFloat(v);
            output.writeInt(end - start);
            for (int index = start; index < end; index++)
                output.writeInt(width == 2 ? Short.toUnsignedInt(data.getShort(index * width)) : data.getInt(index * width));
        }
        require(stream.remaining() == 0, "Unconsumed mesh data");
    }

    public static void main(String[] args) throws Exception {
        if (args.length < 2 || args.length > 3 || (args.length == 3 && !List.of("--stream-only", "--widemaw").contains(args[2])))
            throw new IllegalArgumentException("Expected game directory, stock wire directory and optional --stream-only or --widemaw");
        var dir = Path.of(args[1]);
        boolean widemaw = args.length == 3 && args[2].equals("--widemaw");
        if (args.length == 3 && !widemaw) {
            // Read the first texture-set locator in 837 directly. The stand-alone
            // stream export needs no locale, scene mesh or Java2D dependencies.
            var cache = Path.of(args[0]).resolve("LocalCacheWinGame");
            try (var file = BinaryReader.open(cache.resolve("package/streaming_graph.core"))) {
                var image = (HFW.StreamingGraphResource)new HFWTypeReader().readObject(file, new HFWTypeFactory());
                var group = image.groups().stream().filter(row -> row.groupID() == 837).findFirst().orElseThrow();
                long location = image.locatorTable().get(group.locatorStart()).data();
                String name = image.files().get((int)(location & 0xffffff));
                require(name.equals("cache:package/package.40.16.core.stream"), "Unexpected destructible atlas package");
                try (var stream = DirectStorageReader.open(cache.resolve(name.substring(6)))) {
                    stream.position(location >>> 24);
                    var bytes = Bytes.allocate(5_586_944);
                    stream.readBytes(bytes);
                    Files.write(dir.resolve("snapmaw_gullet_stream.bin"), bytes.toArray());
                }
            }
            return;
        }
        try (var game = (HFWGame)Game.load(Path.of(args[0]))) {
            int stockGroup = widemaw ? 3441 : 837;
            int partsGroup = widemaw ? 3441 : 3788;
            String prefix = widemaw ? "widemaw_belly_" : "snapmaw_gullet_";
            var stock = game.readGroup(stockGroup, true);
            var textureSet = stock.get(widemaw ? 179 : 0);
            var source = (HFW.StreamingDataSource)field(textureSet, "StreamingDataSource");
            require(source.isValid() && source.length() == 5_586_944, "Unexpected stock destructible atlas stream");
            Files.write(dir.resolve(prefix + "stream.bin"), game.readDataSource(source).toArray());
            var atlas = Converter.convert(textureSet, TextureSet.class, game).orElseThrow();
            var color = atlas.findPackedTexture("Color").orElseThrow().texture();
            var pixelFile = dir.resolve(prefix + "stock.bc1");
            try (var out = FileChannel.open(pixelFile, StandardOpenOption.WRITE, StandardOpenOption.TRUNCATE_EXISTING, StandardOpenOption.CREATE)) {
                require(color.surfaces().size() == 12, "Expected twelve stock mip surfaces");
                for (var mip : color.surfaces()) {
                    var pixels = mip.data().asBuffer();
                    while (pixels.hasRemaining()) out.write(pixels);
                }
                require(out.position() == 2_796_216, "Incomplete stock BC1 image");
            }
            var geometry = dir.resolve("sac-uv-" + ProcessHandle.current().pid() + "-" + System.nanoTime() + ".tmp");
            Files.createFile(geometry);
            try {
                try (var output = new DataOutputStream(new BufferedOutputStream(Files.newOutputStream(geometry)))) {
                    var parts = widemaw ? stock : game.readGroup(partsGroup, true);
                    var sacMeshes = list(parts.get(widemaw ? 123 : 99), "RuntimeMeshes").stream().map(row -> id(field(row, "Mesh"))).toList();
                    require(sacMeshes.size() == (widemaw ? 7 : 8), "Unexpected sac LOD count");
                    var materials = new HashMap<String, Boolean>();
                    var exportedSac = new HashSet<String>();
                    for (int group : widemaw ? List.of(partsGroup) : List.of(partsGroup, stockGroup)) {
                        var rows = group == partsGroup ? parts : stock;
                        int matched = 0;
                        for (int index = 0; index < rows.size(); index++) {
                            var row = rows.get(index);
                            Object mesh = switch (row.getType().name()) {
                                case "StaticMeshResource", "RegularSkinnedMeshResource" -> row;
                                default -> null;
                            };
                            if (mesh == null) continue;
                            boolean uses = list(mesh, "ShadingGroups").stream().map(s -> field(s, "RenderEffect"))
                                    .anyMatch(e -> materials.computeIfAbsent(id(e), key -> usesAtlas(e, widemaw)));
                            if (!uses) continue;
                            // A matching body mesh may have another primitive. Protect all its sampled UVs.
                            String meshId = group + ":" + index;
                            boolean isSac = sacMeshes.contains(meshId);
                            exportUVs(game, mesh, output, isSac);
                            if (isSac) exportedSac.add(meshId);
                            matched++;
                        }
                        int expectedMeshes = widemaw ? 49 : group == 3788 ? 336 : 48;
                        require(matched == expectedMeshes, "Changed atlas consumer count in group " + group);
                    }
                    require(exportedSac.equals(Set.copyOf(sacMeshes)), "A sac LOD did not bind the stock color atlas");
                }
                // The bundled game reader omits the native Java2D library. Use the JDK on PATH for rasterization.
                String binary = File.separatorChar == '\\' ? "java.exe" : "java";
                var jdk = Arrays.stream(System.getenv("PATH").split(java.util.regex.Pattern.quote(File.pathSeparator)))
                        .map(path -> Path.of(path).resolve(binary).toAbsolutePath()).filter(Files::isExecutable)
                        .filter(path -> !path.equals(Path.of(System.getProperty("java.home"), "bin", binary))).findFirst().orElseThrow();
                var process = new ProcessBuilder(jdk.toString(), "-Djava.awt.headless=true", "-cp", System.getProperty("java.class.path"),
                        "SacAtlasRaster", geometry.toString(), dir.toString(), widemaw ? "widemaw" : "snapmaw").inheritIO().start();
                require(process.waitFor() == 0, "Sac atlas rasterization failed");
            } finally {
                Files.deleteIfExists(geometry);
            }
        }
    }
}

/** Runs in the desktop JDK and consumes only UV coordinates and indices. */
class SacAtlasRaster {
    static final int SIZE = 2048;

    static void triangle(Graphics2D graphics, float[] uv, int[] indices) {
        var shape = new Path2D.Float();
        int minU = Integer.MAX_VALUE, minV = Integer.MAX_VALUE, maxU = Integer.MIN_VALUE, maxV = Integer.MIN_VALUE;
        for (int index = 0; index < 3; index++) {
            float u = uv[2 * indices[index]], v = uv[2 * indices[index] + 1];
            int tileU = (int)Math.floor(u), tileV = (int)Math.floor(v);
            minU = Math.min(minU, tileU);
            maxU = Math.max(maxU, tileU);
            minV = Math.min(minV, tileV);
            maxV = Math.max(maxV, tileV);
            if (index == 0) shape.moveTo(u * SIZE, v * SIZE); else shape.lineTo(u * SIZE, v * SIZE);
        }
        shape.closePath();
        for (int u = minU; u <= maxU; u++)
            for (int v = minV; v <= maxV; v++) {
                graphics.translate(-u * SIZE, -v * SIZE);
                graphics.fill(shape);
                graphics.translate(u * SIZE, v * SIZE);
            }
    }

    static BitSet mask(BufferedImage image) {
        var result = new BitSet(SIZE * SIZE);
        var pixels = ((DataBufferByte)image.getRaster().getDataBuffer()).getData();
        for (int i = 0; i < pixels.length; i++) if (pixels[i] != 0) result.set(i);
        return result;
    }

    public static void main(String[] args) throws IOException {
        var dir = Path.of(args[1]);
        var sacImage = new BufferedImage(SIZE, SIZE, BufferedImage.TYPE_BYTE_GRAY);
        var otherImage = new BufferedImage(SIZE, SIZE, BufferedImage.TYPE_BYTE_GRAY);
        var sac = sacImage.createGraphics();
        var others = otherImage.createGraphics();
        sac.setColor(Color.WHITE);
        others.setColor(Color.WHITE);
        try (var input = new DataInputStream(new BufferedInputStream(Files.newInputStream(Path.of(args[0]))))) {
            while (input.available() > 0) {
                var target = input.readBoolean() ? sac : others;
                var uv = new float[input.readInt()];
                for (int i = 0; i < uv.length; i++) uv[i] = input.readFloat();
                int count = input.readInt();
                int[] face = new int[3];
                for (int i = 0; i < count; i += 3) {
                    for (int k = 0; k < face.length; k++) face[k] = input.readInt();
                    triangle(target, uv, face);
                }
            }
        } finally {
            sac.dispose();
            others.dispose();
        }
        var target = mask(sacImage);
        var other = mask(otherImage);
        boolean widemaw = args.length > 2 && args[2].equals("widemaw");
        if (target.cardinality() != (widemaw ? 720_702 : 227_943)
                || other.cardinality() != (widemaw ? 1_844_790 : 2_477_151) || target.intersects(other))
            throw new IllegalStateException("Sac atlas coverage changed: " + target.cardinality() + " and " + other.cardinality());
        Files.write(dir.resolve(widemaw ? "widemaw-belly-2048.bits" : "sac-gullet-2048.bits"), target.toByteArray());
        Files.write(dir.resolve(widemaw ? "widemaw-other-2048.bits" : "sac-all-other-2048.bits"), other.toByteArray());
    }
}
