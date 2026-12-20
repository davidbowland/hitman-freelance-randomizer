"""The spot fixes of appended map variants: for each option the clash audit (variant_audit.py) found
spoiling some of Freelancer's territory spots, a fix brick of ours
(fr_<option>) that the variant appends after the option's bricks, as the full Gluttony appends fr_gluttony
(gluttony_spec.py). What a fix brick does and how it is checked: spot_fix.py. Each class below is one spec: one
full version (src/randomizer/core/FullVariant.cpp, its key NAME, "appends": the contract's scene and bricks stay) in its
map's own package (Runtime/chunk<partition>patch290.rpkg).

How the places were chosen (from the game files of the Deck copy, build-variants/audit/<map>):

- A supplier the option crowds is moved (MOVES) to the nearest floor of the scene's navmesh (the option's own when it
  has one, else Freelancer's) with 1 m of clearance on its main island, no act of any brick within 5 m in plan (as
  The Icon's moved suppliers, placement.SUPPLIER_GAP_M; the place chosen keeps a margin past it, nearest act given
  below), no act of the option inside its private volume (which moves with it) and no more of Freelancer's own than
  at its vanilla place, no solid prop within 0.8 m, other spots at least 2 m away. Its rotation is kept unless its
  NPC (who turns with it and faces his local -Y) would face a wall or a prop: then its yaw turns him to open floor
  (spot_fix.check fails one with under 3 m of navmesh in front of him: placement.supplier_problem).
- A stash the option puts a prop on is moved the least distance that clears it, a stash the option seals off out to
  the nearest open floor, at least 3 m from every other spot (4 m from a safe) and no door within 3 m, no act within
  2 m, no prop within 1 m. It stands as IOI's own crates do: its back (local +Y) against a wall or something solid (a
  wall run at least 2.4 m long behind it; no closed door, vehicle, piece of furniture or handrail), its open side
  (local -Y) to the most open floor, on level floor (placement.moved_problem), with a yaw of its own
  (placement.crate_yaw); spot_fix.check fails one that is not (placement.crate_problem).
- Heights: the walking floor (placement.Placement.floor_z: the navmesh floor less the local offset of the navmesh
  above the acts, which stand on the floor; it gives the vanilla supplier of Santa Fortuna back within 0.01 m), never
  the navmesh's own height, which lies 0.05-0.2 m above the floor.
- A spot the option seals off (no floor near it on the option's navmesh, a closed area) or buries is not moved: its
  territory slot is re-pointed (REPOINTS) to a spot of the same kind that the audit found clean, as the full
  Landslide's SLOT_REPOINTS do. A safe has five clues and a guard, a mule its acts: re-pointing keeps each of those
  groups whole where IOI placed it.
- Unless no clean spot of the kind is left: Garden Show seals off all eight safes, so they move out (MOVES), each
  with its whole group (its five clues; where it has one, its guard and his three acts), as The Icon's
  (icon_spec.SPOT_MOVES). A moved safe stands with its back (local -Y) against the outside of a wall (a run at least
  2 m long; no closed door, vehicle or furniture behind it) and its door (local +Y) to open floor, on level floor off
  any stair (placement.moved_problem; spot_fix.check fails one that is not), with a yaw of its own; no act within 3 m
  (the privacy check's 2 m and a margin), no prop within 1 m, other spots at least 4 m and other safes 15 m away. Its
  clues lie on the floor (no table is known to be there) 4-14 m from it, spread round it as
  IOI's are, no act within 1.6 m, no prop within 1 m, other clues at least 3 m away. A guard stands at his first act
  2-4 m from the safe, his other acts 3-8 m from it, 2 m from any other act. Rotations are kept, so an act made for a
  wall or a mirror (Act_MR_Stand_Mirror_FreshenUp, Act_MR_Stand_Wall_Lean_Phone_Text_Shoulder_Right) plays in the
  open: a property override cannot retype it as icon_spec's RETYPE does.

BROKEN lists every spot of the audit's findings: the build fails if a slot still names one the fix does not move.
CLASH_ACCEPTED (scene_audit.audit's accepted clashes) lists the audit's findings that are left on purpose.
"""
MISSIONS = "assembly:/_pro/scenes/missions/"


class SpotFix:
    """The defaults of a spot fix spec (spot_fix.py)."""
    SPOT_FIX = True
    MOVES = {}
    REPOINTS = {}
    DELETES = []
    BROKEN = {}
    CLASH_ACCEPTED = {}
    # An option brick in no mounted package (Sloth's outfits_skunk, chunk1): outfits only, left out of the checks.
    NOT_MOUNTED_OK = []


# --- Santa Fortuna (partition 18, "colombia") -------------------------------------------------------------------------

class SantaFortuna(SpotFix):
    PARTITION = (18, "colombia")
    SCENE_PATH = MISSIONS + "colombia/scene_hippo_mild_trompo.entity"
    SCENE = 0x000D46440A431296
    # Freelancer's scenes the option is offered on: (label, the scene and the contract's bricks, TEMP hashes).
    FREELANCER_SCENES = [
        ("mild", [0x000D46440A431296, 0x009A7356A1593833]),  # scene_hippo_mild_trompo, mission_mild_trompo
        ("showdown", [0x00819EC80A774632, 0x00B05AB27AE01D3B]),  # scene_hippo_hot_trompo, mission_hot_trompo
    ]
    OVERRIDE = (0x00A0CD2B099538B1, 0x00E8B8AA18F809D3)  # override_trompo
    # The fix brick's source: intel_6core_hippo, one of IOI's empty bricks (its root only), chunk18.
    FIX_SOURCE = (0x00E3D19796C52D70, 0x008A8786B2E168D5)
    FIX_SOURCE_NAME = "intel_6core_hippo"


class Revolutionary(SantaFortuna):
    """The Revolutionary (elusive_highball): a meeting round the planning table of the "murder house", about 20 acts
    inside the private volume of Helper_Evergreen_SupplierPackage_02 (availableSupplier01), the nearest 0.5 m, and two
    post-its on the table above him. He moves 10 m north, out of the house into the yard by the fruit truck (the
    nearest act 7.2 m away, under both scenes)."""
    NAME = "revolutionary"
    DISPLAY = "The Revolutionary"
    OPTION = "revolutionary"
    FIX_PATH = MISSIONS + "colombia/fr_revolutionary.brick"
    FIX_IDS = (0x00448854B4FB99A7, 0x00AC0F74ED273E49)
    APPEND_BRICKS = [(MISSIONS + "colombia/elusive_highball.brick", 0x008BF14772B57FFE, 0x002BD6EAE154F593)]
    MOVES = {
        0x13585097AA6EAE12: dict(kind="supplier", to=(-60.37, 310.23, 26.06),
                                 why="availableSupplier01 (Helper_Evergreen_SupplierPackage_02): the Highballers' "
                                     "meeting at his table (about 20 acts in his private volume, 0.5 m nearest)"),
    }
    BROKEN = {0x13585097AA6EAE12: "about 20 elusive_highball acts in its private volume, 0.5 m nearest"}
    FINGERPRINTS = [
        (0x008BF14772B57FFE, "elusive_highball.brick"),
        (0x00A0CD2B099538B1, "override_trompo.brick"),
        (0x00E3D19796C52D70, "intel_6core_hippo.brick"),
    ]


class EmbraceOfTheSerpent(SantaFortuna):
    """Embrace of the Serpent (scenario_anaconda): 14 acts of its soldiers inside the private volume (17.5 x 17.7 m)
    of Helper_Evergreen_SupplierPackage_01 (availableSupplier02), the nearest 0.6 m. The volume is large and the
    soldiers are all over that part of the jungle: the nearest floor with none of them in it, and no act within 5 m,
    is 40 m west, in the tunnel to the village (the nearest act 10.4 m away)."""
    NAME = "serpent"
    DISPLAY = "Embrace of the Serpent"
    OPTION = "embrace_of_the_serpent"
    FIX_PATH = MISSIONS + "colombia/fr_embrace_of_the_serpent.brick"
    FIX_IDS = (0x00228DA6AB636C57, 0x00C48A11270837B5)
    APPEND_BRICKS = [(MISSIONS + "colombia/scenario_anaconda.brick", 0x008AB510D55AF5A3, 0x00DB1E9F60E0C44E)]
    MOVES = {
        0xD746966F6D8C778A: dict(kind="supplier", to=(-106.01, 143.30, 27.46),
                                 why="availableSupplier02 (Helper_Evergreen_SupplierPackage_01): 14 scenario_anaconda "
                                     "acts in his private volume, 0.6 m nearest"),
    }
    BROKEN = {0xD746966F6D8C778A: "14 scenario_anaconda acts in its private volume, 0.6 m nearest"}
    FINGERPRINTS = [
        (0x008AB510D55AF5A3, "scenario_anaconda.brick"),
        (0x00A0CD2B099538B1, "override_trompo.brick"),
        (0x00E3D19796C52D70, "intel_6core_hippo.brick"),
    ]


