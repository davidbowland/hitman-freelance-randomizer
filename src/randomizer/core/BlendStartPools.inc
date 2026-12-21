// The blend start feature's start pool table (randomizer/core/BlendStartPlan.h, VanillaStartsOf): one row per
// Freelancer start, {sceneKey, map, entrance, spawn, name, note}, grouped by map. N for a map is its number of rows:
// the entrances Freelancer can request on it, from docs/research/random-starts/existing-starts.md's per-map tables: the
// rows marked IN POOL (seen in logs, observed-entrances.txt) plus "in pool" (a suit start or Freelancer's own, not seen
// yet). entrance is the spawn's m_sRepositoryId and spawn its herospawn template instance id (spawns.json, which
// holds the same spawns in the mild and the hot scene). Left out: m_bHide spawns (Sapienza AbandonedShop_HeroSpawn),
// Hokkaido's HeroSpawn_PatientRoom (the story's gown start) and Marrakesh's HeroSpawn_MainEntrance ("in pool?",
// never seen requested: an even pick must not give a start Freelancer may never use). Kept by hand: when the blend
// start decision line logs an entrance not listed here, add its row.
// Even starting locations picks among these rows (and the blend spots when Start blended in is on), so every row
// must be a start that is fine for 47 in his suit: Freelancer's own pool is.
// Haven (opulent) and Dubai (golden), by the same rules, from their spawns read off the Deck copies (chunk10, chunk0:
// docs/research/random-starts/haven-dubai/spawns.json), allunlockables.json and the logs (Dubai's eight spawns as the
// start fix lists them in FreelancerRandomizer-20261202-011943.log). Left out: the disguise starts (Haven's Gym,
// Kitchen and Villa Pier; Dubai's Penthouse Staff, Staff Low Tier, Art Installation and Guard_Low_Tier) and Dubai's
// Gecko_Entrance_Outside_Default (43bed210, never seen requested; its unlock equips the skydiving suit, like Berlin's
// fox_Entrance_Default in the suit variant, not in the pool either).
// New York (raccoon; mild only), by the same rules, from its spawns read off the Deck copy (chunk12:
// docs/research/random-starts/new-york/spawns.json) and allunlockables.json (no New York entrance in the logs yet):
// Start_Entrance_Default (no outfit) and Freelancer's own Start_WaitingHall (override_blackjack, an override blend
// start: its sequence NoAnims 47 onto the waiting hall's newspaper sofa). Left out: the disguise starts (Garage bank
// robber, Deposit Box Room guard, Maintenance worker, Audit Area teller, Investment Floor banker) and
// mission_mild_blackjack's RogueStartingPoint1_Dummy (a Freelancer dummy with no director, as on Mendoza and Mumbai).
// clang-format off
    {"tiger", "Bangkok", "9ddbd515-2519-4c16-98aa-0f87af5d8ef5", 0x0ff88552d827e805, "HeroSpawn", "IN POOL (seen 8)"},
    {"tiger", "Bangkok", "719e22d9-4de1-4ab9-be77-fe45c9750fc1", 0x374edce527bb4a3c, "HeroSpawn_AtriumBar", "in pool (Freelancer's own; an override blend start)"},
    {"tiger", "Bangkok", "57e5073f-b4e6-4717-a8db-cbc94cb51087", 0x76a794a41c8d9162, "HeroSpawn_47s_Suite", "in pool (suit start)"},
    {"snowcrane", "Hokkaido", "be6045fd-26ab-4a3b-a6ce-b1ccdf405d09", 0x5901c4eb74132892, "HeroSpawn_Restaurant", "IN POOL (seen 5)"},
    {"snowcrane", "Hokkaido", "85ef518f-0e94-4e5e-9fd2-66fb84d2d0bb", 0x11c4c56c3a255baf, "HeroSpawn_Spa", "IN POOL (seen 3)"},
    {"snowcrane", "Hokkaido", "bdc80464-31dd-440d-ad79-2767b923a0a4", 0x07c7453eb5e842fa, "HeroSpawn_Morgue", "in pool (suit start)"},
    {"costaltown", "Sapienza", "a73d92c4-cd4b-4bd2-9485-943aa613a79c", 0xeb8f4e1b6d88c341, "MainSquare_HeroSpawn", "IN POOL (seen 10)"},
    {"costaltown", "Sapienza", "a72bd197-f996-4e3b-b494-11f62296a2b3", 0xf9084ed3b4cefbf6, "Ruins_HeroSpawn", "IN POOL (seen 14)"},
    {"costaltown", "Sapienza", "4970aae5-e4c1-4d5c-a66a-0fc06616211b", 0x30ce1392198234cb, "Cafe_Tower_HeroSpawn", "IN POOL (seen 1)"},
    {"costaltown", "Sapienza", "1c386bb9-aead-42c0-b604-ad560056ddf4", 0xcbfc6ad8ce70d9b0, "Church_Coffin_HeroSpawn", "IN POOL (seen 1)"},
    {"costaltown", "Sapienza", "c27f76ca-ed71-4b2d-9b9d-693875df830c", 0x39560ba8c11b2fcd, "Harbour1_HeroSpawn", "in pool (suit start)"},
    {"costaltown", "Sapienza", "c113315d-ffcc-4878-9e70-bb35aadf0211", 0xa1045abc4c0991b2, "Apartment_HeroSpawn", "in pool (suit start)"},
    {"flamingo", "Miami", "f1de2373-eebe-4448-808a-8c2764b2c931", 0x74260f3fe59b4bfe, "Start_Main Expo Entrance", "IN POOL (seen 3)"},
    {"flamingo", "Miami", "3e84bc0c-c1a9-4bec-90bf-cfbdb9818ec7", 0xcf7ea24eb0b830f3, "Start_Marina", "in pool (suit start)"},
    {"flamingo", "Miami", "27cc83fa-5fb3-4763-85a4-c584efc90e5e", 0xd811c15713f80445, "Start_Default", "in pool (suit start, default)"},
    {"hippo", "Santa Fortuna", "37d5b96b-2c27-4d1b-a7e4-2fa290e6d2d6", 0xcc857c3068298162, "HeroSpawn_Bar", "IN POOL (seen 3)"},
    {"hippo", "Santa Fortuna", "efae3d00-e6cb-421e-936d-589afd6be8ec", 0xee87db326b6dce06, "HeroSpawn_Jungle", "in pool (suit start)"},
    {"hippo", "Santa Fortuna", "0c848791-ae6e-4442-8bd9-9717e95d2a56", 0x9ba5ab43e90eff53, "HeroSpawn_Hostel", "in pool (suit start)"},
    {"hippo", "Santa Fortuna", "a96c518b-07d7-4b31-bef4-147c9e0ec93a", 0x93c1eb8dbe506cff, "HeroSpawn_Village_Bus", "in pool (suit start, default)"},
    {"mongoose", "Mumbai", "37af536b-3f36-49ed-986a-9d55f4481ed4", 0xfb18b1e8dafa7928, "HeroSpawn_Taxi", "IN POOL (seen 1)"},
    {"mongoose", "Mumbai", "f4659b56-65c3-4f4f-8f20-11d09af2f2d2", 0xbf2450def751e6be, "HeroSpawn_OnTrain", "in pool (suit start)"},
    {"mongoose", "Mumbai", "5e6a6e2c-ee2c-40a7-9de5-d7fb8fbd8dcd", 0x033d8b8196931cdf, "HeroSpawn_Kashmirian", "in pool (suit start)"},
    {"mongoose", "Mumbai", "774b7dec-ce57-4318-9dbd-f6d7fa39ef1d", 0x7be9d6ecd16ab447, "HeroSpawn_Slums_Skywalk", "in pool (suit start)"},
    {"mongoose", "Mumbai", "51145d77-882e-4be0-a471-73704497aa8b", 0x0541ebdb10054ebf, "HeroSpawn_Boat", "in pool (suit start)"},
    {"skunk", "Whittleton Creek", "9034bf0a-6efa-4dec-bb99-5b342804af86", 0x86cf07f44e10e952, "Skunk Entrance _ Default _ Sidewalk", "IN POOL (seen 2)"},
    {"skunk", "Whittleton Creek", "a03e5494-9861-475f-a116-2fa937dcb34c", 0x8c10e5329a36e3f9, "Evergreen_Spawn_House", "in pool (Freelancer's own)"},
    {"skunk", "Whittleton Creek", "3bb173da-7c8d-48fd-b2de-d602ff739ec5", 0xf093cb8c0ea63dd6, "Evergreen_Spawn_Statue", "in pool (Freelancer's own)"},
    {"magpie", "Isle of Sgail", "42bfbe45-85c8-4555-b1fb-256b7006ee06", 0xfc7502beb0a86309, "Default Harbour", "IN POOL (seen 7)"},
    {"magpie", "Isle of Sgail", "9c35b39c-53ca-4d5c-8ec4-90d1fc5a4bb0", 0xc1cee9e6d641dc98, "Default Effigy", "IN POOL (seen 5)"},
    {"magpie", "Isle of Sgail", "5e30a7b9-7e06-464e-b2eb-1aa23635f500", 0x53bba3b41f9974a6, "Default Constants Tower", "in pool (suit start)"},
    {"ancestral", "Dartmoor", "0aec817c-738e-4381-bbd4-a13b5d1c6730", 0xaaae70db265926d9, "Default start", "IN POOL (seen 8)"},
    {"ancestral", "Dartmoor", "b38a7610-5f7f-4fcb-ad09-c554c3544367", 0xee7e0f5e81eb0d64, "Default start with secondary loops", "in pool (suit start)"},
    {"ancestral", "Dartmoor", "3812ea57-e29c-42cb-b93a-ea2d3e6a6806", 0x06fcd3b4dfce0b60, "Start behind mansion wearing suit", "IN POOL (seen 1)"},
    {"ancestral", "Dartmoor", "5a60147f-9c85-4998-b70f-1441ee7ba9b1", 0x3cf80f0ed2fcc81c, "Start behind mansion wearing suit with secondary loops", "in pool (suit start)"},
    {"ancestral", "Dartmoor", "7e17b82c-56a6-4c6c-9666-b4ae2a8c0ac3", 0x44bc69efb5aa958d, "Start Evergreen_AlexaBalcony", "IN POOL (seen 2; an override blend start)"},
    {"elegant", "Mendoza", "cef7b74a-bd2c-4ee9-94cd-4af5b4613556", 0x4746a463e14b9825, "Parking Lot", "IN POOL (seen 5)"},
    {"elegant", "Mendoza", "939ead3c-0602-4144-a8e6-740719d1950f", 0xcceefaf36ec98504, "Shrine", "in pool (suit start)"},
    {"elegant", "Mendoza", "3d4de881-48fb-4bb8-8121-e4fb2dcd182d", 0x1bccee36c144c619, "Start Evergreen_FermentationOverlook", "in pool (Freelancer's own; an override blend start)"},
    {"peacock", "Paris", "d76ae2ee-05ea-4f2b-a9c7-62efa6422628", 0x8aa2483d25715b6d, "HeroSpawn_MainEntrance", "IN POOL (seen 13)"},
    {"peacock", "Paris", "74062d4a-3386-44b8-83e0-1d0348e5976f", 0x5bdc40b945047a89, "HeroSpawn_Palace_Garden", "IN POOL (seen 1)"},
    {"peacock", "Paris", "67aec874-287f-4c82-9e01-3dbd7683faac", 0x81a4bfdabfccb5aa, "HeroSpawn_Sniper_Barge", "in pool (suit start)"},
    {"peacock", "Paris", "3bdb62b5-15ef-4eb6-94b1-7f2e0cdf1d31", 0x5168a4a0ce4bb2ba, "HeroSpawn_Starting_Point_Attic", "IN POOL (seen 1)"},
    {"spider", "Marrakesh", "80b8188c-1783-413a-aff6-516c0ab27ffc", 0x1f46f0b884483362, "HeroSpawn_RoofTopTopSecurityWoman", "in pool (suit start)"},
    {"spider", "Marrakesh", "f8aeef13-b522-4351-bc80-810159e629af", 0xd7b8f6bcd9ea0ed3, "HeroSpawn_SchoolAlley", "in pool (suit start)"},
    {"spider", "Marrakesh", "035838e6-a288-4d1a-a1ae-fba484a7c545", 0x6187d8d31efbd676, "HeroSpawn_Consulate_Basement", "IN POOL (seen 6)"},
    {"bull", "Colorado", "370b4106-96f2-4a04-9bc6-029b86b301aa", 0x592d529aa950d311, "Orchard_HeroSpawn", "in pool (suit start)"},
    {"bull", "Colorado", "1d3a5b4a-5573-4e2d-8a98-d1c881cbd13e", 0xb00b9cbce5db5608, "WestBridge_HeroSpawn", "IN POOL (seen 3)"},
    {"bull", "Colorado", "53ce9bb6-ef1c-4f17-8951-5b501fb941d4", 0x8c2cf0509b12acbd, "WaterTower_HeroSpawn", "in pool (suit start)"},
    {"bull", "Colorado", "f8ff0b17-b9f5-41ce-b7b1-db8bf6c47f4a", 0xd00f3b58db23ceb3, "HeroSpawn_Main", "IN POOL (seen 2)"},
    {"edgy", "Berlin", "16e5ab63-330f-48e5-8d7a-f3ff202f521b", 0xd6715c8b07f43110, "Start_Evergreen_Bar", "IN POOL (seen 6; an override blend start)"},
    {"edgy", "Berlin", "22e52ffa-3c35-4cb4-94a7-2d493e14beb2", 0x54bf6839c38f68a8, "Start_Evergreen_Biker_Rooftop", "IN POOL (seen 3; an override blend start)"},
    {"edgy", "Berlin", "0523519e-608e-49fd-bdda-3edc75fd1f77", 0x5f75bd2c2bf91e7f, "Start_Club_Entrance", "IN POOL (seen 1)"},
    {"edgy", "Berlin", "71de2f76-3f3e-43a0-b508-4992d32a344e", 0x3015305b46054a66, "Start_ForestTower", "in pool (suit start)"},
    {"wet", "Chongqing", "c235f578-f55b-4c9d-b568-db6cad909c8c", 0x4bb4d27ddf45c743, "Rat_Entrance_Street", "in pool (suit start)"},
    {"wet", "Chongqing", "f3944deb-0747-4d67-b26a-99af5f979705", 0x0749b33fc8a0fc80, "Rat_Entrance_Sign", "IN POOL (seen 6)"},
    {"wet", "Chongqing", "f9c65d0b-e5ce-454e-8f20-08a8083a9b9d", 0xd82ece8104b77433, "Rat_Entrance_Default", "in pool (suit start)"},
    {"wet", "Chongqing", "81370220-1fd2-4c59-9e82-d35f9b975c95", 0xc5524ed7d1ea3c7f, "Mahjong_Spawn", "IN POOL (seen 1)"},
    {"rocky", "Ambrose Island", "ba619c92-9c55-4009-aa03-bf207c370548", 0x6ba2ad5eab2c444c, "Start_Shrine", "in pool (suit start)"},
    {"rocky", "Ambrose Island", "af29c8d3-45cd-4b36-b7ed-5acc9398556d", 0x8b52ed4a18bdadb8, "Start_Social hub", "IN POOL (seen 2)"},
    {"rocky", "Ambrose Island", "72f49b21-c240-4cf9-9b6b-8639f762f2d7", 0xd82ece8104b77433, "Dugong_Entrance_Default", "in pool (suit start)"},
    {"rocky", "Ambrose Island", "cd368a51-7a36-4f98-8d1b-fa8a34c3092a", 0x4d2c2f7229260269, "Start_WaterVillage", "in pool (suit start)"},
    {"opulent", "Haven", "6fbe6552-8e48-4971-824a-62cac516638e", 0xd82ece8104b77433, "stingray_Entrance_Default", "IN POOL (seen 2; Main Pier, default)"},
    {"opulent", "Haven", "59224315-c825-42ce-a121-ee0d09558431", 0x50cffc7d678846a2, "stingray_Entrance_47 HUT", "in pool (suit start; a vanilla blend start)"},
    {"opulent", "Haven", "7c0ea7df-ea2b-4b10-8398-5f2667dd7c40", 0xdb2b632aaebaacb7, "stingray_Entrance_Pool", "in pool (suit start; a vanilla blend start)"},
    {"golden", "Dubai", "a4e53696-94ca-4eeb-8e82-e235c212897f", 0x4dafe16a33fbfe0d, "Gecko_Entrance_Inside_Default", "IN POOL (seen 3)"},
    {"golden", "Dubai", "29393ccc-6b84-4f5a-b857-cc8b5fc89860", 0xa8f7712a1ee47e9f, "Gecko_Entrance_Evergreen_BehindSun", "IN POOL (seen 4; Freelancer's own)"},
    {"golden", "Dubai", "34c8a195-8433-4813-aa3d-23a818a9f39a", 0x985b15b2a0fde767, "Gecko_Entrance_Evergreen_OutsideBar", "in pool (Freelancer's own)"},
    {"raccoon", "New York", "087cc56d-6317-4ce1-8f6a-bc2798ee4f3a", 0xd82ece8104b77433, "Start_Entrance_Default", "in pool (suit start)"},
    {"raccoon", "New York", "e0d0e391-a816-48c0-ad62-1fb944e108f4", 0xf76a26694bd35bad, "Start_WaitingHall", "in pool (Freelancer's own; an override blend start)"},
// clang-format on
