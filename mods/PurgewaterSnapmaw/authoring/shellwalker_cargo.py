"""Fit the Frost Shell-Walker with the crate used by its loaded site companions."""
from graph import U32, check


def add_shellwalker_cargo(archive, spawn):
    cargo = (42463, 0)
    attachment = archive.source(cargo)
    donor = archive.source((48688, 1))
    check(attachment.kind == "ChildEntityComponentResource" and
          attachment.refs == [(33960, 0, "Ref", 16), (33960, 2, "Ref", 17)] and
          donor.kind == "SpawnSetup" and [r[:2] for r in donor.refs[-2:]] == [cargo, (48688, 78)],
          "Unexpected retail Shell-Walker crate attachment or loaded donor")
    check(spawn.source == (77567, 2) and spawn.appended and spawn.key == (77567, 85) and
          not any(r[:2] == cargo for r in spawn.refs), "Expected the published Frost Shell-Walker loadout")

    # Retail places the crate immediately before the initial facts component.
    component_array, hierarchy_array = spawn.arrays
    check(component_array == (0x60d087ac6952eb69, 96, 31) and
          hierarchy_array == (0x64ea535b649b9761, 4, 131) and U32.unpack_from(spawn.data, 31) == (96,) and
          spawn.data[35:131] == b"\x01" * 96 and [r[3] for r in spawn.refs[1:]] == list(range(35, 131)) and
          spawn.refs[-1] == (77567, 70, "Ref", 130), "Unexpected Frost Shell-Walker component array")
    spawn.data = spawn.data[:31] + U32.pack(97) + spawn.data[35:130] + b"\x01" + spawn.data[130:]
    spawn.refs[-1:] = [(*cargo, "Ref", 130), (77567, 70, "Ref", 131)]
    spawn.arrays = [(component_array[0], 97, 31), (hierarchy_array[0], 4, 132)]
