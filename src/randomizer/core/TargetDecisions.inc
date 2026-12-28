// Written by hand: people looked at as targets, and what the user decided about each. Only the user decides: a tool or
// an agent may propose someone (tools/variants/find_approach_targets.py), but never makes the decision.
// scripts/gen-mover-table.py rebuilds MoverTable.inc from recordings and never touches this file.
// Rows: {scene (the mild scene, or a full variant's own; any case), repository id, who it is, decision, limit}. One row
// is one person in one scene, never a row per variant. The scene needs recorded rows in MoverTable.inc first.
// The limit is optional, for people who don't walk on every version of the map. Without one, the row covers the normal
// map and every map variant that keeps the scene, later ones included:
//   OnlyIn("the_splitter")                those versions only, so not a variant added later
//   NotIn("the_banker", "normal_map")     every version but those, so also a variant added later
// Versions are variants as MoverTable.inc tags them, and "normal_map". One without rows of its own there can't be named:
// it uses another version's (fr::ChooseMoverTable). Leave a version out only when the game's scripts show why the
// person doesn't walk there, and say why; the finder not seeing a walk isn't enough.
// TargetDecision::Prefer: a GoodWalker there, whatever the recordings say (fr::ApplyTargetDecisions). Most stand until
// 47 comes near and then walk a long way, so the recordings mostly catch them standing. A few hardly walk, but the user
// wants them anyway.
// TargetDecision::Decline: changes nothing in the game. It keeps the finder from proposing the person again, in the
// whole scene, so it takes no limit.

