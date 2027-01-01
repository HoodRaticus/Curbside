/* Store cars are the standard version of the model (HoodRaticus, 29 December 2026).
 *
 * We only ask the game for a model. The game picks the version itself the first time the car is
 * out, and that can be a special one, like a police car with graffiti. So the first time a car
 * we sold is out of the garage, it gets the factory version. It happens before a used car is worn down (used.h).
 *
 * The game does not always keep that: a Sultan was a rally car again the second time it was called
 * (HoodRaticus, 30 December 2026). So we remember the parts it had as the factory version and look again:
 * - it comes back out of the garage with the same parts: the game kept them, and we are done
 * - it comes back with other parts: the game made it anew, so it is set again
 *   Some models lose a part or two each time they come out (V-STR, Sojourn: always the same one). Setting those again
 *   and again is pointless, so once that is seen we are done with the car
 * - its parts change while it is out: that was the player, and we leave the car alone for good
 *
 * A car in a garage has a body only while the player is there. It is tried there first, so the special one is hardly seen.
 * If that doesn't work, or the game forgets it, all of the above still happens once the car is out.
 *
 * How to do this, and the first 76 rows, come from Vice All You Can Buy (GPL-3.0-or-later). The other rows are plain
 * versions picked by src/recorder/standard_versions.py, with part names from Kerosene (MIT). The phone script keeps
 * which cars are still waiting inside the story save. Included by plugin.c after world.h.
 */
#define PARTS_ON     0xA94B764BC661FD57ull /* VEHICLE::_GET_MOD_ITEMS_ON_VEHICLE */
#define VERSIONS_FOR 0xC16C62D9131B10A7ull /* VEHICLE::_GET_POSSIBLE_PRESETS_FOR_VEHICLE */
#define SET_VERSION  0x6641A3E95C5A9BCFull /* VEHICLE::_APPLY_VEHICLE_PRESET_BY_HASH */

enum { MOST_PARTS = 512, MOST_WAITING = 32, LOOK_TRIES = 10 };
#define LOOK_WAIT 1.0 /* seconds */