# --- Hokkaido (partition 22, "hokkaido") ------------------------------------------------------------------------------
    # Starts with an NPC on them that the start-company check (scene_audit.start_company: an NPC up at load or
    # pooled within 3 m of a start, 8 m in a trespassing area) lets pass: {(start entity id, NPC entity id): why}. Found
    # when the check came in (2026-11-29) and left as they are, pending review: none was moved or deleted.
    START_COMPANY_ALLOWANCES = {
        (0xEE87DB326B6DCE06, 0x6A09AB8604E17E87): "HeroSpawn_Jungle: Blair Reddington "
                                                  "(CHAR_CHAR_Anaconda_Target_BlairReddington_M_PRO135641), act "
                                                  "Act_MR_Stand_Confident_ArmsCrossed 1.13 m, trespassing area Jungle",
        (0xEE87DB326B6DCE06, 0xC1D51883372FAA3F): "HeroSpawn_Jungle: CHAR_Colombia_Guard_Mansion_M_PRO00003 "
                                                  "(CHAR_Colombia_Guard_Mansion_M_PRO00003), act "
                                                  "Act_MR_Guard_Stand_ArmsCrossed 1.63 m, trespassing area Jungle",
        (0xEE87DB326B6DCE06, 0x3C4FC796B972C659): "HeroSpawn_Jungle: Mario Ramsey "
                                                  "(CHAR_Colombia_Worker_Chef_M_PRO80552), its start 3.04 m, "
                                                  "trespassing area Jungle",
        (0xEE87DB326B6DCE06, 0x88D727BD87650CCE): "HeroSpawn_Jungle: CHAR_Colombia_Guard_Mansion_M_PRO00001 "
                                                  "(CHAR_Colombia_Guard_Mansion_M_PRO00001), its start 7.68 m, "
                                                  "trespassing area Jungle",
        (0xEE87DB326B6DCE06, 0xC47EFE278B61A5C9): "HeroSpawn_Jungle: CHAR_Colombia_Guard_Mansion_M_PRO00002 "
                                                  "(CHAR_Colombia_Guard_Mansion_M_PRO00002), its start 3.72 m, "
                                                  "trespassing area Jungle",
        (0x36B29A18C8DA2AC3, 0x6A515B9EE3DC773D): "HeroSpawn_Bridge: Gustavo Paci "
                                                  "(CHAR_Colombia_Civilian_Tourist_F_PRO80543), act "
                                                  "Act_FR_Stand_Phone_Read 1.19 m",
        (0x36B29A18C8DA2AC3, 0xD76EE9AC1B4A4237): "HeroSpawn_Bridge: Efrem Paolini "
                                                  "(CHAR_Colombia_Civilian_Tourist_F_PRO00001), act "
                                                  "Act_FR_Stand_ArmsCrossed 1.22 m",
    }

class Reflection(SpotFix):
    """The Reflection (scenario_bellini, the Mirror World): two stashes against its new props, two spots and a mule
    in areas its navmesh leaves out, and the lobby supplier with three of its acts 3.3-4.3 m away.

    - Stash10 (Spawnable_07) stands 0.45 m in front of a 2 m divider: 4.6 m west, against the building's wall by the
      tall window.
    - Stash09 (Spawnable_14) stands 0.5 m in front of a mirror window: 6.1 m north-west, against the staff corridor's
      wall.
    - Supplier01 (Helper_Evergreen_SupplierPackage_01): three bellini acts within 5 m (3.3 m nearest): 10 m west along
      the same floor (the nearest act 6.1 m away).
    - Stash01 (the garage, by exit 02), Stash08 and Mule04: no floor near them on Reflection's navmesh. Their slots
      name Stash04 (the basement corridor by the garage), Stash07 (5 m from Stash08) and Mule08.
    Exit 02 (the garage) is switched off at runtime (src/randomizer/core/VariantExits.cpp), not here. Every start moves
    to the Mirror World's (src/randomizer/mod/HeroStart.h)."""
    NAME = "reflection"
    DISPLAY = "The Reflection"
    OPTION = "reflection"
    PARTITION = (22, "hokkaido")
    SCENE_PATH = MISSIONS + "hokkaido/scene_snowcrane_mild_shogi.entity"
    SCENE = 0x00DAC05E7AF4B6E0
    FREELANCER_SCENES = [
        ("mild", [0x00DAC05E7AF4B6E0, 0x00D6C83B2487913C]),  # scene_snowcrane_mild_shogi, mission_mild_shogi
        ("showdown", [0x00E369E26027DEA4, 0x0003B182E78A42B8]),  # scene_snowcrane_hot_shogi, mission_hot_shogi
    ]
    OVERRIDE = (0x001B8721449A41C9, 0x00F4631DF8921D40)  # override_shogi
    FIX_PATH = MISSIONS + "hokkaido/fr_reflection.brick"
    FIX_IDS = (0x0038F581EB60055C, 0x0080449CFFAFEA03)
    FIX_SOURCE = (0x009126337D7A011F, 0x003DA9B47359FFDC)  # vr_overrides_flu_ps4_vr1 (root and one scene), chunk22
    FIX_SOURCE_NAME = "vr_overrides_flu_ps4_vr1"
    APPEND_BRICKS = [(MISSIONS + "hokkaido/scenario_bellini.brick", 0x002DAF48CF0FD7E6, 0x00C1F36A786202FF)]
    MOVES = {
        # Each stands as IOI's own crates do, its back to a wall, its open side to the most open floor
        # (placement.moved_problem). The first places, 0.9 m out from the divider (turned half round, its back 0.65-0.85
        # m off it) and 1.4 m out from the mirror window, stood free.
        0x229146F0DA45872A: dict(kind="stash", to=(-118.84, 36.78, -0.47), yaw=39.3,
                                 why="availableStash10 (Spawnable_07): 0.45 m from Divider_Auditorium_Consulate_2m_09; "
                                     "now 4.6 m west, its back to the building's wall by the tall window"),
        0x0EC71FC9DB65DFD4: dict(kind="stash", to=(-37.85, 45.77, -0.47), yaw=44.4,
                                 why="availableStash09 (Spawnable_14): 0.5 m from window_hokkaido_200x360_mirror01; "
                                     "now 6.1 m north-west, its back to the staff corridor's wall"),
        0x1DF6C7786C368CE3: dict(kind="supplier", to=(-41.76, 45.37, -0.47),
                                 why="availableSupplier01 (SupplierPackage_01): three bellini acts 3.3-4.3 m away"),
    }
    REPOINTS = {
        "availableStash01": (0xD0A3101C8530B112, 0x2FEF65F84D0D9AE7,
                             "Spawnable (the garage, -68, -63, -9): sealed off -> Spawnable_03 (-14, -19, -5)"),
        "availableStash08": (0x3ECC61E8E7B60C1D, 0x28F104031598DD82,
                             "Spawnable_06 (-39, 12, -0.5): sealed off -> Spawnable_05 (-34, 9, -0.5)"),
        "availableMule04": (0x2ACBCA4B68A8D30C, 0x0EC14DE8AE808F96,
                            "MoneyMuleSetup_Unique_03 (-86, 62, 8): sealed off -> MoneyMuleSetup_Unique_06 "
                            "(-78, 17, -0.7)"),
    }
    BROKEN = {
        0x229146F0DA45872A: "Divider_Auditorium_Consulate_2m_09 0.45 m away",
        0x0EC71FC9DB65DFD4: "window_hokkaido_200x360_mirror01 0.52 m away",
        0x1DF6C7786C368CE3: "three bellini acts 3.3-4.3 m away",
        0xD0A3101C8530B112: "sealed off (the garage)",
        0x3ECC61E8E7B60C1D: "sealed off",
        0x2ACBCA4B68A8D30C: "sealed off",
    }
    FINGERPRINTS = [
        (0x002DAF48CF0FD7E6, "scenario_bellini.brick"),
        (0x001B8721449A41C9, "override_shogi.brick"),
        (0x009126337D7A011F, "vr_overrides_flu_ps4_vr1.brick"),
    ]


# --- Dartmoor (partition 3, "ancestral") ------------------------------------------------------------------------------

class Dartmoor(SpotFix):
    PARTITION = (3, "ancestral")
    SCENE_PATH = MISSIONS + "ancestral/scene_ancestral_mild_bridge.entity"
    SCENE = 0x007A3439FFD302E7
    # Garden Show and Sloth are offered on the mild scene only (Variants.cpp kDartmoorHot).
    FREELANCER_SCENES = [
        ("mild", [0x007A3439FFD302E7, 0x0050299D79861FA5]),  # scene_ancestral_mild_bridge, mission_mild_bridge
    ]
    OVERRIDE = (0x00E188E8DD90384D, 0x00C41F19933FF745)  # override_bridge
    FIX_SOURCE = (0x0018590AE0DD463E, 0x00670FD2E30A993D)  # vr_overrides_ancestral_bulldog (its root only), chunk3
    FIX_SOURCE_NAME = "vr_overrides_ancestral_bulldog"


# Dartmoor's spots, by entity id (override_bridge).
D_SAFE_01, D_SAFE_02, D_SAFE_03 = 0x888F49A793301A74, 0x884792F5BEC3023A, 0xBD6ABCD07B5F2E7B
D_SAFE_04, D_SAFE_05, D_SAFE_06 = 0xA82F1E5F6AF5FA37, 0x54B38367445FBC70, 0x879FE5B0EC978106
D_SAFE_07, D_SAFE_08 = 0xFD4F231521CEC54E, 0x4F41CF6A034C79AE  # Safe_Unique_08 (availableSafe07), _07 (Safe08)
D_STASH = {  # slot number: entity
    1: 0x9BF4159276890D8A, 2: 0xA15CA563A2CAE29B, 3: 0x235E2271403DC301, 4: 0x010E60E569EA3A41,
    5: 0x913E319E05A366D1, 6: 0xB0475C815D271FDA, 7: 0xB8A0FAB33F650CCD, 8: 0x2A0974481EFC2B40,
    9: 0xC04B5404FA159AC8, 10: 0x7210C1B4C917DF00, 11: 0x5F30820D1A40248D, 12: 0x40E6670AA7BD25DD,
    13: 0xF8A60AA270230E2B, 14: 0x93A9DD5681B9DA67, 15: 0x4964FE8017C336ED, 16: 0x5E3CD65A1A3DDBB7,
}
D_MULE = {1: 0xC0234736AF86C7D3, 2: 0xE15F14C8CB2834C1, 3: 0xAC6A7F799BC39BCC, 4: 0xE5E534F01E4B26A4,
          5: 0xD7CCC78BE2CC81C1, 6: 0x6486B48AB7BF12EE, 7: 0x9C83B7356FF965B2, 8: 0xFE147CE475557DF9}