// scene_ancestral_mild_bridge.entity
{"assembly:/_pro/scenes/missions/ancestral/scene_ancestral_mild_bridge.entity", "d2e845c3-6817-485d-801b-449a0eb3d8c9", "Layton Rose, cemetery gardener (Dartmoor)", TargetDecision::Prefer, NotIn("garden_show")}, // it deletes the phone call that has them walk
{"assembly:/_pro/scenes/missions/ancestral/scene_ancestral_mild_bridge.entity", "dde71472-6e9f-4b6a-9b2f-442513d0282e", "Annie Holland", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/ancestral/scene_ancestral_mild_bridge.entity", "92123bab-7ab0-4823-9d94-f38eb55cb07b", "Neil Mobbs", TargetDecision::Decline}, // only seen in harbinger
{"assembly:/_pro/scenes/missions/ancestral/scene_ancestral_mild_bridge.entity", "8f70f147-5950-4c06-929f-bcc3c1935522", "Syd Hoskins", TargetDecision::Decline}, // only seen in harbinger

// scene_tiger_mild_sicbo.entity
{"assembly:/_pro/scenes/missions/bangkok/scene_tiger_mild_sicbo.entity", "020cf5be-902f-48c0-a63b-19d0408b7845", "Noi Lertkunakorn, hotel staff", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/bangkok/scene_tiger_mild_sicbo.entity", "509bf54c-6099-400e-9cc0-8c996a69f023", "Danit Vanich, groundskeeper", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/bangkok/scene_tiger_mild_sicbo.entity", "a912c13a-4170-46d1-bf69-1e63460530bb", "Francis Fish", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/bangkok/scene_tiger_mild_sicbo.entity", "aeabb206-4d1d-4fb6-9be6-934c6b996726", "Millicent McDonald", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/bangkok/scene_tiger_mild_sicbo.entity", "1b267bc0-6e02-4908-941e-5d79b09588a0", "Pakdhi Samsen", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/bangkok/scene_tiger_mild_sicbo.entity", "b3565f1f-fcad-4d90-bf5b-58a8ba81e07e", "Steve Albino", TargetDecision::Decline},

// _scene_copperhead.entity
{"assembly:/_pro/scenes/missions/coastaltown/_scene_copperhead.entity", "89638819-bba2-45d4-8358-05e797b45b91", "Abramo Endrizzi, effects crew", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/coastaltown/_scene_copperhead.entity", "ce81c65b-8b41-48a4-a11e-f18bc96ec203", "Alfredo Napolitano, movie crew", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/coastaltown/_scene_copperhead.entity", "e5b8c96d-126f-4ed9-baca-f9ca6acea986", "Adam Nilsson", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/coastaltown/_scene_copperhead.entity", "acf7a1df-ef03-4f1c-978a-e7bcedc8db8d", "Chris Cresswell", TargetDecision::Decline},

// _scene_mamba.entity
{"assembly:/_pro/scenes/missions/coastaltown/_scene_mamba.entity", "c1fb89eb-19be-46fd-a6c9-eff476203d1d", "Pasqualina Marino, cafe waiter (Landslide)", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/coastaltown/_scene_mamba.entity", "3fa5e5c8-bed6-450e-9578-568dde3db8d8", "Bruna Monaldo", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/coastaltown/_scene_mamba.entity", "489af72e-3b22-41f6-966f-70dd90ee1aa0", "Damiano Monaldo", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/coastaltown/_scene_mamba.entity", "f41cf647-15d3-49d5-8ace-5dbabb848a3d", "Marco Bielli", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/coastaltown/_scene_mamba.entity", "75d9a264-635e-4948-acb1-a7a61098f870", "Pietro Lucchese", TargetDecision::Decline},

// scene_costaltown_mild_bingo.entity
{"assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity", "2b267072-5fd7-4ba9-adfa-dd2222b15065", "Serena Salice, lab technician", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity", "50481272-516e-4cef-a1e8-0843b059b0d2", "Rosario Sapone", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity", "8de9aa5e-6d61-442f-a4c0-e5bba91cd3cd", "Claudia Di Meo", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity", "9ee7b5bc-2a0a-4303-bcaf-4fcce64022cb", "Marcello Ray, mansion chef", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity", "b68a6555-4ecd-4164-9a48-ad2066d23f23", "Paolo Parella", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity", "c8d0d95a-b247-422e-a9d3-5259eda0047c", "Cataldo Pisani, mansion staff", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity", "ed1705c8-6297-4310-a61e-610d48c3eada", "Cesario Bolognese, gardener", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity", "7e243aad-5b1e-48e4-b9cf-aad764256784", "Claudio Velotta", TargetDecision::Decline},

// scene_hippo_mild_trompo.entity
{"assembly:/_pro/scenes/missions/colombia/scene_hippo_mild_trompo.entity", "b8f2aebe-25b1-447b-a245-0c6c69c57f1a", "Unnamed mansion guard (Embrace of the Serpent)", TargetDecision::Prefer}, // only seen in embrace_of_the_serpent
{"assembly:/_pro/scenes/missions/colombia/scene_hippo_mild_trompo.entity", "c0003768-c252-4952-8fcb-045246f72ec7", "Badomero Ocampo, elite guard", TargetDecision::Prefer, NotIn("revolutionary")}, // it has them guard the cave from the start
{"assembly:/_pro/scenes/missions/colombia/scene_hippo_mild_trompo.entity", "f0c2e483-89fe-40c5-bb4a-beacf9a07feb", "Juan Carlos Santana, guard", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/colombia/scene_hippo_mild_trompo.entity", "5d0df6d3-e9c9-48a0-bd96-3a1a418d0de1", "Juven Rivera Ramon", TargetDecision::Decline},

// scene_bull_mild_spades.entity
{"assembly:/_pro/scenes/missions/colorado_2/scene_bull_mild_spades.entity", "2b8cdf82-4e94-4f55-a44d-bfc565cfc878", "Miguel Ellis, militia", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/colorado_2/scene_bull_mild_spades.entity", "b2db9a0d-7a1d-42ba-b9fd-afaf3017e712", "Marcus Nolan, militia", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/colorado_2/scene_bull_mild_spades.entity", "b93a2ccd-8a06-4ecf-a5e6-296a49d274f5", "Larry Bauman, militia", TargetDecision::Prefer},

// scene_elegant_mild_sapo.entity
{"assembly:/_pro/scenes/missions/elegant/scene_elegant_mild_sapo.entity", "7d0f02e3-5ece-4232-ab01-dbf80d573f7c", "Nesto Sanchez, guard (Mendoza)", TargetDecision::Prefer},

// scene_golden_mild_chess.entity
{"assembly:/_pro/scenes/missions/golden/mission_gecko/scene_golden_mild_chess.entity", "16c1020a-98dc-46d6-a992-3212b6e8a5de", "Zaheer Pasha", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/golden/mission_gecko/scene_golden_mild_chess.entity", "7f1b07a9-c640-4c1a-bd1b-a944093c5646", "Mariam Amir", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/golden/mission_gecko/scene_golden_mild_chess.entity", "cd54a9c8-cc38-4548-a9b3-77f73c4f0e11", "Amaan Kassem", TargetDecision::Prefer, NotIn("the_ascensionist")}, // it deletes their wait: they pace the lounge from the start
{"assembly:/_pro/scenes/missions/golden/mission_gecko/scene_golden_mild_chess.entity", "f8d07a60-2630-4324-9c16-b4665f58b312", "Nimah Jamil", TargetDecision::Prefer, NotIn("the_ascensionist")}, // it deletes the talk that sends them to dust

// scene_raccoon_mild_blackjack.entity
{"assembly:/_pro/scenes/missions/greedy/mission_raccoon/scene_raccoon_mild_blackjack.entity", "1afcaef8-0a92-4b86-bdc7-885fae639e81", "Davis Stamper, bank customer (New York)", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/greedy/mission_raccoon/scene_raccoon_mild_blackjack.entity", "07157dab-839b-4a5b-bbe8-1d439c52d3c9", "Chester Nuckols", TargetDecision::Decline},

// _scene_flu.entity
{"assembly:/_pro/scenes/missions/hokkaido/_scene_flu.entity", "2e1a30c5-b1e0-4984-b3f4-67f01f9ebfef", "Akira Nakamura", TargetDecision::Decline},

// _scene_python.entity
{"assembly:/_pro/scenes/missions/marrakesh/_scene_python.entity", "b6c5b69d-a773-4596-8092-9b151feb7c94", "Safiy Yasin Sarkis", TargetDecision::Decline}, // only seen in entertainer

// scene_spider_mild_mancala.entity
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "124c4ff5-b4e0-4be5-a538-0ea86bb5346c", "Ziyad Boulos Sleiman", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "15ad68eb-989b-4ecf-8953-d1378701b626", "Khalidah Darwish", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "163397ee-b837-43ef-9ef1-cb19f180d4ea", "Bishr Abdul-Shahid Bahar", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "1e142575-830c-4e58-8bdb-8d39b613e406", "Hilda Berg", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "1ef4fcd5-a721-4fc0-8fd0-2892c86ea707", "Sayyed Mohammed", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "2666a829-bd29-44ce-96de-8189eb0ed02b", "Marta Monarka", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "33cdf73d-a29b-4f4b-aeec-b6709835a5d5", "Pernille Hansson", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "3dd40096-05eb-471f-aa9e-225e5106975b", "Umayr Samih Bitar", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "4305b036-2cc2-4afa-9848-99a982d6129d", "Riaasat Yousif", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "62cc634c-e454-4bb5-bd0c-5042c7428493", "Junaid Irani", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "80ebf6f8-7b8d-42e9-84b0-fa68bc27d4cf", "Asad Habeeb", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "8df7debb-1ed9-460b-bebd-7169c8d9d018", "Khalida Ghazi", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "9528ebd3-ab8a-49e2-8d4d-d5b46bbc8f0e", "Mansoor Jamail, elite guard", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "954593b4-40ee-4a90-a8ac-0990948a260d", "Aamir Qadir", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "a35845bf-5004-47c0-a78f-cf0885c95f0b", "Ashraf Raghib Mustafa", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "a3b79fd5-4f6d-435b-92db-5ca2809c5c75", "Shaukat Shahan", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "b914ec7f-041d-4779-b985-2fd79a03237b", "Terry Strong", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "b9c465be-82a6-4bf6-bee7-c44055a7c64b", "Peder Valind", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "c90c8b30-19cd-4c87-a185-f40d235243e0", "M Sofranov", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "ca967a22-8b3a-406a-b7d9-788fb9f56d01", "Jeff Baker", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "e324d6f5-add5-42c2-9e6a-265d64875b0c", "Naadim Wahab", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "ea3565ee-575c-4cd1-aee9-7995324b8ab7", "Amaan Zaki", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "d376b9af-677f-40bf-a8bd-4483e90d9e92", "Hektor Berggren", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_mancala.entity", "8bf35f41-a9ec-4758-9513-8074d07b0fb5", "Lars Christiansson", TargetDecision::Decline},

// scene_flamingo_mild_pinochle.entity
{"assembly:/_pro/scenes/missions/miami/scene_flamingo_mild_pinochle.entity", "1c106c55-6bb8-4b39-91e1-e974fda2b90b", "Jay Smart, cameraman", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/miami/scene_flamingo_mild_pinochle.entity", "4dac36ea-0df5-4eee-b345-f18bde88cad6", "Alex Wiesenhauer, Kronstadt mechanic (Miami)", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/miami/scene_flamingo_mild_pinochle.entity", "6a1d5a96-66d5-424e-9a94-cdada18d326a", "Markus Blekinson", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/miami/scene_flamingo_mild_pinochle.entity", "85f6ec10-9bb0-4fd8-952c-d19487ca2d48", "Lindsey La Coeur, reporter", TargetDecision::Prefer},

// scene_peacock_mild_craps.entity
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "25c6dda5-b907-4486-9f4e-90da839718ca", "Eugene Marleau, lazy waiter", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "6483f35c-2fdf-45a0-9c7d-c0379383131f", "Leopold Georges, bartender", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "791103da-5886-4bd4-8ffb-696be9dd45b3", "Arnou Camus, stage crew", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "95fdddcb-34db-4fb1-9973-ce014954db06", "Christophe Mothe, guard", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "97d02236-39ef-4a0c-90c6-cff13fb46766", "Germain Marleau, event crew", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "9f7cd379-8321-440c-b166-7b6746695e91", "Scoville Marier, stylist", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "a245262c-3e66-4477-b334-0f693ed5acb7", "Stephane Lafreniere, waiter", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "b3050a5f-77e7-4deb-8a8a-09f39bfaf4af", "Leopold Beaudoin, guest", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "b3d3d11c-989d-414c-86a6-700fff65b536", "Faustin D'Aoust", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "c6b70e77-8b10-48e1-867a-f69a700fd5d2", "Nathalie Bourque, guest", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "c72e112c-7073-4e7b-9f9f-93dc17e9c5a0", "Claire Swanson, model", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "c9ba330a-9c8d-40e1-9fbc-551fd46bae2d", "Chapin Leroy, stylist", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "cd7bd6b0-2d78-43af-a759-9420d921aeca", "Courtland Pelchat, guard", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "d5220463-43ca-4d48-a5b5-3b4825713bda", "Bertrand Poussard", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "ffa05f01-d6f4-4578-864d-54c09abe40e0", "Jeremy Huxley, rookie guard", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "27d8d6d2-245d-4a90-9c97-f5388c82dcea", "Alan Veselovski", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "2eb4515a-68ff-43b8-abc8-1c6b4304bd22", "Dexter Cantin", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "5b7b00b7-3243-4033-b5f4-4616794e64db", "Jean-Luc Salois", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "ea6513f6-58de-4cde-b004-f4b151d4fa8b", "Lana Caprice", TargetDecision::Decline},

// scene_rocky_mild_poker.entity
{"assembly:/_pro/scenes/missions/rocky/scene_rocky_mild_poker.entity", "10646643-e9ac-46b3-af0c-b54df7e9a2b4", "Rahul Patil", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/rocky/scene_rocky_mild_poker.entity", "176723fd-85d8-466e-b35f-2f045d69eef9", "Manindra Subramanian, local (Ambrose)", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/rocky/scene_rocky_mild_poker.entity", "7651787d-c0a1-4582-96b7-cf7c1f26bea5", "Nianzu Chen", TargetDecision::Prefer},

// scene_skunk_mild_solitaire.entity
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "3b58ba90-ed18-4138-86af-b111c9e0b88f", "Petra Vue", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "3d3ab3c8-687b-4e42-8527-14e1bbb9b881", "Sebastian Skinner", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "53c1bee8-289a-498b-8b09-1167a981fd5c", "Jose Alvarez, exterminator", TargetDecision::Prefer}, // paces 7 m: the user's pick
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "55d381d5-deff-4423-93bf-9c2e0a2946a0", "Valentine Creech, construction worker", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "56b016aa-c8e6-4301-9c12-aa4a1121225d", "Lon Monroe, garbage man", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "61385660-3dc2-4560-a62a-5212e0560b18", "Penelope Troutt, BBQ guest", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "7271eae1-6bdd-4936-b763-b2390fb07fe7", "Susan Wilson, BBQ host", TargetDecision::Prefer, NotIn("serial_killer")}, // it deletes the walk to 47
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "77c78674-d54b-4c77-ad84-3454ba6fad9e", "Brad Eastman", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "88e277b3-9bf8-4032-9985-113dec131436", "Hollis Mack, undercover garbage man", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "a3e5c2f6-3d0e-468f-b9c6-529c726d6bf8", "Gayle Pooley, gardener", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "b89e5053-5bc1-4b6b-ab76-5c37f2994138", "Joseph Brinson, construction worker", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "ce496422-f567-4a62-b2b0-d803ee249de4", "Sergio Simonds, garbage man", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "f162d97b-fce4-4b4e-a8bd-ee92583f5300", "Alfred Troutt, BBQ guest", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "f8dc2a26-342e-471f-a683-f36b43485f23", "Daren Swart, deputy", TargetDecision::Prefer},

// scene_magpie_mild_whist.entity
{"assembly:/_pro/scenes/missions/theark/scene_magpie_mild_whist.entity", "019c9b08-11d6-42ff-a427-f0a9ee4cdda6", "Kyle Mclaughlin, guest (Sgail, The Wizard)", TargetDecision::Prefer}, // only seen in the_wizard
{"assembly:/_pro/scenes/missions/theark/scene_magpie_mild_whist.entity", "7e76ec25-d2b1-4c9e-a366-5200bd51e8c1", "Michelle Price, custodian (Sgail)", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/theark/scene_magpie_mild_whist.entity", "558ee5ef-e82c-4f4f-a0d8-56522b4a6d4f", "Charlie Parsons", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/theark/scene_magpie_mild_whist.entity", "d80d1187-66c7-4154-a00b-cd5c06b70753", "Philip La Verne", TargetDecision::Decline},

// scene_wet_mild_mahjong.entity
{"assembly:/_pro/scenes/missions/wet/scene_wet_mild_mahjong.entity", "18324739-f01e-47f4-8c8b-c7f880805491", "Meifeng Zhao, local", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/wet/scene_wet_mild_mahjong.entity", "415319ba-b510-49e4-9bcc-be6d678afe7f", "Donnie Demiraca, dumpling cook", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/wet/scene_wet_mild_mahjong.entity", "4569e046-2d9f-4a52-b3fd-6bc0c847a4e5", "Longwei Feng", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/wet/scene_wet_mild_mahjong.entity", "81bb6bd5-f4a2-4bb1-a91c-a6a950be16f5", "Huiqing Zhu, local", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/wet/scene_wet_mild_mahjong.entity", "fc776f90-eda8-4aaf-83d9-bb069c3827ab", "Jinhai Zhao, local", TargetDecision::Prefer},
{"assembly:/_pro/scenes/missions/wet/scene_wet_mild_mahjong.entity", "d8ad6ddd-f089-4111-bbf2-731261d8404b", "Harald Newcombe", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/wet/scene_wet_mild_mahjong.entity", "217a9e73-a016-4c92-abad-4ecef5c0abd5", "Jefferey Malloy", TargetDecision::Decline},
{"assembly:/_pro/scenes/missions/wet/scene_wet_mild_mahjong.entity", "95d06826-8e8e-43c2-9949-8affb95a89f8", "Valentine Bloomer", TargetDecision::Decline},