/* model, its factory (or plain, see below) version, and a fingerprint of the parts that version has */
static const struct { uint32_t id, version; uint64_t parts; } STANDARD[] = {
    {0x318d0040u, 0x4c3af444u, 0x11c317cd037423e4ull}, /* primo */
    {0x9f3dee85u, 0x050a92b4u, 0x97cb4b3fbc8e50e5ull}, /* futo */
    {0x207709b7u, 0xf51b5067u, 0xe26c04dcbf2724e8ull}, /* sultan */
    {0x70b62180u, 0x2d3ac520u, 0xb11a3a9af7f24431ull}, /* cypher */
    {0xe7812671u, 0xdf17b9e4u, 0x873b2e9af04b67edull}, /* sentinelclassic2 */
    {0xaf9d338fu, 0x3a6350eeu, 0x42d8d46d5fe52f3eull}, /* reblagts */
    {0x6f41c811u, 0x931d854cu, 0x90aa44feb22b8f61ull}, /* zion2 */
    {0x2c9fe006u, 0x23c13e99u, 0xf1239b98ff16fa17ull}, /* comet7 */
    {0xfd5f2fcbu, 0xe801baefu, 0x278e811c45a67fe8ull}, /* growler */
    {0x66a60ae5u, 0x53f3e3cdu, 0x1ee7d2b730a22630ull}, /* banshee */
    {0x7632b9c2u, 0x749ec1dau, 0x5e05fa194bbabf51ull}, /* buffalo */
    {0x893f984bu, 0xa56f3dafu, 0xdeac7cc6797caec6ull}, /* dominator */
    {0x85d66b73u, 0x6d2bbc93u, 0x2b066f7ad30d62c8ull}, /* schafter3 */
    {0x025f4e84u, 0xba1bf8c9u, 0x1cfd926b7d4b9bc5ull}, /* drafter */
    {0x5d8d764du, 0x112c0a29u, 0x7fe796a538c0f265ull}, /* tailgater2 */
    {0x51957fdfu, 0x5b03e578u, 0xdcbc9cf1f2e3fcdfull}, /* astron */
    {0xd496e859u, 0xa67cc151u, 0xd794e3156acbcbbaull}, /* neon */
    {0xb96caceau, 0xd2ac1e87u, 0xe4bb0637effc6430ull}, /* paragon */
    {0xeef17f72u, 0xd02aa729u, 0xe1b23d2d91b1acd5ull}, /* carbonizzare */
    {0x30261540u, 0x16e031c4u, 0x9e5ab176fa490a53ull}, /* tempesta */
    {0x92ed7092u, 0xd2f779f4u, 0x57ee0ed2cca5de1full}, /* emerus */
    {0xcac34113u, 0x4492c785u, 0x658839c0e2a2e664ull}, /* asterope2 */
    {0x866fc728u, 0xc7b88f23u, 0x82d29139c7df9e76ull}, /* impaler5 */
    {0xa4dbfa98u, 0x9f560850u, 0x0d46707034881f3cull}, /* minivan */
    {0x417b2ee2u, 0xacb0caacu, 0x5dfe00147f5aca07ull}, /* ruiner */
    {0x91bd3041u, 0x5d2358c8u, 0xf786204715227174ull}, /* penumbra */
    {0xd29f94cdu, 0xf320acbau, 0x7f31c455c7c64ff4ull}, /* bison */
    {0xb11851f8u, 0xb65e0be5u, 0xc391d8a995a577acull}, /* granger */
    {0x8e8123fau, 0x6d2a3a42u, 0x2abf21aa130d7437ull}, /* fr36 */
    {0xf0ed4bfcu, 0x3d34e686u, 0x0430893e80d290fcull}, /* sugoi */
    {0xff93b502u, 0xb60d5265u, 0x88f7794fcd583a20ull}, /* tulip */
    {0x6f433a91u, 0x5d7f7774u, 0x0eefc1f9cfdcf480ull}, /* phoenix */
    {0xff4fb00au, 0x2123e17bu, 0xb016a33718ef17dbull}, /* vamos */
    {0x09f8d750u, 0x908ba1fdu, 0xf1b52aec37e9744dull}, /* hermes */
    {0x38b94886u, 0xa8aea859u, 0x6808d6166b9a4c16ull}, /* coquette */
    {0x981cf7eau, 0x3c665714u, 0x94ed3f0861cf06cdull}, /* gauntlet4 */
    {0x0d9c71b0u, 0x0a85b9a4u, 0x31b59e874b96cb2cull}, /* vstr */
    {0x2c4d4706u, 0xbd5ad269u, 0x30ee4d2912b83081ull}, /* vigero3 */
    {0x35aa3a7cu, 0xf3f0b96eu, 0x62b3ca6573d18a17ull}, /* coquette2 */
    {0xbb488490u, 0xe9cd46d0u, 0xdee5ba53d7326a21ull}, /* sanchez */
    {0x00a63ca2u, 0x87f99462u, 0x38120a6ef372cc6aull}, /* manchez */
    {0xed00efbau, 0x73a17abcu, 0xcc83989887ef3177ull}, /* cliffhanger */
    {0x0569912bu, 0xdb6b21e9u, 0xb869fdf698362106ull}, /* esskey */
    {0xfb64cd11u, 0xe9eded1bu, 0x509c6f448415b2e0ull}, /* double */
    {0x228f88c8u, 0xa84a34fbu, 0x1cf748c33b314a9dull}, /* fcr */
    {0xa0abd19cu, 0x997fa260u, 0x71ed635d3dc226cbull}, /* carbonrs */
    {0xf44e8ee3u, 0x6c167d11u, 0xf496cff0bd77aa76ull}, /* avarus */
    {0x4aa25307u, 0x7ed69b7fu, 0xcbf4250f92708a46ull}, /* zombieb */
    {0xe41b75b3u, 0xaf55545fu, 0xe6ef05548fabda36ull}, /* italirsx */
    {0x5bab7d3fu, 0x769f351eu, 0x7851b0a0e6a28ea9ull}, /* windsor2 */
    {0x689e38fbu, 0x155d71e1u, 0x9c0121e53d52bc5aull}, /* baller2 */
    {0xbcacc6fbu, 0x187d9459u, 0xef258d4eeb492466ull}, /* landstalker2 */
    {0x332ff6e4u, 0x93ac190bu, 0x74f1e8cfc41ee569ull}, /* aleutian */
    {0x667e1ad0u, 0xd8fbb21au, 0xf0683870e63967c1ull}, /* cavalcade3 */
    {0x3262a68du, 0xff1e623bu, 0x88ec96d31ca896aaull}, /* baller8 */
    {0xf578f9d4u, 0x25520c8fu, 0x67bf14f66d967bb9ull}, /* dubsta */
    {0x5f9464cau, 0x7acf4d35u, 0x39aa90d553dc21b9ull}, /* jubilee */
    {0xaa3b9841u, 0x37f1fc00u, 0x3f1db8cf94597b00ull}, /* emperor */
    {0xc806c320u, 0xf469668du, 0x6cb0d3f8905c18eeull}, /* stanier */
    {0x29b6c8bcu, 0x9dbc138du, 0x1c2ba10de85b163full}, /* intruder */
    {0x7a64f672u, 0x2159fa61u, 0x79fc6c34dc4cbc5cull}, /* youga2 */
    {0x6cce2d16u, 0x642c9039u, 0xdd4b9ded9478405full}, /* dorado */
    {0x99d65c7au, 0x9155623au, 0x5cd39ed96d68c31full}, /* mesa */
    {0x42a39b7au, 0x9d117893u, 0x4ba9920677cc5183ull}, /* vivanite */
    {0xb53451e9u, 0xea14beb4u, 0x4d4e649eb792912aull}, /* bobcatxl */
    {0x57884951u, 0x47560a33u, 0x1070773a16557bbbull}, /* rebel */
    {0x8a88cb61u, 0x5bef8764u, 0x66d5dbac163c0337ull}, /* riata */
    {0xe7f24dfcu, 0x0919d6aeu, 0x865c1ed17fc3a9d1ull}, /* coquette4 */
    {0x3d3fa7d9u, 0x8f53ca20u, 0x1ee318eaf515bcefull}, /* picador */
    {0xf58270e3u, 0x15a37956u, 0xdf80b1b3095727ecull}, /* buccaneer */
    {0x7a0c9e46u, 0x100e3fb0u, 0x501e1e8770c0d13dull}, /* chino */
    {0xca1cb05du, 0x0ee0d406u, 0xacf6b7ef67134a8cull}, /* hustler */
    {0xdeb9baa9u, 0x74282f87u, 0x1a1bb661db8e2cd9ull}, /* infernus2 */
    {0x7a068821u, 0x83f18ce9u, 0x6e99d897c8b981ebull}, /* furia */
    {0xea61b00bu, 0x76aba5aau, 0xa642ff3cdcae0f1full}, /* zorrusso */
    {0x31cd4fafu, 0xfe87bf74u, 0xc521a8346dcad97dull}, /* thrax */
    /* From here on: a plain version, picked by src/recorder/standard_versions.py. Not proven to be the factory one. */
    {0x850eb5a6u, 0x79788cb0u, 0xced4e65c3d45f02dull}, /* grouse */
    {0xe74ad09bu, 0x6fe8028eu, 0x23c13f9e55351127ull}, /* manana */
    {0x65c5392bu, 0x0e61f651u, 0xf40428e0fb9f81b8ull}, /* arcturus */
    {0x0f4f6452u, 0x70304654u, 0x85170938e5b0334aull}, /* feroci */
    {0xcda6a1a1u, 0x6b535917u, 0x53ff9cc25691c42bull}, /* burrito */
    {0x451f9125u, 0x3cb74021u, 0xcbaa79e7899ea17aull}, /* impaler6 */
    {0x616aad01u, 0xb8e39868u, 0x8c11bdb8b400458bull}, /* blista2 */
    {0x9b4bfea3u, 0x6422042fu, 0x473185fc94d390f3ull}, /* trotter */
    {0x4f026032u, 0x25a7347au, 0x2720620e84b49a68ull}, /* moocher */
    {0xa710eae3u, 0xc878cebau, 0xcb39c14971963fb6ull}, /* journey */
    {0x3eeb5437u, 0xdb65396bu, 0x1c301ed419c7680dull}, /* walton */
    {0x1339d759u, 0x15d40ed3u, 0x0d20bd659225b6a6ull}, /* yougaxl */
    {0x14e2857bu, 0xe5e4f6a1u, 0x16c892d2a17a4725ull}, /* willard */
    {0x542676c6u, 0xd1cf3506u, 0xe662250a769dcf45ull}, /* lasso */
    {0xa4c91100u, 0xbcebb544u, 0xe34f2d2698f83d1full}, /* woodland */
    {0x2d22fa8du, 0xa6c9ac62u, 0xaaef13c2491214c9ull}, /* bison900 */
    {0xfc30a2a8u, 0x463ffad6u, 0xb2a180f9b3983eefull}, /* stanierg2 */
    {0xd44cf553u, 0xd44e0594u, 0xa562f327d2634fd4ull}, /* rancher */
    {0x99ba31c6u, 0xf7c9e1b4u, 0x324adc4b91164194ull}, /* rumpo */
    {0xcc038c12u, 0xcbcb7771u, 0x2a25b319faeaeb25ull}, /* crawler */
    {0x772f2378u, 0x3a2cf591u, 0x3de12ef6e4386193ull}, /* speedo */
    {0x08e9d604u, 0x80099bfau, 0x86169ccf6da2ea8cull}, /* verus */
    {0xd5f56270u, 0x38c9f240u, 0x12ddb777408fd39eull}, /* ganado */
    {0x34f0c579u, 0x5cb9c56bu, 0x29e570fe9f78cc83ull}, /* bogan */
    {0x3a96d083u, 0x64e29d73u, 0x049aabb452ff15acull}, /* penumbraff */
    {0x5c6db91fu, 0x7d43ec27u, 0x20f0d75042729952ull}, /* bfinjection4 */
    {0xb355e4a7u, 0x49bcf232u, 0xd8193f982afe2c7bull}, /* hellion */
    {0xce469824u, 0x97c89dd5u, 0xd0faea292b93e1c7ull}, /* bandito */
    {0x98653eb9u, 0x7c21f33du, 0x3a5cdedbdae2db7cull}, /* parkland */
    {0x8f56a9b6u, 0xbfba39b4u, 0x7a00fa31a5fc8183ull}, /* bison4 */
    {0x8b205d2bu, 0xfd454db7u, 0x77fc97978dc4d900ull}, /* blast */
    {0x69f6929eu, 0xf8931f97u, 0xf6721d71f65345b3ull}, /* tulip2 */
    {0x3fb92c59u, 0x2829477eu, 0xb7e5b301e0182106ull}, /* reclaimerclassic */
    {0x07935274u, 0x455b75ffu, 0xd0e4912adfb27aa3ull}, /* yosemite */
    {0x1c50690bu, 0xb35444e1u, 0x5e87ff342b96e5b2ull}, /* greta */
    {0x0e4b5625u, 0xfc8a600cu, 0x2a0638b208503dd9ull}, /* outlaw */
    {0x87a27c3bu, 0x906d4d64u, 0x4cb160ff0ef41230ull}, /* chavosxs */
    {0x2ce8c1e0u, 0xbd6f6fbbu, 0x9dadfdab9fdde19full}, /* meritlx */
    {0x8c1c772fu, 0xb6173b4du, 0xca9604124bb8c9a8ull}, /* dominatorbuggy */
    {0x294d2b94u, 0x29d64f03u, 0xeebd6db0b6e14db3ull}, /* allander */
    {0x57f26216u, 0xfc1efac3u, 0x86922efed84ab840ull}, /* lowline */
    {0x55ca9055u, 0x29f99864u, 0x6107600e08fd7076ull}, /* pmp700 */
    {0x12b0604au, 0x6798473au, 0x070ff8ded6453eb3ull}, /* wymankitcar */
    {0xa6818353u, 0x999f5cadu, 0x5695e73371e5ef17ull}, /* buffalo6 */
    {0x3fd018f2u, 0x362848b6u, 0x8aa9edfaf8fdcba9ull}, /* stallion */
    {0x83e6fb1eu, 0x608a8558u, 0x3703d5f1cfe5c6f6ull}, /* akane */
    {0x05c8a166u, 0x94c39463u, 0xbdcf324014b3ddb2ull}, /* shifter */
    {0x65132744u, 0x16ee16a7u, 0x456eb43de8911ab4ull}, /* slamvan */
    {0xfb7f4f4bu, 0xe93cad06u, 0xafef5c1debf73213ull}, /* gresleyxt */
    {0x381809f8u, 0x9a13a5c5u, 0x8790259bf50028b6ull}, /* stanier55 */
    {0x30291860u, 0xbf6a114bu, 0xab8a55ad36a730a0ull}, /* spritz */
    {0xe8162fa5u, 0x7e01062au, 0xb234426b0e6b80bdull}, /* bison1800 */
    {0x89d63c9bu, 0x730a7e6cu, 0x4badc813ddb9458cull}, /* dominator7 */
    {0xf522d8d0u, 0x678fb523u, 0x5a6e042b5f965f39ull}, /* montagne */
    {0x742044f6u, 0x9d489854u, 0x5a9e5cced5602875ull}, /* declasse500 */
    {0x4135760fu, 0x5b161c43u, 0xde40071ef96daa2full}, /* deviant */
    {0xf856efdbu, 0xb751a178u, 0x466dfb7ea69a3c88ull}, /* elegy */
    {0xb5434732u, 0xf1c5ebdfu, 0x407d3232e4ed3286ull}, /* montagnepu */
    {0xa2e8ff9eu, 0x17f1455eu, 0x62e888e31367c95cull}, /* patriot3 */
    {0xb3b4bc71u, 0x8ae533b1u, 0x3bc4c440f6c83741ull}, /* yosemite1500 */
    {0x89218095u, 0x540db88bu, 0x9784f6293ba05499ull}, /* riataclassic */
    {0x25ac4b59u, 0xfa829cb0u, 0xb121304e068938d8ull}, /* reclaimer */
    {0xc79273dfu, 0xbbe27c08u, 0x18686303a9e062dcull}, /* contender */
    {0x3e9b1465u, 0x6ac9ebe6u, 0x95c026e25abd955bull}, /* montagnexl */
    {0xe373055eu, 0x27d77584u, 0x5ee6141f174e2942ull}, /* dominatorclassic */
    {0x0cfea779u, 0xed70c929u, 0x5e84ba7722f1bbbaull}, /* dominator9 */
    {0x190a0949u, 0x57cc4328u, 0x777e88b013653383ull}, /* bison3800 */
    {0xbb31b336u, 0x77da0b04u, 0xc584917fc6058e42ull}, /* sandkingxt */
    {0xb52a3f73u, 0x2f226172u, 0xb1ba69558e81db6cull}, /* transgressor */
    {0x308367b5u, 0xc801ff5cu, 0xa1c747ebc550f8fbull}, /* schafters */
    {0xef4e56bdu, 0x21f6d730u, 0x349a44defefeb8e1ull}, /* sandking_4dr */
    {0x5323c3a3u, 0x7cbe5c52u, 0x80f51d1ff9f9d941ull}, /* vectre */
    {0x91cbddaau, 0xf517db53u, 0x8738a379991bbc57ull}, /* granger3600lx */
    {0xbaa20821u, 0x374f3ac3u, 0x47500bb6772b80deull}, /* schutzen */
    {0xb4421473u, 0x647d2e09u, 0xb3763e8d29e79226ull}, /* xls */
    {0x53700765u, 0xd14db8c0u, 0x01d1b04b9a4e635bull}, /* kamacho */
    {0x9414ceb9u, 0x1af8e89au, 0xf625f468eecc96a8ull}, /* caracara4x4 */
    {0xb1377cd4u, 0x11c716a1u, 0x7d13c1e63ee1c468ull}, /* gauntlet5 */
    {0x82b26445u, 0xd3b1b1d9u, 0xace7fb4d711af383ull}, /* animus */
    {0xfa83b7dau, 0xa0bf80adu, 0xa532158f2bc9487full}, /* devanity */
    {0xcb65c5c9u, 0x318f45a1u, 0xde739992fa6c2a5eull}, /* swamp */
    {0x94b0054au, 0x40d6ac19u, 0xaaaf79b71a23eb80ull}, /* raiden */
    {0x29975587u, 0x1e314504u, 0x385088c8d679e866ull}, /* cometretro */
    {0xa2b0b1d7u, 0x06ee3fa1u, 0xd91a358c2819bf97ull}, /* jugular */
    {0xdd757aa7u, 0xf4f4e006u, 0xfb20c8221953b545ull}, /* wastelander */
    {0x75c79da4u, 0x9ca51c55u, 0x36d8eeb32461d15full}, /* sungrazer */
    {0x383e3797u, 0x6ab46da5u, 0xf55ae1a8cbe13e34ull}, /* toros */
    {0xe318f7dfu, 0x250c99cdu, 0x8185cb5113d02247ull}, /* cheetah2 */
    {0x629d02ccu, 0x3f8d1483u, 0x3de507c5110db2c7ull}, /* mambagt */
    {0x0d49a96au, 0x1f00fa3eu, 0x8bea140ae794ab26ull}, /* marshall */
    {0xfc4e8c1au, 0x2a259bc4u, 0xce3b74b42b380fccull}, /* vitello */
    {0xb4b2c12fu, 0x25bae6d2u, 0xae74c301ca92b36full}, /* alvinov1 */
    {0x0881c14eu, 0xe0c2b861u, 0x767d402c960af9dfull}, /* sfb1000 */
    {0x0846f0b1u, 0x6c5c8214u, 0xdfc642328f8e8048ull}, /* lectro */
    {0xf703a778u, 0x1a768284u, 0xd29c9e28fd032428ull}, /* sovereign107 */
    {0x77ff1497u, 0xaac944e7u, 0x6987f093593d635cull}, /* nightblade2 */
    {0x2fd02b02u, 0xeb21ffd1u, 0x7910c4f93156c161ull}, /* ragno */
    {0x9a481610u, 0xd5d18c8fu, 0x1ced5ceffb0d54c9ull}, /* nimbe */
    {0x1020a4ccu, 0xe649a389u, 0xc884f77541c69f12ull}, /* enduro */
    {0xeee54143u, 0x2357786eu, 0xe47a3a8c702b07baull}, /* aphid */
};