# Garden Show's safes, out of the closed mansion with their clues, guards and guards' acts (GardenShow): (entity, kind,
# world position on the walking floor, why). Chosen on Garden Show's navmesh (007E5EF2677D6424) with the
# show's acts and props, the stash and supplier moves of the same fix brick in place; the place names are the folders
# of scenario_bulldog's entities there. Each safe stands with its back against the outside of the mansion's walls (or
# the front terrace's wall), its door to open floor (placement.moved_problem; its yaw: GARDEN_SAFE_YAW). The first
# places (2026-11-15) were searched for open floor, 1.4 m from the navmesh's edge with no prop within 1.2 m: in game
# the safes stood free, and Safe02 stood on the landing halfway up the back terrace's steps (9.00, 65.00, 3.02).
GARDEN_SAFES = [
    # availableSafe01: Safe_Unique_01 (30, 46, 11) -> the back garden's east end
    (0x888F49A793301A74, "safe", (29.39, 60.56, 1.06),
     "availableSafe01 (Safe_Unique_01): the back garden's east end, against the mansion's north wall below the "
     "balconies"),
    (0x72CAC2958BAEC7EF, "clue", (33.45, 59.75, 1.07),
     "availableSafe01 Clue01 (Documents_Unique): floor, in a corner of two walls (skunk_ivy_vine_bundle_c), 4.1 m "
     "east of the safe"),
    (0xBAE9075C8CA3F256, "clue", (24.15, 63.25, 1.07),
     "availableSafe01 Clue02 (Tablet_Unique): floor, against a wall (a_ext_ledge_4x020_blank_a), 5.9 m north-west of "
     "the safe"),
    (0xCA035245AA2A8BC9, "clue", (31.75, 70.02, 0.11),
     "availableSafe01 Clue03 (Laptop_Unique): floor, against a wall (balustre_italian_150_cm_c), 9.7 m north of the "
     "safe"),
    (0x5FEECFFF5D0D08F0, "clue", (26.00, 69.86, 0.01),
     "availableSafe01 Clue04 (Tablet_Unique_08): floor, against a wall (balustre_italian_250_cm_c), 9.9 m north of "
     "the safe"),
    (0xA8DF61532D9F9305, "clue", (17.65, 63.25, 1.06),
     "availableSafe01 Clue05 (Documents_Unique_10): floor, against a wall (a_ext_basetrim_4x1_blank_a), 12.0 m west "
     "of the safe"),
    # availableSafe02: Safe_Unique_02 (3, 57, 18) -> the west terrace's north end
    (0x884792F5BEC3023A, "safe", (-48.45, 43.39, 3.94),
     "availableSafe02 (Safe_Unique_02): the west terrace's north end, against the west wing's wall (its first wall "
     "place on the back terrace stood against a wicker chest one hides bodies in)"),
    (0x375275FF078C9940, "clue", (-51.89, 30.54, 4.01),
     "availableSafe02 Clue01 (Documents_Unique_05): on table_metal_plain_1m_b, on the rubber mat laid over its top "
     "(rubber_floor_cover_a, 4.00), 13.3 m south of the safe (at 3.98 it lay under the mat, barely scannable: "
     "playtest, 2026-12-05)"),
    (0x93A64ADE4D0A4E5D, "clue", (-35.84, 28.43, 5.06),
     "availableSafe02 Clue02 (Tablet_Unique_05): on the top of Catering_Box_Mobile_A_00_01, 19.6 m "
     "south-east of the safe"),
    (0x3272E2764B79AB8C, "clue", (-53.24, 23.70, 4.16),
     "availableSafe02 Clue03 (Laptop_Unique_02): on paris_terrace_table_tall_b_00_03, 20.3 m south of the safe"),
    (0x64C339B95485D89C, "clue", (-37.71, 54.53, 4.54),
     "availableSafe02 Clue04 (Documents_Unique_15): on table_garden_wicker_b, 15.5 m north-east of the safe"),
    (0xBE65A5CD22668BCB, "clue", (-37.50, 37.00, 5.00),
     "availableSafe02 Clue05 (Tablet_Unique_13): on Table_Cast_Iron_1m_B (its ashtray and newspaper at 4.99-5.00), "
     "12.7 m south-east of the safe, 2.3 m from its wall place (the newspaper 0.34 m off once failed the clash "
     "check)"),
    # availableSafe03: Safe_Unique_03 (22, 40, 11) -> the east service yard
    (0xBD6ABCD07B5F2E7B, "safe", (41.03, 28.82, 2.95),
     "availableSafe03 (Safe_Unique_03): the east service yard, against the east wing's wall"),
    (0x8D9F832AFD4A5186, "clue", (46.04, 42.93, 0.98),
     "availableSafe03 Clue01 (Documents_Unique_01): on the top of Barrel_Metal_A_00_02, 15.0 m north of the safe"),
    (0x2B9F414E7E0E2298, "clue", (14.35, 41.73, 5.01),
     "availableSafe03 Clue02 (Tablet_Unique_01): on Cabinet_Wooden_Tuscan_A_03, 29.6 m north-west of the safe"),
    (0x4EA3067817F7416D, "clue", (41.09, 35.49, 3.95),
     "availableSafe03 Clue03 (Documents_Unique_02): floor, against a wall (mansion_exterior_h), 6.7 m north of the "
     "safe"),
    (0x41BE852A80BCD70E, "clue", (40.34, 10.74, 3.02),
     "availableSafe03 Clue04 (Tablet_Unique_10): floor, against a wall (side_right_b), 18.1 m south of the safe"),
    (0x676E53892833F2D6, "clue", (35.85, 9.15, 3.06),
     "availableSafe03 Clue05 (Documents_Unique_12): floor, in a corner of two walls (mansion_exterior_e), 20.3 m "
     "south of the safe"),
    # availableSafe04: Safe_Unique_04 (-29, 54, 4) -> the back terrace's west end
    (0xA82F1E5F6AF5FA37, "safe", (-39.63, 55.38, 4.00),
     "availableSafe04 (Safe_Unique_04): the back terrace's west end, against the west wing's north wall"),
    (0xD6B940ED5A28B26D, "clue", (-14.45, 41.97, 5.03),
     "availableSafe04 Clue01 (Documents_Unique_07): on Table_Drawer_Antique_A_Black_A_01, 28.5 m south-east of the "
     "safe (on Chair_Antique_A_00_03 it lay in a handbag)"),
    (0x2928542731D3A4C8, "clue", (-43.85, 52.85, 2.92),
     "availableSafe04 Clue02 (Tablet_Unique_06): floor, in a corner of two walls (a_ext_basetrim_050x1_cornerout_a), "
     "4.9 m south-west of the safe"),
    (0x6AF4C7258456FFB3, "clue", (-43.07, 54.77, 2.94),
     "availableSafe04 Clue03 (Documents_Unique_06): floor, against a wall (a_ext_basetrim_050x1_cornerout_a), 3.5 m "
     "west of the safe"),
    (0xABE283FBE2F5D52F, "clue", (-35.44, 54.72, 4.00),
     "availableSafe04 Clue04 (Documents_Unique_16): floor, against a wall (a_ext_wall_3x7_window_a_frame), 4.2 m east "
     "of the safe"),
    (0x5DECF30575387828, "clue", (-30.85, 57.25, 4.00),
     "availableSafe04 Clue05 (Tablet_Unique_14): floor, against a wall (a_ext_wall_1x7_window_a_frame), 9.0 m east of "
     "the safe"),
    # availableSafe05: Safe_Unique_05 (33, 7, 4) -> the front drive
    (0x54B38367445FBC70, "safe", (33.11, -0.55, 3.01),
     "availableSafe05 (Safe_Unique_05): the front drive, against the east wing's front wall"),
    (0x7CF1B10856DDEF42, "clue", (26.25, 0.15, 3.04),
     "availableSafe05 Clue01 (Documents_Unique_04): floor, against a wall (skunk_ivy_vine_bundle_c), 6.9 m west of "
     "the safe"),
    (0x874F0B83E47127C6, "clue", (35.85, 6.65, 3.05),
     "availableSafe05 Clue02 (Tablet_Unique_02): floor, against a wall (mansion_exterior_e), 7.7 m north of the safe"),
    (0x69F71B6206DA5128, "clue", (23.75, 0.15, 3.04),
     "availableSafe05 Clue03 (Laptop_Unique_01): floor, against a wall (skunk_ivy_vine_bundle_a), 9.4 m west of the "
     "safe"),
    (0x6B4DDE6B272E5481, "clue", (11.98, -1.79, 4.02),
     "availableSafe05 Clue04 (Tablet_Unique_11): floor, against a wall (a_ext_basetrim_020x1_cornerout45_a), 21.2 m "
     "west of the safe"),
    (0x8B4C8E471506C2DE, "clue", (8.75, -5.95, 4.05),
     "availableSafe05 Clue05 (Documents_Unique_13): floor, against a wall (a_ext_pillar_1x7_square45_a), 25.0 m west "
     "of the safe"),
    (0xD53E65BB07050966, "guard", (30.50, -2.50, 3.03),
     "availableSafe05's guard (Setpiece_Evergreen_SafeActor_Unique), at his first act"),
    (0x4668BDF6A0CC11BB, "act", (30.50, -2.50, 3.03),
     "availableSafe05's guard act act_mr_stand_smoke_armscrossed, 3.3 m south-west of the safe"),
    (0x1D6EA1E56453D4ED, "act", (40.50, -3.50, 2.97),
     "availableSafe05's guard act act_mr_guard_stand_armsback, 8.0 m east of the safe"),
    (0x0C9D3F005B430A52, "act", (35.00, -8.00, 2.95),
     "availableSafe05's guard act act_mr_stand_mirror_freshenup, 7.7 m south of the safe"),
    # availableSafe06: Safe_Unique_06 (22, 11, 11) -> the front drive
    (0x879FE5B0EC978106, "safe", (17.97, -2.55, 3.04),
     "availableSafe06 (Safe_Unique_06): the front drive, against the front terrace's wall"),
    (0xCCA859E0F261B2A1, "clue", (6.25, -15.70, 4.00),
     "availableSafe06 Clue01 (Documents_Unique_08): floor, against a wall (a_ext_basetrim_4x1_blank_a), 17.6 m "
     "south-west of the safe (1.5 m west of its first wall place, where the navmesh ends at a handrail)"),
    (0xA8A87D03DD514E28, "clue", (6.25, -8.85, 3.99),
     "availableSafe06 Clue02 (Tablet_Unique_07): floor, against a wall (a_ext_basetrim_050x1_cornerout_a), 13.3 m "
     "south-west of the safe"),
    (0x20AA7FE24CEF85A7, "clue", (16.15, 0.25, 3.96),
     "availableSafe06 Clue03 (Documents_Unique_09): floor, against a wall (a_ext_basetrim_1x1_blank_a), 3.3 m "
     "north-west of the safe"),
    (0xA2C6CC9D56AA5234, "clue", (3.75, -7.85, 4.00),
     "availableSafe06 Clue04 (Tablet_Unique_15): floor, against a wall (a_ext_basetrim_2x1_blank_a), 15.2 m west of "
     "the safe"),
    (0x99FC2FC5B1CDD4E7, "clue", (3.75, -16.05, 4.00),
     "availableSafe06 Clue05 (Tablet_Unique_16): floor, in a corner of two walls (a_ext_basetrim_050x1_cornerin_a), "
     "19.6 m south-west of the safe"),
    (0x466E651506191C30, "guard", (18.67, -6.49, 3.00),
     "availableSafe06's guard (Setpiece_Evergreen_SafeActor_Unique_01), at his first act"),
    (0x2894162956815C40, "act", (18.67, -6.49, 3.00),
     "availableSafe06's guard act act_mr_guard_stand_armsback, 4.0 m south of the safe"),
    (0x8D5B9830378B4183, "act", (20.97, -2.55, 3.04),
     "availableSafe06's guard act act_mr_stand_warmhands_100cm, 3.0 m east of the safe"),
    (0x1533976A4D51B7D9, "act", (19.90, -4.85, 3.04),
     "availableSafe06's guard act act_mr_stand_wall_lean_phone_text_shoulder_right, 3.0 m south-east of the safe"),
    # availableSafe07: Safe_Unique_08 (-18, 17, 18) -> the front grounds' west end
    (0xFD4F231521CEC54E, "safe", (-30.63, -0.47, 2.99),
     "availableSafe07 (Safe_Unique_08): the front grounds' west end, against the west wing's ivy-covered front wall, "
     "6.5 m west of its first wall place (a bush one hides in 1.4 m off it)"),
    (0x52F8D35BCE12B4B5, "clue", (-38.17, 15.64, 4.09),
     "availableSafe07 Clue01 (Tablet_Unique_04): on the top of market_stand_d_02, 17.8 m north-west of the safe"),
    (0x5099FD25AAB33DCE, "clue", (-32.82, 2.53, 3.04),
     "availableSafe07 Clue02 (Documents_Unique_03): floor, against a wall (skunk_ivy_vine_bundle_c), 3.7 m north-west "
     "of the safe"),
    (0x500B9AAD1088F828, "clue", (-34.08, 4.41, 2.96),
     "availableSafe07 Clue03 (Tablet_Unique_03): floor, against a wall (skunk_ivy_vine_bundle_c), 6.0 m north-west of "
     "the safe"),
    (0x737CEEBE6B0072D9, "clue", (-24.85, 0.18, 2.92),
     "availableSafe07 Clue04 (Tablet_Unique_12): floor, against a wall (side_front_f), 5.8 m east of the safe"),
    (0xB3AF6649B9C51756, "clue", (-20.96, -1.76, 2.95),
     "availableSafe07 Clue05 (Documents_Unique_14): floor, against a wall (skunk_ivy_vine_bundle_a), 9.8 m east of "
     "the safe"),
    # availableSafe08: Safe_Unique_07 (-13, 29, 18) -> the west terrace's south end
    (0x4F41CF6A034C79AE, "safe", (-33.39, 20.45, 3.01),
     "availableSafe08 (Safe_Unique_07): the west terrace's south end, against the west wing's wall (its first wall "
     "place had a wicker chest one hides bodies in 1.5 m off it)"),
    (0x11D7EF970E737E19, "clue", (-33.39, 39.88, 4.00),
     "availableSafe08 Clue01 (Documents_Unique_11): floor, in a corner of two walls (side_left_e), 19.4 m north of the "
     "safe (at (-33.68, 13.31, 3.75) it hung 0.75 m over Chair_Cast_Iron_A's origin, at the height of the cups on "
     "the table beside it)"),
    (0xBF8104E685FB290A, "clue", (-44.33, 20.26, 4.18),
     "availableSafe08 Clue02 (Laptop_Unique_03): on paris_terrace_table_tall_b_00_03, 10.9 m west of the safe"),
    (0x5DFE644A65709099, "clue", (-32.85, 14.05, 2.94),
     "availableSafe08 Clue03 (Tablet_Unique_09): floor, against a wall (skunk_ivy_vine_bundle_c), 6.4 m south of the "
     "safe (at (-41.19, 11.88, 4.02) it hung 1.15 m over Plastic_Chair_B_00_01's origin, at the height of the stall "
     "beside it)"),
    (0xD0B89A32668731B6, "clue", (-27.43, 35.90, 4.75),
     "availableSafe08 Clue04 (Documents_Unique_17): on Table_Wood_Rustic_2m_A, 16.6 m north of the safe"),
    (0xA97B42CC480EF9CE, "clue", (-27.41, 37.94, 4.75),
     "availableSafe08 Clue05 (Tablet_Unique_17): on Table_Wood_Rustic_2m_A_01, 18.5 m north of the safe"),
]

