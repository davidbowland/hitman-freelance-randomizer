"""The full Mutiny's Freelancer layer: what build_bricks.py changes in IOI's two Freelancer bricks of mild Ambrose Island
so they play on The Mutiny's own scene, the island as a pirate-era flashback (the Rockstar pack's special assignment).

The swap loads The Mutiny's scene (scene_grog, which both of its contracts use) with one brick instead of the contract's
mission_mild_poker (and its hard brick, made for the normal island): our copy of it, fr_mission_mild_mutiny, which in
turn loads our copy of override_poker, fr_override_mutiny. As for the other full variants (landslide_spec.py,
patientzero_spec.py), both copies keep every entity id of the original, so the game's CPD keys and the mod's tables
still apply. Both bricks go into Ambrose Island's own package, Runtime/chunk28patch290.rpkg (partition 28, "dugong", an
addon partition at patch level 1: chunk28patch1 came with the 2026-11-26 update and was rebuilt by the 2026-12-11 one).

How The Mutiny differs from Freelancer's Ambrose Island, from the bricks (docs/variants/mutiny-research.md and the
design note docs/superpowers/specs/2026-11-27-mutiny-exits-starts-spec.md):
- scene_grog loads scenario_grog (the flashback: 98 NPCs, its starts, exits, items and navmesh), an unnamed look brick
  (lighting and dressing) and scenario_grog_audio, which loads mission_grog (the story). All three and scenario_grog
  itself load scenario_dugong, the level Freelancer's scene loads too. Their deletes, with each deleted entity's
  logical subtree in scenario_dugong (SUBTREE_BRICKS), take 20,966 of scenario_dugong's 45,003 entities: all its NPCs
  (the 24 pool slots that named them), every start (Gameplay/Starting locations), every exit (Gameplay/Exit
  locations, which all six of Freelancer's exits and their sequences, keys and keywords hang off) and the militia cave.
  build_bricks counts the deletes of every one of those bricks (LOADED_BRICKS) and finds the unnamed look brick by
  the bricks' external scenes (CLOSURE_BY_SCENES).
- scenario_grog sets its own navmesh and reasoning grid on scenario_dugong's PathfinderConfiguration and AI Reasoning
  Grid; override_poker set Freelancer's on the same two: our copy no longer does (REMOVE_PROPERTY_OVERRIDES).
- mission_grog's Diana lines, objectives, hints, contract events and treasure hunt are all inside one folder,
  Mission_Grog: our override deletes it (DELETE_SCENE_SUBTREES), with the one entity outside it, Client done leading.
  No IOI Contracts-mode switch exists for it.
- override_poker's 59 property overrides, 36 deletes and pin overrides into what scenario_grog deletes act on nothing:
  they go (DROP_INERT_OVERRIDES).

How places were judged: every spot, clue, safe guard, mule act, kept target act, exit and start must have navmesh floor
of scene_grog.navp within build_bricks.KEPT_FLOOR_M (EXIT_FLOOR_M for exits) on the default start's island (NAVMESH),
be within build_bricks.REACH_M of an act of scenario_grog (or be listed in REACH_EXCEPTIONS with why), and lie outside
scenario_grog's collision boxes and pathfinder obstacles. Every NPC of our two bricks that starts enabled or is in the
pool must stand and play every act on grog's navmesh (build_bricks.check_own_npcs: grog's floor within
build_bricks.OWN_NPC_FLOOR_M, or about as far as Freelancer's own navmesh's; not on ground grog blocks off; no solid
prop or blocker of grog's on the place): the six that did not (five of override_poker's guards, inside the
flashback's cliffs and rocks, and the Secret Lovers' buddy) are deleted (DELETE_OVERRIDE, DELETE_MISSION); the welder
Jayant Kannan, hemmed in by grog's props, and Mahika Lodi, beside a beam frame the 2026-12-11 update added to the
tavern, leave the pool (DROP_LOCAL_TARGETS). The supply crates open toward floor (build_bricks.check_crates,
against Freelancer's navmesh). The flashback's people live in the town and the pirate camp (x -60..60, y 80..220);
the beaches, the jungle paths and the ruins stand open (grog's navmesh has floor there on the start's island) but
empty, so the spots there are reach exceptions.

Rules: a slot (its CPD index) keeps meaning a usable place of its kind (re-point, never delete); only spot entities
are re-pointed, never the supplier's choice conditions.

Design: from vanilla IOI data only.
"""

ROCKY = "assembly:/_pro/scenes/missions/rocky/"
NAME = "mutiny"
DISPLAY = "The Mutiny"
MISSION_PATH = ROCKY + "fr_mission_mild_mutiny.brick"
OVERRIDE_PATH = ROCKY + "fr_override_mutiny.brick"
# Their resource ids (gen_package_inc.rid of "[path].pc_entitytype" / ".pc_entityblueprint"; in no IOI package and not
# in the hash list).
MISSION_IDS = (0x008144E4F9F6FCED, 0x0095EBC70364103D)
OVERRIDE_IDS = (0x001844C892B87CE0, 0x00EF7C88DDBA1EC8)

# Its package: partition 28 ("dugong" in packagedefinition, an addon partition at patch level 1),
# Runtime/chunk28patch290.rpkg.
PARTITION = (28, "dugong")

