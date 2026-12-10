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
import java.util.List;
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

/** Export the ordinary Snapmaw albedo and texel ownership masks for paint_sac.py. */
public class ExtractSacAtlas extends CheckVariant {
    static boolean usesAtlas(Object effect) {
        return list(effect, "TechniqueSets").stream().flatMap(s -> list(s, "RenderTechniques").stream())
                .flatMap(t -> list(t, "TextureBindings").stream()).anyMatch(b -> field(b, "BindingNameHash").equals(0x22b75ba0)
                        && field(b, "TextureResource") != null && id(field(b, "TextureResource")).equals("837:0"));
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
        if (args.length < 2 || args.length > 3 || (args.length == 3 && !args[2].equals("--stream-only")))
            throw new IllegalArgumentException("Expected game directory, stock wire directory and optional --stream-only");
        var dir = Path.of(args[1]);
        if (args.length == 3) {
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
            var stock = game.readGroup(837, true);
            var source = (HFW.StreamingDataSource)field(stock.getFirst(), "StreamingDataSource");
            require(source.isValid() && source.length() == 5_586_944, "Unexpected stock destructible atlas stream");
            Files.write(dir.resolve("snapmaw_gullet_stream.bin"), game.readDataSource(source).toArray());
            var atlas = Converter.convert(stock.getFirst(), TextureSet.class, game).orElseThrow();
            var color = atlas.findPackedTexture("Color").orElseThrow().texture();
            var pixelFile = dir.resolve("snapmaw_gullet_stock.bc1");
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
                    var parts = game.readGroup(3788, true);
                    var gullet = list(parts.get(99), "RuntimeMeshes").stream().map(row -> id(field(row, "Mesh"))).toList();
                    require(gullet.size() == 8, "Expected eight Snapmaw gullet LODs");
                    var materials = new HashMap<String, Boolean>();
                    for (int group : List.of(3788, 837)) {
                        var rows = group == 3788 ? parts : stock;
                        int matched = 0;
                        for (int index = 0; index < rows.size(); index++) {
                            var row = rows.get(index);
                            Object mesh = switch (row.getType().name()) {
                                case "StaticMeshResource", "RegularSkinnedMeshResource" -> row;
                                default -> null;
                            };
                            if (mesh == null) continue;
                            boolean uses = list(mesh, "ShadingGroups").stream().map(s -> field(s, "RenderEffect"))
                                    .anyMatch(e -> materials.computeIfAbsent(id(e), key -> usesAtlas(e)));
                            if (!uses) continue;
                            // Protect all primitives in a matching mesh. Eight body meshes have a second primitive.
                            exportUVs(game, mesh, output, gullet.contains(group + ":" + index));
                            matched++;
                        }
                        require(matched == (group == 3788 ? 336 : 48), "Changed Snapmaw atlas consumer count in " + group);
                    }
                }
                // The bundled game reader omits the native Java2D library. Use the JDK on PATH for rasterization.
                String binary = File.separatorChar == '\\' ? "java.exe" : "java";
                var jdk = Arrays.stream(System.getenv("PATH").split(java.util.regex.Pattern.quote(File.pathSeparator)))
                        .map(path -> Path.of(path).resolve(binary).toAbsolutePath()).filter(Files::isExecutable)
                        .filter(path -> !path.equals(Path.of(System.getProperty("java.home"), "bin", binary))).findFirst().orElseThrow();
                var process = new ProcessBuilder(jdk.toString(), "-Djava.awt.headless=true", "-cp", System.getProperty("java.class.path"),
                        "SacAtlasRaster", geometry.toString(), dir.toString()).inheritIO().start();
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
        var gullet = mask(sacImage);
        var other = mask(otherImage);
        if (gullet.cardinality() != 227_943 || other.cardinality() != 2_477_151 || gullet.intersects(other))
            throw new IllegalStateException("Snapmaw atlas coverage changed: " + gullet.cardinality() + " and " + other.cardinality());
        Files.write(dir.resolve("sac-gullet-2048.bits"), gullet.toByteArray());
        Files.write(dir.resolve("sac-all-other-2048.bits"), other.toByteArray());
    }
}
