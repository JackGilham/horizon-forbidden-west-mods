import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import sh.adelessfox.odradek.game.Game;
import sh.adelessfox.odradek.game.hfw.game.HFWGame;
import sh.adelessfox.odradek.game.hfw.rtti.HFW;

/** Extract the five stock, skinned belly LODs for the resident Acid Widemaw mesh. */
public class ExtractWidemawMesh extends CheckVariant {
    public static void main(String[] args) throws Exception {
        require(args.length == 2, "Expected game directory and stock wire directory");
        var output = Path.of(args[1]);
        try (var game = (HFWGame)Game.load(Path.of(args[0]))) {
            var retail = game.readGroup(3441, true);
            var ids = List.of(1974, 6796, 6502, 4657, 6110);
            var meshes = list(retail.get(123), "RuntimeMeshes");
            require(meshes.size() == 7, "Unexpected Widemaw belly LOD count");
            for (int tier = 0; tier < ids.size(); tier++) {
                var mesh = field(meshes.get(tier), "Mesh");
                int index = ids.get(tier);
                require(id(mesh).equals("3441:" + index), "Unexpected Widemaw belly mesh");
                var source = (HFW.StreamingDataSource)field(mesh, "StreamingDataSource");
                require(source.isValid() && source.channel() == 42 && source.offset() == 0, "Unexpected mesh source");
                var data = game.readDataSource(source).toArray();
                require(data.length == source.length(), "Incomplete Widemaw belly geometry");
                Files.write(output.resolve("widemaw_belly_mesh_" + index + ".bin"), data);
            }
        }
    }
}