/* before: how many parts it had, once the version was set and until that is checked.
 * now: short form of the parts it had after that. 0: not set yet. away: it has been in the garage since. */
typedef struct { uint32_t a, b; int tries, before; uint64_t seen; uint32_t now; int away, again, no_shed, shed; } Waiting; /* no_shed: done with it inside the garage. shed: set there, and not out since */
static Waiting waiting_look[MOST_WAITING];
static int waiting_looks;
static double look_time;
/* The parts a car came back with, sorted, while it is set again: whose they are, and how many. */
static uint32_t back_parts[512], back_a, back_b;
static int back_n;
#define FEW_PARTS 3
static int look_turn;
static int shed_turn; /* one car in a garage each time: each look goes through all vehicles nearby */

static void send_standard(uint32_t a, uint32_t b, uint32_t now); /* now 0: done with this car */

static int look_waits(uint32_t a, uint32_t b)
{
    for (int i = 0; i < waiting_looks; i++) if (waiting_look[i].a == a && waiting_look[i].b == b) return i + 1;
    return 0;
}

static int standard_row(uint32_t id)
{
    for (size_t i = 0; i < COUNT(STANDARD); i++) if (STANDARD[i].id == id) return (int)i;
    return -1;
}

/* A used car can be a special edition (upgrades.h). Returns its row + 1, or 0. */
static int edition_of(uint32_t a, uint32_t b, uint32_t id)
{
    for (int i = 0; i < history_count; i++) {
        if (history[i].a != a || history[i].b != b) continue;
        int edition = used_car(history[i].day, history[i].slot).edition;
        return edition && EDITIONS[edition - 1].id == id ? edition : 0;
    }
    return 0;
}

