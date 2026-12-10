"""Give the Acid Widemaw's held and thrown rocks their own presentation."""
import struct

from affinities import remove_component
from combat_variants import use_donor
from graph import check


def single_burst(blast, owners, primary):
    # Each water blast layers several emitters. Keep the host with its rumble,
    # transform and light, and emit one native Acid splash from that host.
    components = [(3441, owner, "Ref", 33 + i) for i, owner in enumerate(owners)]
    check(primary in owners and blast.arrays[0] == (0x60d087ac6952eb69, len(owners), 29) and
          blast.refs[:len(owners)] == components,
          f"Unexpected native Widemaw explosion layout at {blast.source}")
    for _, owner, _, offset in reversed(components):
        if owner != primary:
            remove_component(blast, offset)


def author_widemaw_boulder(archive, resources):
    clone = resources.clone
    held = resources.copies[3441, 443]
    physical = resources.copies[3441, 611]
    fragments = resources.copies[3441, 646]
    impact_donor = (15725, 140)
    flight_donor = (15725, 221)

    # The elemental rock's mesh supplies a second surface under the particles.
    # Use this Widemaw's own opaque rock model, which has the same joint, model
    # layout and empty physics slot. Both model hierarchies stay in retail.
    check((3441, 3092) in [r[:2] for r in physical.refs] and
          archive.source((3441, 6714)).refs == [(3441, 6112, "Ref", 20)] and
          archive.source((3441, 3092)).refs == [(3441, 4442, "Ref", 20)] and
          archive.source((3441, 6112)).refs == [(10286, 29, "Ref", 16)] and
          archive.source((3441, 4442)).refs == [(43786, 3, "Ref", 16)],
          "Unexpected Widemaw vacuum rock models")
    archive.redirect(held, (3441, 6714), (3441, 3092))

    # The little tail-chase clods use their own water surface. A native Acid
    # Bellowback pellet draws its body with particles on a collision-only part.
    # Match that layout while retaining the Widemaw's clod shape and motion.
    small_model = clone((3441, 2831))
    small_part = clone((3441, 3295))
    pellet_part = archive.source((15725, 121))
    check((3441, 2831) in [r[:2] for r in fragments.refs] and
          small_model.refs == [(3441, 3295, "Ref", 20)] and
          [r[:2] for r in small_part.refs] == [(10286, 7), (3441, 4476)] and
          small_part.refs[0][3] == 16 and small_part.data[16] == 1 and
          archive.source((15725, 196)).refs == [(15725, 121, "Ref", 20)] and
          pellet_part.refs[0][:2] == (2312, 58) and
          archive.wire(15725).raw[pellet_part.offset + 16] == 0,
          "Unexpected Widemaw clod or native Acid pellet model")
    small_part.data = small_part.data[:16] + b"\x00" + small_part.data[17:]
    small_part.refs = small_part.refs[1:]

    # 504 is attached to the rock in the mouth and in its ejected component
    # set. 5289 is the smaller water rock emitted by both tail-chase attacks.
    # Adopt the donor's immediate start and particle ownership on destruction:
    # these two continuous systems must stop when their projectile is gone.
    for host, emitter, old_particle, delay in [(held, 504, 1601, 1.0), (fragments, 5289, 1535, 0.0)]:
        cue = clone((3441, emitter))
        donor = archive.source(flight_donor)
        donor_data = archive.wire(flight_donor[0]).raw[donor.offset:donor.offset + donor.length]
        check((3441, emitter) in [r[:2] for r in host.refs] and
              (3441, old_particle, "Ref", 99) in cue.refs and (57996, 0, "Ref", 99) in donor.refs and
              cue.data[100:109] == struct.pack("<ff?", delay, 0.0, True) and
              donor_data[100:109] == struct.pack("<ff?", 0.0, 0.0, False),
              "Unexpected held or ejected elemental rock effect")
        archive.redirect(cue, (3441, old_particle), (57996, 0))
        cue.data = cue.data[:100] + donor_data[100:109] + cue.data[109:]

    # Ground impact, interrupted mouth charge and secondary rock eruption.
    # Their targeting, physical secondary damage and pool selection are
    # independent of the visual and sound component arrays.
    for index, old_particles, old_light, old_sound in (
            (5054, (47232, 0), (47653, 0), (3441, 258)),
            (6115, (3441, 996), (19559, 0), (3441, 935)),
            (5576, (3441, 2348), (19559, 0), None)):
        cue = clone((3441, index))
        use_donor(archive, cue, old_particles, impact_donor, (43461, 0))
        use_donor(archive, cue, old_light, impact_donor, (41528, 0))
        if old_sound:
            use_donor(archive, cue, old_sound, impact_donor, (36242, 0))
    use_donor(archive, clone((3441, 3208)), (3441, 258), impact_donor, (36242, 0))
    single_burst(resources.copies[3441, 1150], [5054, 2336], 5054)
    single_burst(resources.copies[3441, 4409], [6356, 6115, 5357], 6115)

    # Besides their ordinary resource links, the firing-event graph compares
    # literal entity UUIDs. The small rock also ignores collisions by UUID.
    # Rebind these to the same private rocks the firing program now creates.
    clone((3441, 622))
    resources.clone_program((3441, 3703))
    for owner, offsets, rocks in [(3869, (277, 294), (held, physical)),
                                  (5932, (21, 38, 55), (held, fragments, physical))]:
        entry = clone((3441, owner))
        for offset, rock in zip(offsets, rocks, strict=True):
            old = archive.source(rock.source).uuid
            check(entry.data[offset:offset + 16] == old and entry.data.count(old) == 1,
                  f"Unexpected Widemaw rock UUID at {owner}:{offset}")
            entry.data = entry.data[:offset] + rock.data[:16] + entry.data[offset + 16:]