# Garden Show's moved clues that lie on a surface (spotfix_spec.GARDEN_SAFES; the surface each lies on), and why the
# others lie on the floor (placement's rules: a clue lies on a surface within 30 m of its safe when there is a free one;
# tools/variants/clue_surfaces.py found them, 2026-12-04; again 2026-12-05 with the surface measured: the floor under
# a clue the highest beside it, nothing lying over it by its model bounds, a seat's height its own item's, a newspaper
# on a cafe table no clash: seven clues moved, three of them off the floor onto a surface, two off a chair onto
# the floor; a floor clue by a handrail moved 1.5 m along its wall). A clue on the floor lies
# against a wall (placement's rule 6: the mansion's walls and their ivy, a terrace's wall, a balustrade), never out on
# open floor: in playtesting two of them lay in the middle of the grounds' paths, where they first went 4-14 m round
# their safes. clue_surfaces.py found the wall places (2026-12-04), near the old ones; the front drive has few walls
# for its two safes' ten floor clues, so some lie up to 25 m off along the front terrace.
GARDEN_TABLE_CLUES = {
    0x375275FF078C9940: "table_metal_plain_1m_b",
    0x93A64ADE4D0A4E5D: "Catering_Box_Mobile_A_00_01",
    0x3272E2764B79AB8C: "paris_terrace_table_tall_b_00_03",
    0x64C339B95485D89C: "table_garden_wicker_b",
    0xBE65A5CD22668BCB: "Table_Cast_Iron_1m_B",
    0x8D9F832AFD4A5186: "Barrel_Metal_A_00_02",
    0x2B9F414E7E0E2298: "Cabinet_Wooden_Tuscan_A_03",
    0xD6B940ED5A28B26D: "Table_Drawer_Antique_A_Black_A_01",
    0x52F8D35BCE12B4B5: "market_stand_d_02",
    0xBF8104E685FB290A: "paris_terrace_table_tall_b_00_03",
    0xD0B89A32668731B6: "Table_Wood_Rustic_2m_A",
    0xA97B42CC480EF9CE: "Table_Wood_Rustic_2m_A_01",
}
_ON_THE_FLOOR = ", so it lies on the floor against a wall"
_FRONT_DRIVE = ("no surface within 30 m of the safe the build can confirm: the front drive's only tops are its "
                "parked cars, whose models (chunk1) the local package copy lacks, so their roofs' height is unknown" +
                _ON_THE_FLOOR)
_SURFACES_TAKEN = ("the free surfaces within 30 m of the safe (tables, seats, crates, carts and other flat tops) hold "
                   "other clues or are crowded with the show's props (the spot fix's 0.6 m clash check)" +
                   _ON_THE_FLOOR)