# Vanilla resources (TEMP, TBLU), all in chunk28patch1.
SRC_MISSION = (0x00EC6F39AB4C993D, 0x00B37E6B96CDA6B1)   # mission_mild_poker
SRC_OVERRIDE = (0x005764DFC88FED44, 0x00EAC09F607BD5E0)  # override_poker
SRC_NAMES = ("mission_mild_poker", "override_poker")
SCENARIO_GROG = (0x008E2D6C60CD0074, 0x0021DC20B4C35DA3)        # the flashback (9472 entities)
LOOK_GROG = (0x00C515781B880277, 0x008A608320F17367)            # the look brick (unnamed: lights, fog, dressing)
SCENARIO_GROG_AUDIO = (0x00D68CE8A8AF0E12, 0x00ABF4CE2ED7AB99)  # music states; loads mission_grog
MISSION_GROG = (0x00E6BC115A34EA21, 0x00DCABB1D7436466)         # the story (412 entities)
OUTFITS_GROG = (0x00C9EFE559A793C3, 0x00DE4F4DED58D97A)
SCENARIO_DUGONG = (0x00D4CB4858E849BE, 0x003C5911B9591221)      # the level both scenes load (45003 entities)

SCENE = 0x00022817C26FEF69  # scene_grog.entity, the scene the swap loads
SCENE_TBLU = 0x00E1578394001711
SCENE_PATH = ROCKY + "scene_grog.entity"
BASE = SCENARIO_GROG

LOCATION = SCENARIO_DUGONG[0]
EVERGREEN_SETUP = 0x006864DBF5FD7CD4
SCENE_ROCKY_MILD_POKER = (0x0083E8004D67AF65, 0x00507EAA3CBD08C3)  # the contract's scene
# Freelancer's scene, for the own-NPC check's prop test (build_bricks.npc_prop_check: what scene_grog places that it
# does not).
FREELANCER_SCENE = SCENE_ROCKY_MILD_POKER[0]
DIFFICULTY_HARD = 0x008075B16E3D2D49  # difficulty_hard_dugong (left out by the swap)

# grog's navmesh (scene_grog.navp, 1060268 bytes in chunk28patch1): build_bricks.py finds *<HASH>.NAVP in its --navp
# folders. Freelancer's (scene_rocky_mild_poker.navp, override_poker's) for the crate check.
NAVMESH = (0x00889921D7E72641, "scene_grog.navp")
FREELANCER_NAVMESH = (0x00EB68B0CB7348A3, "scene_rocky_mild_poker.navp")
FREELANCER_AIRG = 0x00630004DAD6D55D  # scene_rocky_hot_poker_scene.airg (override_poker sets this one on mild too)

# Where a spot counts as reachable: near an act of scenario_grog's people (build_bricks.REACH_M), and on the navmesh.
REACH_SOURCES = [("scenario_grog", SCENARIO_GROG)]
REACH_MIN_ACTS = 200

# The scene's other bricks, read only: their deletes count (LOADED_BRICKS), and a delete into one of SUBTREE_BRICKS
# takes the deleted entity's logical subtree in it. The look brick has no name in the hash list: the closure follows
# the bricks' external scenes too (CLOSURE_BY_SCENES).
LOADED_BRICKS = [LOOK_GROG, SCENARIO_GROG_AUDIO, MISSION_GROG]
SUBTREE_BRICKS = [SCENARIO_DUGONG, SCENARIO_GROG, MISSION_GROG]
CLOSURE_BY_SCENES = True

# --- fr_mission_mild_mutiny (copy of mission_mild_poker) ------------------------------------------------------------

# mission_mild_poker's own external scenes (evergreen_setup, override_poker, scenario_dugong), then scenario_grog,
# whose people join the pool.
MISSION_SCENES = [EVERGREEN_SETUP, "OVERRIDE", SCENARIO_DUGONG[0], SCENARIO_GROG[0]]

SPAWN_TARGETS = 0x2A4C5AE131266493  # Helper_Evergreen_Spawn_Targets (src/core/SceneKinds.cpp kKnownHelpers)
# mission_mild_poker's pool has 47 slots (its 23 dedicated targets, 24 scenario_dugong NPCs, one listed twice); ours has
# 46: 4 kept dedicated targets and 42 POOL_ADDITIONS.
POOL_SIZE = 46

