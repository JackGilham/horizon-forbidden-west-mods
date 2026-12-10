"""Use native Acid effects for the Widemaw's elemental attack cues."""
from affinities import remove_component
from combat_variants import use_donor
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


def author_widemaw_animation_effects(archive, resources):
    # The animation tag, buildup and mud-blast stop handlers can retrieve an
    # effect independently of its start handler. Both must refer to the same
    # component for the native exit/cancel events to stop its emitter.
    for owner, program, constants in ((9, 2108, 1941), (25, 1721, 1811), (1489, 3908, 4754),
                                      (1489, 2444, 4174), (2886, 3689, 4372), (5388, 6817, 6193)):
        component = resources.clone((3441, owner))
        code = resources.clone_program((3441, program))
        check(any(r[:2] == code.source for r in component.refs) and
              any(r[:2] == (3441, constants) for r in code.refs), "Unexpected Widemaw animation effect path")
        resources.clone((3441, constants))

    # 231 is paired with the mouth's Water buildup sound, 945 with its scoop.
    # 1451 uses the same particle/light pair as the water sprayer ejector.
    # 296 is the water-infused mud blast, with a separate dry and overcharged cue.
    lob = (15725, 221)
    splash = (15725, 140)
    for cue, original, light in (
        (231, 2120, None), (945, 6957, None), (1451, 569, 31676),
        (296, 5668, 17609), (1253, 4859, None), (1051, 1605, None),
    ):
        effect = resources.clone((3441, cue))
        use_donor(archive, effect, (3441, original), lob, (57996, 0))
        if light is not None:
            use_donor(archive, effect, (light, 0), lob, (42863, 0))

    # Chomp and the machine animation graph each own a separate water burst.
    for cue, original, light in ((3842, (47232, 0), 47653), (714, (3441, 3126), 19559)):
        effect = resources.clone((3441, cue))
        use_donor(archive, effect, original, splash, (43461, 0))
        use_donor(archive, effect, (light, 0), splash, (41528, 0))
        use_donor(archive, effect, (3441, 258), splash, (36242, 0))

    # Both spray modes draw the elemental shot with two mesh emitters around
    # a collision-only model. The first belonged to the stock impact graph.
    # Use the Acid lob's particle body alongside the existing Acid trail.
    shot = resources.clone((3441, 1716))
    check((3441, 383, "Ref", 39) in shot.refs and (3441, 3679, "Ref", 40) in shot.refs and
          all(r[:2] != (3441, 4837) for r in shot.refs), "Unexpected elemental mud shot")
    remove_component(shot, 39)
    coating = resources.clone((3441, 3679))
    use_donor(archive, coating, (3441, 4095), lob, (57996, 0))

    # The Bellowback owns its continuous particle until its component dies.
    # Match this for interrupted casts, carcass despawn and projectile death.
    donor = archive.source(lob)
    stock = archive.wire(lob[0]).raw
    check((57996, 0, "Ref", 99) in donor.refs and stock[donor.offset + 108] == 0,
          "Unexpected Acid lob particle ownership")
    for index in (231, 945, 1451, 296, 1253, 1051, 522, 3679):
        effect = resources.copies[3441, index]
        positions = [r[3] for r in effect.refs if r[:2] == (57996, 0)]
        check(len(positions) == 1, "Expected one continuous Acid particle")
        flag = positions[0] + 9
        check(effect.data[flag] in (0, 1), "Invalid particle ownership flag")
        effect.data = effect.data[:flag] + b"\x00" + effect.data[flag + 1:]
