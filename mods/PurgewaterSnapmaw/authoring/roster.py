from combat_variants import author_combat
from field_variants import FieldVariant
from variant_gameplay import author_gameplay


ROSTER = (
    FieldVariant("Shock Grazer", "Grazer",
                 ("into biofuel.", "into biofuel. It carries Sparkers on its back."),
                 79235, 10, (40928, 2), author_gameplay),
    FieldVariant("Fire Lancehorn", "Lancehorn",
                 ("into useable materials.", "into useable materials. Its rear canisters carry Blaze."),
                 81805, 13, (37708, 2), author_gameplay),
    FieldVariant("Acid Widemaw", "Widemaw",
                 ("a variety of dangerous attacks", "a variety of dangerous attacks, including sprays of corrosive mud"),
                 78566, 8, (34891, 2), author_combat),
    FieldVariant("Frost Shell-Walker", "Shell-Walker",
                 ("firing Shock attacks", "firing Frost attacks"),
                 77567, 77, (77567, 2), author_combat),
    FieldVariant("Shock Ravager", "Ravager",
                 ("melee and ranged attacks", "melee attacks and Shock cannon"),
                 90227, 2, (43345, 1), author_combat),
)