# The brick's 23 dedicated targets: these 4 have every act on grog's navmesh (floor within 1.5 m, on the start's
# island) and within 15 m of an act of scenario_grog (the town, the market and the dock side) and keep their slot.
# Jayant Kannan, the welder, left the pool when the own-NPC check found his welding yard hemmed in by grog's props
# (2026-11-28), and Mahika Lodi when it found the beam frame the 2026-12-11 update added to the tavern (2026-12-13).
KEEP_LOCAL_TARGETS = [
    0x5D12653785F5A4FA,  # Civilian_LocalFox_F (Lin Singh): 4 acts
    0x1C087E8A22D6F0B7,  # Civilian_LocalAnnoyedHousewife_F (Rajalaksmi Vasa): 6 acts
    0x188CB33C2EC153BA,  # Civilian_Local_F (Aradhana Anand): 6 acts
    0x1C396A9DD831B639,  # CustomTarget_Civilian_VillageCook_F (Padma Sarin): 5 acts
]
# The other 18 have acts where grog's navmesh has no floor (the militia cave and the ruins, which grog deletes, the
# shrine, the north beach, the pirate camp's roofs) or 18-72 m from every act of the flashback, or (Bobbie Haddox)
# acts that look for an item scenario_grog deletes: they leave the pool, staying in the brick, disabled (Aroon Ratana
# is deleted with his lover: DELETE_MISSION).
DROP_LOCAL_TARGETS = [
    0x99C2B3E18441A626,  # Guard_DrunkMilitia_M (Bobbie Haddox): 4 of his 13 acts drink from scenario_dugong's
                         # whiskey glass (ItemKey_Poisonable_WhiskeyGlass db122804f8f9bd50), which scenario_grog deletes
                         # and has no copy of
    0xBC51395046498BDA,  # Guard_PirateSentry_M (Victor Bremi?): 5 of 5 acts off grog's navmesh, 20-65 m
    0xD1D5031DC053284B,  # GuardMilitia_Simpleton_M (Neil Nielsen): 6 of 6, the ruins
    0x62FEA90455A4915F,  # GuardMilitia_M (Damian LeShaft): 4 of 4, the ruins and the shrine path
    0xB9321167B46F5AC0,  # BadMechanic_M (Bhudev Ratta): 7 of 8, the warehouse, 18-25 m
    0x0C2101D24C96768E,  # Civilian_SleepyLocal_M (Anwan 'Sleepy' Batwa): 8 of 8, the west beach, 35-58 m
    0x12799CF42624864A,  # GuardMilitia_M (Kim Arwood): 5 of 5, the militia cave
    0xC0D96342AACB5DFF,  # Civilian_LocalHobo_M (Chuachai Anand): 1 of 6 acts 21 m away
    0x0A630FFD39756A79,  # Guard_RuinsMilitia_M (Shane Broomfield): 7 of 7, the ruins
    0x09B9001994977DFF,  # Civilian_SecretLovers_M (Aroon Ratana): 3 of 8, the east beach
    0x9467A10E639E835E,  # MichelinCook_M (Freddy Uhrman): 1 of 6 acts 24 m away
    0xF8FFEE6749D96158,  # Civilian_LocalFisherman_M (Nathaniel Pagelino): 4 of 4, the south pier, 33-42 m
    0xD43857C987890B92,  # Guard_Pirate_M (Maliwan Wongkrachang): 1 of 5 acts off grog's navmesh (a roof)
    0x7B25246E2C1FC2C3,  # GuardMilitie_PumpedUp_M (Frederick Creek): 7 of 9, the militia gym
    0x8FA670F14AD57221,  # Guard_LostMilitia_M (Franklin Pascoe): 7 of 11 acts 23-36 m away
    0x585A5D3B7692BAE8,  # Civilian_ShrineKeeper_F (Anju Balakrishnan): 6 of 6, the shrine
    0x899DC41E290D63D7,  # CivilianLocal_Gatherer_F (Yasmin Vohra): 8 of 10 acts 16-44 m away
    0x5DBAA1743A3BD2D0,  # CustomTarget_Worker_LeadWelder_M (Jayant Kannan): his start and his welding act in the
                         # welding yard, hemmed in by scenario_grog's crate, workbench and buckets (19, 147, 1.6),
                         # where grog's navmesh has no floor (the own-NPC check, build_bricks.check_own_npcs)
    0x22F9317A98A81A7D,  # CustomTarget_Local_VIP_F (Mahika Lodi): the 2026-12-11 update added a beam frame under
                         # scenario_grog's Room_113_Bar_D on the tavern's upper floor; its Ceiling_Beam_B_4m_05
                         # (9db48fa02e7a2fec, 0.93 m up) is 0.58 m from her Act_FR_Stand_Look_Far (16.31, 125.67, 5.94)
                         # (the own-NPC check), and another of her acts is on floor grog blocks off
]
# Dropped dedicated targets whose slot leaves the pool rather than taking a POOL_ADDITIONS NPC (build_bricks
# build_mission): the pool is POOL_SIZE, this many slots shorter than mission_mild_poker's.
DROP_POOL_SLOTS = [
    0x22F9317A98A81A7D,  # Mahika Lodi (2026-12-13)
]

# The mission brick's NPCs the flashback has no place for, deleted (build_bricks.build_mission, after the pool is set):
# The Secret Lovers. Her buddy, Neelam Sehgal, starts enabled (the only NPC of the brick that does) and walks to her
# two acts on the east beach (Act_FR_Sit_Ground_01 (87.7, 191.7, 1.4) and Act_FR_Stand_Kissing (87.2, 191.3, 1.3)),
# where grog's navmesh has no floor within 6 m (Freelancer's has it under both). Her drama (NPC_20) and his (NPC_21)
# name each other, so the pair goes together with both groups; Aroon Ratana is a dropped dedicated target (above),
# never spawned. (entity id, entity name, why)
DELETE_MISSION = [
    (0x9DDEECEF2050B818, "NPC_20", "Neelam Sehgal's drama: her role, acts and the kissing-buddy logic"),
    (0x7710645BC5AC45FC, "NPC_21", "Aroon Ratana's drama, which names hers"),
    (0xAE0CCFACD52E1FA2, "CHAR_Dugong_CustomTarget_BUDDY_Civilian_SecretLovers_F_PRO74784",
     "Neelam Sehgal (repo 1d07f77b-77e9-4298-8b05-953273f16e52), start enabled: 2 of her 4 acts are on the east "
     "beach, off grog's navmesh"),
    (0x09B9001994977DFF, "CHAR_Dugong_CustomTarget_Civilian_SecretLovers_M_PRO74785",
     "Aroon Ratana, her lover (a dropped dedicated target, start disabled): 3 of his 8 acts on the east beach"),
]

# Places of NPCs kept in the pool that the own-NPC check fails, left as they are (build_bricks.check_own_npcs; each must
# still fail, or the build stops): {(NPC entity id, place entity id): why}. An allowance is only for an NPC that stays
# in the pool (or stays enabled in the map) for a stated reason; one that fails otherwise leaves the pool
# (DROP_LOCAL_TARGETS) or the map (DELETE_MISSION, DELETE_OVERRIDE).
OWN_NPC_ALLOWANCES = {}

# No scenario_dugong NPC survives: the 24 slots that named one (one NPC twice) take the flashback's people.
KEEP_SCENE_TARGETS = []
KEEP_SCENE_NAMES = {}