/* Not the factory version yet, so it is too early for wear. */
static int look_first(uint32_t a, uint32_t b)
{
    int at = look_waits(a, b);
    return at && (!waiting_look[at - 1].now || waiting_look[at - 1].before);
}

static void drop_look(int i) { waiting_look[i] = waiting_look[--waiting_looks]; }

static void set_look(uint32_t a, uint32_t b, int on, uint32_t now)
{
    int at = look_waits(a, b);
    if (at && !on) drop_look(at - 1);
    if (at || !on || waiting_looks == MOST_WAITING) return;
    Waiting w = {a, b, 0, 0, 0, now, now != 0, 0, 0, 0}; /* told after a load: the game made all cars anew */
    waiting_look[waiting_looks++] = w;
}

/* A list the game makes for scripts: count at 8, size of an element at 0x10, elements at 0x28. */
static int car_list(uint64_t native, const Body *car, uint32_t out[MOST_PARTS])
{
    _Alignas(16) uint64_t list[2] = {0, 0};
    uint32_t head[10];
    vise_native_ctx_v1 c = {0};
    c.arg_count = 3;
    c.args[0] = car->handle[0];
    c.args[1] = car->handle[1];
    c.args[2] = address(list);
    if (!look_up(native, &c) || !safe_read(list[0], head, sizeof head)) return 0;
    if (head[2] > MOST_PARTS || head[4] < 4 || head[4] > 16) return 0;
    for (uint32_t i = 0; i < head[2]; i++)
        if (!safe_read(list[0] + 0x28 + (uint64_t)i * head[4], &out[i], 4)) return 0;
    return (int)head[2];
}

