import java.lang.reflect.Method;
import java.nio.ByteBuffer;
import java.util.List;
import sh.adelessfox.odradek.game.decima.StreamingGraph;
import wtf.reversed.toolbox.collect.Ints;
import java.util.zip.CRC32;
import wtf.reversed.toolbox.collect.Bytes;

/** Verify the variant and both retail controls, following the real archive sources of all twelve mips. */
class CheckSacSurface extends CheckVariant {
    static final int ATLAS_SLOT = 0x22b75ba0;
    static final int[] MIP_CHECKSUMS = {
            0xe6e52c0c, 0xa5f4650c, 0x1a42a106, 0xb81d4ed0, 0x5b927842, 0x4bbd2aa0,
            0xab41cf3e, 0x8abe7836, 0x20c04032, 0x6a3b7d66, 0xf9f94026, 0x4fc1981e
    };
    static final List<String> EFFECTS = List.of("3788:4452", "3788:4181", "3788:1271", "3788:4312",
            "3788:2153", "3788:4201", "3788:3303", "3788:4121");

    static void checkBinding(Object binding) {
        require(field(binding, "BindingNameHash").equals(ATLAS_SLOT) && field(binding, "BindingSwizzleNameHash").equals(0x50046fdf)
                && field(binding, "SamplerNameHash").equals(0) && field(binding, "PackedData").equals(966), "Wrong destructible atlas slot");
    }

    static void checkMesh(Object spawn) {
        var parts = list(find(list(spawn, "ComponentResources"), "DestructibilityResource"), "ConvertedParts");
        int found = 0;
        for (var part : parts) {
            Object state = field(part, "InitialState");
            if (state == null) continue;
            Object model = field(state, "ModelPartResource");
            if (model == null) continue;
            Object lod = field(model, "MeshResource");
            if (lod == null || !id(lod).equals("3788:99")) continue;
            found++;
            var states = list(part, "AllAvailableStates");
            require(states.size() == 2 && states.stream().allMatch(s ->
                    id(field(field(s, "ModelPartResource"), "MeshResource")).equals("3788:99")), "Wrong damaged gullet geometry");
            var lods = list(lod, "RuntimeMeshes");
            require(lods.size() == EFFECTS.size(), "Wrong number of gullet LODs");
            for (int i = 0; i < lods.size(); i++) {
                var groups = list(field(lods.get(i), "Mesh"), "ShadingGroups");
                var effect = field(groups.getFirst(), "RenderEffect");
                require(groups.size() == 1 && id(effect).equals(EFFECTS.get(i)), "Wrong gullet material at LOD " + i);
                var slots = list(effect, "TechniqueSets").stream().flatMap(s -> list(s, "RenderTechniques").stream())
                        .flatMap(t -> list(t, "TextureBindings").stream()).filter(b -> field(b, "BindingNameHash").equals(ATLAS_SLOT)).toList();
                require(!slots.isEmpty(), "Missing gullet atlas at LOD " + i);
                for (var slot : slots) {
                    checkBinding(slot);
                    require(id(field(slot, "TextureResource")).equals("837:0"), "Changed global gullet texture");
                }
            }
        }
        require(found == 1, "Expected a unique intact gullet");
    }

    static ByteBuffer readAtlasStream(Object set, StreamingGraph graph, Object storage, Method read,
                                              String expectedPath, int ownerGroup) throws Exception {
        var source = field(set, "StreamingDataSource");
        long locator = ((Number)field(source, "Locator")).longValue();
        int index = (int)(locator & 0xffffff);
        long position = locator >>> 24;
        int offset = (int)field(source, "Offset"), length = (int)field(source, "Length");
        var rows = graph.group(ownerGroup).locators();
        require(rows.stream().anyMatch(row -> row.fileIndex() == index && row.offset() == position),
                "Texture set does not own its native locator");
        require(locator != 0 && offset == 0 && length == 5_586_944
                && graph.files().get(index).equals(expectedPath), "Unexpected sac texture stream");
        return readSpan(read, storage, expectedPath, position + offset, length).asBuffer();
    }