# The 42 flashback NPCs that take the other slots (18 of the 19 dropped dedicated targets' and the 24 deleted
# townspeople's; Mahika Lodi's slot leaves the pool, DROP_POOL_SLOTS), in slot order: (brick, entity id, name; the
# comment is how each was picked), all npcactors of scenario_grog with a name no other NPC of the flashback has (its
# guards, "Nero Pamperin" and the like, share names) and every one start-enabled. Re-picked from the mover table
# (src/randomizer/core/MoverTable.inc, 2026-11-29: scene_grog's rows, 13 good walkers and 5 other movers from 2
# recordings): the 6 movers with a name of their own (4 good, 2 other), then the 14 guards with a name of their own that
# the table does not list, then 22 of the earlier picks that both recordings found stationary, the ones that moved most
# first. Every one stands on grog's navmesh, on the start's island.
# Left out of the pool (the target pool swap may still take some of them; only NEVER_IN_POOL never): The Mutiny's
# three targets and its story's people (NEVER_TARGETS), Auntie Farah (Ambrose Island's story character), Zui's
# bodyguard (Chandrayan Bora 5412406faf9339ec) and Spoon's friend (Abhaijeet Oak 9f6c713305f7cd6d), the NPCs that
# share a name (among them 7 movers of the table: two Chandrayan Bora, two Nero Pamperin, Gulzar Kade, Chetan Bali,
# Nikhil Doshi), the stationary civilians the earlier picks did not take (Utsav Nigam, Marcin Tsabai, Bandasak Srisai,
# Boqin Lin, Lata Raval, Gulzar Chand: four of them, with more references in the brick than the rest, were left out
# for depth before any recording), and six earlier picks that never moved in either recording (Shivani Ranganathan,
# Candrakanta Sitompul, Amar Panchal, Indukala Dani, Aaarti Bal, Nirmal Lad). The table's three Maliwan Wongkrachang
# rows are override_poker's guards (our override brick's, all of that name), never pool additions.
POOL_ADDITIONS = [
    ("base", 0x04A7A26936517912, "Amar Bains"),  # good walker
    ("base", 0x073E54F108E841ED, "Lakshminath Halder"),  # good walker
    ("base", 0x4255F0D46428A89D, "Manmohan Nadig"),  # good walker
    ("base", 0x6F764EC2BD34D0CE, "Sadashiv Kohli"),  # good walker (guard)
    ("base", 0x9BEC9B8A871CCD91, "Giri Parekh"),  # mover
    ("base", 0xE763A96D38273ABF, "Vaishvi More"),  # mover
    ("base", 0xDE8B7CD1BE30CD20, "Arvalan Mand"),  # guard
    ("base", 0xC721A045653A7BCC, "Babu Ramroop"),  # guard
    ("base", 0xF557CE71961DF4DA, "Dewey MacFarlane"),  # guard
    ("base", 0x1B82D19E10641D66, "Dylan Saul"),  # guard
    ("base", 0xB4AABD22C4CC62CE, "Dylon Swanson"),  # guard
    ("base", 0xF825DA9540BE61DE, "Earnest Eckard"),  # guard
    ("base", 0xA7EAAB3902695CA7, "Everett Bernabe"),  # guard
    ("base", 0xC7C593A031385AA6, "Gurudas Keer"),  # guard
    ("base", 0xEDF78B1DC6B7088F, "Hemachandra Jani"),  # guard
    ("base", 0x3922AF170217DD86, "Jamel Remick"),  # guard
    ("base", 0xA28B64C93DBD86EF, "Jere Daw"),  # guard
    ("base", 0xA3E2554BBB47C547, "Jeramey Ziemba"),  # guard
    ("base", 0x90EFDF3652785817, "Kalyan Kapur"),  # guard
    ("base", 0x9FA2B4BF233F00BB, "Milan Mukherjee"),  # guard
    ("base", 0xF120560ADC2ADB98, "Madhumati Deshmukh"),  # stationary
    ("base", 0x80A38D2B1520EB8A, "Sweta Sitompul"),  # stationary
    ("base", 0x63484B7BB242AA36, "Aradhna Jha"),  # stationary
    ("base", 0x122B5F711242C55A, "Jaladhija More"),  # stationary
    ("base", 0x566FDBAB57DD0C71, "Suyin Wang"),  # stationary
    ("base", 0xCEFD057501567FAF, "Kumar Sarna"),  # stationary
    ("base", 0x340A8C50AE4BD6BE, "Adinata Manullang"),  # stationary
    ("base", 0x933171FCBCC93EDD, "Huizhong Lai"),  # stationary
    ("base", 0x6C348C82EAA11318, "Chander Sheth"),  # stationary
    ("base", 0xAAC5C5F15D696C1C, "Shunyuan Liao"),  # stationary
    ("base", 0xC2D03338AF6645B0, "Tej Varty"),  # stationary
    ("base", 0x0E08B544E20DB00B, "Satyen Batra"),  # stationary
    ("base", 0x2AB8DB1603F53D43, "Amar Chanda"),  # stationary
    ("base", 0x59E1675C7AE08141, "Jianjun Liao"),  # stationary
    ("base", 0xD004675D71B188AB, "Anganan Beharry"),  # stationary
    ("base", 0xCFC22BD55154D31E, "Aradhna Chaudhari"),  # stationary
    ("base", 0x65628D08FEB6E92B, "Dwarka Kohli"),  # stationary
    ("base", 0x19A82CBC6393A3B0, "Mumtaz Meda"),  # stationary
    ("base", 0x149DEA85954A8526, "Kanupriya Ravi"),  # stationary
    ("base", 0x748B262D7EC08AD4, "Bhaskar Karpe"),  # stationary
    ("base", 0x5E4BE8C43074C589, "Nikhil Nair"),  # stationary
    ("base", 0xA0D63AEE64FFAAC0, "Eswari Ravi"),  # stationary
]

