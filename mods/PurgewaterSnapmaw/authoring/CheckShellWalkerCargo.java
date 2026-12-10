import java.util.List;

/** Check the crate through the reconstructed private spawn and stock donor resources. */
final class CheckShellWalkerCargo extends CheckVariant {
    static void verify(Object spawn, Object stock) {
        var components = list(spawn, "ComponentResources");
        var stockComponents = list(stock, "ComponentResources");
        var children = components.stream().filter(c -> deref(c).getType().name().equals("ChildEntityComponentResource")).toList();
        require(uuid(spawn).equals("80ff3b83fbd35fa9a169b943769b04ff") &&
                children.stream().map(CheckVariant::id).toList().equals(List.of("4475:39", "42463:0")) &&
                components.size() == stockComponents.size() + 1 &&
                stockComponents.stream().filter(c -> deref(c).getType().name().equals("ChildEntityComponentResource"))
                        .map(CheckVariant::id).toList().equals(List.of("4475:39")),
                "Unexpected Frost or stock Shell-Walker children");
        var child = children.getLast();
        var mover = field(child, "MoverResource");
        var crate = field(child, "EntityResource");
        require(id(mover).equals("33960:2") && deref(mover).getType().name().equals("AttachToHelperMoverResource") &&
                field(mover, "Helper").toString().equals("Box_Lx_helper") && id(crate).equals("33960:0"),
                "Wrong Shell-Walker crate or joint attachment");
        var parts = list(crate, "EntityComponentResources");
        require(name(find(parts, "CharacterDescriptionComponentResource")).equals("Shell-Walker Crate") &&
                id(find(parts, "LootComponentResource")).equals("33960:41") &&
                id(find(parts, "DestructibilityResource")).equals("33960:153"),
                "Missing retail loot or destructibility on the Shell-Walker crate");
    }
}