    static void checkPlane(Object texture, Object stockTexture, String parent, String stockParent, int[] colorMipChecksums,
                           String colorHash, ByteBuffer stream, ByteBuffer stockStream) {
        boolean color = colorMipChecksums != null;
        require(id(texture).startsWith(parent.substring(0, parent.indexOf(':') + 1)) && id(field(texture, "TextureSetParent")).equals(parent)
                && id(field(stockTexture, "TextureSetParent")).equals(stockParent), "Wrong sac texture parent");
        for (Object item : List.of(texture, stockTexture)) {
            var source = field(item, "StreamingDataSource");
            require(((Number)field(source, "Length")).longValue() == 0, "Texture owns a second stream");
        }
        var header = field(texture, "Header");
        var originalHeader = field(stockTexture, "Header");
        for (String attr : List.of("Type", "Width", "Height", "NumSurfaces", "NumMips", "PixelFormat", "TexCoordType",
                "ColorSpace", "Flags", "CreationFlags", "StreamingMipCount", "HighMipSkipCount"))
            require(field(header, attr).equals(field(originalHeader, attr)), "Changed sac texture header " + attr);
        require(((Number)field(header, "Width")).intValue() == 2048 && ((Number)field(header, "NumMips")).intValue() == 12
                && field(header, "PixelFormat").toString().equals("BC1"), "Wrong sac texture format");
        String expectedHash = color ? colorHash : uuidField(originalHeader, "Hash");
        require(uuidField(header, "Hash").equals(expectedHash), "Wrong sac texture content identity");

        var data = field(texture, "Data");
        var original = field(stockTexture, "Data");
        require(field(data, "TotalSize").equals(2756) && field(data, "EmbeddedSize").equals(2744)
                && field(data, "StreamedSize").equals(2_793_472) && field(data, "StreamedMips").equals(5),
                "Incorrect texture mip split");
        var tail = ((Bytes)field(data, "EmbeddedData")).asBuffer();
        require(tail.mismatch(((Bytes)field(original, "EmbeddedData")).asBuffer()) == -1,
                "Resident sac mip tail differs from retail");
        var offsets = (Ints)field(texture, "StreamingMipOffsets");
        var sourceOffsets = (Ints)field(stockTexture, "StreamingMipOffsets");
        require(offsets.length() == 8 && sourceOffsets.length() == 8, "Wrong sac texture offset table");
        for (int mip = 0; mip < offsets.length(); mip++)
            require(offsets.get(mip) == sourceOffsets.get(mip), "Changed interleaved mip offset");
        int streamCursor = 0;
        for (int mip = 0; mip < 12; mip++) {
            int dimension = Math.max(1, 2048 >> mip);
            int blocks = Math.max(1, dimension / 4);
            int size = blocks * blocks * 8;
            ByteBuffer pixels;
            if (mip < 5) {
                int offset = offsets.get(mip);
                require(offset == streamCursor + (color ? 0 : size), "Unexpected interleaved mip position");
                pixels = stream.slice(offset, size);
                if (!color) require(pixels.mismatch(stockStream.slice(offset, size)) == -1, "Paint changed companion mip " + mip);
                streamCursor += 2 * size;
            } else {
                pixels = tail.slice(tail.position(), size);
                tail.position(tail.position() + size);
            }
            if (color) {
                var checksum = new CRC32();
                checksum.update(pixels);
                require((int)checksum.getValue() == colorMipChecksums[mip], "Unexpected painted sac at mip " + mip);
            }
        }
        require(streamCursor == stream.remaining() && !tail.hasRemaining(), "Unexpected trailing texture bytes");
    }

    static void verify(Object spawn, Object normal, Object apex, Object stockSet, StreamingGraph graph, Object storage,
                       Method read, String privateTextureStream) throws Exception {
        checkMesh(spawn);
        checkMesh(normal);
        checkMesh(apex);
        String kind = "ShaderOverridesComponentResource";
        require(list(normal, "ComponentResources").stream().noneMatch(r -> deref(r).getType().name().equals(kind)),
                "Ordinary Snapmaw gained a shader override");
        var apexComponent = find(list(apex, "ComponentResources"), kind);
        var apexRows = list(apexComponent, "ShaderOverrides");
        require(id(apexComponent).equals("22527:0") && id(apexRows.getFirst()).equals("22527:12"), "Changed Apex override");
        var stockSlot = list(field(apexRows.getFirst(), "ShaderOverrides"), "ShaderTextureOverrides").getFirst();
        checkBinding(stockSlot);
        require(id(field(stockSlot, "TextureResource")).equals("22527:3"), "Changed Apex texture");
        var variantParts = list(spawn, "ComponentResources");
        require(variantParts.size() == list(normal, "ComponentResources").size()
                && variantParts.stream().filter(r -> deref(r).getType().name().equals(kind)).count() == 1,
                "Wrong variant shader component count");
        var component = privateComponent(variantParts, kind);
        var rows = list(component, "ShaderOverrides");
        var overrides = field(rows.getFirst(), "ShaderOverrides");
        var slots = list(overrides, "ShaderTextureOverrides");
        require(rows.size() == 1 && slots.size() == 1 && field(overrides, "PrimitiveIndex").equals(-1)
                && list(overrides, "ShaderVariableOverrides").isEmpty(), "Expected a single private destructible texture override");
        var slot = slots.getFirst();
        checkBinding(slot);
        var set = field(slot, "TextureResource");
        var entries = list(set, "Entries");
        var stockEntries = list(stockSet, "Entries");
        require(id(set).startsWith("87605:") && entries.size() == 2 && stockEntries.size() == 2
                && id(field(stockEntries.getFirst(), "Texture")).equals("837:558")
                && id(field(stockEntries.get(1), "Texture")).equals("837:2")
                && !id(field(entries.getFirst(), "Texture")).equals(id(field(entries.get(1), "Texture")))
                && id(field(set, "Preset")).equals(id(field(stockSet, "Preset"))), "Unexpected packed sac texture set");
        require(graph.group(87605).locators().size() == 1, "Only the gullet texture set should own a site stream");
        var stockLoc = graph.group(837).locators().getFirst();
        var stockPath = graph.files().get(stockLoc.fileIndex());
        require(!stockPath.equals(privateTextureStream) && stockPath.endsWith(".core.stream"), "Unexpected stock stream path");
        var stockStream = readAtlasStream(stockSet, graph, storage, read, stockPath, 837);
        var stream = readAtlasStream(set, graph, storage, read, privateTextureStream, 87605);
        require(field(field(set, "StreamingDataSource"), "Channel").equals(field(field(stockSet, "StreamingDataSource"), "Channel")),
                "Unexpected sac stream channel");
        for (int i = 0; i < 2; i++) {
            for (String attr : List.of("PackingInfo", "TextureType", "ColorSpace", "CompressMethod", "CreateMipMaps"))
                require(field(entries.get(i), attr).equals(field(stockEntries.get(i), attr)), "Changed packed texture " + attr);
            checkPlane(field(entries.get(i), "Texture"), field(stockEntries.get(i), "Texture"), id(set), "837:0",
                    i == 0 ? MIP_CHECKSUMS : null, i == 0 ? "54d6f00e6c1b2dfad96b0c80f0ca808e" : null, stream, stockStream);
        }
    }
}