# The Mutiny's three targets and its story's people never enter the pool (fr::MutinyFull().neverTargets too): (entity
# id in scenario_grog, repository id, name).
NEVER_TARGETS = [
    (0x74CB4229C10749A2, "50751716-3fe4-4a60-8c05-5b70aefb1e69", "Zui"),
    (0x68AE9708A02E3DC8, "7c8dae23-d119-4ee9-8343-333ed84f61f4", "Oswald Spoon"),
    (0x021396310F72EAC9, "bc7a6f0c-43b1-41d0-b13d-285efa3bd8de", "Captain Horace Stockton"),
    (0x53D00BD0314F35B7, "990d44aa-a1ff-4703-9681-0ad97760bd97", "Grog"),
    (0x08D46FD01F109429, "cf9f754c-e329-4e2c-9884-61afa991e1da", "Grog Double"),
    (0x78E9F9F11B748FCF, "eeed6014-1df6-4b1a-b25e-efb688377cf8", "Madame Saraphine"),
]
NEVER_IN_POOL = [entity for entity, _, _ in NEVER_TARGETS]

# --- fr_override_mutiny (copy of override_poker) -------------------------------------------------------------------

TERRITORY = 0x49397681843248A6  # Helper_Evergreen_CPD_TerritorySetupRandomizer

# override_poker's external scenes (evergreen_setup, scenario_dugong), plus scenario_grog (the exit our button takes
# over, the starts, the exits our override deletes) and mission_grog (the story our override deletes).
OVERRIDE_SCENES = [EVERGREEN_SETUP, SCENARIO_DUGONG[0], SCENARIO_GROG[0], MISSION_GROG[0]]
DROP_INERT_OVERRIDES = True

# Freelancer's own navmesh and AI grid: override_poker sets scenario_dugong's pathfinder and reasoning grid to
# Freelancer's; scenario_grog sets grog's on the same two. Our copy leaves both alone and no longer references the
# two resources (so Freelancer's navmesh is not loaded either).
REMOVE_PROPERTY_OVERRIDES = [
    (LOCATION, 0x3F33852272BBD53F, "m_NavpowerResourceID",
     "PathfinderConfiguration: Freelancer's navmesh; grog's (scenario_grog) stays"),
    (LOCATION, 0x4247B786624F801F, "m_pGrid", "AI Reasoning Grid: Freelancer's AI grid; grog's stays"),
]
DROP_REFS = [
    (FREELANCER_NAVMESH[0], "scene_rocky_mild_poker.navp, Freelancer's navmesh"),
    (FREELANCER_AIRG, "scene_rocky_hot_poker_scene.airg, its AI grid"),
]

# The exit button that stays was filed under scenario_dugong's Exit locations, which scenario_grog deletes.
OVERRIDE_REPARENT = [
    (0x2B44FC68C53BC12A, "Exit_Evergreen_PushButton: its logical parent was scenario_dugong's Exit locations, which "
                         "scenario_grog deletes"),
]
# override_poker's eight "Custom Non target NPCs" (all "Maliwan Wongkrachang", start enabled: Freelancer's own guards
# of the normal island) stay in the flashback. Three of them stand where scenario_grog put its cliffs and rocks, off
# grog's navmesh (no floor within 6 m; Freelancer's has floor under each), and walk to acts there: in game (2026-11-28,
# 1:44 into the mission) one walked out of a rock and was shot, and another stood inside one by his path. Two more
# (NPC_09's, NPC_08's) have acts on Freelancer's floor that grog's rocks and walls block off: one engaged 47 from
# inside a rock (2026-11-28); the stricter check_own_npcs fails both. Each goes with its drama group (NPC_06, NPC_07,
# NPC_10, NPC_09, NPC_08: its Role, acts and DramaSituationProxy), the group first (its Role names the guard). The
# other three stand and play every act on grog's floor (check_own_npcs) and stay.
DELETE_OVERRIDE = [
    (0xAF11DB031551492D, "NPC_06"),
    # repo 18ac8b6d-0c1a-4a93-b6a9-26fa7b155b28, pirate: start (53.3, 179.2, 7.2), 1 m inside scenario_grog's coastal
    # cliff quixel_nordic_coastal_cliff_umriahgfa_a_23 (c15220c09e6fbdef); all 4 acts off grog's navmesh (the old
    # pirate camp's slope, (50-74, 179-223))
    (0xC4C9EA610C6700CC, "CHAR_Dugong_CustomTarget_Guard_Pirate_M_PRO74779"),
    (0xBD69900FF8F74EED, "NPC_07"),
    # repo 4ed0c760-f526-4b24-ad7f-bbacc8594399, pirate: start (79.1, 201.6, 9.7) and 3 of 4 acts off grog's navmesh;
    # his fourth act, (16.7, 169.5, 1.0) in the town, takes him out of the rock past the one above (the guard shot
    # on 2026-11-28)
    (0xCD8A1AF0A8039BF0, "CHAR_Dugong_CustomTarget_Guard_Pirate_M_PRO74780"),
    (0x0B4C965A9236E19F, "NPC_10"),
    # repo 10374286-8790-4bca-8aca-44aa71bb7b8a, militia: start (-89.0, 276.6, 1.6) at the militia cave's mouth and
    # all 4 acts in the cave and the ruins, which scenario_grog deletes
    (0x124AF440489275C8, "CHAR_Dugong_CustomNPC_Guard_Militia_M_PRO74783"),
    (0xEDFB087A1B6C415E, "NPC_09"),
    # militia: start (-107.8, 153.1, 1.8) 1.5 m off both navmeshes among scenario_grog's rocks by the west beach;
    # Act_MR_Guard_Stand_ArmsCrossed (-80.6, 144.6, 2.8) 1.0 m off grog's navmesh, on Freelancer's (the dig site
    # grog blocks off); Act_MR_Guard_Stand_ArmsBack (-54.6, 139.9, 6.4) 0.1 m inside grog's navmesh edge, against
    # Forest_Cliff_Directional_09 and Forest_Rock_Directional_11. In game (2026-11-28) he engaged 47 from inside a rock
    (0xA5257862F8F59893, "CHAR_Dugong_CustomNPC_Guard_Militia_M_PRO74782"),
    (0x36952D2EA5F2D3C0, "NPC_08"),
    # militia: Act_MR_Stand_Basic (-65.1, 85.8, 1.5) 0.75 m off grog's navmesh, on Freelancer's; grog's walls 0.7-1.2 m
    # away
    (0xA57C7DBCAC354B44, "CHAR_Dugong_CustomNPC_Guard_Militia_M_PRO74781"),
]

