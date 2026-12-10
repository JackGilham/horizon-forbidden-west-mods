"""Give the Widemaw's existing belly-sac destruction event its Acid loadout."""
from field_variants import english, localized
from graph import check


def author_widemaw_sac(archive, resources):
    clone = resources.clone
    # The stock event handles the sac's part tag and turns off the sprayers.
    # Its two elemental inputs live in the cooked graph's object constants.
    # Keep the same compiled program, event table and non-elemental inputs.
    graph = resources.clone_program((3441, 3334))
    check([r[:2] for r in graph.refs] == [(3441, 3847), (10209, 0), (10209, 0)],
          "Widemaw sac event program changed")
    component = clone((3441, 69))
    check(any(r[:2] == graph.source for r in component.refs), "Missing sac event component")
    constants = clone((3441, 3847))
    check(any(r[:2] == (3441, 1055) for r in constants.refs), "Missing stock sac explosion")
    # The Apex Snapmaw's Acid gullet requests this series on the machine
    # itself. Keep the Widemaw's impact damage and localized blast shape.
    archive.redirect(constants, (42986, 0), (1, 910))
    blast = clone((3441, 1055))
    check(any(r[:2] == (3441, 3370) for r in blast.refs), "Missing Widemaw sac damage")
    archive.redirect(clone((3441, 3370)), (2, 166), (2, 123))
    fx = clone((3441, 2391))
    donor = archive.source((15725, 140))
    for old, new in (((41767, 1), (43461, 0)), ((38869, 0), (36242, 0))):
        check(any(r[:2] == new for r in donor.refs), "Unexpected native Acid impact")
        archive.redirect(fx, old, new)

    # The original 100% loot roll is conditional on this specific sac being
    # intact. Keep both the condition and its native quantity distribution.
    component = clone((55367, 0))
    slot = clone((3441, 131))
    check(any(r[:2] == slot.source for r in component.refs)
          and any(r[:2] == (3441, 4183) for r in slot.refs), "Missing intact sac loot slot")
    archive.redirect(clone((3441, 1825)), (1, 173), (1, 163))

    catalogue = clone((1, 9059))
    # There is one entry in the Notebook body list and one keyed to the sac.
    check([r[3] for r in catalogue.refs if r[:2] == (1, 173)] == [222, 386],
          "Unexpected Purgewater entries in the Widemaw Notebook")
    archive.redirect(catalogue, (1, 173), (1, 163))
    part = clone((1, 50185))
    title = clone((1, 13213))
    check(english(title) == "Purgewater Sac", "Unexpected Widemaw sac title")
    localized(title, "Acid Sac")
    localized(clone((1, 13506)),
              "Metalbite storage. Destroy to trigger an Acid explosion and disable Acid attacks, "
              "or leave intact to add Metalbite to the carcass.")
    scannable = clone((1, 9503))
    archive.redirect(scannable, (1, 5374), title.key)
    category = clone((2426, 0))
    check(any(r[:2] == scannable.source for r in category.refs)
          and any(r[:2] == scannable.source for r in part.refs), "Missing sac Focus or Notebook link")
    for scan in ((37958, 2), (37958, 3)):
        check(any(r[:2] == category.source for r in clone(scan).refs), "Missing Widemaw sac scan category")

    # A separate body slot always rolls crafting fluid. Its two weighted
    # branches roll the same one-unit item once or twice, even with a broken sac.
    body = (3441, 128)
    leaf = (42211, 0)
    check(any(r[:2] == body for r in component.refs), "Missing Widemaw body fluid slot")
    for key, children in (
            (body, [(3441, 6603)]),
            ((3441, 6603), [(3441, 3485)]),
            ((3441, 3485), [(3441, 6243), (3441, 4931)]),
            ((3441, 6243), [leaf]),
            ((3441, 4931), [leaf])):
        check([r[:2] for r in clone(key).refs] == children, f"Unexpected Widemaw body loot at {key}")
    archive.redirect(clone(leaf), (1, 173), (1, 163))