/* The same sum as in Vice All You Can Buy: sorted, each part once, without the trackers. */
static uint64_t fingerprint(uint32_t *parts, int n)
{
    uint64_t sum = 0xcbf29ce484222325ull;
    for (int i = 1; i < n; i++) {
        uint32_t part = parts[i];
        int k = i;
        for (; k && parts[k - 1] > part; k--) parts[k] = parts[k - 1];
        parts[k] = part;
    }
    for (int i = 0; i < n; i++) {
        uint32_t p = parts[i];
        if ((i && p == parts[i - 1]) || p == 0x8bc8be8du || p == 0x3a402c7eu || p == 0xbcd8a25fu || p == 0x6cfddd3eu) continue;
        sum = (sum ^ p) * 0x100000001b3ull;
    }
    return sum;
}

/* Did it come back as the standard version but for a few parts? Both lists sorted (fingerprint does that). */
static int nearly_same(const Waiting *w, const uint32_t *parts, int n)
{
    int i = 0, k = 0, other = 0;
    if (!back_n || back_a != w->a || back_b != w->b) return 0;
    while (i < n || k < back_n) {
        if (i < n && k < back_n && parts[i] == back_parts[k]) { i++; k++; continue; }
        if (k == back_n || (i < n && parts[i] < back_parts[k])) i++; else k++;
        other++;
    }
    return other <= FEW_PARTS;
}