# Spots grog's navmesh has no floor at (the militia cave and the ruins, which scenario_grog deletes, a roof of the
# pirate camp, the north beach): the slot keeps meaning a usable place and now names a reachable spot of the same
# kind. The unreachable spot entities stay (no slot spawns them). Only two of the eight safes stand on grog's floor
# with all their clues: every safe slot names one of them.
#   slot property: (old entity, new entity, why)
_SAFE_05 = 0xD13F799CD8DEB0CF  # Safe_Unique_05 (22, 129, 6), the town's upper floor
_SAFE_07 = 0x73F8EE86EF636876  # Safe_Unique_07 (-15, 122, 5), the market's house
_MULE_01 = 0x7AF6521F11C2A92C  # MoneyMuleSetup_Unique_01 (-16, 185, 2)
_MULE_02 = 0xF7545ADFF6882A5E  # MoneyMuleSetup_Unique_02 (6, 131, 1)
_MULE_06 = 0x182E483BE10AC09D  # MoneyMuleSetup_Unique_06 (-28, 112, 1)
SLOT_REPOINTS = {
    "availableSafe01": (0x47A7D17C3D8DFFE9, _SAFE_07,
                        "Safe_Unique_01 (-85, 280, 13), the militia camp, off grog's navmesh -> Safe_Unique_07"),
    "availableSafe02": (0x7060BB87249BD8B3, _SAFE_05,
                        "Safe_Unique_02 (-30, 285, 1), the militia cave -> Safe_Unique_05"),
    "availableSafe03": (0xC4363FB78A663C5B, _SAFE_05,
                        "Safe_Unique_03 (77, 152, 10), the pirate camp's upper floor, off grog's navmesh -> "
                        "Safe_Unique_05"),
    "availableSafe04": (0x115DC051B94845C7, _SAFE_05,
                        "Safe_Unique_04 (52, 101, 10), a pirate camp roof room grog's navmesh lacks -> Safe_Unique_05"),
    "availableSafe06": (0x44C5A85A7619EAE8, _SAFE_07,
                        "Safe_Unique_08 (-33, 51, 4), the warehouse office, off grog's navmesh -> Safe_Unique_07"),
    "availableSafe07": (0xA85D5D2F325E4061, _SAFE_07,
                        "Safe_Unique_06 (-37, 241, 1), the militia cave's mouth -> Safe_Unique_07"),
    "availableStash01": (0xF72836A72834D4F9, 0x202841013784D9A4,
                         "Stash_01 (-82, 57, 2), the warehouse yard, off grog's navmesh -> Stash_02 (-92, 115, 1)"),
    "availableStash03": (0x5987622D3BAD5981, 0xF1BE927C96A0BD16,
                         "Stash_03 (-20, 49, 2), the south docks: grog's dressing leaves no floor before its open side "
                         "(3 m under Freelancer's) -> Stash_04 (23, 52, 2)"),
    "availableStash08": (0xD82F0DFEEEF2CBF2, 0x305C1B8D04DD0249,
                         "Stash_08 (47, 177, 1), the east path: no floor before its open side (3 m under Freelancer's) "
                         "-> Stash_09 (-38, 124, 4)"),
    "availableStash10": (0x78D14F44C454B5DE, 0x9AFCF60259DD2970,
                         "Stash_10 (-10, 197, 2), by the start: one of the flashback's acts (Act_FR_Stand_Lean_Back_"
                         "Wall_Smoke 25d1b7bf47efd0c4) is 0.96 m from it (the clash audit's privacy check) -> Stash_16 "
                         "(-54, 144, 7)"),
    "availableStash06": (0x4C754B190B7E0D18, 0x6CDF0B8888343D29,
                         "Stash_06 (72, 114, 22), a pirate camp roof -> Stash_05 (48, 65, 7)"),
    "availableStash11": (0x02521F190AEFFE90, 0x8956EAF690AE0616,
                         "Stash_11 (88, 193, 1), the east beach, off grog's navmesh -> Stash_07 (100, 95, 1)"),
    "availableStash12": (0x872DC873C7AC2666, 0xFF787AA6000CCFF7,
                         "Stash_12 (-34, 267, 15), the ruins -> Stash_15 (-95, 240, 2)"),
    "availableStash13": (0xC25BF4574DD7616D, 0x9AFCF60259DD2970,
                         "Stash_13 (-104, 274, 2), the militia camp's beach -> Stash_16 (-54, 144, 7)"),
    "availableStash14": (0x62D72AE9B789F752, 0x6CDF0B8888343D29,
                         "Stash_14 (-33, 305, 4), the militia cave -> Stash_05 (48, 65, 7)"),
    # Money mules: three of the eight have every act on grog's floor near its people (Unique_01, _02 and _06, in the
    # town and the market); the other five slots name them.
    "availableMule01": (0x38109CA2B14434C5, _MULE_01,
                        "MoneyMuleSetup_Unique (-70, 82, 2): two of its acts by the warehouse yard are off grog's "
                        "navmesh -> MoneyMuleSetup_Unique_01 (-16, 185, 2)"),
    "availableMule04": (0x2D9161AF18D89167, _MULE_06,
                        "MoneyMuleSetup_Unique_03 (64, 219, 15), the shrine: its acts are off grog's navmesh -> "
                        "MoneyMuleSetup_Unique_06 (-28, 112, 1)"),
    "availableMule05": (0x1558F932D45A7F0E, _MULE_01,
                        "MoneyMuleSetup_Unique_05 (-116, 152, 1): its acts on the west beach are 23-42 m from the "
                        "flashback's people -> MoneyMuleSetup_Unique_01"),
    "availableMule06": (0xD95C5ED88BAEF727, _MULE_02,
                        "MoneyMuleSetup_Unique_04 (-80, 257, 11): one act in the ruins is off grog's navmesh -> "
                        "MoneyMuleSetup_Unique_02 (6, 131, 1)"),
    "availableMule07": (0x846AEE970E4313AC, _MULE_02,
                        "MoneyMuleSetup_Unique_07 (94, 86, 1): two of its acts on the east shore are 36-38 m from the "
                        "flashback's people -> MoneyMuleSetup_Unique_02"),
}