GARDEN_FLOOR_WHY = dict(
    [(eid, _FRONT_DRIVE) for eid in (
        0x7CF1B10856DDEF42, 0x874F0B83E47127C6, 0x69F71B6206DA5128, 0x6B4DDE6B272E5481, 0x8B4C8E471506C2DE,
        0xCCA859E0F261B2A1, 0xA8A87D03DD514E28, 0x20AA7FE24CEF85A7, 0xA2C6CC9D56AA5234, 0x99FC2FC5B1CDD4E7,
    )] +
    [(eid, _SURFACES_TAKEN) for eid in (
        0x72CAC2958BAEC7EF, 0xBAE9075C8CA3F256, 0xCA035245AA2A8BC9, 0x5FEECFFF5D0D08F0, 0xA8DF61532D9F9305,
        0x4EA3067817F7416D, 0x41BE852A80BCD70E, 0x676E53892833F2D6, 0x2928542731D3A4C8, 0x6AF4C7258456FFB3,
        0xABE283FBE2F5D52F, 0x5DECF30575387828, 0x5099FD25AAB33DCE, 0x500B9AAD1088F828, 0x737CEEBE6B0072D9,
        0xB3AF6649B9C51756, 0x5DFE644A65709099, 0x11D7EF970E737E19,
    )])


# Garden Show's moved safes turned with their back (local -Y) to the wall and their door (local +Y) to open floor.
GARDEN_SAFE_YAW = {
    D_SAFE_01: -3.2, D_SAFE_02: 90.0, D_SAFE_03: -91.0, D_SAFE_04: -1.2, D_SAFE_05: -180.0, D_SAFE_06: -180.0,
    D_SAFE_07: 179.5, D_SAFE_08: 90.0,
}

# Garden Show's moved stashes stand as IOI's own crates do: their back (local +Y) to a wall or something solid, their
# open side (local -Y) to the most open floor (placement.moved_problem, placement.crate_yaw). The first places stood
# half of them out in the open (seen in game), and one crate in a room deeper than wide faced across it, 90 degrees off
# the most open side (placement.crate_yaw kept a vanilla yaw with 1.5 m in front). Each now has a yaw; no closed door,
# vehicle or piece of furniture is the wall behind it, none stands in a doorway or narrows a passage
# (placement.crate_in_the_way), and each has at least 1.95 m of navmesh in front. Stash05 (out of the plant exhibition)
# once stood just inside the greenhouse's north double door, across 1.45 m of its 2.05 m opening ("you have to walk
# around it to get inside"); it now stands outside, no door within 3 m.
GARDEN_STASH_YAW = {1: 0.0, 2: -92.2, 5: -162.3, 7: 90.7, 9: -89.3, 10: 0.0, 11: -90.0, 12: -180.0, 13: 0.0, 14: 88.5,
                    15: -180.0, 16: -180.0}

# Garden Show's moved supplier turned half round. His NPC (Bhavan Supplier, CHAR_Ancestral_Worker_MansionStaff_F, a
# child of the spot turned 176 degrees in it) faces his local -Y; with the spot's vanilla rotation (yaw 0) kept he faced
# north (heading 86), at the mansion's south wall: 2.1 m of navmesh in front (2.4 m from his feet, a 1 m-wide
# obstruction there: 4 m either side of it), and the player found him staring at it (seen in game). Half round
# he faces south (heading -94) across the terrace toward the front grounds: over 8 m of
# open navmesh from heading -140 to -50, he faces its middle (placement.supplier_problem: 3.0 m, the full measure).
# His private volume (LaundryRoom, a child of the spot 3.1 m in front of him) turns with him onto that open floor.
GARDEN_SUPPLIER_YAW = -180.0

# Garden Show's security recorder (placement's rules 7 and 8). Dartmoor's only one (SetPiece_Surveillance_Recorder_A,
# 20, 18.3, 4) stands in the mansion the show closes, so with the map alerted and its cameras on, 47 could not erase
# the footage, and the "Destroy Surveillance Recorder" requirement was impossible. Its camera list names all five of
# Dartmoor's cameras by entity, so they stay its own; its desk set (laptop_b_rat and Office_Documents_B_00 of
# override_bridge, children of it 1 m up) moves with it, 0.53 m east and 0.83 m west of its root. It moves onto the
# west terrace's guard area (the show's "Guard Area" trespassing zone, bodyguards only), on the 2 m rustic table there
# against the mansion's north wall (Table_Wood_Rustic_2m_A_02 of scenario_smoothsnake: its long side along the wall,
# its top 0.75 m up by its PRIM's bounds and the items IOI put on it at 4.75): its back to the wall, facing the terrace
# (yaw 0: it faces its local -Y), its stand point in the pocket of floor in front of the table, the documents clear of
# the wall's pilaster at the table's west end and the laptop of the flower boxes on the east wall. The table is 0.25 m
# lower than the template's 1.0 m desk height, so its root (and the stand point with it) is 0.25 m below the floor
# (placement.RECORDER_SINK_M). The user's first choice; the two concrete benches against the same wall
# (Paris_Bench_C, their tops 0.47 m up) would put it 0.53 m below.
D_RECORDER = 0x3AEF1A0CE36CE54A
GARDEN_RECORDER = (-23.02, 39.26, 3.75)
GARDEN_RECORDER_YAW = 0.0
# What the table held, moved off it (PROP_MOVES): the recorder and its desk set fill it. The show's Military Remote
# Explosive (an item spawner) and its office metal box (a white toolbox-like prop) go onto the seat of the porch bench
# 1.5-2 m west along the same wall (Porch_bench_A_03, its seat 0.46 m up, where the show's gym bag lies), as a clue
# goes to the nearest free surface (placement's rule 5).
SMOOTHSNAKE = 0x00E56CA467419D97
GARDEN_TABLE_ITEMS = {
    (SMOOTHSNAKE, 0x8865B0D6F22D8899): dict(
        kind="item", to=(-24.95, 38.55, 4.46),
        why="ItemSpawner (ItemKey_Military Remote Explosive) of scenario_smoothsnake, from the table the recorder "
            "takes (-23.58, 38.90, 4.75) onto the seat of the porch bench beside it"),
    (SMOOTHSNAKE, 0x1F825CD16A08FF0F): dict(
        kind="prop", to=(-24.50, 38.58, 4.46),
        why="office_metalbox_a of scenario_smoothsnake, from the table the recorder takes (-22.95, 39.18, 4.75) "
            "onto the seat of the porch bench beside it, by the remote explosive"),
}