static uint32_t short_sum(uint32_t *parts, int n)
{
    uint64_t sum = fingerprint(parts, n);
    uint32_t half_sum = (uint32_t)(sum ^ sum >> 32);
    return half_sum ? half_sum : 1;
}

static void log_look(vise_log_level_t level, uint32_t id, const char *what, int before, int now)
{
    Line l = {{0}, 0};
    const Price *car = price_of(id);
    add(&l, "STANDARD the ");
    add(&l, car ? car->name : "car");
    add(&l, " ");
    add(&l, what);
    add(&l, ". Parts: ");
    add_number(&l, before);
    add(&l, " before, ");
    add_number(&l, now);
    add(&l, " now");
    say(level, l.text);
}

/* To find out which part is missing from the table's version, or too many. */
static void log_parts(const uint32_t *parts, int n)
{
    for (int i = 0; i < n;) {
        Line l = {{0}, 0};
        add(&l, "PARTS");
        for (int k = 0; k < 20 && i < n; k++, i++) { add(&l, " "); add_hex(&l, parts[i]); }
        say(VISE_LOG_INFO, l.text);
    }
}

static int set_version(Waiting *w, const Body *car, uint32_t version, int parts)
{
    vise_native_ctx_v1 c = {0};
    c.arg_count = 3;
    c.args[0] = car->handle[0];
    c.args[1] = car->handle[1];
    c.args[2] = version;
    if (!look_up(SET_VERSION, &c)) return 0;
    w->before = parts;
    w->tries = w->away = 0;
    return 1;
}