# Spawnable spots farther than build_bricks.REACH_M from scenario_grog's acts that are reachable anyway: each has grog
# navmesh floor under it on the start's island (checked), where the flashback has no one standing.
_OPEN = "on grog's navmesh on the start's island (checked); no flashback NPC stands near"
REACH_EXCEPTIONS = {
    0x202841013784D9A4: "Stash_02 (-92, 115, 1), the west village path, 30 m: " + _OPEN,
    0xF1BE927C96A0BD16: "Stash_04 (23, 52, 2), the south docks, 30 m: " + _OPEN,
    0x8956EAF690AE0616: "Stash_07 (100, 95, 1), the east shore, 41 m: " + _OPEN,
    0x305C1B8D04DD0249: "Stash_09 (-38, 124, 4), the market's back, 16 m: " + _OPEN,
    0xFF787AA6000CCFF7: "Stash_15 (-95, 240, 2), the northwest path, 21 m: " + _OPEN,
    0x9AFCF60259DD2970: "Stash_16 (-54, 144, 7), the west hill, 27 m: " + _OPEN,
    0x2B44FC68C53BC12A: "Exit_Evergreen_PushButton, moved to (23, 46, 2), 34 m: grog's own boat exit at the south "
                        "dock, " + _OPEN,
}
KEPT_RAISED = {}

# The clash audit's findings left on purpose (scene_audit.audit): {(brick, entity id): why}.
CLASH_ACCEPTED = {
    (SCENARIO_GROG[0], 0xE972D07B477855FC): "floor_animal_skin_d, a rug lying flat 0.5 m from Grog_Entrance_Alternative: "
                                            "scenario_grog's own start, as IOI's scene_rambutan_level2 plays it",
}

# Freelancer's six exits all hang off scenario_dugong's Exit locations, which scenario_grog deletes with everything
# they wire into (their exit sequences, keys and keywords). The beach push button moves onto grog's own boat exit
# (Exit_Boat_Grog, at the dock under Boat Exit): it keeps its id and template (a Freelancer exit: its hijacker pays out
# and steps the campaign) and is wired to grog's boat sequence as Exit_Boat_Grog is (Exit -> SequenceDirectorExit.Play,
# OnStop -> Trigger, and the event transmitter grog's exit fires). Our override deletes grog's two vanilla exits
# (DELETE_BASE_EXITS); the other five Freelancer exits go (DELETE_EXITS, and from "Any exit used").
EXIT_MOVES = {
    0x2B44FC68C53BC12A: dict(
        place=("entity", SCENARIO_GROG[0], 0x688AACDDD11178EE),
        old=(SCENARIO_DUGONG[0], 0x08F6D2C088627393, "StartExitSequence", "ExitSequenceOver"),
        new=(SCENARIO_GROG[0], 0xF95AADDE5EC78816, "Play", "OnStop"), wired_by="brick", drop=[],
        extra=[("Exit", (SCENARIO_GROG[0], 0xA8B3D16A5C1785C0), "TransmitEvent")],
        why="the beach push button (-147, 129, 1) -> grog's boat exit at the dock (Exit_Boat_Grog under Boat Exit), "
            "wired to its longtail boat sequence"),
}
UNMOVED_EXITS = []
DELETE_EXITS = {
    0x90DF63BDB5316F43: "Exit_Evergreen_PushButton_01 (34, 245, 14), the helicopter: its sequence and Grey exit enabled "
                        "are deleted with scenario_dugong's Exit locations",
    0x1700D423007A8408: "Exit_Evergreen_UseKey (-3, 194, 2), the inland cove boat: its sequence and key are deleted",
    0xC181D1A0449D20A0: "Exit_Evergreen_UseKey_01 (-46, 293, 1), the militia speedboat: the militia cave is deleted",
    0x45443738295BD11F: "Exit_Evergreen_UseKey_02 (91, 167, 1), the submarine: its sequence and key are deleted",
    0x437689DC86EE157B: "Exit_Evergreen_UseItem (-69, 61, 2), the wrench boat: its sequence, item and key are deleted",
}
MISSION_ANY_EXIT = 0xFCF20198A14359D3  # mission_mild_poker's "Any exit used"
# grog's own two exits: vanilla exit_pushbutton instances with no Freelancer hijacker (they would end the contract with
# no payout). The boat's place and sequence are the moved button's; the Bawma exit is the story's ending (the treasure).
DELETE_BASE_EXITS = [(0x688AACDDD11178EE, "Exit_Boat_Grog"), (0x57F58BAC28080B5D, "Bawma Exit")]