class GardenShow(Dartmoor):
    """The Garden Show (scenario_smoothsnake): the mansion is closed. Its navmesh has no floor in the rooms of all 8
    safes, 9 of the 16 stashes, 3 of the 8 mules and Supplier02 (the audit's 3 m test missed Safe04, Safe05 and
    Stash09, whose nearest floor, 2-2.8 m away, is behind a wall); Stash02 has one of the show's acts 0.34 m from it,
    Stash05 (the plant exhibition) a sign 0.95 m away and no floor there, Stash01 a young maple tree 0.5 m away.

    - Supplier02 (Helper_Evergreen_SupplierPackage, the laundry room upstairs) moves outside, onto the south terrace
      (24 m; the nearest act 7.3 m away), turned half round to face across the terrace (GARDEN_SUPPLIER_YAW).
    - The nine sealed stashes move out of their closed rooms onto the floor round the mansion's outside (5-32 m: the
      terraces, the east service yard, the back garden), Stash02 2.3 m along the terrace off the act, Stash05 out of
      the exhibition to a box hedge south-east of the greenhouse, Stash01 3.4 m off the maple: every stash slot keeps
      a stash of its own. Each stands with its back to a wall or something solid and its open side to the most open
      floor (GARDEN_STASH_YAW).
    - The sealed mule slots name Mule05, Mule08 and Mule01.
    - All eight safes move out of the mansion (none is reachable under the show, so no slot could be re-pointed to
      one), each with its five clues and, for Safe05 and Safe06, its guard and his three acts (GARDEN_SAFES): round
      the mansion's outside, 8-25 m from where they were (the back garden and terrace, the east service yard, the
      front drive, the front grounds' west end, the west terrace), each with its back against a wall and its door
      to open floor, on level ground off any steps (GARDEN_SAFE_YAW).
    - The security recorder, the map's only one, moves out of the mansion with its laptop and documents onto the
      rustic table of the west terrace's guard area, its cameras kept (GARDEN_RECORDER); the remote explosive and the
      metal box on that table move onto the porch bench beside it (GARDEN_TABLE_ITEMS).
    Exit 02's boat sequence with its guard deleted, and the start Evergreen_AlexaBalcony inside, are runtime matters
    (src/randomizer/core/VariantExits.cpp, src/randomizer/core/HeroStart.*)."""
    NAME = "gardenshow"
    DISPLAY = "Garden Show"
    OPTION = "garden_show"
    FIX_PATH = MISSIONS + "ancestral/fr_garden_show.brick"
    FIX_IDS = (0x00B0619C7BEBFEDC, 0x00A3595AEF450311)
    APPEND_BRICKS = [(MISSIONS + "ancestral/scenario_smoothsnake.brick", 0x00E56CA467419D97, 0x0007338CF9FA38AA)]
    MOVES = dict(
        [(0xFF9E9AB27A8DAB46, dict(kind="supplier", to=(-10.00, -4.90, 4.07), yaw=GARDEN_SUPPLIER_YAW,
                                   why="availableSupplier02 (Helper_Evergreen_SupplierPackage, the laundry room "
                                       "upstairs, -7, 16, 18): sealed off"))] +
        [(D_STASH[n], dict(kind="stash", to=to, yaw=GARDEN_STASH_YAW.get(n),
                           why="availableStash%02d (%s): %s" % (n, name, why)))
         for n, name, to, why in (
            (1, "Spawnable", (-124.91, -0.60, 0.01),
             "the young maple maple_fal_tiny_a_09 0.52 m away; now 3.4 m west, its back to the wooden crates"),
            (2, "Spawnable_01", (-33.46, 55.34, 4.00),
             "Act_FR_Stand_RArmSide of the show 0.34 m away; now 2.3 m off, its back to the mansion's wall"),
            (5, "Spawnable_04", (9.75, 122.28, 0.05),
             "in the plant exhibition, a sign 0.95 m away, no floor; now south-east of the greenhouse, its back to a "
             "box hedge"),
            (7, "Spawnable_05 at 25, 21, 4", (40.02, 16.77, 2.90), "sealed off; now against the east wing's wall"),
            (9, "Spawnable_14 at -31, 19, 4", (-30.48, 24.10, 4.00), "sealed off; now against the west wing's wall"),
            (10, "Spawnable_07 at 31, 27, 11", (49.15, 39.60, 2.99),
             "sealed off; now against the brick wall at the east service yard's north end"),
            (11, "Spawnable_08 at 28, 53, 11", (24.00, 56.31, 3.99),
             "sealed off; now on the back terrace, against the mansion's wall by an open window (0.9 m from its "
             "first wall place, which had a wicker chest one hides bodies in 1.6 m off it)"),
            (12, "Spawnable_16 at -30, 50, 11", (-25.62, 54.50, 3.99),
             "sealed off; now on the back terrace, against the mansion's north wall"),
            (13, "Spawnable_09 at 17, 33, 18", (14.04, 0.50, 3.96),
             "sealed off; now on the front terrace, against the mansion's front wall"),
            (14, "Spawnable_10 at 9, 1, 18", (7.97, -2.54, 4.03), "sealed off; now on the front terrace, against a "
                 "wall"),
            (15, "Spawnable_11 at -18, 45, 18", (-27.96, 57.00, 4.00),
             "sealed off; now on the back terrace's west end, against the mansion's north wall"),
            (16, "Spawnable_15 at 12, 53, 18", (15.92, 63.00, 1.06),
             "sealed off; now in the back garden, against the back terrace's wall"))] +
        [(eid, dict(kind=kind, to=to, why=why, yaw=GARDEN_SAFE_YAW.get(eid),
                    **({"table": True} if eid in GARDEN_TABLE_CLUES else
                       {"floor_why": GARDEN_FLOOR_WHY[eid]} if eid in GARDEN_FLOOR_WHY else {})))
         for eid, kind, to, why in GARDEN_SAFES] +
        [(D_RECORDER, dict(kind="recorder", to=GARDEN_RECORDER, yaw=GARDEN_RECORDER_YAW,
                           why="SetPiece_Surveillance_Recorder_A (20, 18.3, 4): sealed off in the closed mansion, "
                               "the map's only recorder; now on the rustic table of the west terrace's guard area"))])
    PROP_MOVES = GARDEN_TABLE_ITEMS
    REPOINTS = dict(
        [("availableMule%02d" % n, (D_MULE[n], D_MULE[to], why)) for n, to, why in (
            (4, 5, "MoneyMuleSetup_Unique_03 (0.3, 27, 18): sealed off"),
            (6, 8, "MoneyMuleSetup_Unique_04 (-39, 48, 11): sealed off"),
            (7, 1, "MoneyMuleSetup_Unique_07 (-24, 6, 4): sealed off"))])
    BROKEN = dict(
        [(0xFF9E9AB27A8DAB46, "sealed off"), (D_STASH[1], "maple_fal_tiny_a_09 0.52 m away"),
         (D_STASH[2], "an act 0.34 m away"), (D_STASH[5], "a sign 0.95 m away, no floor")] +
        [(D_STASH[n], "sealed off") for n in (7, 9, 10, 11, 12, 13, 14, 15, 16)] +
        [(D_MULE[n], "sealed off") for n in (4, 6, 7)] +
        [(eid, "sealed off") for eid, kind, _, _ in GARDEN_SAFES if kind == "safe"])
    FINGERPRINTS = [
        (0x00E56CA467419D97, "scenario_smoothsnake.brick"),
        (0x00E188E8DD90384D, "override_bridge.brick"),
        (0x0018590AE0DD463E, "vr_overrides_ancestral_bulldog.brick"),
    ]


class Sloth(Dartmoor):
    """Sloth (ancestral_harebell: the hoarder's mansion): Stash14 (Spawnable_10) under a suitcase box, pots and fabric
    rolls (0.3-0.6 m), and Safe02 (Safe_Unique_02) with a painting and a chair against it and no floor in front.
    Their slots name Stash03 and Safe04. The papers lying on Stash09 and the creams, documents and globe by safe clues
    are left (CLASH_ACCEPTED): flat or small, the crate and the scan still work."""
    NAME = "sloth"
    DISPLAY = "Sloth"
    OPTION = "sloth"
    FIX_PATH = MISSIONS + "ancestral/fr_sloth.brick"
    FIX_IDS = (0x0064412BCC303F9C, 0x00061D1ACE672DB5)
    APPEND_BRICKS = [(MISSIONS + "ancestral/ancestral_harebell.brick", 0x002F7D8B6D31F6E0, 0x0062F83DFAFC749F)]
    NOT_MOUNTED_OK = [0x00D98058A63761D7]  # outfits_skunk (chunk1): outfits only
    REPOINTS = {
        "availableStash14": (D_STASH[14], D_STASH[3],
                             "Spawnable_10 (9, 1, 18): Suitcase_Box_A_00, two pots and fabric rolls on it"),
        "availableSafe02": (D_SAFE_02, D_SAFE_04,
                            "Safe_Unique_02 (2.5, 57, 18): Painting_Classic_Frame_D_00_06 and "
                            "Chair_Antique_Worn_A_0002 "
                            "against it, no floor in front"),
    }
    BROKEN = {D_STASH[14]: "a suitcase box, pots and fabric on it", D_SAFE_02: "a painting and a chair against it"}
    FINGERPRINTS = [
        (0x002F7D8B6D31F6E0, "ancestral_harebell.brick"),
        (0x00E188E8DD90384D, "override_bridge.brick"),
        (0x0018590AE0DD463E, "vr_overrides_ancestral_bulldog.brick"),
    ]


# --- Mumbai (partition 17, "mongoose") --------------------------------------------------------------------------------

class IllusionsOfGrandeur(SpotFix):
    """Illusions of Grandeur (scenario_kingcobra): its navmesh leaves out the block of the luxury apartments it closes
    (override_blockluxury) and the construction site: Safe01, Safe06, Stash07, Stash13, Stash16 and Mule03 have no
    floor near them; Mule01 is 0.63 m from a parked minibus, with no floor there. Their slots name Safe07, Safe03,
    Stash06 (the water channel, as Stash07 by the water), Stash11, Stash10, Mule05 and Mule02. Freelancer's starts
    HeroSpawn_Barge and HeroSpawn_Bollywood_Dancer, inside too, are the runtime start fix's
    (src/randomizer/core/HeroStart.*). The crate check (scene_audit.crate_faces) finds Stash07, Stash13 and Stash16 with
    no navmesh in front (1.75-3 m under Freelancer's): the same closed block, already re-pointed. The crates their slots
    name now have 3 m in front (spot_fix.check)."""
    NAME = "illusions"
    DISPLAY = "Illusions of Grandeur"
    OPTION = "illusions_of_grandeur"
    PARTITION = (17, "mongoose")
    SCENE_PATH = MISSIONS + "mumbai/scene_mongoose_mild_ludo.entity"
    SCENE = 0x0090306D8E645E2E
    FREELANCER_SCENES = [
        ("mild", [0x0090306D8E645E2E, 0x0085023077F99752]),  # scene_mongoose_mild_ludo, mission_mild_ludo
        ("showdown", [0x005867F42AD9288F, 0x00E3A5B5E3AD1F77]),  # scene_mongoose_hot_ludo, mission_ludo
    ]
    OVERRIDE = (0x00B03EB467FEA625, 0x00184B3FC2B4B0AB)  # override_ludo
    FIX_PATH = MISSIONS + "mumbai/fr_illusions_of_grandeur.brick"
    FIX_IDS = (0x001B235A4E50D08E, 0x00C5EDF2262160B6)
    FIX_SOURCE = (0x00E78C0E8CA566AE, 0x009AEDEC062CD5D7)  # vr_overrides_mongoose (its root only), chunk17
    FIX_SOURCE_NAME = "vr_overrides_mongoose"
    APPEND_BRICKS = [(MISSIONS + "mumbai/scenario_kingcobra.brick", 0x00EFFE23BA968693, 0x008ADD3CCFA5B56E),
                     (MISSIONS + "mumbai/outfits_kingcobra.brick", 0x00EC26C1DF84A092, 0x009F04A42841B328)]
    REPOINTS = {
        "availableSafe01": (0xEE9EB1730DC570C0, 0x68AE4BD2E089B6A5,
                            "Safe_Unique_01 (-48, 40, 15): sealed off -> Safe_Unique_07 (-66, -45, 2)"),
        "availableSafe06": (0x1EDBA0918CDA8EA5, 0x178F6CB0ADA6CFD4,
                            "Safe_Unique_06 (-44, 16, 10): sealed off -> Safe_Unique_03 (-128, -142, 0)"),
        "availableStash07": (0xA3B78AF96B7E6A21, 0xEF9B4F8E5BE7EEFA,
                             "Spawnable_ConstructionSite (11, 21, -1): sealed off -> Spawnable_WaterChannel "
                             "(0, -38, -1)"),
        "availableStash13": (0xD9EE92EE2005ABD2, 0xA50C7C57E4F015F4,
                             "Spawnable_Apartments_05 (-34, 26, 25): sealed off -> Spawnable_Apartments_04 "
                             "(-42, -50, -1)"),
        "availableStash16": (0x4F0BF123639F03FD, 0x5F8167B0F80580D3,
                             "Spawnable_Apartments_08 (-49, 38, 10): sealed off -> Spawnable_Apartments_03 "
                             "(-87, -18, 5)"),
        "availableMule03": (0x0716BC30EB82B7D2, 0x342AC67509FA40EA,
                            "MoneyMuleSetup_Unique_02 (-35, 10, 15): sealed off -> MoneyMuleSetup_Unique_04 "
                            "(-4, -67, 8)"),
        "availableMule01": (0x8B6CFBDECE61D7D1, 0x5C6AD31A69CEDA7A,
                            "MoneyMuleSetup_Unique (-59, 74, -1): Mumbai_Taxi_MiniBus_A_02 0.63 m away, no floor -> "
                            "MoneyMuleSetup_Unique_01 (-117, 6, -1)"),
    }
    BROKEN = {0xEE9EB1730DC570C0: "sealed off", 0x1EDBA0918CDA8EA5: "sealed off", 0xA3B78AF96B7E6A21: "sealed off",
              0xD9EE92EE2005ABD2: "sealed off", 0x4F0BF123639F03FD: "sealed off", 0x0716BC30EB82B7D2: "sealed off",
              0x8B6CFBDECE61D7D1: "Mumbai_Taxi_MiniBus_A_02 0.63 m away"}
    FINGERPRINTS = [
        (0x00EFFE23BA968693, "scenario_kingcobra.brick"),
        (0x00EC26C1DF84A092, "outfits_kingcobra.brick"),
        (0x00B03EB467FEA625, "override_ludo.brick"),
        (0x00E78C0E8CA566AE, "vr_overrides_mongoose.brick"),
    ]