/* It was set to the factory version before. Returns 1 when done with it. */
static int look_again(Waiting *w, uint32_t id, const Body *car, uint32_t version)
{
    static uint32_t parts[MOST_PARTS];
    int n = car_list(PARTS_ON, car, parts);
    if (!n) return 0;
    if (short_sum(parts, n) == w->now) {
        w->tries = 0;
        if (w->shed) { w->shed = w->away = 0; return 0; } /* its first time out: the game can still forget it after that */
        if (w->away) log_look(VISE_LOG_INFO, id, "is still the standard version", n, n);
        return w->away;
    }
    if (++w->tries < 3) return 0; /* parts can take a moment to arrive */
    if (!w->away) { log_look(VISE_LOG_INFO, id, "was changed by the player, so it is left alone", n, n); return 1; }
    log_look(VISE_LOG_INFO, id, "came back as another version, so it is set again", n, n);
    w->again = 1;
    w->shed = 0;
    for (int i = 0; i < n; i++) back_parts[i] = parts[i];
    back_n = n;
    back_a = w->a;
    back_b = w->b;
    return !set_version(w, car, version, n);
}

/* One look at a car that is out. Returns 1 when done with it. */
static int look_at(Waiting *w, uint32_t id, const Body *car)
{
    static uint32_t parts[MOST_PARTS], versions[MOST_PARTS];
    int offered = 0, last, row = standard_row(id), edition = edition_of(w->a, w->b, id);
    if (row < 0) { /* written down, so its row can be made */
        int has = car_list(PARTS_ON, car, parts), can = car_list(VERSIONS_FOR, car, versions);
        if ((!has || !can) && ++w->tries < LOOK_TRIES) return 0;
        log_look(VISE_LOG_INFO, id, "has no known standard version, so it stays as it came. Next: its versions, then its parts", can, has);
        log_parts(versions, can);
        log_parts(parts, has);
        return 1;
    }
    uint32_t version = edition ? EDITIONS[edition - 1].version : STANDARD[row].version;
    uint64_t its_parts = edition ? EDITIONS[edition - 1].parts : STANDARD[row].parts;
    if (w->now && !w->before) return look_again(w, id, car, version);
    last = ++w->tries >= LOOK_TRIES;
    int n = car_list(PARTS_ON, car, parts);
    int same = n && fingerprint(parts, n) == its_parts;
    if (w->before) {
        if (!same && !last) return 0; /* parts can take a moment to arrive */
        log_look(same ? VISE_LOG_INFO : VISE_LOG_WARN, id, same ? "is the standard version now" : "was set to the standard version, but its parts differ", w->before, n);
        if (!same && !w->again) log_parts(parts, n);
        if (!n) return 1;
        w->now = short_sum(parts, n);
        if (w->again && nearly_same(w, parts, n)) {
            log_look(VISE_LOG_INFO, id, "only loses a small part when it comes out, so it is done", w->before, n);
            return 1;
        }
        w->before = w->tries = 0;
        send_standard(w->a, w->b, w->now);
        return 0;
    }
    if (same) { log_look(VISE_LOG_INFO, id, "came as the standard version", n, n); return 1; }
    int choices = n ? car_list(VERSIONS_FOR, car, versions) : 0;
    if (!choices || failed) {
        if (last) log_look(VISE_LOG_ERROR, id, "could not be looked at, so it stays as it is", n, n);
        return last;
    }
    for (int i = 0; i < choices; i++) offered |= versions[i] == version;
    if (!offered) { log_look(VISE_LOG_ERROR, id, "has no standard version here, so it stays as it is", n, n); return 1; }
    if (edition) log_look(VISE_LOG_INFO, id, "was sold as a special edition, so it becomes that one", n, n);
    return !set_version(w, car, version, n);
}