# The story: mission_grog's Mission_Grog folder (Handler Speak, Intel, Objectives, Intro cut end, ContractsEvent: 58
# Diana lines, 5 objective hints, 6 contract events, the treasure hunt's logic) and its one entity outside it, filed
# under scenario_grog's Client done talking, whose only pin override sets a value nothing reads.
#   {brick: [(entity id, name, why)]}
DELETE_SCENE_SUBTREES = {
    MISSION_GROG[0]: [
        (0xF9A6B8ED24A923BB, "Mission_Grog", "The Mutiny's story: Diana's lines, objectives, hints, contract events"),
        (0x96A7572872581492, "Client done leading", "the story's lead-in flag (sets scenario_grog's Lead in complete)"),
    ],
}

# --- Starting locations (hero spawns) --------------------------------------------------------------------------
#
# Under the swap: scenario_dugong's six (Freelancer's six Ambrose starts, Gameplay/Starting locations) are deleted
# by scenario_grog; grog's two are scenario_grog's own. Its default, Grog_Entrance_Default, plays the stranded wake-up
# and takes 47's carried items into a container; our override makes Grog_Entrance_Alternative the default instead and
# hides the other, as IOI's scene_rambutan_level2 does (its fifth override, 0x30CEBA41, of unknown name, and its m_sId
# are left out: the mod's runtime start fix re-points the default spawn to the contract's entrance). Every Freelancer
# start then begins at the Alternative.
DEFAULT_HERO_SPAWN = 0x620F466F5117DC3A  # scenario_grog Grog_Entrance_Alternative (-9.5, 215.9, 2.1)
HERO_SPAWN_TYPE = 0x00F3EA8B2DB49189
HERO_SPAWN_REQUIRED = [SCENARIO_GROG[0]]
HERO_SPAWN_FORBIDDEN = []
HERO_SPAWN_OVERRIDES = [
    (SCENARIO_GROG[0], 0xEA2B329D264262A2, "Grog_Entrance_Default", "m_bDefaultHeroSpawn", "bool", False,
     "the stranded start (47's items go into a container) is no longer the default"),
    (SCENARIO_GROG[0], 0xEA2B329D264262A2, "Grog_Entrance_Default", "m_bHide", "bool", True,
     "and hidden, as in scene_rambutan_level2"),
    (SCENARIO_GROG[0], 0x620F466F5117DC3A, "Grog_Entrance_Alternative", "m_bDefaultHeroSpawn", "bool", True,
     "the Alternative start (a skippable intro, the loadout kept) is the default"),
]
PARENT_BRICKS = []
BLOCKER_BRICKS = [(SCENARIO_GROG, "solid")]
SPOT_BLOCKER_CHECK = True
DELETE_HERO_SPAWNS = {}
# Starts with an NPC on them that the start-company check (scene_audit.start_company: an NPC up at load or pooled
# within 3 m of a start, 8 m in a trespassing area) lets pass: {(start entity id, NPC entity id): why}. Found when the
# check came in (2026-11-29) and left as they are, pending review: none was moved or deleted.
START_COMPANY_ALLOWANCES = {
    (0x620F466F5117DC3A, 0x78E9F9F11B748FCF): "Grog_Entrance_Alternative: Madame Saraphine (Sage), its start 1.50 m",
}
HERO_SPAWN_EXCEPTIONS = {
    0xEA2B329D264262A2: "Grog_Entrance_Default (-100, 210, 1), the stranded start on the northwest beach, 45 m from the "
                        "flashback's people: hidden and no longer the default (HERO_SPAWN_OVERRIDES); no Freelancer "
                        "entrance names it, and its beach is on grog's navmesh",
}
LOCATION_WORLD_FOLDERS = set()

# --- The package's checks ----------------------------------------------------------------------------------------

# The vanilla resources the bricks are built against (gen_package_inc.py adds each TEMP's blueprint): the scene and
# every brick it loads that our copies reference or the places were checked against, the navmesh, and the Freelancer
# sources they copy.
FINGERPRINTS = [
    (SCENE, "scene_grog.entity"),
    (SCENARIO_GROG[0], "scenario_grog.brick"),
    (LOOK_GROG[0], "the look brick (00C515781B880277)"),
    (SCENARIO_GROG_AUDIO[0], "scenario_grog_audio.brick"),
    (MISSION_GROG[0], "mission_grog.brick"),
    (OUTFITS_GROG[0], "outfits_grog.brick"),
    (SCENARIO_DUGONG[0], "scenario_dugong.brick"),
    (NAVMESH[0], NAVMESH[1]),
    (EVERGREEN_SETUP, "evergreen_setup.brick"),
    (SRC_MISSION[0], "mission_mild_poker.brick"),
    (SRC_OVERRIDE[0], "override_poker.brick"),
    (SCENE_ROCKY_MILD_POKER[0], "scene_rocky_mild_poker.entity"),
]

# The reads this spec was built from (TEMP and TBLU pairs, plus the navmeshes), chunk 28, vanilla only: extracted from
# build-variants/deckcopy/chunk28 into build-variants/raw/mutiny/raw (tools/rpkg/rpkg.py extract).
READS = [
    SRC_MISSION, SRC_OVERRIDE, SCENARIO_GROG, LOOK_GROG, SCENARIO_GROG_AUDIO, MISSION_GROG, OUTFITS_GROG,
    SCENARIO_DUGONG, (SCENE, SCENE_TBLU), SCENE_ROCKY_MILD_POKER, (NAVMESH[0],), (FREELANCER_NAVMESH[0],),
]
