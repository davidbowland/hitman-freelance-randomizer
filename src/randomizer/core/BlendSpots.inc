// Generated from docs/research/random-starts/blend/inventory_mild.tsv (the rows graded "clean" or "trespass-ok"):
// the blend start spots (randomizer/core/BlendStart.h). Map, scene key (scene_<key>_mild|hot_*.entity), the
// setpiece's brick (for the log), its entity id in that brick, its name, its grade and the research's hero point.
// The showdown (hot) scenes hold the same setpieces under the same ids (tables_hot.md).
// Removed by hand: 14 spots a game start or a story drives (randomizer/core/BlendStart.h, BlendSpots).
// Added by hand at the end: Haven's rows graded "npc" (an NPC within 3 m, >= 0.7 m) with verdict VALID (no
// requirement), first as NpcProbeOnly (the probe cycles through them, the feature never offers them); the in-game
// sweep of 2026-12-02 moved three to Clean (Meditate_Ground, the Sit_Normal at -65,97, LIP_Roleplay_Sit_Normal_01)
// and found three bad (Sit_Normal_01, the spa chair, the massage table): they stay NpcProbeOnly, on the skip list
// (BlendStartPlan.cpp), so the probe still reaches them. Left out: the two named START LOCATION (42cb2540534948a6,
// bf3a5ae53e2bc231).
// Then New York's (raccoon; mild only, no map variants): its four "clean" rows and its three "npc" rows at >= 0.7 m,
// first probe-only (UntestedProbeOnly, NpcProbeOnly); all seven tested good in game 2026-12-02, now Clean. Left out:
// the waiting hall's newspaper sofa 81e6714c2c47ac8f (Freelancer's own Start_WaitingHall NoAnims 47 onto it),
// ff7b2e2a7c5458e6 (an NPC 0.67 m away), the stock market and repair computer LIPs (an NPC on them; a trespassing or
// hostile area), and the disguise setpieces (four of them the disguise starts' own). Every magazine seat signals
// 'unlock magazine intel' when entered.
// Then, 2026-12-02, five "npc" rows (an NPC within 3 m, >= 0.7 m, VALID) on maps that had none, first NpcProbeOnly;
// all five tested in game 2026-12-02, now Clean: Paris's fashion show Stand_Table_Drink (Prof_Agent47 listed),
// Marrakesh's two shisha cafe newspaper chairs, Berlin's Lean_100CM at the club railing and Chongqing's LIP umbrella
// (entered by EnterSafeZoneNoAnim, as BlendSpotEntry has it). Left out: Paris's
// auction chair d619f010c92fdde7 and Chongqing's Umbrella_01 58a1edb580b842d6 (a start NoAnims 47 onto each),
// Paris's 68f0370fe766d78c (an NPC 0.1 m away) and Berlin's Sit_Bed 759f0ada87ea52ab (graded clean, but its
// 'START in Forest' bool sends DEBUG_EnterSafeZone to it: Start_ForestTower's setpiece, blend/out/nopins_mild.txt).
// Then, 2026-12-02: the 0.7 m candidates on every map, probe-only until swept. Every inventory_mild.tsv row with
// usable_0.7m_rule "yes" not yet here, grade "npc" (VALID: no requirement, or 47's suit listed), as NpcProbeOnly when
// its nearest NPC is under 3 m and UntestedProbeOnly when farther (the research's "npc" grade without one within 3 m),
// after the rows above so each map's earlier spots keep their probe order. Left out: the rows a game start drives
// (vanilla_start / nearest_start NoAnim, the "left out" ids above and kKnownBlendStarts), seven more a start sends
// DEBUG_EnterSafeZone to (blend/out/nopins_mild.txt: Hokkaido's Lie_Bed_Sleep 7128489be44daa9c by
// HeroSpawnSequenceDirector, Mendoza's Kneel_Work 1b51b1cf4babeadd by 'Grapefields start camera cut' and
// Stand_Bodyguard 824b8de5ce92229a by 'Tasting Room', Ambrose Island's DrinkBottleTipsy_05 8d4a4b90aea4fc0c by
// 'START at Social Hub', Mumbai's three LIP leans 16ad9803a42f87fc, 199ca29f56e559e3 and 1e0e12cbe6b4d94e by
// 'Enter HIPS 1'), and seven whose template root takes no entry input (the template dumps of 2026-12-02: Hokkaido's
// three LIP_Roleplay_Meditate, Mendoza's four Stand_Table_120cm). Scripted by a story, kept for the probe: Hokkaido's
// Yoga a5dc66ca4f1e5014 and Dartmoor's Lean_100CM b174b28577bd1952 (DEBUG_ExitSafeZone when a target or bodyguard
// leaves or nears), Mendoza's DrinkWine f3caa38dcee78b8c ('Disable HIPS Conditions').
// The in-game sweep of 2026-12-02 (Miami, Dartmoor) moved six to Clean: Miami's Sit_Normal a5a215e82ecbd09b, Read
// Newspaper 4 and 3, LIP_Roleplay_Lean 66fae94edbf77938 and HoleInBoard, and Dartmoor's Lean_100CM b174b28577bd1952
// (NPCs spot 47 after about two minutes; judged okay). It found four bad, kept probe-only on the skip list
// (BlendStartPlan.cpp): Dartmoor's Kneel_Leaves_05 and Lean_100CM_01, Miami's two Sit_Normal at -68,120 and -80,115.
// Miami's LIP_Roleplay_Lean 66fae94edbf77938 joined the skip list on 2026-12-23: a guard spotted 47 at once.
// The in-game sweep of 2026-12-02 (Dubai, Santa Fortuna, Ambrose Island, Hokkaido, Mendoza;
// logs/FreelancerRandomizer-20261202-164642.log and .prev.log) moved twenty to Clean: Dubai's Read_Magazine
// 16add73827c3d6bf and LIP_Roleplay_Sit_Normal, _02 and _03, Santa Fortuna's six, Ambrose Island's two, Hokkaido's four
// (Morgue_Table_B; Stand_Pray 610a2f7365e6fa7e, where leaving drops three coins around 47 and he can't enter again, as
// its 'Can Pray' bool, forced true by the mod, is normally set by '5 Coins Consumed' and cleared by 'Prayers Answered';
// Yoga a5dc66ca4f1e5014; LIP_Roleplay_Lean 651e0e37b07f6262) and Mendoza's four (Sit_Wait_01, tense, and the DrinkWine
// spots 2bfaec8d77257b4d, 2dbff2a9ffb30646 and f3caa38dcee78b8c). It found four bad, kept probe-only on the skip list
// (BlendStartPlan.cpp): Dubai's LIP_Roleplay_Lean a1a02c571217802b and Sit_Normal_47Ass Sit 2 41fe459ef46ea959,
// Mendoza's Sit_Wait 18d8f1d09b0f236a and DrinkWine 76b82e8d7d9538dc.
// The in-game sweep of 2026-12-02 (Isle of Sgail, Whittleton Creek, Bangkok;
// logs/FreelancerRandomizer-20261202-175346.log) moved eleven to Clean: Isle of Sgail's seven (Sit_Wait
// 5ea8dce28154fca7, Stand_Table_Drink_07, _01, _06, Stand_Table_Drink, _02 and DrinkWine_100cm), Whittleton Creek's
// Kneel_Leaves_06 b6ae81582fa2a601 (good enough) and Sit_Normal edbda306a30e947b, and Bangkok's DrinkWine_100cm
// a25c66c9487d67ad and LIP_Roleplay_Lean 3910d43eeff4929f in the VIP suite (good enough; on the skip list since
// 2026-12-28). It found eight bad, every one because 47 is spotted, kept probe-only on the skip list (BlendStartPlan.cpp): Isle of Sgail's LIP_Roleplay_Lean
// 3ef75fa640b7f442, Whittleton Creek's Kneel_Leaves_03, _02, _01, _04 and _05, Bangkok's LIP_Roleplay_Lean
// 156f3f326b3296f6 and LIP_Roleplay_Lean_01 f79123b493252371.
// The final in-game sweep of 2026-12-02 (Sapienza, Mumbai; logs/FreelancerRandomizer-20261202-185651.log, cut at its
// 7 MiB cap before Mumbai's spot 19) moved all twenty-five left to Clean, none found bad: Sapienza's sixteen
// (Lie_Morgue_Table_A_00 366b41c896c78491, the nine Read Newspaper and two Sit_Wait chairs, and Stand_Pray03, _02, _01
// and Stand_Pray) and Mumbai's nine (Sit_Wait_03 13208c46e6d40540, Read Newspaper 193640402183ffbf, Sit_Wait
// 1448db390ea2bd0a, Stand_LookAtWares_03, _02, _01 and _04, LIP_Roleplay_Lean_02 2910ee6c2b004499 and _01
// e4b843a349a2d977). The morgue table's visibility condition, VBB_DisabledHIPS (a ValueBool the mod forces true), did
// not get in the way.
// Leaving a blend: 47 got stuck (no exit prompt) only on setpieces whose root m_aValuesothercond holds a condition that
// reads false in the suit (Miami's c23bc462631ec027 and febc51102fd78de8, Haven's 2048664394d51a6f). A false
// ZHeroKeywordCondition only in m_aValuesconditionsvisible (Dubai's 41fe459ef46ea959, Hokkaido's Yoga) did not block
// it. 47 left every spot of the Isle of Sgail, Whittleton Creek and Bangkok sweep and of the Sapienza and Mumbai sweep;
// none has a condition on its root's m_aValuesothercond.
// clang-format off
    {"Sapienza", "costaltown", "location.brick", 0x04f8e7c87277c122, "Setpiece_Hips_Sit_Read Newspaper", BlendGrade::Clean, {-135.29f, -0.85f, 0.35f}},
    {"Sapienza", "costaltown", "mission01.brick", 0x3cd4a17f65aacbaa, "Setpiece_Hips_Sit_Read Newspaper07", BlendGrade::Clean, {-108.11f, -24.40f, 0.35f}},
    {"Sapienza", "costaltown", "mission01.brick", 0x66a9bcdbade1dc01, "Setpiece_Hips_Sit_Read Newspaper06", BlendGrade::Clean, {-80.25f, 67.83f, -0.26f}},
    {"Sapienza", "costaltown", "mission01.brick", 0x6966309082080823, "Setpiece_Hips_Sit_Read Newspaper09", BlendGrade::Clean, {-15.68f, 85.63f, 3.24f}},
    {"Bangkok", "tiger", "dressing_arrival.brick", 0xcd91d7fe3674b414, "Setpiece_Hips_Lie_Deckchair", BlendGrade::Clean, {35.45f, -77.21f, 47.89f}},
    {"Bangkok", "tiger", "dressing_arrival.brick", 0x2f754ac842336cce, "Setpiece_Hips_Sit_Read Newspaper", BlendGrade::Clean, {52.80f, -15.09f, 49.70f}},
    {"Bangkok", "tiger", "dressing_arrival.brick", 0x4be77cd32ae3d093, "Setpiece_Hips_Sit_Read Newspaper01", BlendGrade::Clean, {61.26f, -23.88f, 49.70f}},
    {"Bangkok", "tiger", "dressing_sidegarden.brick", 0xdaac36797759d89b, "Setpiece_Hips_Sit_Read Newspaper", BlendGrade::Clean, {81.94f, -101.48f, 49.75f}},
    {"Bangkok", "tiger", "dressing_arrival.brick", 0x0c170aaf8b29b454, "Setpiece_LIP_Roleplay_Lean", BlendGrade::Clean, {33.55f, -19.67f, 47.90f}},
    {"Bangkok", "tiger", "dressing_wing_b_floor1_restaurant_lounge.brick", 0x5f0b35515945d735, "Setpiece_LIP_Roleplay_Lean_01", BlendGrade::TrespassOk, {116.96f, -90.55f, 55.03f}},
    {"Hokkaido", "snowcrane", "location.brick", 0xecae06be807807be, "Setpiece_Hips_Lie_Morgue_Table_A_00", BlendGrade::TrespassOk, {-78.85f, 53.79f, -0.47f}},
    {"Hokkaido", "snowcrane", "location.brick", 0x30d7ea3c347b8095, "Setpiece_LIP_Roleplay_Lean_01", BlendGrade::TrespassOk, {-115.36f, -37.87f, -4.87f}},
    {"Miami", "flamingo", "location.brick", 0x0d5670dbd7daa122, "Setpiece_Hips_Sit_Read Newspaper 8", BlendGrade::Clean, {-183.84f, 65.23f, -0.01f}},
    {"Miami", "flamingo", "location.brick", 0x2c3d52c05f4600a7, "Setpiece_Hips_Sit_Read Newspaper 6", BlendGrade::Clean, {-216.13f, -8.31f, 0.00f}},
    {"Miami", "flamingo", "location.brick", 0x3a0f0ef6bac098c5, "Setpiece_Hips_Sit_Read Newspaper 5", BlendGrade::Clean, {-232.10f, -92.77f, 0.00f}},
    {"Miami", "flamingo", "location.brick", 0xdfda118386db4b0a, "Setpiece_Hips_Sit_Read Newspaper 7", BlendGrade::Clean, {-232.10f, -83.29f, 0.00f}},
    {"Miami", "flamingo", "location.brick", 0x315f41f45c564c6f, "Setpiece_LIP_Roleplay_Lean", BlendGrade::Clean, {-92.64f, -20.75f, 4.00f}},
    {"Santa Fortuna", "hippo", "scenario_hippo.brick", 0x8fc6221103b8bece, "Setpiece_Hips_Stand_Table_02", BlendGrade::Clean, {-29.41f, 341.01f, 20.20f}},
    {"Santa Fortuna", "hippo", "scenario_hippo.brick", 0x1b88173c15b5499b, "Setpiece_LIP_Roleplay_Lean", BlendGrade::Clean, {-128.46f, 280.59f, 27.45f}},
    {"Santa Fortuna", "hippo", "scenario_hippo.brick", 0xcf6b0586b2f93204, "Setpiece_LIP_Roleplay_Lean_01", BlendGrade::Clean, {-101.85f, 278.96f, 31.33f}},
    {"Santa Fortuna", "hippo", "scenario_hippo.brick", 0x88a1198ba6e3b5ec, "Setpiece_LIP_Roleplay_Lean_100CM", BlendGrade::Clean, {-90.95f, 183.46f, 27.83f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x0697635c20aa1634, "Setpiece_Hips_Sit_Read Newspaper", BlendGrade::Clean, {-138.47f, -19.39f, -0.76f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x0f5f6873ac219970, "Setpiece_Hips_Sit_Wait_02", BlendGrade::Clean, {-95.82f, -25.65f, 5.64f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x1b9edb7cd1de322d, "Setpiece_Hips_Sit_Wait_04", BlendGrade::Clean, {-148.70f, -73.07f, -0.93f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0xd69d72864a92f860, "Setpiece_Hips_Sit_Read Newspaper 2", BlendGrade::Clean, {-99.88f, -35.92f, 5.64f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0xeb1eaed24e2cc92f, "Setpiece_Hips_Sit_Wait", BlendGrade::Clean, {-98.11f, -44.59f, 5.64f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0xf79b12344ce779c9, "Setpiece_Hips_Sit_Tablet_Read", BlendGrade::Clean, {-122.17f, -35.50f, -0.93f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x36f0dcf5e943c35f, "Setpiece_Hips_Sit_Wait_03", BlendGrade::Clean, {-143.53f, -77.05f, -0.93f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x7ec69ef00cfa041c, "Setpiece_Hips_Sit_Wait_02", BlendGrade::Clean, {-147.84f, -89.50f, -0.95f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x153ee6fd63d4a502, "Setpiece_LIP_Roleplay_Lean_04", BlendGrade::Clean, {-98.42f, -42.91f, -0.15f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x49bf2de9ae7115e6, "Setpiece_LIP_Roleplay_Lean_01", BlendGrade::Clean, {-134.68f, -22.08f, 3.24f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x6ee06d14578ded6e, "Setpiece_LIP_Roleplay_Lean_03", BlendGrade::Clean, {-100.36f, -43.11f, -0.15f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x98f1bc109eadeff3, "Setpiece_LIP_Roleplay_Lean", BlendGrade::Clean, {-136.14f, -89.88f, 2.48f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0xefd4628d18f08668, "Setpiece_LIP_Roleplay_Lean", BlendGrade::Clean, {-132.62f, -20.02f, 7.24f}},
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x843fdbc3403d8d22, "Setpiece_LIP_Roleplay_Lean_02", BlendGrade::TrespassOk, {-10.38f, 16.87f, 9.84f}},
    {"Whittleton Creek", "skunk", "scenario_skunk.brick", 0x060ade0490dfbb2f, "Setpiece_Hips_Sit_Read Newspaper", BlendGrade::Clean, {16.88f, 101.62f, 4.70f}},
    {"Whittleton Creek", "skunk", "scenario_skunk.brick", 0xf8ad76c722e1f0dc, "Setpiece_HIPS_Kneel_Leaves", BlendGrade::TrespassOk, {-53.42f, -29.07f, 5.04f}},
    {"Isle of Sgail", "magpie", "scenario_magpie.brick", 0x3016df1e2f81d737, "Setpiece_Hips_Sit_Wait_02", BlendGrade::Clean, {70.24f, 56.72f, 14.00f}},
    {"Isle of Sgail", "magpie", "scenario_magpie.brick", 0xd998917be7899133, "Setpiece_Hips_Sit_Wait_01", BlendGrade::Clean, {54.72f, 85.20f, 14.02f}},
    {"Isle of Sgail", "magpie", "scenario_magpie.brick", 0x204627eea623a1f1, "Setpiece_Hips_Stand_Table_Drink_05", BlendGrade::Clean, {56.25f, 60.26f, 14.00f}},
    {"Isle of Sgail", "magpie", "scenario_magpie.brick", 0x23936501fe52dcc1, "Setpiece_Hips_Stand_Table_Drink_03", BlendGrade::Clean, {51.88f, 78.45f, 14.00f}},
    {"Isle of Sgail", "magpie", "scenario_magpie.brick", 0xd2a869b490161c03, "Setpiece_Hips_Stand_Table_Drink_04", BlendGrade::Clean, {58.65f, 67.77f, 14.00f}},
    {"Haven", "opulent", "scenario_stingray.brick", 0x9f2bd2d70c2557d2, "setpiece_hips_lie_deckchair_b", BlendGrade::Clean, {-96.95f, 121.46f, 1.39f}},
    {"Haven", "opulent", "scenario_stingray.brick", 0xac7c9f20fb4c2fe3, "Setpiece_Hips_Sit_Normal", BlendGrade::Clean, {-12.23f, 132.01f, 1.40f}},
    {"Dubai", "golden", "scenario_gecko.brick", 0xdb6d240bcce04b13, "Setpiece_Hips_Sit_Wait_01", BlendGrade::Clean, {-29.05f, 16.46f, 42.00f}},
    {"Dubai", "golden", "scenario_gecko.brick", 0x333ef7b58bd92737, "Setpiece_Hips_Stand_Bodyguard", BlendGrade::Clean, {-15.54f, -31.49f, 62.20f}},
    {"Dartmoor", "ancestral", "scenario_bulldog.brick", 0x18db2c984e7b2562, "Setpiece_HIPS_Kneel_Leaves_06", BlendGrade::Clean, {-17.66f, 117.12f, 0.01f}},
    {"Dartmoor", "ancestral", "scenario_bulldog.brick", 0xac5e1c3dd9b2ac29, "Setpiece_LIP_Roleplay_Lean_100CM_04", BlendGrade::TrespassOk, {0.00f, -17.25f, 11.00f}},
    {"Mendoza", "elegant", "scenario_llama.brick", 0x7524bcc7822f0d77, "Setpiece_Hips_StandLaenRailing_100CM", BlendGrade::TrespassOk, {13.59f, -210.47f, -7.21f}},
    {"Mendoza", "elegant", "scenario_llama.brick", 0x1463e2dbc1335ca3, "Setpiece_S03_HIPS_Stand_Railing_075CM", BlendGrade::TrespassOk, {23.25f, -82.00f, -7.20f}},
    {"Mendoza", "elegant", "scenario_llama.brick", 0xb6d28007108524bf, "Setpiece_S03_HIPS_Stand_Railing_075CM_01", BlendGrade::TrespassOk, {23.25f, -90.81f, -7.20f}},
    {"Haven", "opulent", "scenario_stingray.brick", 0xaba9c61f9c3df057, "Setpiece_Hips_Meditate_Ground", BlendGrade::Clean, {30.49f, 118.68f, 6.05f}}, // tested in game 2026-12-02
    {"Haven", "opulent", "scenario_stingray.brick", 0x2048664394d51a6f, "Setpiece_Hips_Sit_Normal_01", BlendGrade::NpcProbeOnly, {-83.86f, 128.47f, 5.12f}},
    {"Haven", "opulent", "scenario_stingray.brick", 0xc2b318ce7dbc93d2, "Setpiece_Hips_Sit_Normal", BlendGrade::Clean, {-65.43f, 97.10f, 6.20f}}, // tested in game 2026-12-02
    {"Haven", "opulent", "scenario_stingray.brick", 0x1eed0a0fe1f5c684, "Setpiece_Hokkaido_Hips_Sit_SpaChair", BlendGrade::NpcProbeOnly, {1.21f, 163.90f, 2.42f}},
    {"Haven", "opulent", "scenario_stingray.brick", 0xd571cee8b69cbc8e, "Setpiece_LIP_Roleplay_Sit_Normal_01", BlendGrade::Clean, {-98.57f, 158.97f, 1.41f}}, // tested in game 2026-12-02
    {"Haven", "opulent", "scenario_stingray.brick", 0xddd2c463276a8616, "Setpiece_Opulent_Hips_Lie_Massage", BlendGrade::NpcProbeOnly, {-7.97f, 174.10f, 2.42f}},
    {"New York", "raccoon", "scenario_raccoon.brick", 0x530e4eef9d0507fc, "Setpiece_Hips_Sit_Read Magazine 2", BlendGrade::Clean, {14.65f, 30.26f, 6.02f}}, // tested in game 2026-12-02
    {"New York", "raccoon", "scenario_raccoon.brick", 0x6c5c23dc5ee694d5, "Setpiece_Hips_Sit_Read_Magazine_01", BlendGrade::Clean, {2.71f, -34.19f, 6.03f}}, // tested in game 2026-12-02
    {"New York", "raccoon", "scenario_raccoon.brick", 0xc39cb1124cbb5932, "Setpiece_Hips_Sit_Read Magazine 4", BlendGrade::Clean, {-49.54f, 32.33f, 10.00f}}, // tested in game 2026-12-02
    {"New York", "raccoon", "scenario_raccoon.brick", 0xe60770ce51dcd60d, "Setpiece_Hips_Sit_Read Magazine 3", BlendGrade::Clean, {-1.71f, 43.94f, 2.02f}}, // tested in game 2026-12-02
    {"New York", "raccoon", "scenario_raccoon.brick", 0x0656b3ab3d2916d0, "Setpiece_Hips_Sit_Read Magazine", BlendGrade::Clean, {-45.54f, 8.15f, 10.00f}}, // tested in game 2026-12-02
    {"New York", "raccoon", "scenario_raccoon.brick", 0x3354e9ecd5b6d513, "Setpiece_Hips_Sit_Read_Magazine", BlendGrade::Clean, {-11.99f, -27.49f, 6.03f}}, // tested in game 2026-12-02
    {"New York", "raccoon", "scenario_raccoon.brick", 0x5a43e43b53053a77, "Setpiece_LIP_Roleplay_Lean_100CM", BlendGrade::Clean, {-2.30f, 40.91f, 10.00f}}, // tested in game 2026-12-02
    {"Paris", "peacock", "gameplay_palace_fashionshow.brick", 0xf4397864728c146c, "Setpiece_Hips_Stand_Table_Drink", BlendGrade::Clean, {-178.44f, 59.29f, -0.54f}}, // tested in game 2026-12-02
    {"Marrakesh", "spider", "dressing_shiha.brick", 0x8fd6f75e950b5220, "Setpiece_Hips_Sit_Read Newspaper01", BlendGrade::Clean, {18.37f, 37.85f, 0.00f}}, // tested in game 2026-12-02
    {"Marrakesh", "spider", "dressing_shiha.brick", 0xd36a6dda134ad570, "Setpiece_Hips_Sit_Read Newspaper", BlendGrade::Clean, {16.00f, 30.79f, 0.00f}}, // tested in game 2026-12-02
    {"Berlin", "edgy", "scenario_fox.brick", 0x2f8fab579fa04904, "Setpiece_LIP_Roleplay_Lean_100CM", BlendGrade::Clean, {-53.75f, -13.00f, -10.01f}}, // tested in game 2026-12-02
    {"Chongqing", "wet", "scenario_rat.brick", 0x82c8187e7ee93a70, "Setpiece_Rat_LIP_Umbrella", BlendGrade::Clean, {-98.79f, 19.32f, 101.00f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "location.brick", 0x366b41c896c78491, "Setpiece_Hips_Lie_Morgue_Table_A_00", BlendGrade::Clean, {-31.84f, 94.32f, 3.87f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0x0e2b12f0cbe7dc37, "Setpiece_Hips_Sit_Read Newspaper01", BlendGrade::Clean, {27.37f, -103.53f, 12.75f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0x1cdb7f00f99cb775, "Setpiece_Hips_Sit_Read Newspaper03", BlendGrade::Clean, {-26.30f, 26.58f, 1.34f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0x2834326f948a3c13, "Setpiece_Hips_Sit_Read Newspaper10", BlendGrade::Clean, {-20.61f, 66.55f, 3.24f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0x3573d699db0d68d0, "Setpiece_Hips_Sit_Read Newspaper08", BlendGrade::Clean, {59.45f, 40.10f, 9.45f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0x410e9d7e0db7e594, "Setpiece_Hips_Sit_Read Newspaper12", BlendGrade::Clean, {-74.26f, 104.24f, 3.23f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0x57031102f1f4b521, "Setpiece_Hips_Sit_Read Newspaper02", BlendGrade::Clean, {58.67f, -47.59f, 16.58f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0xdaa4d35be2ff1459, "Setpiece_Hips_Sit_Read Newspaper", BlendGrade::Clean, {43.87f, -23.62f, 12.82f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0xecf8a3b133cd027f, "Setpiece_Hips_Sit_Read Newspaper05", BlendGrade::Clean, {-50.81f, 54.89f, 1.34f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0xf497a456507c9052, "Setpiece_Hips_Sit_Read Newspaper04", BlendGrade::Clean, {-13.51f, 58.40f, 1.44f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0x6f62c87054ded1d8, "Setpiece_Hips_Sit_Wait", BlendGrade::Clean, {-42.02f, 72.62f, 4.26f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "location.brick", 0xa143325af7f7efe3, "Setpiece_Hips_Sit_Wait", BlendGrade::Clean, {4.03f, 48.49f, 2.29f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0x5e2b61e7fa6019b5, "Setpiece_Hips_Stand_Pray03", BlendGrade::Clean, {-87.78f, 110.90f, 1.87f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0x82d752f51aede732, "Setpiece_Hips_Stand_Pray02", BlendGrade::Clean, {-64.05f, 117.62f, 3.59f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0x901b0e61b0b50f78, "Setpiece_Hips_Stand_Pray01", BlendGrade::Clean, {-55.75f, 72.59f, 4.87f}}, // tested in game 2026-12-02
    {"Sapienza", "costaltown", "mission01.brick", 0xb2eb36ff95609056, "Setpiece_Hips_Stand_Pray", BlendGrade::Clean, {-48.32f, 110.03f, 3.77f}}, // tested in game 2026-12-02
    {"Bangkok", "tiger", "location.brick", 0xa25c66c9487d67ad, "Setpiece_Hips_Stand_Table_DrinkWine_100cm", BlendGrade::Clean, {101.22f, -62.46f, 54.90f}}, // tested in game 2026-12-02
    {"Bangkok", "tiger", "dressing_wing_b_floor1_restaurant_lounge.brick", 0x156f3f326b3296f6, "Setpiece_LIP_Roleplay_Lean", BlendGrade::NpcProbeOnly, {112.31f, -90.55f, 55.03f}},
    {"Bangkok", "tiger", "dressing_wing_b_vip_suite.brick", 0x3910d43eeff4929f, "Setpiece_LIP_Roleplay_Lean", BlendGrade::Clean, {85.21f, 12.18f, 64.88f}}, // tested in game 2026-12-02 (good enough); skipped since 2026-12-28
    {"Bangkok", "tiger", "dressing_room_205_tiger.brick", 0xf79123b493252371, "Setpiece_LIP_Roleplay_Lean_01", BlendGrade::NpcProbeOnly, {85.98f, 12.09f, 60.16f}},
    {"Miami", "flamingo", "location.brick", 0xa5a215e82ecbd09b, "Setpiece_Hips_Sit_Normal", BlendGrade::Clean, {-154.21f, 29.47f, 0.80f}}, // tested in game 2026-12-02
    {"Miami", "flamingo", "location.brick", 0xc23bc462631ec027, "Setpiece_Hips_Sit_Normal_01", BlendGrade::UntestedProbeOnly, {-68.07f, 120.78f, 0.60f}},
    {"Miami", "flamingo", "location.brick", 0xfebc51102fd78de8, "Setpiece_Hips_Sit_Normal", BlendGrade::NpcProbeOnly, {-80.21f, 115.90f, 0.00f}},
    {"Miami", "flamingo", "location.brick", 0x82d4fa9b5bf6ddf6, "Setpiece_Hips_Sit_Read Newspaper 4", BlendGrade::Clean, {-213.10f, 74.98f, 0.08f}}, // tested in game 2026-12-02
    {"Miami", "flamingo", "location.brick", 0x8c881e65db97c5e4, "Setpiece_Hips_Sit_Read Newspaper 3", BlendGrade::Clean, {-94.76f, 35.28f, 4.09f}}, // tested in game 2026-12-02
    {"Miami", "flamingo", "location.brick", 0x66fae94edbf77938, "Setpiece_LIP_Roleplay_Lean", BlendGrade::Clean, {-128.03f, -59.77f, 11.04f}}, // on the skip list since 2026-12-23
    {"Miami", "flamingo", "location.brick", 0x8d5495b11ee0d6e2, "Setpiece_Miami_HIPS_Stand_HoleInBoard", BlendGrade::Clean, {-192.54f, 56.82f, 0.00f}}, // tested in game 2026-12-02
    {"Santa Fortuna", "hippo", "scenario_hippo.brick", 0xa9a6ac8a0ae639f2, "Setpiece_Hips_Sit_Read Newspaper 2", BlendGrade::Clean, {-73.09f, 267.83f, 32.01f}}, // tested in game 2026-12-02
    {"Santa Fortuna", "hippo", "scenario_hippo.brick", 0xe1815b6d7b53aec1, "Setpiece_Hips_Sit_Read Newspaper", BlendGrade::Clean, {-105.87f, 290.70f, 27.60f}}, // tested in game 2026-12-02
    {"Santa Fortuna", "hippo", "scenario_hippo.brick", 0x09b31ad1c61b1041, "Setpiece_Hips_Sit_Wait_02", BlendGrade::Clean, {-94.94f, 228.15f, 27.45f}}, // tested in game 2026-12-02
    {"Santa Fortuna", "hippo", "scenario_hippo.brick", 0x830ed8e2ea8467d6, "Setpiece_Hips_Sit_Wait_01", BlendGrade::Clean, {-74.54f, 292.49f, 27.52f}}, // tested in game 2026-12-02
    {"Santa Fortuna", "hippo", "scenario_hippo.brick", 0xbc4dc2febce80bc0, "Setpiece_Hips_Sit_Wait_03", BlendGrade::Clean, {-90.05f, 281.34f, 27.44f}}, // tested in game 2026-12-02
    {"Santa Fortuna", "hippo", "scenario_hippo.brick", 0xc14f26e7bbe14c50, "Setpiece_Hips_Stand_DrinkBottleTipsy", BlendGrade::Clean, {-0.03f, 311.77f, 20.48f}}, // tested in game 2026-12-02
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x13208c46e6d40540, "Setpiece_Hips_Sit_Wait_03", BlendGrade::Clean, {-121.75f, -74.23f, 5.64f}}, // tested in game 2026-12-02
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x193640402183ffbf, "Setpiece_Hips_Sit_Read Newspaper", BlendGrade::Clean, {-89.04f, -71.21f, -0.97f}}, // tested in game 2026-12-02
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x1448db390ea2bd0a, "Setpiece_Hips_Sit_Wait", BlendGrade::Clean, {-50.81f, -40.11f, -0.97f}}, // tested in game 2026-12-02
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x12748e64baa5e619, "Setpiece_Hips_Stand_LookAtWares_03", BlendGrade::Clean, {-117.27f, -97.42f, -0.96f}}, // tested in game 2026-12-02
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x66146770bb1e2ae6, "Setpiece_Hips_Stand_LookAtWares_02", BlendGrade::Clean, {-35.27f, -82.39f, -0.94f}}, // tested in game 2026-12-02
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0xad15514b52dcabd4, "Setpiece_Hips_Stand_LookAtWares_01", BlendGrade::Clean, {-53.66f, -84.46f, -0.96f}}, // tested in game 2026-12-02
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0xcefe48ccc256c60d, "Setpiece_Hips_Stand_LookAtWares_04", BlendGrade::Clean, {-120.36f, -72.89f, -0.95f}}, // tested in game 2026-12-02
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0x2910ee6c2b004499, "Setpiece_LIP_Roleplay_Lean_02", BlendGrade::Clean, {-61.40f, -26.80f, -0.25f}}, // tested in game 2026-12-02
    {"Mumbai", "mongoose", "scenario_mongoose.brick", 0xe4b843a349a2d977, "Setpiece_LIP_Roleplay_Lean_01", BlendGrade::Clean, {-62.73f, -28.24f, -0.26f}}, // tested in game 2026-12-02
    {"Whittleton Creek", "skunk", "scenario_skunk.brick", 0x233b5f0947373f0c, "Setpiece_HIPS_Kneel_Leaves_03", BlendGrade::UntestedProbeOnly, {-70.49f, 28.07f, 5.00f}},
    {"Whittleton Creek", "skunk", "scenario_skunk.brick", 0x2a3452b24bb35045, "Setpiece_HIPS_Kneel_Leaves_02", BlendGrade::UntestedProbeOnly, {-91.16f, 30.47f, 5.00f}},
    {"Whittleton Creek", "skunk", "scenario_skunk.brick", 0x4ec010fd5fc8af80, "Setpiece_HIPS_Kneel_Leaves_01", BlendGrade::NpcProbeOnly, {-84.13f, 40.54f, 5.00f}},
    {"Whittleton Creek", "skunk", "scenario_skunk.brick", 0x7446c37d83290a8e, "Setpiece_HIPS_Kneel_Leaves_04", BlendGrade::NpcProbeOnly, {-67.32f, 10.89f, 5.00f}},
    {"Whittleton Creek", "skunk", "scenario_skunk.brick", 0xb6ae81582fa2a601, "Setpiece_HIPS_Kneel_Leaves_06", BlendGrade::Clean, {-85.58f, -1.90f, 5.00f}}, // tested in game 2026-12-02 (good enough)
    {"Whittleton Creek", "skunk", "scenario_skunk.brick", 0xe92c4a47dc2bc8c5, "Setpiece_HIPS_Kneel_Leaves_05", BlendGrade::UntestedProbeOnly, {-73.07f, 36.98f, 5.00f}},
    {"Whittleton Creek", "skunk", "scenario_skunk.brick", 0xedbda306a30e947b, "Setpiece_Hips_Sit_Normal", BlendGrade::Clean, {-21.20f, -8.41f, 6.04f}}, // tested in game 2026-12-02
    {"Isle of Sgail", "magpie", "scenario_magpie.brick", 0x5ea8dce28154fca7, "Setpiece_Hips_Sit_Wait", BlendGrade::Clean, {66.93f, 73.21f, 14.03f}}, // tested in game 2026-12-02
    {"Isle of Sgail", "magpie", "scenario_magpie.brick", 0x3846228878efb2be, "Setpiece_Hips_Stand_Table_Drink_07", BlendGrade::Clean, {58.09f, 57.48f, 14.00f}}, // tested in game 2026-12-02
    {"Isle of Sgail", "magpie", "scenario_magpie.brick", 0x3c1c70812952c05f, "Setpiece_Hips_Stand_Table_Drink_01", BlendGrade::Clean, {54.74f, 69.11f, 14.00f}}, // tested in game 2026-12-02
    {"Isle of Sgail", "magpie", "scenario_magpie.brick", 0x8e1b3d4b71b4cc76, "Setpiece_Hips_Stand_Table_Drink_06", BlendGrade::Clean, {54.12f, 56.95f, 14.00f}}, // tested in game 2026-12-02
    {"Isle of Sgail", "magpie", "scenario_magpie.brick", 0xa90044ba77aea034, "Setpiece_Hips_Stand_Table_Drink", BlendGrade::Clean, {49.94f, 71.33f, 14.00f}}, // tested in game 2026-12-02
    {"Isle of Sgail", "magpie", "scenario_magpie.brick", 0xaf8470d363b98380, "Setpiece_Hips_Stand_Table_Drink_02", BlendGrade::Clean, {57.27f, 75.71f, 14.00f}}, // tested in game 2026-12-02
    {"Isle of Sgail", "magpie", "scenario_magpie.brick", 0xea5f026413443771, "Setpiece_Hips_Stand_Table_DrinkWine_100cm", BlendGrade::Clean, {51.72f, 59.42f, 14.00f}}, // tested in game 2026-12-02
    {"Isle of Sgail", "magpie", "scenario_magpie.brick", 0x3ef75fa640b7f442, "Setpiece_LIP_Roleplay_Lean", BlendGrade::NpcProbeOnly, {-12.41f, 57.04f, 32.00f}},
    {"Hokkaido", "snowcrane", "location.brick", 0x0ca98a8e6f3f5e06, "Setpiece_Hips_Lie_Morgue_Table_B", BlendGrade::Clean, {-74.61f, 79.90f, -0.47f}}, // tested in game 2026-12-02
    {"Hokkaido", "snowcrane", "location.brick", 0x610a2f7365e6fa7e, "Setpiece_Hips_Stand_Pray", BlendGrade::Clean, {-48.13f, 29.66f, -0.46f}}, // tested in game 2026-12-02 (leaving drops three coins; 47 can't enter again)
    {"Hokkaido", "snowcrane", "npc_mission_snowcrane.brick", 0xa5dc66ca4f1e5014, "Setpiece_Hokaido_HIPS_Yoga", BlendGrade::Clean, {-18.30f, 13.28f, -0.48f}}, // tested in game 2026-12-02
    {"Hokkaido", "snowcrane", "location.brick", 0x651e0e37b07f6262, "Setpiece_LIP_Roleplay_Lean", BlendGrade::Clean, {-67.40f, -71.08f, -9.25f}}, // tested in game 2026-12-02
    {"Dartmoor", "ancestral", "scenario_bulldog.brick", 0xfd37d38b8e28234a, "Setpiece_HIPS_Kneel_Leaves_05", BlendGrade::NpcProbeOnly, {-27.74f, 120.53f, 0.00f}},
    {"Dartmoor", "ancestral", "scenario_bulldog.brick", 0x21509437ce903968, "Setpiece_LIP_Roleplay_Lean_100CM_01", BlendGrade::NpcProbeOnly, {31.90f, 58.44f, 11.00f}},
    {"Dartmoor", "ancestral", "scenario_bulldog.brick", 0xb174b28577bd1952, "Setpiece_LIP_Roleplay_Lean_100CM", BlendGrade::Clean, {41.46f, 32.86f, 11.00f}}, // tested in game 2026-12-02 (NPCs spot 47 after ~2 min; judged okay)
    {"Mendoza", "elegant", "scenario_llama.brick", 0x18d8f1d09b0f236a, "Setpiece_Hips_Sit_Wait", BlendGrade::UntestedProbeOnly, {-28.07f, 19.97f, 3.92f}},
    {"Mendoza", "elegant", "scenario_llama.brick", 0xfe406c5bf49446ae, "Setpiece_Hips_Sit_Wait_01", BlendGrade::Clean, {-68.20f, 70.71f, -9.26f}}, // tested in game 2026-12-02 (tense)
    {"Mendoza", "elegant", "scenario_llama.brick", 0x2bfaec8d77257b4d, "Setpiece_Hips_Stand_Table_DrinkWine_100cm", BlendGrade::Clean, {3.11f, -30.30f, -14.20f}}, // tested in game 2026-12-02
    {"Mendoza", "elegant", "scenario_llama.brick", 0x2dbff2a9ffb30646, "Setpiece_Hips_Stand_Table_DrinkWine_100cm_01", BlendGrade::Clean, {-42.74f, -71.94f, -7.21f}}, // tested in game 2026-12-02
    {"Mendoza", "elegant", "scenario_llama.brick", 0x76b82e8d7d9538dc, "Setpiece_Hips_Stand_Table_DrinkWine_100cm_01", BlendGrade::UntestedProbeOnly, {-2.47f, -30.22f, -14.20f}},
    {"Mendoza", "elegant", "scenario_llama.brick", 0xf3caa38dcee78b8c, "Setpiece_Hips_Stand_Table_DrinkWine_100cm", BlendGrade::Clean, {13.15f, -133.00f, -7.20f}}, // tested in game 2026-12-02
    {"Dubai", "golden", "scenario_gecko.brick", 0x16add73827c3d6bf, "Setpiece_Hips_Sit_Read_Magazine", BlendGrade::Clean, {-19.89f, 11.90f, 42.00f}}, // tested in game 2026-12-02
    {"Dubai", "golden", "scenario_gecko.brick", 0xa1a02c571217802b, "Setpiece_LIP_Roleplay_Lean", BlendGrade::NpcProbeOnly, {-51.06f, -30.78f, 68.61f}},
    {"Dubai", "golden", "scenario_gecko.brick", 0x41fe459ef46ea959, "Setpiece_LIP_Roleplay_Sit_Normal_47Ass Sit 2", BlendGrade::NpcProbeOnly, {-38.09f, -33.68f, 68.55f}},
    {"Dubai", "golden", "scenario_gecko.brick", 0x5c6d0301009d99b5, "Setpiece_LIP_Roleplay_Sit_Normal_03", BlendGrade::Clean, {54.48f, -7.65f, 41.04f}}, // tested in game 2026-12-02
    {"Dubai", "golden", "scenario_gecko.brick", 0x629e4b71ac7479d1, "Setpiece_LIP_Roleplay_Sit_Normal_02", BlendGrade::Clean, {43.87f, 1.53f, 41.00f}}, // tested in game 2026-12-02
    {"Dubai", "golden", "scenario_gecko.brick", 0xe9d9e5dcc0d9fe61, "Setpiece_LIP_Roleplay_Sit_Normal", BlendGrade::Clean, {42.01f, 29.85f, 39.00f}}, // tested in game 2026-12-02
    {"Ambrose Island", "rocky", "scenario_dugong.brick", 0x43fb73cd48904ffd, "Setpiece_Colombia_Hips_PlayChess", BlendGrade::Clean, {8.52f, 141.20f, 2.41f}}, // tested in game 2026-12-02
    {"Ambrose Island", "rocky", "scenario_dugong.brick", 0xce74b7a9b7b7defc, "Setpiece_S03_HM_LIP_Stand_Fishing", BlendGrade::Clean, {-1.08f, 200.84f, 1.87f}}, // tested in game 2026-12-02
// clang-format on