/* Makes no game calls unless a car we sold has not been out yet. */
static void standard_tick(double dt)
{
    uint32_t inventory;
    look_time += dt;
    if (!waiting_looks || look_time < LOOK_WAIT || step != IDLE) return;
    look_time = 0;
    look_turn = !look_turn;
    int due = look_turn; /* a car that was set before is only looked at every other time */
    for (int i = 0; i < waiting_looks; i++) due |= !waiting_look[i].now || waiting_look[i].before;
    if (!due) return;
    failed = 0;
    if (open_inventory(&inventory) || !normal_inventory(inventory)) return;
    shed_turn = (shed_turn + 1) % waiting_looks;
    int shed = shed_turn;
    for (int i = 0; i < waiting_looks; i++) if (waiting_look[i].seen && !waiting_look[i].now) shed = i; /* finish that one first */
    for (int i = 0; i < waiting_looks; i++) {
        Waiting *w = &waiting_look[i];
        if (w->now && !w->before && !look_turn) continue;
        Guid guid = {{0x80000000u, 0, w->a, w->b}};
        Item item;
        Body car = {{0, 0}, 0, 0};
        failed = 0;
        int out = is_out(inventory, guid);
        if (!out && !failed && w->now) w->away = 1;
        int inside = !out && !failed && !w->now && !w->no_shed && (i == shed || w->before);
        if ((out || inside) && get_item(inventory, guid, &item) && !find_body(inventory, guid, &car)) return;
        if (!car.entity) {
            w->before = w->tries = 0; /* gone before it could be checked: next time */
            w->seen = 0;
            continue;
        }
        /* Seen twice, so the game has finished setting it up. */
        if (w->seen != car.entity) { w->seen = car.entity; continue; }
        if (look_at(w, item.id, &car)) {
            if (!out) { w->no_shed = 1; w->before = w->tries = 0; w->seen = 0; continue; } /* again once it is out */
            send_standard(w->a, w->b, 0);
            drop_look(i--);
        } else if (!out && w->now) {
            w->shed = 1;
        }
    }
}
