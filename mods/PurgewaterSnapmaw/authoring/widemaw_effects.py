"""Use the retail Acid Bomb flight trail and a single Acid splash on the mud spray."""
from graph import U32, check


def author_widemaw_effects(archive, resources):
    shot = resources.clone((3441, 1716))
    trail = resources.clone((3441, 6131))
    donor = archive.source((51207, 7))
    check((3441, 6131, "Ref", 38) in shot.refs and
          (51207, 7, "Ref", 35) in archive.source((51207, 62)).refs and
          archive.source(trail.source).kind == donor.kind == "ProjectileTrailComponentResource" and
          trail.refs == [(3441, 2399, "Ref", 93)] and donor.refs == [(35139, 0, "Ref", 93)],
          "Unexpected Widemaw or Acid Bomb trail")
    archive.redirect(trail, (3441, 2399), (35139, 0))

    # The ground sprayer's ejection program selects one of two effects. Its
    # blue-white water cue has four rendered layers. Keep the native branches,
    # timing, attachment and other cue, and use the Acid Bellowback's particles
    # and green light for this slot. The other spray mode has no ejection graph.
    ejector = resources.clone((3441, 6260))
    program = resources.clone_program((3441, 5327))
    constants = resources.clone((3441, 4015))
    cue = resources.clone((3441, 522))
    check((3441, 6260, "Ref", 60) in resources.clone((3441, 10)).refs and
          (3441, 5327, "Ref", 176) in ejector.refs and program.refs == [(3441, 4015, "Ref", 312)]
          and [r[:2] for r in constants.refs] == [
              (3441, 201), (6790, 0), (3441, 1323), (3441, 522), (3441, 816), (3441, 328)
          ] and (15725, 221, "Ref", 41) in archive.source((15725, 143)).refs,
          "Unexpected Widemaw ejection graph or Acid Bellowback projectile effect")
    native_effect = archive.source((15725, 221))
    for old, new, host_slot, donor_slot in [((3441, 569), (57996, 0), 115, 99),
                                          ((31676, 0), (42863, 0), 127, 111)]:
        check((*old, "Ref", host_slot) in cue.refs and (*new, "Ref", donor_slot) in native_effect.refs,
              "Unexpected water or Acid ejection effect")
        archive.redirect(cue, old, new)

    # The ordinary mud ball emits a second splash. Keep the converted Acid
    # burst and the Widemaw's two damage settings, as in the native Acid lob.
    blast = resources.clone((3441, 6670))
    components, damage = blast.arrays
    check((3441, 6670, "Ref", 76) in shot.refs and
          components == (0x60d087ac6952eb69, 2, 29) and damage[1:] == (2, 42) and
          U32.unpack_from(blast.data, 29) == (2,) and blast.data[33:35] == b"\x01\x01" and
          blast.refs[:2] == [(3441, 5972, "Ref", 33), (3441, 6281, "Ref", 34)] and
          archive.source((15725, 155)).arrays[0] == (components[0], 1, 29) and
          archive.source((15725, 155)).refs[0] == (15725, 140, "Ref", 33),
          "Unexpected Widemaw or Acid Bellowback explosion layout")
    blast.data = blast.data[:29] + U32.pack(1) + blast.data[33:34] + blast.data[35:]
    blast.refs = [(*ref[:3], ref[3] - int(ref[3] > 34)) for ref in blast.refs if ref[3] != 34]
    blast.arrays = [(components[0], 1, 29), (damage[0], 2, 41)]