# --- Miami (partition 19, "miami") ------------------------------------------------------------------------------------
    # Starts with an NPC on them that the start-company check (scene_audit.start_company: an NPC up at load or
    # pooled within 3 m of a start, 8 m in a trespassing area) lets pass: {(start entity id, NPC entity id): why}. Found
    # when the check came in (2026-11-29) and left as they are, pending review: none was moved or deleted.
    START_COMPANY_ALLOWANCES = {
        (0x033D8B8196931CDF, 0xD885C73A8CA8BD46): "HeroSpawn_Kashmirian: Kunal Divakar (CHAR_Kunal), its start 0.46 "
                                                  "m, trespassing area Chawl",
        (0x033D8B8196931CDF, 0xC8C9C64C6F4BA856): "HeroSpawn_Kashmirian: Basil Carnaby "
                                                  "(CHAR_CHAR_KingCobra_Unique_BasilCarnaby_M_PRO135659), act "
                                                  "Act_MR_Stand_Sweating 3.92 m, trespassing area Chawl",
        (0x6FDDC61C64DFDAA4, 0x149C52EE7F793A9A): "KingCobra_Chawl_Entrance: Ravi Thakre (CHAR_Taxi driver), its "
                                                  "start 1.71 m",
    }

class Miami(SpotFix):
    PARTITION = (19, "miami")
    SCENE_PATH = MISSIONS + "miami/scene_flamingo_mild_pinochle.entity"
    SCENE = 0x0017CB8C7D1C65D8
    FREELANCER_SCENES = [
        ("mild", [0x0017CB8C7D1C65D8, 0x004D4229C4B64540]),  # scene_flamingo_mild_pinochle, mission_mild_pinochle
        ("showdown", [0x000B15D29325A23F, 0x004515D081FAE064]),  # scene_flamingo_hot_pinochle, mission_hot_pinochle
    ]
    OVERRIDE = (0x006084EBBAE6AF4F, 0x00A8DCCBAECC6674)  # override_pinochle
    FIX_SOURCE = (0x009D5E83492C6928, 0x007297E04AC19324)  # difficulty_easy_miami_cottonmouth (its root only), chunk19
    FIX_SOURCE_NAME = "difficulty_easy_miami_cottonmouth"
    # mission_sambuca's workshop: a roll container, canisters and a trolley round Safe08 (Safe_Unique_07), 0.4-0.8 m,
    # no floor in front. Its slot names Safe04 (Safe_Unique_04, -66, 12, 0).
    REPOINTS = {
        "availableSafe08": (0x03DBA4DE4030A0D2, 0x9B28B05BA5B914F4,
                            "Safe_Unique_07 (-142, -7, 11): boxed in by mission_sambuca's "
                            "Roll_Container_A_Open_B_00_01, "
                            "canisters and Trolly_Wheel_A -> Safe_Unique_04 (-66, 12, 0)"),
    }
    BROKEN = {0x03DBA4DE4030A0D2: "a roll container, canisters and a trolley round it"}


class TheUndying(Miami):
    """The Undying (mission_sambuca): Safe08 boxed in (Miami)."""
    NAME = "undying"
    DISPLAY = "The Undying"
    OPTION = "the_undying"
    FIX_PATH = MISSIONS + "miami/fr_the_undying.brick"
    FIX_IDS = (0x00066AFAE19E328B, 0x002E0052B8353CCE)
    APPEND_BRICKS = [(MISSIONS + "miami/mission_sambuca.brick", 0x00D7DD7E8B8E3723, 0x0052AC190550231C)]
    FINGERPRINTS = [
        (0x00D7DD7E8B8E3723, "mission_sambuca.brick"),
        (0x006084EBBAE6AF4F, "override_pinochle.brick"),
        (0x009D5E83492C6928, "difficulty_easy_miami_cottonmouth.brick"),
    ]
    # Starts with an NPC on them that the start-company check (scene_audit.start_company: an NPC up at load or
    # pooled within 3 m of a start, 8 m in a trespassing area) lets pass: {(start entity id, NPC entity id): why}. Found
    # when the check came in (2026-11-29) and left as they are, pending review: none was moved or deleted.
    START_COMPANY_ALLOWANCES = {
        (0x778EADC343BAB4D9, 0x7F1262B3C6521B46): "Start_Kronstad_Engineer: Antonio Suarez "
                                                  "(CHAR_Miami_Guard_KronstadtSecurity_M_PRO75015), act "
                                                  "Act_MR_Guard_Stand_ArmsBack_04 4.91 m, trespassing area Expo 1st "
                                                  "Floor Conference Office, Zone",
        (0x778EADC343BAB4D9, 0xA9FB6A1E8203B225): "Start_Kronstad_Engineer: Antonio Suarez "
                                                  "(CHAR_Miami_Worker_KronstadtEngineer_M_PRO75008), act "
                                                  "Act_MR_Sit_Chair_Table_Type_Keyboard_Enter_B_R 2.08 m, trespassing "
                                                  "area Expo 1st Floor Conference Office, Zone",
        (0x778EADC343BAB4D9, 0x080F3FF666EED0BE): "Start_Kronstad_Engineer: Johnny Himenez "
                                                  "(CHAR_Miami_Guard_KronstadtSecurity_M_PRO00003), its start 7.74 m, "
                                                  "trespassing area Expo 1st Floor Conference Office, Zone",
        (0x778EADC343BAB4D9, 0xC8B67461047BF2DD): "Start_Kronstad_Engineer: Antonio Suarez "
                                                  "(CHAR_Miami_Worker_KronstadtEngineer_F_PRO75009), act "
                                                  "Act_MR_Stand_Take_Notes 6.27 m, trespassing area Expo 1st Floor "
                                                  "Conference Office, Zone",
        (0x778EADC343BAB4D9, 0x9FAC4737F5D8E3BB): "Start_Kronstad_Engineer: Johnny Himenez "
                                                  "(CHAR_Miami_Guard_KronstadtSecurity_M_PRO00002), its start 0.66 m, "
                                                  "trespassing area Expo 1st Floor Conference Office, Zone",
    }


class TheUndyingReturns(Miami):
    """The Undying Returns (scenario_sambuca2, which loads mission_sambuca): Safe08 boxed in, as The Undying's."""
    NAME = "undyingreturns"
    DISPLAY = "The Undying Returns"
    OPTION = "the_undying_returns"
    FIX_PATH = MISSIONS + "miami/fr_the_undying_returns.brick"
    FIX_IDS = (0x000A4C6A5974F532, 0x008921F9CCF4DC43)
    APPEND_BRICKS = [(MISSIONS + "miami/scenario_sambuca2.brick", 0x00BE05F31F56D254, 0x00CC729D30C5F4EB)]
    FINGERPRINTS = [
        (0x00BE05F31F56D254, "scenario_sambuca2.brick"),
        (0x00D7DD7E8B8E3723, "mission_sambuca.brick"),
        (0x006084EBBAE6AF4F, "override_pinochle.brick"),
        (0x009D5E83492C6928, "difficulty_easy_miami_cottonmouth.brick"),
    ]


# --- Paris (partition 27, "paris") ------------------------------------------------------------------------------------
    # Starts with an NPC on them that the start-company check (scene_audit.start_company: an NPC up at load or
    # pooled within 3 m of a start, 8 m in a trespassing area) lets pass: {(start entity id, NPC entity id): why}. Found
    # when the check came in (2026-11-29) and left as they are, pending review: none was moved or deleted.
    START_COMPANY_ALLOWANCES = {
        (0x778EADC343BAB4D9, 0x7F1262B3C6521B46): "Start_Kronstad_Engineer: Antonio Suarez "
                                                  "(CHAR_Miami_Guard_KronstadtSecurity_M_PRO75015), act "
                                                  "Act_MR_Guard_Stand_ArmsBack_04 4.91 m, trespassing area Expo 1st "
                                                  "Floor Conference Office, Zone",
        (0x778EADC343BAB4D9, 0xA9FB6A1E8203B225): "Start_Kronstad_Engineer: Antonio Suarez "
                                                  "(CHAR_Miami_Worker_KronstadtEngineer_M_PRO75008), act "
                                                  "Act_MR_Sit_Chair_Table_Type_Keyboard_Enter_B_R 2.08 m, trespassing "
                                                  "area Expo 1st Floor Conference Office, Zone",
        (0x778EADC343BAB4D9, 0x080F3FF666EED0BE): "Start_Kronstad_Engineer: Johnny Himenez "
                                                  "(CHAR_Miami_Guard_KronstadtSecurity_M_PRO00003), its start 7.74 m, "
                                                  "trespassing area Expo 1st Floor Conference Office, Zone",
        (0x778EADC343BAB4D9, 0xC8B67461047BF2DD): "Start_Kronstad_Engineer: Antonio Suarez "
                                                  "(CHAR_Miami_Worker_KronstadtEngineer_F_PRO75009), act "
                                                  "Act_MR_Stand_Take_Notes 6.27 m, trespassing area Expo 1st Floor "
                                                  "Conference Office, Zone",
        (0x778EADC343BAB4D9, 0x9FAC4737F5D8E3BB): "Start_Kronstad_Engineer: Johnny Himenez "
                                                  "(CHAR_Miami_Guard_KronstadtSecurity_M_PRO00002), its start 0.66 m, "
                                                  "trespassing area Expo 1st Floor Conference Office, Zone",
    }

class TheBanker(SpotFix):
    """The Banker (scenario_frenchmartini): Stash15 (Spawnable_15) behind an antique leather sofa (0.72 m, no floor
    there) with a table lamp 0.4 m above it. Its slot names Stash10 (Spawnable_10, -148, -9, -0.5). The crate check
    (scene_audit.crate_faces) finds Stash15's open side against the sofa (no navmesh in front, 3 m
    under Freelancer's): the same sofa, already re-pointed; Stash10 has 2.3 m in front (spot_fix.check)."""
    NAME = "banker"
    DISPLAY = "The Banker"
    OPTION = "the_banker"
    PARTITION = (27, "paris")
    SCENE_PATH = MISSIONS + "paris/scene_peacock_mild_craps.entity"
    SCENE = 0x0074C54DEDDE9A7A
    FREELANCER_SCENES = [
        ("mild", [0x0074C54DEDDE9A7A, 0x00C257440C6A6F3A]),  # scene_peacock_mild_craps, mission_mild_craps
        ("showdown", [0x00A253096D93422B, 0x00C7C33D9B7F165F]),  # scene_peacock_hot_craps, mission_hot_craps
    ]
    OVERRIDE = (0x00598B6364BC39F5, 0x004ACDA3BB626CA1)  # override_craps
    FIX_PATH = MISSIONS + "paris/fr_the_banker.brick"
    FIX_IDS = (0x006CB049FA39E076, 0x00E8480082F57F32)
    FIX_SOURCE = (0x0002B258EDBAA5CF, 0x007FF49D2B80E28D)  # dressing_mission_peacock (root and one scene), chunk27
    FIX_SOURCE_NAME = "dressing_mission_peacock"
    APPEND_BRICKS = [(MISSIONS + "paris/scenario_frenchmartini.brick", 0x00250CEFFB630F13, 0x004FEBFEEA1D4177)]
    REPOINTS = {
        "availableStash15": (0x0FF6C5C4EA064A8E, 0xB18C7E78D94B12D6,
                             "Spawnable_15 (-192, -12, -0.5): behind sofa_leather_antique_a, under "
                             "Lamp_Table_Iron_Tuscan_A -> Spawnable_10 (-148, -9, -0.5)"),
    }
    BROKEN = {0x0FF6C5C4EA064A8E: "sofa_leather_antique_a 0.72 m away, no floor"}
    FINGERPRINTS = [
        (0x00250CEFFB630F13, "scenario_frenchmartini.brick"),
        (0x00598B6364BC39F5, "override_craps.brick"),
        (0x0002B258EDBAA5CF, "dressing_mission_peacock.brick"),
    ]


# --- Whittleton Creek (partition 16, "skunk") -------------------------------------------------------------------------

class ABitterPill(SpotFix):
    """A Bitter Pill (scenario_gartersnake: the For Sale house as a drug lab, with its own navmesh and two trespassing
    rules of its own, "First Floor" and "Basement" (b8173f8fde526644), whose disguise zones cover the whole house):

    - Safe07 (Safe_Unique_08, the For Sale house's garage, -20.4, -31.5, 5.0) stands inside the display fridge
      Kitchen_Fridge_C_00 (4996bf5145a4c730) the option puts there, 0.91 m in plan from its origin (in game
      the safe was in the fridge), with the option's toys and boxes on two of its clues. Its slot names
      Safe04 (Safe_Unique_04, the BBQ house's basement, -29.8, -0.4, 2.0): the nearest of the other seven, none of
      which the option touches (no prop, no act within 2 m, its clues clear, under none of the option's trespassing
      zones).

    Only spots inside something the option adds move: its trespassing zones alone are no reason (a safe,
    stash or supplier in a hostile area is fine), so Supplier01 (in the hostile basement, a scared
    NPC's act in his private volume) and Stash08 (the attic) stay."""
    NAME = "bitterpill"
    DISPLAY = "A Bitter Pill"
    OPTION = "a_bitter_pill"
    PARTITION = (16, "skunk")
    SCENE_PATH = MISSIONS + "skunk/scene_skunk_mild_solitaire.entity"
    SCENE = 0x00ACF2242E22C7CA
    FREELANCER_SCENES = [
        ("mild", [0x00ACF2242E22C7CA, 0x00B4DA544A107E74]),  # scene_skunk_mild_solitaire, mission_mild_solitaire
        ("showdown", [0x00C48C8FE142BE7F, 0x00106DEEE9EFBB76]),  # scene_skunk_hot_solitaire, mission_hot_solitaire
    ]
    OVERRIDE = (0x002118F4F5EFB3ED, 0x005BC0FB02E9C182)  # override_solitaire
    FIX_PATH = MISSIONS + "skunk/fr_a_bitter_pill.brick"
    FIX_IDS = (0x00FC4CC073DC94D0, 0x0077179A0A86DABC)
    FIX_SOURCE = (0x0096D03899E253FC, 0x00170DE3EAB8B5B4)  # intel_6core_skunk (its root only), chunk16
    FIX_SOURCE_NAME = "intel_6core_skunk"
    APPEND_BRICKS = [(MISSIONS + "skunk/scenario_gartersnake.brick", 0x00794561315ED1ED, 0x003247D5B90E66B3)]
    MOVES = {}
    REPOINTS = {
        "availableSafe07": (0x67BD17D846E3FAEA, 0xBE47BBA78FC7FA4A,
                            "Safe_Unique_08 (-20, -32, 5): inside scenario_gartersnake's Kitchen_Fridge_C_00 -> "
                            "Safe_Unique_04 (-30, -0.4, 2)"),
    }
    BROKEN = {0x67BD17D846E3FAEA: "inside Kitchen_Fridge_C_00 (0.91 m from its origin)"}
    FINGERPRINTS = [
        (0x00794561315ED1ED, "scenario_gartersnake.brick"),
        (0x002118F4F5EFB3ED, "override_solitaire.brick"),
        (0x0096D03899E253FC, "intel_6core_skunk.brick"),
    ]
    # Starts with an NPC on them that the start-company check (scene_audit.start_company: an NPC up at load or
    # pooled within 3 m of a start, 8 m in a trespassing area) lets pass: {(start entity id, NPC entity id): why}. Found
    # when the check came in (2026-11-29) and left as they are, pending review: none was moved or deleted.
    START_COMPANY_ALLOWANCES = {
        (0x8C10E5329A36E3F9, 0xED002DD1212A1CB1): "Evergreen_Spawn_House: Liam Nielsen (UNDERCOVERBBQ07), act "
                                                  "Act_MR_Sit_Couch_Relaxed_01 4.80 m, trespassing area For Sale "
                                                  "First Floor, For Sale house",
        (0x8C10E5329A36E3F9, 0x666A5B608DAD4E4E): "Evergreen_Spawn_House: Galen Vholes "
                                                  "(CHAR_Skunk_Civilian_GalenVholes_M), act "
                                                  "Act_MR_Stand_ArmsSide_Basic 0.77 m, trespassing area For Sale "
                                                  "First Floor, For Sale house",
        (0x8C10E5329A36E3F9, 0x293A070CCD6B3F6F): "Evergreen_Spawn_House: Dale Anderson (Mail man), act "
                                                  "Act_MR_Sit_ChairBasic_LeanForward 3.75 m, trespassing area For "
                                                  "Sale First Floor, For Sale house",
        (0x8C10E5329A36E3F9, 0xB010EA7431DACD10): "Evergreen_Spawn_House: Grant Masterson (Sherif Masterson), act "
                                                  "Act_MR_Sit_ChairBasic_LeanForward 3.75 m, trespassing area For "
                                                  "Sale First Floor, For Sale house",
    }


# In package order (after the full variants of build_bricks.VARIANTS).
SPECS = [Revolutionary, EmbraceOfTheSerpent, Reflection, GardenShow, Sloth, IllusionsOfGrandeur, TheUndying,
         TheUndyingReturns, TheBanker, ABitterPill]
