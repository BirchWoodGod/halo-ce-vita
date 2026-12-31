/*
NETWORK_SERVER_MANAGER.C

symbols in this file:
0011B5D0 0030:
	_countdown_timer_update (0000)
0011B600 0060:
	_countdown_timer_get_time_remaining (0000)
0011B660 0090:
	_countdown_timer_increment (0000)
0011B6F0 0090:
	_countdown_timer_decrement (0000)
0011B780 0040:
	_countdown_timer_set_time_remaining (0000)
0011B7C0 0070:
	_network_game_server_set_game_name (0000)
0011B830 0040:
	_network_game_server_get_game_name (0000)
0011B870 0040:
	_network_game_server_get_state (0000)
0011B8B0 0050:
	_network_game_server_open_game (0000)
0011B950 0060:
	_network_game_server_game_is_open (0000)
0011B9B0 0060:
	_network_game_server_game_is_valid (0000)
0011BA10 00d0:
	_network_game_server_send_player_quit_messages_ingame (0000)
0011BAE0 00e0:
	_network_game_server_start_network_game (0000)
0011BBC0 00a0:
	_network_game_server_switch_to_postgame (0000)
0011BC60 00f0:
	_network_game_server_graceful_shutdown (0000)
0011BD50 0060:
	_network_game_server_client_machine_is_joined_to_game (0000)
0011BDB0 0130:
	_network_game_server_accept_client_machine_into_game (0000)
0011BEE0 0040:
	_player_name_is_unique (0000)
0011BF20 0080:
	_get_unique_random_name (0000)
0011BFA0 0090:
	_get_unique_random_color (0000)
0011C030 0140:
	_network_game_server_add_player_to_game (0000)
0011C170 00e0:
	_network_game_server_remove_player_from_game (0000)
0011C250 00a0:
	_network_game_server_adjust_machine_settings (0000)
0011C2F0 0080:
	_network_game_server_all_machines_have_loaded (0000)
0011C370 00c0:
	_network_game_server_client_machine_game_loading_complete (0000)
0011C430 0030:
	_network_game_server_client_machine_is_precached (0000)
0011C460 0150:
	_network_game_server_handle_client_update_packet (0000)
0011C5B0 0050:
	_network_game_server_switch_machine_from_postgame_to_pregame (0000)
0011C600 01b0:
	_network_game_server_update_ticks (0000)
0011C7B0 0070:
	_network_game_server_queue_player_for_addition (0000)
0011C820 0070:
	_network_game_server_begin_game_start_countdown (0000)
0011C890 0080:
	_server_needs_more_teams (0000)
0011C910 0090:
	_server_has_a_player_on_each_machine (0000)
0011C9A0 0070:
	_server_has_enough_machines (0000)
0011CA10 0050:
	_server_ok_to_countdown (0000)
0011CA60 0040:
	_network_game_server_invalidate_network_machine (0000)
0011CAA0 00a0:
	_network_game_generate_join_game_token (0000)
0011CB40 0090:
	_network_game_server_get_client_machine (0000)
0011CBD0 0030:
	_network_game_server_get_connection (0000)
0011CC00 0020:
	_network_game_server_get_client_connection (0000)
0011CC20 0080:
	_network_game_server_get_machine_connection (0000)
0011CCA0 0050:
	_network_game_server_get_client_machine_at_index (0000)
0011CCF0 00d0:
	_network_game_server_get_client_machine_at_address (0000)
0011CDC0 0040:
	_network_game_server_get_game (0000)
0011CE90 0050:
	_network_game_server_game_can_start (0000)
0011CEE0 0060:
	_network_game_server_pause_countdown (0000)
0011CF40 0100:
	_network_game_server_change_map_name (0000)
0011D040 0090:
	_network_game_server_change_game_variant (0000)
0011D0D0 0170:
	_code_0011d0d0 (0000)
0011D240 00a0:
	_code_0011d240 (0000)
0011D2E0 00a0:
	_network_game_server_send_rejection_message (0000)
0011D380 0030:
	_network_game_server_reject_connection_game_is_full (0000)
0011D3B0 0050:
	_code_0011d3b0 (0000)
0011D400 0070:
	_code_0011d400 (0000)
0011D470 00d0:
	_code_0011d470 (0000)
0011D540 0030:
	_network_game_server_get_client_machine_count (0000)
0011D570 0100:
	_dump_network_game_data (0000)
0011D670 0130:
	_network_game_server_dump (0000)
0011D7A0 0140:
	_network_game_server_remove_client_machine_from_game (0000)
0011D8E0 0140:
	_network_game_server_remove_machine_from_game (0000)
0011DBF0 01e0:
	_network_game_server_update_countdown (0000)
0011DDD0 01d0:
	_code_0011ddd0 (0000)
0011DFA0 02b0:
	_code_0011dfa0 (0000)
0011E250 0120:
	_network_game_server_dispose (0000)
0011E370 0180:
	_network_game_server_idle (0000)
0011E4F0 0250:
	_network_game_server_reset_to_pregame (0000)
0011E740 0150:
	_network_game_server_create (0000)
00285104 001b:
	??_C@_0BL@DEKPBLAE@timer?9?$DOtime_remaining?5?$DO?$DN?50?$AA@ (0000)
00285120 0033:
	??_C@_0DD@CFCGIJJL@c?3?2halo?2SOURCE?2networking?2networ@ (0000)
00285154 0010:
	??_C@_0BA@LLGNDOEI@adjustment?5?$DO?$DN?50?$AA@ (0000)
00285164 0007:
	??_C@_06HJHJCKIO@server?$AA@ (0000)
0028516C 000d:
	??_C@_0N@JPPODHNK@opening?5game?$AA@ (0000)
0028517C 000d:
	??_C@_0N@DMKJHMIA@closing?5game?$AA@ (0000)
0028518C 0032:
	??_C@_0DC@GCAPAPEJ@?$CITRUE?5?$DN?$DN?5game_is_open?$CJ?5?$HM?$HM?5?$CIFALSE@ (0000)
002851C0 0034:
	??_C@_0DE@CFAOOLOB@?$CITRUE?5?$DN?$DN?5game_is_valid?$CJ?5?$HM?$HM?5?$CIFALS@ (0000)
002851F8 0086:
	??_C@_0IG@MNBBLADP@network_game_server_send_message@ (0000)
00285280 0024:
	??_C@_0CE@IKCKJLGP@sending?5quit?5out?5of?5game?0?5time?5?$DN@ (0000)
002852A4 0033:
	??_C@_0DD@OJCFEAMH@_network_game_server_state_ingam@ (0000)
002852D8 0043:
	??_C@_0ED@MDKIICLM@failed?5to?5signal?5client?5machines@ (0000)
0028531C 003d:
	??_C@_0DN@JMGGBBEG@signalling?5client?5machines?5to?5be@ (0000)
0028535C 003a:
	??_C@_0DK@JICNHAFB@failed?5to?5create?5a?5_message_type@ (0000)
00285398 003b:
	??_C@_0DL@ICMNGBFO@failed?5to?5signal?5all?5client?5mach@ (0000)
002853D4 002d:
	??_C@_0CN@DJJDFOFP@server?5sent?5message_game_over?5to@ (0000)
00285408 0045:
	??_C@_0EF@JHLALKAD@server?5going?5down?0?5but?5failed?5to@ (0000)
00285450 0040:
	??_C@_0EA@EJEKFFFL@server?5closing?5down?$DL?5all?5client?5@ (0000)
00285490 003d:
	??_C@_0DN@KLHIBLCI@failed?5to?5create?5a?5message_serve@ (0000)
002854D0 003e:
	??_C@_0DO@IAODKJJI@failed?5to?5create?5a?5message_serve@ (0000)
00285510 0008:
	??_C@_07MHDNFCJE@machine?$AA@ (0000)
00285518 006e:
	??_C@_0GO@BGKBFJIE@network_game_server_accept_clien@ (0000)
00285588 005b:
	??_C@_0FL@EIIOKBIG@network_game_add_machine?$CI?$CJ?5faile@ (0000)
002855E4 003b:
	??_C@_0DL@MGNGFOBG@server?5added?5machine?5?$EA?5?$CFs?5to?5the@ (0000)
00285620 004c:
	??_C@_0EM@PJMBGAIG@client?5machine?5tried?5to?5add?5a?5pl@ (0000)
00285670 004d:
	??_C@_0EN@DNDECHNF@network_game_add_player?$CI?$CJ?5failed@ (0000)
002856C0 0049:
	??_C@_0EJ@LCGCJMBE@server?5added?5player?5from?5machine@ (0000)
00285710 004f:
	??_C@_0EP@COKGKJNJ@client?5machine?5tried?5to?5remove?5a@ (0000)
00285760 0055:
	??_C@_0FF@BKKCLGKI@network_game_remove_player?$CI?$CJ?5fai@ (0000)
002857B8 004d:
	??_C@_0EN@LDDPDGNO@server?5removed?5player?5from?5machi@ (0000)
00285808 004d:
	??_C@_0EN@KMKKCDOM@client?5machine?5tried?5to?5update?5i@ (0000)
00285858 0056:
	??_C@_0FG@IPMBAPCA@network_game_update_machine?$CI?$CJ?5fa@ (0000)
002858B0 0024:
	??_C@_0CE@NCDPADPN@server?5updated?5machine?5?$CD?$CFd?5setti@ (0000)
002858D4 0029:
	??_C@_0CJ@ECFINOOJ@server?5?$CG?$CG?5machine?5?$CG?$CG?5machine_des@ (0000)
00285900 001b:
	??_C@_0BL@PFJPBEPF@local?5game?5data?5not?5loaded?$AA@ (0000)
0028591C 0026:
	??_C@_0CG@JHLMGKLE@all?5machines?5have?5successfully?5l@ (0000)
00285944 002f:
	??_C@_0CP@JBNFJJAE@still?5waiting?5on?5machine?5?$CD?$CFd?5to?5@ (0000)
00285978 0047:
	??_C@_0EH@NKIEAGCA@client?5update?5packet?5from?5machin@ (0000)
002859C0 0040:
	??_C@_0EA@BIPOHPNI@received?5an?5outdated?5client?5upda@ (0000)
00285A00 004b:
	??_C@_0EL@GBABNBCE@client?5machine?5?$CD?$CFd?5is?5out?5of?5syn@ (0000)
00285A4C 000f:
	??_C@_0P@OKCBNOPP@message_packet?$AA@ (0000)
00285A5C 0031:
	??_C@_0DB@OKJCLNBN@machine?5?$CD?$CFd?5has?5successfully?5swi@ (0000)
00285A90 0012:
	??_C@_0BC@HJLNGPOP@server?5?$CG?$CG?5machine?$AA@ (0000)
00285AA8 0085:
	??_C@_0IF@CCOGGKBF@network_game_server_send_player_@ (0000)
00285B30 002e:
	??_C@_0CO@BNMPLHFO@server?5failed?5to?5add?5a?5network?5p@ (0000)
00285B60 005d:
	??_C@_0FN@BDPHLOBF@server?5failed?5to?5send?5game?5updat@ (0000)
00285BC0 0011:
	??_C@_0BB@JLJAPHKN@server?5?$CG?$CG?5player?$AA@ (0000)
00285BD4 0024:
	??_C@_0CE@KMCEHK@server?5game?5start?5countdown?5star@ (0000)
00285BF8 000b:
	??_C@_0L@DEEHFDNB@join_token?$AA@ (0000)
00285C04 003c:
	??_C@_0DM@GFDOGMMN@client_machine?9?$DOmachine_index?$DMMA@ (0000)
00285C40 0019:
	??_C@_0BJ@PDBLHLMI@server?5?$CG?$CG?5client_machine?$AA@ (0000)
00285C5C 002c:
	??_C@_0CM@HFLLHELF@server?5?$CG?$CG?5network_machine_is_val@ (0000)
00285C88 0030:
	??_C@_0DA@BAJANDFN@server?5?$CG?$CG?5?$CIindex?$DMMAXIMUM_NETWORK@ (0000)
00285CB8 001b:
	??_C@_0BL@OEHAOKDP@no?5machine?5found?5?$EA?5ip?5?$CD?$CFlX?$AA@ (0000)
00285CD4 0026:
	??_C@_0CG@LADAADEM@server?9?$DOclient_machines?$FLi?$FN?4conne@ (0000)
00285CFC 0015:
	??_C@_0BF@BGCFGMDN@server?5?$CG?$CG?5ip_address?$AA@ (0000)
00285D18 0056:
	??_C@_0FG@ENHBPECG@network_game_server_change_map_n@ (0000)
00285D70 0034:
	??_C@_0DE@OPKCBBPP@server?9?$DOstate?5?$DN?$DN?5_network_game_s@ (0000)
00285DA4 0022:
	??_C@_0CC@DFOMMGAI@server?5?$CG?$CG?5map_name?5?$CG?$CG?5map_name?$FL0@ (0000)
00285DC8 005a:
	??_C@_0FK@HEDIBIPF@network_game_server_change_game_@ (0000)
00285E24 0012:
	??_C@_0BC@DLOLLBOD@server?5?$CG?$CG?5variant?$AA@ (0000)
00285E38 0047:
	??_C@_0EH@GICIMKGF@network_game_server_add_new_clie@ (0000)
00285E80 0051:
	??_C@_0FB@EIEHAMPG@failed?5to?5find?5an?5available?5mach@ (0000)
00285ED8 0067:
	??_C@_0GH@CKJGDANO@network_connection_get_address?$CI?$CJ@ (0000)
00285F40 0027:
	??_C@_0CH@GMPLHAIM@new?5remote?5connection?5accepted?5f@ (0000)
00285F68 0062:
	??_C@_0GC@GMAADHDI@remote?5system?5tried?5to?5join?5our?5@ (0000)
00285FCC 0019:
	??_C@_0BJ@BMKILIN@server?5?$CG?$CG?5new_connection?$AA@ (0000)
00285FE8 005d:
	??_C@_0FN@HKDNEOAD@network_game_server_handle_datag@ (0000)
00286048 0069:
	??_C@_0GJ@NFGOFIEO@failed?5to?5create?5a?5message_serve@ (0000)
002860B8 0041:
	??_C@_0EB@ILPMAAHI@error?5sending?5rejection?5message?5@ (0000)
002860FC 0038:
	??_C@_0DI@LLMEOPEK@endpoint?5?$CG?$CG?5?$CIreason?5?$DM?5NUMBER_OF_@ (0000)
00286134 0028:
	??_C@_0CI@NMINAOIB@client?5connection?5refused?$DL?5game?5@ (0000)
00286160 0061:
	??_C@_0GB@DCECGEGP@?$CBall_machines_have_precached?5?$HM?$HM?5@ (0000)
002861C4 003e:
	??_C@_0DO@MCCLFBCA@network?5game?5setup?5failed?$DL?5proba@ (0000)
00286204 0016:
	??_C@_0BG@OLFNBGNL@setting?5up?5a?5net?5game?$AA@ (0000)
0028621C 001c:
	??_C@_0BM@JFGLKNKN@?$CFsnumber_of_games_played?5?$CFd?$AA@ (0000)
00286238 001e:
	??_C@_0BO@JOAPPGLE@?$CFsnetwork_game_random_seed?5?$CFx?$AA@ (0000)
00286258 0018:
	??_C@_0BI@BAJBJCMP@?$CFs?7player_list_index?5?$CFx?$AA@ (0000)
00286270 0011:
	??_C@_0BB@EOOHLDJC@?$CFs?7team_index?5?$CFx?$AA@ (0000)
00286284 0017:
	??_C@_0BH@LNCHICCP@?$CFs?7controller_index?5?$CFx?$AA@ (0000)
0028629C 0014:
	??_C@_0BE@HLHKAFCI@?$CFs?7machine_index?5?$CFx?$AA@ (0000)
002862B0 000c:
	??_C@_0M@ONJMLKP@?$CFsplayer?5?$CFd?$AA@ (0000)
002862BC 0012:
	??_C@_0BC@MPDEELBJ@?$CFsplayer_count?5?$CFd?$AA@ (0000)
002862D0 0011:
	??_C@_0BB@NMBMNGAB@?7?$CFsmachine?5?$CFd?5?$CFx?$AA@ (0000)
002862E4 0013:
	??_C@_0BD@FGMHAHMN@?$CFsmachine_count?5?$CFd?$AA@ (0000)
002862F8 0014:
	??_C@_0BE@JAKJKGBL@?$CFsnetwork_game_data?$AA@ (0000)
0028630C 001e:
	??_C@_0BO@KBMOCMCI@?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CKEND?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$AA@ (0000)
0028632C 002c:
	??_C@_0CM@KBELBPJF@?7time_of_first_client_loading_co@ (0000)
00286358 001c:
	??_C@_0BM@EADPCOLB@?7time_of_last_keep_alive?5?$CFd?$AA@ (0000)
00286374 0017:
	??_C@_0BH@BNHPAHB@?7next_update_number?5?$CFd?$AA@ (0000)
0028638C 000b:
	??_C@_0L@EEANCMOB@?7?7flags?5?$CFx?$AA@ (0000)
00286398 0013:
	??_C@_0BD@JKAKGNJM@?7?7machine_index?5?$CFx?$AA@ (0000)
002863AC 0016:
	??_C@_0BG@PPFEBDPA@?7?7stall_start_time?5?$CFd?$AA@ (0000)
002863C4 002a:
	??_C@_0CK@BMPEFDDJ@?7?7last_received_update_sequence_@ (0000)
002863F0 0013:
	??_C@_0BD@NOBCPADN@?7?7connection?5?$CFx?5?$CFs?$AA@ (0000)
00286404 000b:
	??_C@_0L@NIBBMIDE@?7client?5?$CFd?$AA@ (0000)
00286410 0007:
	??_C@_06NEHEIOHK@?$CIdead?$CJ?$AA@ (0000)
00286418 0009:
	??_C@_08MGFPAODM@?$CIactive?$CJ?$AA@ (0000)
00286424 000e:
	??_C@_0O@EFMNOFHN@no?5connection?$AA@ (0000)
00286434 0011:
	??_C@_0BB@HDACINMK@client_machines?3?$AA@ (0000)
00286448 0002:
	??_C@_01GPOEFGEJ@?7?$AA@ (0000)
0028644C 000a:
	??_C@_09LHENMLPO@?7flags?5?$CFx?$AA@ (0000)
00286458 000a:
	??_C@_09JEKGPEEJ@?7state?5?$CFx?$AA@ (0000)
00286464 000f:
	??_C@_0P@IGEGAEKH@?7connection?5?$CFx?$AA@ (0000)
00286474 0020:
	??_C@_0CA@JIMNGMN@?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CKBEGIN?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$CK?$AA@ (0000)
00286494 002d:
	??_C@_0CN@BOOLPEKD@server?5failed?5to?5close?5a?5client?8@ (0000)
002864C8 005b:
	??_C@_0FL@JJMLLPJG@network_game_server_remove_clien@ (0000)
00286528 0080:
	??_C@_0IA@HCKJGBDF@network_game_server_remove_clien@ (0000)
002865A8 0013:
	??_C@_0BD@OGPILLHP@machine?5index?5?$DN?5?$CFx?$AA@ (0000)
002865BC 0021:
	??_C@_0CB@BNBDJEGI@machine?5name?5?$DN?5?$DMnot?5implemented?$DO@ (0000)
002865E0 0067:
	??_C@_0GH@MMONEEJC@attempted?5to?5remove?5an?5invalid?5m@ (0000)
00286648 0069:
	??_C@_0GJ@MMCLLNAF@network_game_server_remove_machi@ (0000)
002866B8 0057:
	??_C@_0FH@BABKECJC@network_game_remove_machine?$CI?$CJ?5fa@ (0000)
00286710 0054:
	??_C@_0FE@BFPCFLEJ@network_game_server_remove_machi@ (0000)
00286768 006f:
	??_C@_0GP@EIJIPAGB@network_game_server_remove_clien@ (0000)
002867D8 0051:
	??_C@_0FB@JOJEBAMD@network_game_server_remove_machi@ (0000)
0028682C 0008:
	??_C@_07DPHHBAJ@removed?$AA@ (0000)
00286834 003c:
	??_C@_0DM@CCJHIKEB@forcibly?5removing?5client?5system?5@ (0000)
00286870 000f:
	??_C@_0P@IOAOPNJI@?$DMunknown?5name?$DO?$AA@ (0000)
00286880 0010:
	??_C@_0BA@JMALINEK@culprit?5?$CB?$DN?5NONE?$AA@ (0000)
00286890 003e:
	??_C@_0DO@BHFBBCGG@server?5?$CG?$CG?5server?9?$DOstate?5?$DN?$DN?5_netw@ (0000)
002868D0 002a:
	??_C@_0CK@CDKFKGHB@failed?5to?5remove?5client?5machine?5@ (0000)
002868FC 0021:
	??_C@_0CB@MJKIPMIF@client?5machine?5removed?5from?5game@ (0000)
00286920 0063:
	??_C@_0GD@ILCKCFLA@network_game_server_handle_clien@ (0000)
00286984 002d:
	??_C@_0CN@GAKEIIC@failed?5to?5remove?5client?5machine?5@ (0000)
002869B4 0024:
	??_C@_0CE@CPAGILJL@client?5machine?5?$CFx?5removed?5from?5g@ (0000)
002869D8 004b:
	??_C@_0EL@DJHOLFOA@forcibly?5removing?5client?5system?5@ (0000)
00286A28 0041:
	??_C@_0EB@FNLOGEMK@failed?5to?5send?5a?5message_server_@ (0000)
00286A6C 0030:
	??_C@_0DA@IPEDOIIA@network_game_server_start_networ@ (0000)
00286A9C 001f:
	??_C@_0BP@CKGEOJEP@booting?5dead?5client?5machine?5?$CFd?$AA@ (0000)
00286ABC 0018:
	??_C@_0BI@BNPOAEPH@network?5server?5disposed?$AA@ (0000)
00286AD4 0036:
	??_C@_0DG@DABJFLIB@network_game_server_memory_do_no@ (0000)
00286B10 0059:
	??_C@_0FJ@KJNIDGHK@network_game_server_handle_clien@ (0000)
00286B70 004b:
	??_C@_0EL@BMJJENN@failed?5to?5create?5a?5_message_type@ (0000)
00286BBC 0034:
	??_C@_0DE@CJDOLHKA@failed?5to?5notify?5all?5clients?5tha@ (0000)
00286BF0 002c:
	??_C@_0CM@DJIIBLPE@notified?5all?5clients?5that?5we?5are@ (0000)
00286C20 004c:
	??_C@_0EM@NAIJHAGO@failed?5to?5create?5a?5_message_type@ (0000)
00286C6C 001d:
	??_C@_0BN@CJOEAMG@the?5server?8s?5game?5is?5invalid?$AA@ (0000)
00286C8C 0021:
	??_C@_0CB@OBPDACNL@network_connection_idle?$CI?$CJ?5failed@ (0000)
00286CB0 0034:
	??_C@_0DE@MJEBDOOH@network_game_server_handle_publi@ (0000)
00286CE4 0034:
	??_C@_0DE@ECHDPAEM@network_game_server_handle_clien@ (0000)
00286D18 0015:
	??_C@_0BF@HDEDCFJD@unknown?5server?5state?$AA@ (0000)
00286D30 0030:
	??_C@_0DA@GGCMIGDD@failed?5to?5add?5new?5client?5connect@ (0000)
00286D60 0035:
	??_C@_0DF@CAHJJMAP@new?5client?5connected?5from?5ip?5?$CFs?5@ (0000)
00286D98 003a:
	??_C@_0DK@OICDNHOL@failed?5to?5signal?5all?5client?5mach@ (0000)
00286DD8 0050:
	??_C@_0FA@CGIOIDCF@the?5playlist?5has?5ended?5?9?5server?5@ (0000)
00286E28 002b:
	??_C@_0CL@GEFANPJI@the?5playlist?5has?5ended?5?9?5server?5@ (0000)
00286E54 001c:
	??_C@_0BM@DEOHMBDO@server?5resetting?5to?5pregame?$AA@ (0000)
00286E70 0027:
	??_C@_0CH@LGNFBGFC@failed?5to?5create?5the?5server?5conn@ (0000)
00286E98 002d:
	??_C@_0CN@LEAKMMND@failed?5to?5initialize?5server?5preg@ (0000)
00286EC8 0037:
	??_C@_0DH@KNNCDAKL@?$CBnetwork_game_server_memory_do_n@ (0000)
00456CF4 0008:
	_network_game_server_memory_do_not_use_directly_in_use (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "bungie_net/common/message_header.h"
#include "bungie_net/network/transport.h"
#include "bungie_net/network/transport_address_constants.h"
#include "bungie_net/network/transport_endpoint_winsock.h"
#include "cseries/cseries_windows.h"
#include "cseries/errors.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/player_queues_new.h"
#include "game/players.h"
#include "interface/ui_widget.h"
#include "main/main.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "networking/network_client_manager.h"
#include "networking/network_connection.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_game_protocol.h"
#include "networking/network_game_ui.h"
#include "networking/network_messages.h"
#include "networking/network_server_manager.h"
#include "networking/network_server_manager_internal.h"
#include "networking/network_server_message_handler.h"
#include "mcc_ui_network.h"
#include "mcc_workshop.h" /* port: an MCC map's Workshop item in the listing */
#include "mcc_maps.h" /* port: its name in this machine's catalog, for the listing */
#include "mcc_cache.h" /* port: mcc_level_name */
#include "saved games/player_profile.h"
#include "text/unicode.h"

#include "cache/cache_files.h"
#include "halo_map_families.h" /* port: map_family_parse */
#include "opensauce_maps.h" /* port: opensauce_maps_host_needs_delta */
#ifdef HALO_GAME_BROWSER
#include "../../port/linux/src/browser.h"
#include "../../port/linux/game/party_teams.h"
#endif
#include "../../port/linux/game/network_rules.h" /* port: the game modes' rules (docs/modes.md; every build's) */
#include "opence_wire.h" /* port: the OpenCE compatibility wire */
#include "interface/player_ui.h"
#include "tag_files/tag_files.h"

#include <time.h>
#include "stubbs_mode.h" /* port: port/linux/game/stubbs_mode.c */
#include "shadowrun_mode.h" /* port: port/common/modes/shadowrun/game/shadowrun_mode.c */
#include "shadowrun_network.h" /* port: port/common/modes/shadowrun/game/shadowrun_network.c */
#include "stubbs_multiplayer.h" /* port: port/linux/game/stubbs_multiplayer.c (a console's empty ones) */
#ifdef HALO_HALO2
#include "halo2_mode.h" /* port: port/linux/game/halo2_mode.c */
#endif
#ifdef HALO_GAME_BROWSER
#include "map_share.h" /* port: map sharing's downloading machines (port/linux/game/map_share_host.c) */
/* port: OpenCE's MCC admission holds (port/linux/game/network_distributed.c,
mcc_network_messages.h) */
boolean network_distributed_mcc_admission_holding(long machine_index);
#define NETWORK_GAME_SERVER_MACHINE_DOWNLOADING(machine_index) \
	(map_share_host_downloading(machine_index) || network_distributed_mcc_admission_holding(machine_index))
#else
#define NETWORK_GAME_SERVER_MACHINE_DOWNLOADING(machine_index) FALSE
#endif

/* port: internet play's Discord presence (port/linux/src/p2p.c), and the
server browser's listing of a public game (p2p_lobby.c) */
void p2p_set_game_player_counts(int count, int maximum);
void p2p_set_game_listing(const char *name, const char *map, const char *gametype, int engine_type, int open,
	int in_progress, int has_teams);
/* port: and the listed game's kind (version 37: an OpenCE game type and
Hardcore, the game modes layer's) */
void p2p_set_game_kind(int kind);
/* port: and its bots among its players (-1: not known) and its map's format
(p2p.h's P2P_MAP_*: 0 not said, 1 Xbox, 2 Custom Edition, 3 MCC), which
OpenCE's browsers of network version 46 show */
void p2p_set_game_population(int bot_count, int map_format);
/* (the modes the hosted game needs: below, with the gametype's further
options) */
static unsigned network_game_server_modes_needed(struct network_game_server *server);
#ifdef HALO_GAME_BROWSER
/* port: Delta Peer (port/linux/src/delta_peer.h), beside the game's
protocol, which it leaves as it is: the hosted game's machines and players
told to it each idle, and the game gone */
static void network_game_server_delta_frame(struct network_game_server *server);
static boolean network_game_server_delta_only(struct network_game_server *server);
static void network_game_server_delta_refusals(struct network_game_server *server);
static boolean network_game_server_delta_ready(struct network_game_server *server);
int delta_peer_game_machine_pending(int machine_index);
void delta_peer_game_stop(int host);
#endif

/* ---------- constants */

#define NETWORK_SERVER_MANAGER_FILE "c:\\halo\\SOURCE\\networking\\network_server_manager.c"

enum
{
	/* the native builds' session limits (port/linux/include/halo_port_limits.h) */
	MAXIMUM_NETWORK_MACHINE_COUNT = HALO_PORT_MAXIMUM_NETWORK_MACHINES,
	MAXIMUM_NETWORK_PLAYER_COUNT = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	/* port: the most players a game this machine hosts takes: a console's
	own hosting limit (HALO_CONSOLE_HOST_PLAYERS, halo_console_features.h:
	the original Xbox hosts 16 though its builds of 32 join 32), held in the
	game itself, so with or without Delta and its settings; and the list
	shows it */
#if defined(HALO_CONSOLE_HOST_PLAYERS) && HALO_CONSOLE_HOST_PLAYERS < HALO_PORT_MAXIMUM_NETWORK_PLAYERS
	MAXIMUM_HOSTED_PLAYER_COUNT = HALO_CONSOLE_HOST_PLAYERS,
#else
	MAXIMUM_HOSTED_PLAYER_COUNT = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
#endif
	/* port: the most players of a co-op game this machine hosts: 16 by
	default (the PC menus' Server Setup can change it), a console's own most
	(HALO_CONSOLE_COOP_PLAYERS, halo_console_features.h: the original Xbox's
	4) whatever it is asked for */
#ifdef HALO_CONSOLE_COOP_PLAYERS
	COOPERATIVE_HOSTED_PLAYER_COUNT = MIN(HALO_CONSOLE_COOP_PLAYERS, MAXIMUM_HOSTED_PLAYER_COUNT),
#else
	COOPERATIVE_HOSTED_PLAYER_COUNT = MIN(16, MAXIMUM_HOSTED_PLAYER_COUNT),
#endif
	NETWORK_GAME_NAME_LENGTH = 16,
	NETWORK_GAME_MAP_NAME_LENGTH = 0x80,
	NETWORK_PLAYER_NAME_LENGTH = 12,
	MAXIMUM_MACHINE_NAME_LENGTH = 32,
	NUMBER_OF_MULTIPLAYER_TEAMS = 2,
	NETWORK_GAME_PLAYER_QUIT_DELAY = 33,
	/* the time the other machines have to load the map once the first has
	finished, allowing for many machines of mixed speed */
	NETWORK_GAME_SERVER_MAXIMUM_WAIT_TIME_FOR_LEVEL_LOADING =
		60 * MILLISECONDS_PER_SECOND,
	MAXIMUM_PLAYERS_PER_MACHINE = MAXIMUM_LOCAL_PLAYERS,
	PLAYER_UPDATE_SIZE = 0x20,
	MAXIMUM_GOOD_COLOR_ATTEMPTS = 10,
	/* with more players than random names or colours, the pickers settle for a
	numbered name or a shared colour after this many tries */
	MAXIMUM_UNIQUE_NAME_ATTEMPTS = 64,
	MAXIMUM_UNIQUE_COLOR_ATTEMPTS = 64,
	/* (the top bit was the lockstep netcode's out of sync, which clients no
	longer set) */
	CLIENT_UPDATE_SEQUENCE_NUMBER_MASK = 0x7FFFFFFF,
	NETWORK_GAME_COUNTDOWN_TIME = 30999,
	NETWORK_GAME_SPLITSCREEN_COUNTDOWN_TIME = 10999,
	NETWORK_GAME_COUNTDOWN_ADJUSTMENT = 5000,
	NETWORK_GAME_MINIMUM_COUNTDOWN_TIME = 999,
	_network_client_machine_connected_bit = 0,
	_network_client_machine_validated_bit,
	_network_client_machine_level_loaded_bit,
	_network_client_machine_precached_bit,
	/* started in the game in progress (network_game_server_start_late_joiner) */
	_network_client_machine_started_late_bit,
	/* port: a machine of the host's own making, with no connection: a
	dedicated server's Custom Edition client's (port/common/server/host/server_ce.c),
	whose one player's input the host takes from that client. Always loaded
	and precached; never timed out, sent to, or dropped for its silence.
	The host's alone: no machine is told of it but as a machine */
	_network_client_machine_virtual_bit,
	NUMBER_OF_NETWORK_CLIENT_MACHINE_FLAGS,
	/* the protocol's largest message (a client's hits come near it) */
	MAXIMUM_NETWORK_MESSAGE_SIZE = HALO_PORT_MAXIMUM_NETWORK_MESSAGE_SIZE,
	/* a machine that connects must join within this, and one in the game
	not go silent for longer (it sends ten times a second) */
	NETWORK_GAME_SERVER_JOIN_TIMEOUT = 10 * MILLISECONDS_PER_SECOND,
	NETWORK_GAME_SERVER_CLIENT_TIMEOUT = 15 * MILLISECONDS_PER_SECOND,
	/* a machine joining the game in progress, silent while it loads */
	NETWORK_GAME_SERVER_LATE_JOINER_TIMEOUT = 120 * MILLISECONDS_PER_SECOND,
	/* port: how long a frame the host spends on the messages its machines'
	streams brought, all machines' and each one's (machines that flood it with
	them would hold each frame for as long as they took): those left wait in
	the queue, in order, for the next frame's. Each machine always has one
	handled (network_game_server_handle_client_machines; the client's is
	network_client_manager.c's) */
	MAXIMUM_MESSAGE_MILLISECONDS_PER_IDLE = 50,
	MAXIMUM_MESSAGE_MILLISECONDS_PER_MACHINE = 10,
};

enum
{
	_network_game_server_game_open_bit = 0,
	_network_game_server_game_valid_bit,
};

enum
{
	_network_game_server_countdown_event_player_left,
	_network_game_server_countdown_event_player_joined,
	_network_game_server_countdown_event_stop,
	_network_game_server_countdown_event_start_immediately,

	NUMBER_OF_NETWORK_GAME_SERVER_COUNTDOWN_EVENTS
};

enum
{
	_network_game_server_state_pregame,
	_network_game_server_state_ingame,
	_network_game_server_state_postgame,

	NUMBER_OF_NETWORK_GAME_SERVER_STATES
};
/* port: (opence_wire_game.c's OPENCE_WIRE_SERVER_STATE_PREGAME) */
typedef char network_game_server_pregame_state_assert[_network_game_server_state_pregame == 0 ? 1 : -1];

/* ---------- macros */

#define network_machine_is_valid(machine) \
	((machine) && (machine)->machine_index >= 0 && \
	(machine)->machine_index < MAXIMUM_NETWORK_MACHINE_COUNT)

/* ---------- structures */

struct countdown_timer
{
	long time_remaining;
	unsigned long last_update_time;
};

struct message_server_game_over
{
	long unused;
};

struct message_server_begin_game
{
	/* port: the host's game time, its low 16 bits (in place of an unused
	long). The message carries the first two bytes as a short, which on a
	big-endian machine are a long's high half, so it is a short here */
	short unused;
	short pad;
};

struct message_server_remove_player_ingame
{
	struct network_player player;
	long reason;
};

struct message_server_graceful_game_exit_pregame
{
	long unused;
};

struct message_server_switch_to_pregame
{
	long unused;
};

struct message_server_graceful_game_exit_postgame
{
	long unused;
};

struct message_server_machine_rejected
{
	word reason;
};

struct message_server_pregame_countdown
{
	short seconds_to_start;
};

struct message_server_pregame_keep_alive
{
	/* (a short on the Xbox, a long on the wire: network_messages.c) */
	long unused;
};

struct message_server_postgame_keep_alive
{
	short unused;
};

struct message_client_game_update
{
	unsigned long update_number;
	short unknown04;
	short player_count;
	struct player_action actions[MAXIMUM_PLAYERS_PER_MACHINE];
};

struct message_server_game_update
{
	long update_number;
	long random_seed;
	long game_time;
	word unknown0C;
	word player_count;
	byte player_updates[MAXIMUM_NETWORK_PLAYER_COUNT * PLAYER_UPDATE_SIZE];
};

typedef char network_machine_size_assert[
	sizeof(struct network_machine) == 0x44 ? 1 : -1];

struct network_game_server_client_machine
{
	struct network_connection *connection;
	unsigned long last_received_update_sequence_number;
	/* when it was last heard from (the lockstep netcode's stall_start_time) */
	unsigned long last_heard_time;
	short machine_index;
	word flags;
};

struct network_game_server_countdown_state
{
	struct countdown_timer timer;
	long last_countdown_message_time;
	boolean active;
	boolean paused;
	boolean adjusted_time_this_tick;
	byte padding0F;
};

struct network_game_server
{
	struct network_connection *connection;
	word state;
	word flags;
	struct network_game game;
	struct network_game_server_client_machine client_machines[MAXIMUM_NETWORK_MACHINE_COUNT];
	long next_update_number;
	long time_of_last_keep_alive;
	unsigned long time_of_first_client_loading_completion;
	struct network_game_server_countdown_state countdown_state;
	struct network_player queued_player;
	boolean queued_player_valid;
	boolean sent_start_game_message;
	byte padding4BA[2];
	/* in-game joins waiting behind queued_player (the Xbox game keeps one
	and drops any other that arrives meanwhile) */
	struct network_player waiting_players[MAXIMUM_NETWORK_PLAYER_COUNT];
	long waiting_player_count;
};

/* the layout follows the session limits (port/linux/include/halo_port_limits.h) */
typedef char network_game_players_offset_assert[
	offsetof(struct network_game, players) == HALO_PORT_NETWORK_GAME_PLAYERS_OFFSET ? 1 : -1];
typedef char network_game_variant_has_teams_offset_assert[
	offsetof(struct network_game, variant) +
		offsetof(struct game_variant, universal_variant.teams) == 0xC0 ? 1 : -1];
typedef char network_game_size_assert[
	sizeof(struct network_game) == HALO_PORT_NETWORK_GAME_SIZE ? 1 : -1];
#ifndef HALO_64BIT /* the server's header holds pointers */
typedef char network_game_server_client_machines_offset_assert[
	offsetof(struct network_game_server, client_machines) == 8 + HALO_PORT_NETWORK_GAME_SIZE ? 1 : -1];
typedef char network_game_server_countdown_state_offset_assert[
	offsetof(struct network_game_server, countdown_state) ==
		8 + HALO_PORT_NETWORK_GAME_SIZE + MAXIMUM_NETWORK_MACHINE_COUNT * 0x10 + 0xC ? 1 : -1];
#endif

/* ---------- prototypes */

void countdown_timer_increment(
	struct countdown_timer *timer,
	long adjustment,
	long maximum);

static boolean network_game_server_setup_game_from_playlist(
	struct network_game_server *server);
static boolean network_game_server_machine_has_waiting_players(
	struct network_game_server *server,
	long machine_index);
static boolean network_game_server_machine_has_players(
	struct network_game_server *server,
	long machine_index);
static void network_game_server_refuse_late_joiner(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine,
	word reason);
static boolean network_game_server_drop_client_machine(
	struct network_game_server *server,
	struct network_game_server_client_machine *client);
static void network_game_server_start_late_joiner(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine);
static void network_game_server_show_late_joiner_players(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine);
static void network_game_server_start_waiting_late_joiners(
	struct network_game_server *server);
static void network_game_server_late_joiner_replies(
	struct network_game_server *server);
static void network_game_server_keep_late_joiners_alive(
	struct network_game_server *server);
static boolean network_game_server_add_new_client(
	struct network_game_server *server,
	struct network_connection *new_connection);
static boolean network_game_server_handle_public_endpoint(
	struct network_game_server *server);
static boolean network_game_server_handle_client_machines(
	struct network_game_server *server);
static boolean network_game_server_idle_postgame_tasks(
	struct network_game_server *server);
static boolean network_game_server_have_all_machines_have_precached(
	struct network_game_server *server);
static boolean network_game_server_idle_pregame_tasks(
	struct network_game_server *server);
static void network_game_server_send_rejection_message(
	struct transport_endpoint *endpoint,
	word reason);
static void network_game_server_reject_connection_game_is_full(
	struct transport_endpoint *endpoint);
static short network_game_server_get_client_machine_count(
	struct network_game_server *server);
void get_unique_random_name(
	struct network_game_server *server,
	struct network_player *player);
void get_unique_random_color(
	struct network_game_server *server,
	struct network_player *player);
static boolean player_name_is_unique(
	struct network_game_server *server,
	wchar_t const *name);
static void network_game_server_dump(
	struct network_game_server *server);
static void network_game_server_countdown_started(
	struct network_game_server *server);
static void network_game_server_variant_options(
	struct game_variant const *variant,
	struct game_variant_options *options);
static void network_game_server_remove_players_gone_while_loading(
	struct network_game_server *server);

/* ---------- globals */

/* port: the map for the next co-op round after a win
(network_game_server_port_cooperative_won); empty when there is none */
static char network_game_server_cooperative_next_map[sizeof(((struct network_game *)NULL)->map.name)];

struct network_game_server network_game_server_memory_do_not_use_directly;
boolean network_game_server_memory_do_not_use_directly_in_use = FALSE;

/* port: the players in the settings the game started with: every machine
spawned them, and those whose machines left while the game loaded (whom no
quit message reached, the server being in the pregame) are removed from the
game once it has loaded (network_game_server_all_machines_have_loaded) */
static struct network_player network_game_server_start_players[MAXIMUM_NETWORK_PLAYER_COUNT];

/* port: each joined client machine's IPv4 address (0: none), by slot, which
a datagram is matched to without asking every connection for its address
(network_game_server_get_client_machine_at_address) */
static unsigned long network_game_server_client_machine_addresses[MAXIMUM_NETWORK_MACHINE_COUNT];

/* port: the port the last datagram of each joined client machine came from
(0: none yet), which the host answers its per-tick datagrams at: a second
game on one computer has a port of its own. Kept only of a datagram from the
machine's own address (network_game_server_note_datagram_port). */
static word network_game_server_client_machine_datagram_ports[MAXIMUM_NETWORK_MACHINE_COUNT];

/* port: a machine's datagrams are taken from a port of its address only
once that port has proven its own (network_game_server_take_datagram_port,
#2521): this many game updates in sequence came from it, each with a number
the machine could send now (network_game_server_datagram_update_in_band);
and, to move from a port its datagrams came from before (a router that gave
it another), none from that port for this long and no move for this long.
Until then the port's datagrams are no machine's: they don't keep it heard,
and the host's answers stay where they went. */
#define DATAGRAM_PORT_MOVE_UPDATES 5
#define DATAGRAM_PORT_MOVE_SILENCE_MILLISECONDS 1000
#define DATAGRAM_PORT_MOVE_INTERVAL_MILLISECONDS 10000
/* a client's game update repeats the latest of the host's game updates it
has, which come over its stream (every tick for its first second in the
game, then once a second) whatever its datagrams' port: one more than
3 seconds of the host's ticks behind is not one a machine sends now (a
frozen machine's, sent again; a guess) */
#define DATAGRAM_UPDATE_NUMBER_BAND (3 * TICKS_PER_SECOND)

struct network_game_server_datagram_port_move
{
	/* when an update in sequence last came from the noted port */
	unsigned long noted_port_time;
	/* when the datagrams last moved (moved: once at least) */
	unsigned long moved_time;
	boolean moved;
	/* the port being proven, its game updates so far, and its latest
	update number */
	word candidate_port;
	short candidate_updates;
	unsigned long candidate_update_number;
};
static struct network_game_server_datagram_port_move network_game_server_datagram_port_moves[MAXIMUM_NETWORK_MACHINE_COUNT];

/* port: a port being proven is proven again in a new round (the host's
update numbers start again at 0) */
static void network_game_server_forget_datagram_port_candidate(
	long index)
{
	network_game_server_datagram_port_moves[index].candidate_port = 0;
	network_game_server_datagram_port_moves[index].candidate_updates = 0;
	network_game_server_datagram_port_moves[index].candidate_update_number = 0;
}

/* port: the slot's datagrams have no port yet (a machine new to the slot) */
static void network_game_server_forget_datagram_port(
	long index)
{
	network_game_server_client_machine_datagram_ports[index] = 0;
	csmemset(&network_game_server_datagram_port_moves[index], 0,
		sizeof(network_game_server_datagram_port_moves[index]));
}

/* port: the update number up to which a machine that has loaded (at the
start, or joining the game in progress) gets the host's game update every
tick; after that once a second (network_game_server_update_ticks) */
static long network_game_server_frequent_updates_until[MAXIMUM_NETWORK_MACHINE_COUNT];

/* port: the client machines that have slowed this countdown (once each:
network_game_server_client_machine_may_slow_countdown) */
static boolean network_game_server_countdown_slowed[MAXIMUM_NETWORK_MACHINE_COUNT];

/* port/linux/game/network_distributed.c's (the host's bans: bans.txt) */
boolean network_distributed_banned(unsigned long address, char const *hardware_id);
#ifdef HALO_GAME_BROWSER
/* (port/linux/game/host_rules.c's: whether the host takes no new machines now) */
boolean host_rules_joins_locked(void);
/* (port/linux/src/p2p.c's: whether the game hosted has a password) */
int p2p_hosting_has_password(void);
#endif
/* (its budget for a client machine's lobby messages, full again) */
void network_distributed_lobby_budget_reset(long machine_index);
void network_distributed_machine_gone(long machine_index);
/* (its limit on the machines of one address: network.max_machines_per_address,
a dedicated server's max_machines_per_address) */
boolean network_distributed_address_full(unsigned long address, unsigned long const *others, short count);
long network_distributed_address_limit(void);
void network_distributed_ban(long machine_index, unsigned long address, char const *names);
void network_distributed_ban_until(long machine_index, unsigned long address, char const *names, char const *reason,
	unsigned long until);
void network_distributed_kick(char const *names);
void network_distributed_kick_reason(char const *names, char const *reason);
/* port/linux/src/p2p.c's */
enum
{
	P2P_HARDWARE_ID_SIZE = 33,
};
void p2p_hardware_id_sanitize(char *destination, int size, const char *source);
/* console.c's */
void console_warning(const char *format, ...);

/* port: the client machines to drop, as this server next looks at its
machines: those the distributed netcode asked to (their games sped up:
network_game_server_kick_machine) and those the host banned, whose
addresses are kept out of this server's games while it lasts; and those the
host kicked, which may join again at once */
enum
{
	MAXIMUM_KICKED_ADDRESSES = 64,
};
enum
{
	_kick_none = 0,
	_kick_kept_out,
	_kick_rejoinable,
};
static byte network_game_server_kick_pending[MAXIMUM_NETWORK_MACHINE_COUNT];
/* (a virtual machine: a dedicated server's Custom Edition client's, below) */
static boolean network_game_server_client_machine_is_virtual(
	struct network_game_server_client_machine const *machine);
/* (how each is refused: the dedicated server's commands give their own
reasons, port/common/server/host/server_commands.c) */
static short network_game_server_kick_rejection_codes[MAXIMUM_NETWORK_MACHINE_COUNT];
/* port: each client machine's hardware id as it told it joining, hex only
(p2p_hardware_id_sanitize), by slot */
static char network_game_server_hardware_ids[MAXIMUM_NETWORK_MACHINE_COUNT][P2P_HARDWARE_ID_SIZE];
static unsigned long network_game_server_kicked_addresses[MAXIMUM_KICKED_ADDRESSES];
static long network_game_server_kicked_address_next;

/* port: when each client machine joined (system_milliseconds): one that has
added no player this long after holds the lobby's countdown (a machine's
player is asked for as it joins) */
static unsigned long network_game_server_client_machine_join_times[MAXIMUM_NETWORK_MACHINE_COUNT];
/* port: when each machine said its level was loaded (its first frames, a
slow GPU's pipelines made in them, are given longer) */
static unsigned long network_game_server_client_machine_loaded_times[MAXIMUM_NETWORK_MACHINE_COUNT];
#define NETWORK_GAME_SERVER_FIRST_FRAMES_GRACE 60000UL
/* port: whether each machine's first frames are over: heard with no gap of
more than NETWORK_GAME_SERVER_FIRST_FRAMES_GAP for
NETWORK_GAME_SERVER_FIRST_FRAMES_STEADY since it loaded (from when, in
steady_since). Until then, and for at most NETWORK_GAME_SERVER_FIRST_FRAMES_WINDOW
after it loaded, it may be silent up to NETWORK_GAME_SERVER_FIRST_FRAMES_LIMIT
at once (network_rules_first_frames_timed_out): a Halo 3 level's first frame
on a software renderer made its shaders for 94 s in one go, with nothing
sent, after the machine said it was loaded (#4310) */
static boolean network_game_server_client_machine_first_frames_over[MAXIMUM_NETWORK_MACHINE_COUNT];
static unsigned long network_game_server_client_machine_steady_since[MAXIMUM_NETWORK_MACHINE_COUNT];
#define NETWORK_GAME_SERVER_FIRST_FRAMES_GAP 3000UL
#define NETWORK_GAME_SERVER_FIRST_FRAMES_STEADY 10000UL
#define NETWORK_GAME_SERVER_FIRST_FRAMES_LIMIT 180000UL
#define NETWORK_GAME_SERVER_FIRST_FRAMES_WINDOW 600000UL
static void network_game_server_client_machine_first_frames_begin(
	struct network_game_server_client_machine *machine);
/* port: a machine joining the game in progress, in its pregame screen:
when the host last took a team pick of its players, and last sent it its
players because it asked (system_milliseconds, 0 for not yet), and whether
an answer waits for that limit (network_game_server_late_joiner_player_settings):
one pick every few seconds, and at most one answer a second, however often
it asks */
static unsigned long network_game_server_late_joiner_pick_times[MAXIMUM_NETWORK_MACHINE_COUNT];
static unsigned long network_game_server_late_joiner_reply_times[MAXIMUM_NETWORK_MACHINE_COUNT];
static boolean network_game_server_late_joiner_reply_due[MAXIMUM_NETWORK_MACHINE_COUNT];
enum
{
	NETWORK_GAME_SERVER_PLAYERLESS_MACHINE_TIMEOUT = 15 * MILLISECONDS_PER_SECOND,
	/* a machine just let into the lobby asks for its players as its
	pregame screen opens: the start waits this long for them
	(network_game_server_joiner_players_due) */
	NETWORK_GAME_SERVER_JOINER_PLAYERS_WAIT = 5 * MILLISECONDS_PER_SECOND,
	/* the connections of one address that have not joined yet a server
	takes (network_game_server_add_new_client) */
	MAXIMUM_WAITING_CONNECTIONS_PER_ADDRESS = 2,
	/* a late joiner's team picks before it starts, and the host's answers */
	LATE_JOINER_PICK_INTERVAL = 3 * MILLISECONDS_PER_SECOND,
	LATE_JOINER_REPLY_INTERVAL = MILLISECONDS_PER_SECOND,
};

/* port: the players added to the game in progress from each client
machine's address (a machine joins from one address, and joining again
drops the old: network_game_server_accept_client_machine_into_game), no
more than MAXIMUM_INGAME_ADDITIONS_PER_ADDRESS a game, so that players
added and removed, or a machine joining again and again, do not take
every player of the game (a player gone stays for its scores) */
enum
{
	MAXIMUM_INGAME_ADDITIONS_PER_ADDRESS = 2 * MAXIMUM_PLAYERS_PER_MACHINE,
};
static struct
{
	unsigned long address;
	short count;
} network_game_server_ingame_additions[MAXIMUM_NETWORK_PLAYER_COUNT];

static short *network_game_server_ingame_addition_count(
	unsigned long address,
	boolean create)
{
	long index;

	if (!address)
		return NULL;
	for (index = 0; index < (long)NUMBEROF(network_game_server_ingame_additions); index++)
	{
		if (network_game_server_ingame_additions[index].address == address)
			return &network_game_server_ingame_additions[index].count;
	}
	/* (more addresses than players: the game is full anyway) */
	for (index = 0; create && index < (long)NUMBEROF(network_game_server_ingame_additions); index++)
	{
		if (!network_game_server_ingame_additions[index].address)
		{
			network_game_server_ingame_additions[index].address = address;
			network_game_server_ingame_additions[index].count = 0;
			return &network_game_server_ingame_additions[index].count;
		}
	}
	return NULL;
}

/* port: a player's name in ASCII (player_name_character_ascii: a letter
with a mark its plain one, what is not ASCII else "?"), for the host's ban
command */
static void network_game_server_player_name_text(
	struct network_player const *player,
	char *text,
	long size)
{
	long index;

	for (index = 0; index < (long)NUMBEROF(player->name) && player->name[index] && index < size - 1; index++)
		text[index] = player_name_character_ascii(player->name[index]);
	text[index] = 0;
}

/* port: whether a player's name (in ASCII) begins with the text, in either
case */
static boolean network_game_server_name_begins_with(
	char const *name,
	char const *text)
{
	for (; *text; name++, text++)
	{
		char a = *name >= 'A' && *name <= 'Z' ? *name - 'A' + 'a' : *name;
		char b = *text >= 'A' && *text <= 'Z' ? *text - 'A' + 'a' : *text;

		if (!*name || a != b)
			return FALSE;
	}
	return TRUE;
}

/* port: the names of the players of the game's other machines beginning with
the text (the host's ban command's completion: console.c); how many */
short network_game_server_matching_player_names(
	char const *text,
	char (*names)[NETWORK_GAME_SERVER_NAME_TEXT_SIZE],
	short maximum_count)
{
	struct network_game_server *server = global_network_game_server_get();
	short count = 0;
	long index;

	if (!server)
		return 0;
	for (index = 0; index < MAXIMUM_NETWORK_PLAYER_COUNT && count < maximum_count; index++)
	{
		struct network_player const *player = &server->game.players[index];

		if (!network_player_is_valid(player) || !VALID_INDEX(player->machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) ||
			network_game_server_client_machine_is_local(server, &server->client_machines[player->machine_index]))
		{
			continue;
		}
		network_game_server_player_name_text(player, names[count], NETWORK_GAME_SERVER_NAME_TEXT_SIZE);
		if (network_game_server_name_begins_with(names[count], text))
			count++;
	}
	return count;
}

/* port: the names of every player of a machine, "A, B" (the host's ban and
kick warnings and bans.txt's players=) */
static void network_game_server_machine_player_names(
	struct network_game_server *server,
	long machine_index,
	char *names,
	long names_size)
{
	long index;

	names[0] = 0;
	for (index = 0; index < MAXIMUM_NETWORK_PLAYER_COUNT; index++)
	{
		struct network_player const *player = &server->game.players[index];
		char name[NETWORK_GAME_SERVER_NAME_TEXT_SIZE];

		if (!network_player_is_valid(player) || player->machine_index != machine_index)
			continue;
		network_game_server_player_name_text(player, name, sizeof(name));
		if (names[0] && csstrlen(names) + 2 < names_size)
			csstrcat(names, ", ");
		if (csstrlen(names) + csstrlen(name) < names_size)
			csstrcat(names, name);
	}
}

/* port: the host's ban and kick commands' player: the other machine of the
player of the name (in either case; else the one player whose name begins
with it), and the names of that machine's players (each command's warnings
start with its own name); FALSE (said) if there is none */
static boolean network_game_server_named_machine(
	char const *command,
	char const *text,
	long *machine_index,
	char *names,
	long names_size)
{
	struct network_game_server *server = global_network_game_server_get();
	long found_index = NONE;
	long match_count = 0;
	long exact_index = NONE;
	long exact_count = 0;
	long index;

	names[0] = 0;
	if (!server)
	{
		console_warning("%s: only the host of a game does this", command);
		return FALSE;
	}
	for (index = 0; index < MAXIMUM_NETWORK_PLAYER_COUNT; index++)
	{
		struct network_player const *player = &server->game.players[index];
		char name[NETWORK_GAME_SERVER_NAME_TEXT_SIZE];

		if (!network_player_is_valid(player))
			continue;
		network_game_server_player_name_text(player, name, sizeof(name));
		/* (the whole name first) */
		if (network_game_server_name_begins_with(name, text) && csstrlen(name) == csstrlen(text))
		{
			exact_index = index;
			exact_count++;
		}
		if (network_game_server_name_begins_with(name, text))
		{
			found_index = index;
			match_count++;
		}
	}
	if (exact_count > 1)
	{
		/* (the host numbers players of the same name: network_server_message_handler.c) */
		console_warning("%s: %ld players are named \"%s\"", command, exact_count, text);
		return FALSE;
	}
	if (exact_count == 1)
	{
		found_index = exact_index;
		match_count = 1;
	}
	if (!text[0])
	{
		console_warning("%s: give a player's name (Tab completes it)", command);
		return FALSE;
	}
	if (match_count > 1)
	{
		console_warning("%s: %ld players' names begin with \"%s\": give more of it", command, match_count, text);
		return FALSE;
	}
	if (match_count == 0)
	{
		console_warning("%s: no player's name begins with \"%s\"", command, text);
		return FALSE;
	}
	*machine_index = server->game.players[found_index].machine_index;
	if (!VALID_INDEX(*machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) ||
		!network_game_server_client_machine_is_joined_to_game(server, &server->client_machines[*machine_index]) ||
		network_game_server_client_machine_is_local(server, &server->client_machines[*machine_index]))
	{
		console_warning("%s: not a player of the host's own machine, nor one not joined", command);
		return FALSE;
	}
	network_game_server_machine_player_names(server, *machine_index, names, names_size);
	return TRUE;
}

/* port: the host's ban command: the player's machine (as
network_game_server_named_machine finds it) dropped, its address in
bans.txt (network_distributed_ban), and kept out */
boolean network_game_server_ban_player(
	char const *text)
{
	long machine_index;
	char names[96];

	if (!network_game_server_named_machine("ban", text, &machine_index, names, sizeof(names)))
		return FALSE;
	network_distributed_ban(machine_index, network_game_server_client_machine_addresses[machine_index], names);
	network_game_server_kick_pending[machine_index] = _kick_kept_out;
	network_game_server_kick_rejection_codes[machine_index] = _rejection_code_blacklisted_machine;
	return TRUE;
}

/* port: the host's kick command: the player's machine (as the ban
command's) dropped, every machine told, and nothing kept: it may join again
at once */
boolean network_game_server_kick_player(
	char const *text)
{
	long machine_index;
	char names[96];

	if (!network_game_server_named_machine("kick", text, &machine_index, names, sizeof(names)))
		return FALSE;
	network_distributed_kick(names);
	network_game_server_kick_pending[machine_index] = _kick_rejoinable;
	network_game_server_kick_rejection_codes[machine_index] = _rejection_code_blacklisted_machine;
	return TRUE;
}

/* port: whether a machine is one the host may kick or ban: another
machine's, joined to the game (never the host's own) */
static boolean network_game_server_host_may_drop(
	struct network_game_server *server,
	long machine_index)
{
	return server && VALID_INDEX(machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) &&
		network_game_server_client_machine_is_joined_to_game(server, &server->client_machines[machine_index]) &&
		!network_game_server_client_machine_is_local(server, &server->client_machines[machine_index]);
}

/* port: the host's kick from its Moderation screen (moderation_screen.c):
as the kick command, of a machine rather than a name, with a reason (NULL
or empty: none) */
boolean network_game_server_host_kick_machine(
	long machine_index,
	char const *reason)
{
	struct network_game_server *server = global_network_game_server_get();
	char names[96];

	if (!network_game_server_host_may_drop(server, machine_index))
		return FALSE;
	network_game_server_machine_player_names(server, machine_index, names, sizeof(names));
	network_distributed_kick_reason(names, reason);
	network_game_server_kick_pending[machine_index] = _kick_rejoinable;
	network_game_server_kick_rejection_codes[machine_index] = _rejection_code_blacklisted_machine;
	return TRUE;
}

/* port: the host's ban from its Moderation screen: as the ban command, of a
machine, for so many minutes (0: for ever, as the command's), with a reason
(NULL or empty: none); bans.txt's line as the dedicated server's sv_ban
writes it, "banned by the host[ for <time>][: <reason>]" */
boolean network_game_server_host_ban_machine(
	long machine_index,
	long minutes,
	char const *reason)
{
	struct network_game_server *server = global_network_game_server_get();
	char names[96];
	char text[128];
	char duration[32] = "";
	unsigned long until = 0;

	if (!network_game_server_host_may_drop(server, machine_index))
		return FALSE;
	network_game_server_machine_player_names(server, machine_index, names, sizeof(names));
	if (minutes > 0)
	{
		if (minutes % (24 * 60) == 0)
			snprintf(duration, sizeof(duration), " for %ldd", minutes / (24 * 60));
		else if (minutes % 60 == 0)
			snprintf(duration, sizeof(duration), " for %ldh", minutes / 60);
		else
			snprintf(duration, sizeof(duration), " for %ldm", minutes);
		until = (unsigned long)time(NULL) + (unsigned long)minutes * 60UL;
	}
	snprintf(text, sizeof(text), "banned by the host%s%s%s", duration, reason && reason[0] ? ": " : "",
		reason && reason[0] ? reason : "");
	network_distributed_ban_until(machine_index, network_game_server_client_machine_addresses[machine_index], names,
		text, until);
	network_game_server_kick_pending[machine_index] = minutes > 0 ? _kick_rejoinable : _kick_kept_out;
	network_game_server_kick_rejection_codes[machine_index] = _rejection_code_blacklisted_machine;
	return TRUE;
}

/* port: a client machine's hardware id as it told it joining (its join
request: network_server_message_handler.c), kept as hex only */
void network_game_server_set_machine_hardware_id(
	struct network_game_server_client_machine *machine,
	char const *hardware_id)
{
	if (machine && VALID_INDEX(machine->machine_index, MAXIMUM_NETWORK_MACHINE_COUNT))
	{
		p2p_hardware_id_sanitize(network_game_server_hardware_ids[machine->machine_index],
			P2P_HARDWARE_ID_SIZE, hardware_id);
	}
}

/* port: ... and as the distributed netcode logs it (empty if none told) */
char const *network_game_server_machine_hardware_id(
	long machine_index)
{
	return VALID_INDEX(machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) ?
		network_game_server_hardware_ids[machine_index] : "";
}

/* port: a joined client machine's IPv4 address (host byte order; 0 if
none), for the distributed netcode's log of cheaters */
unsigned long network_game_server_machine_address(
	long machine_index)
{
	return VALID_INDEX(machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) ?
		network_game_server_client_machine_addresses[machine_index] : 0;
}

/* port: the distributed netcode asks that a client machine be dropped (its
game ran faster than this one's: network_distributed.c); it is, once this
server next looks at its machines, not while its messages are read. Its
address kept out of this server's games (kept_out), else it may join
again, as a kick's */
void network_game_server_kick_machine(
	long machine_index,
	boolean kept_out)
{
	struct network_game_server *server = global_network_game_server_get();

	if (!server || !VALID_INDEX(machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) ||
		!network_game_server_client_machine_is_joined_to_game(server, &server->client_machines[machine_index]) ||
		network_game_server_client_machine_is_local(server, &server->client_machines[machine_index]))
	{
		return;
	}
	network_game_server_kick_pending[machine_index] = kept_out ? _kick_kept_out : _kick_rejoinable;
	network_game_server_kick_rejection_codes[machine_index] = _rejection_code_blacklisted_machine;
}

boolean network_game_server_drop_machine(
	long machine_index,
	short rejection_code)
{
	struct network_game_server *server = global_network_game_server_get();

	if (!server || !VALID_INDEX(machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) ||
		!network_game_server_client_machine_is_joined_to_game(server, &server->client_machines[machine_index]) ||
		network_game_server_client_machine_is_local(server, &server->client_machines[machine_index]))
	{
		return FALSE;
	}
	network_game_server_kick_pending[machine_index] = _kick_rejoinable;
	network_game_server_kick_rejection_codes[machine_index] = rejection_code;
	return TRUE;
}

/* (a client machine's player queued to add in game: one refused is as one
the game has no room for) */
static boolean network_game_server_machine_may_add_player_ingame(
	struct network_game_server *server,
	long machine_index)
{
	short *count;

	if (!VALID_INDEX(machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) ||
		network_game_server_client_machine_is_local(server, &server->client_machines[machine_index]) ||
		/* (port: a virtual machine's one player: its client was held to
		the address limit as it joined, port/common/server/host/server_ce.c) */
		network_game_server_client_machine_is_virtual(&server->client_machines[machine_index]))
	{
		return TRUE;
	}
	count = network_game_server_ingame_addition_count(network_game_server_client_machine_addresses[machine_index], FALSE);
	if (count && *count >= MAXIMUM_INGAME_ADDITIONS_PER_ADDRESS)
	{
		network_event("client machine #%ld added too many players in game", machine_index);
		return FALSE;
	}

	return TRUE;
}

/* port: (port/linux/game/network_distributed.h) */
boolean network_damage_host_tables_allocate(void);
void network_damage_host_tables_free(void);
static boolean network_game_server_late_joiners_allocate(void);
static void network_game_server_late_joiners_free(void);

/* port: the port of the server made last (network_game_server_create) */
static word network_game_server_local_port_bound = NETWORK_GAME_SERVER_PORT;

word network_game_server_local_port(
	void)
{
	return network_game_server_local_port_bound;
}

/* ---------- public code */

struct network_game_server *network_game_server_create(
	void)
{
	struct network_game_server *server =
		&network_game_server_memory_do_not_use_directly;

	match_assert(
		NETWORK_SERVER_MANAGER_FILE,
		0xE0,
		!network_game_server_memory_do_not_use_directly_in_use);
	network_game_server_memory_do_not_use_directly_in_use = TRUE;

	csmemset(server, 0, sizeof(*server));

	/* port: the host's tables, which a machine that only joins doesn't
	carry: its damage tables (network_damage.c) and its late joiners'
	players. A game others can join isn't hosted without them (its clients'
	hits couldn't be dealt): it says so and the menus go on as when the
	server can't be made. A split-screen game takes no hit reports or late
	joiners and goes on without them */
	if ((!network_damage_host_tables_allocate() || !network_game_server_late_joiners_allocate()) &&
		!network_game_port_hosting_local())
	{
		error(_error_silent, "network server: not hosting: no memory for the host's tables");
		display_error_text_when_main_menu_loaded(L"Not enough memory to host a game.");
		network_damage_host_tables_free();
		network_game_server_late_joiners_free();
		network_game_server_memory_do_not_use_directly_in_use = FALSE;
		return NULL;
	}

	if (server != NULL)
	{
		server->connection = network_connection_new(
			FLAG(_connection_create_server_bit),
			NETWORK_GAME_SERVER_PORT);
		network_game_server_local_port_bound = NETWORK_GAME_SERVER_PORT;
		/* port: a split-screen game (its own players alone, its sockets on
		this machine's loopback: xnet.c) whose port another copy of the game
		holds, a game or a dedicated server: one of the next free ports, which
		its own client joins (network_game_server_local_port). The game went
		on with no server, and its pregame screen showed the screen's
		placeholder words ("Searching for available game") */
		if (!server->connection && network_game_port_hosting_local())
		{
			word port;

			for (port = NETWORK_GAME_SERVER_PORT + 20;
				!server->connection && port < NETWORK_GAME_SERVER_PORT + 36;
				port++)
			{
				server->connection = network_connection_new(FLAG(_connection_create_server_bit), port);
				if (server->connection)
				{
					network_game_server_local_port_bound = port;
					error(_error_silent, "the game port is in use: this split-screen game is on port %d", (int)port);
				}
			}
		}

		if (server->connection != NULL)
		{
			int i;

#ifdef xbox
			transport_server_initialize();
#endif

			server->state = _network_game_server_state_pregame;
			server->flags = FLAG(_network_game_server_game_valid_bit);
			csmemset(&server->game, 0, sizeof(server->game));

			network_connection_set_connection_rejection_procedure(
				server->connection,
				network_game_server_reject_connection_game_is_full);

			network_game_invalidate(&server->game);

			server->game.difficulty = main_get_difficulty();
			server->game.number_of_games_played = -1;

			for (i = 0; i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
			{
				server->client_machines[i].connection = NULL;
				server->client_machines[i].last_received_update_sequence_number = 0;
				server->client_machines[i].last_heard_time = 0;
				server->client_machines[i].machine_index = NONE;
				server->client_machines[i].flags = 0;
				network_game_server_client_machine_addresses[i] = 0;
				network_game_server_forget_datagram_port(i);
				network_game_invalidate_machine(&server->game, i);
			}

			server->sent_start_game_message = FALSE;
			server->time_of_first_client_loading_completion = 0;
			csmemset(network_game_server_start_players, NONE, sizeof(network_game_server_start_players));

			if (!network_game_server_reset_to_pregame(server))
			{
				error(
					_error_silent,
					"failed to initialize server pregame settings");
				network_game_server_dispose(server);
				server = NULL;
			}
		}
		else
		{
			error(
				_error_silent,
				"failed to create the server connection");
			/* port: nothing to dispose of (the Xbox game disposed of it: its
			client machines, all zero, have machine 0 with no connection,
			which the dispose's machine check reads; the port in use, by
			another copy of the game, gets here) */
			network_game_server_memory_do_not_use_directly_in_use = FALSE;
			network_damage_host_tables_free();
			network_game_server_late_joiners_free();
			server = NULL;
		}
	}

	return server;
}

/* port: a game on an MCC map is hosted at the newest OpenCE number this build
or the signed table proves whose record and messages carry MCC's (42 on,
mcc_network_messages.h; delta_legacy_mcc_version, 44 built in from
chupa-44a), whatever this machine announces otherwise; any other map at the
usual number. Asked as the map is chosen (network_game_server_change_map_name),
each lobby frame, and undone as hosting ends; said once if this build can't */
/* (network_server_message_handler.c) */
unsigned network_game_server_machine_joined_number(struct network_game_server *server,
	struct network_game_server_client_machine *machine);
boolean network_game_server_machine_without_delta(struct network_game_server *server,
	struct network_game_server_client_machine *machine);
#ifdef HALO_GAME_BROWSER
boolean dedicated_server_active(void); /* (port/common/server/host/dedicated.c) */
boolean server_matchmaking_pregame(struct network_game *game); /* (port/common/server/host/server_matchmaking.c) */
boolean server_matchmaking_active(void);
long dedicated_playlist_count(void);
char const *dedicated_playlist_map(long entry);
#else
/* (no dedicated server in a build without the game browser: port/linux/host is
left out) */
#define dedicated_server_active() FALSE
#define dedicated_playlist_count() 0L
#define dedicated_playlist_map(entry) ((void)(entry), (char const *)NULL)
#endif
#if defined(HALO_MCC) && HALO_MCC
#include "delta.h" /* the capabilities */
char const *config_string(char const *name);
int delta_peer_game_machine_lacks(int machine_index, int capability);
int delta_legacy_host_game_at(int version); /* (port/linux/src/delta.c) */
int delta_legacy_mcc_version(void);
static int network_game_server_mcc_asked = -1;
static void network_game_server_port_cooperative_apply(struct network_game_server *server, short difficulty);
/* (when the number changed: the record is sent again a little later, which
the Delta machines that follow it read at the new number; 0 for none) */
static unsigned long network_game_server_mcc_resend_time;
static int network_game_server_mcc_resends;
/* (every 2 seconds for 20, while HOST_NUMBER goes every second: a client
that lost one, or a record, takes a later; one that still has the map
before never starts, the pregame load timeout drops it) */
#define NETWORK_GAME_SERVER_MCC_RESENDS 10
#define NETWORK_GAME_SERVER_MCC_RESEND_INTERVAL 2000UL

static void network_game_server_mcc_version(
	char const *map_name)
{
	boolean mcc = map_name && mcc_level_name(map_name);
	int want;

	/* (a dedicated server whose playlist has an MCC map hosts every game at
	the MCC number: a number changed between games would leave its players,
	who joined at the one before) */
	if (!mcc && dedicated_server_active())
	{
		long entry;

		for (entry = 0; entry < dedicated_playlist_count(); entry++)
		{
			if (mcc_level_name(dedicated_playlist_map(entry)))
			{
				mcc = TRUE;
				break;
			}
		}
	}
	/* (the newest MCC-capable number this build or the table proves: 44
	built in, a table's later one; none when a local table narrows below
	42, said once) */
	want = mcc ? delta_legacy_mcc_version() : 0;
	if (mcc && !want && network_game_server_mcc_asked != -2)
	{
		network_game_server_mcc_asked = -2;
		error(_error_silent, "mcc: this build can't host an MCC map's game: no OpenCE network version from 43 on is "
			"within the numbers it plays (the legacy table in use)");
		return;
	}

	if (want == network_game_server_mcc_asked)
		return;
	network_game_server_mcc_asked = want;
	network_game_server_mcc_resend_time = system_milliseconds();
	network_game_server_mcc_resends = NETWORK_GAME_SERVER_MCC_RESENDS;
	if (!delta_legacy_host_game_at(want) && want)
		error(_error_silent, "mcc: this build can't host OpenCE's %d, which MCC maps need", want);
	else if (want)
		network_event("hosting %s at OpenCE's network version %d (an MCC map%s)", map_name, want,
			mcc_level_name(map_name) ? "" : " in this server's playlist");
}

/* port: (dedicated.c) a dedicated server's playlist was read: its number
asked before it hosts, so that no game's changes under its players */
void network_game_server_mcc_playlist_changed(
	void)
{
	network_game_server_mcc_version("");
}

/* port: a host's lobby moving to or from an MCC map changes the number its
game is played at: how many machines in it would not follow (no Delta with
mcc_maps), which leave. The host is asked first (invite_prompt_ask), unless
it is a dedicated server or a test, or the build has no game browser, whose
overlay asks */
static long network_game_server_mcc_would_drop(
	struct network_game_server *server,
	char const *map_name)
{
	boolean want = mcc_level_name(map_name);
	long index, count = 0;

#ifndef HALO_GAME_BROWSER
	return 0;
#endif
	if (dedicated_server_active() || config_string("debug.network_test")[0] ||
		want == (network_game_server_mcc_asked > 0))
	{
		return 0;
	}
	for (index = 0; index < MAXIMUM_NETWORK_MACHINE_COUNT; index++)
	{
		struct network_game_server_client_machine *machine = &server->client_machines[index];

		if (!network_game_server_client_machine_is_joined_to_game(server, machine) ||
			network_game_server_client_machine_is_local(server, machine) ||
			machine->machine_index < 0 || machine->machine_index >= MAXIMUM_NETWORK_MACHINE_COUNT)
		{
			continue;
		}
		if (delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_platform) ||
			delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_mcc_maps))
		{
			count++;
		}
	}
	return count;
}

/* (the host's answer: yes, the map it picked) */
static char network_game_server_mcc_confirm_map[NETWORK_GAME_MAP_NAME_LENGTH];
static boolean network_game_server_mcc_confirmed;
/* (the hosting the question was asked in: a yes after the host left its
lobby, or hosts another, changes nothing) */
static unsigned long network_game_server_mcc_session;
static unsigned long network_game_server_mcc_confirm_session;
static struct network_game_server *network_game_server_mcc_confirm_server;
/* (whether the question is out: asked and not yet answered or taken back) */
static boolean network_game_server_mcc_asking;
/* (a co-op level's difficulty, when the map asked about is a campaign
level picked for co-op: its co-op settings go on with the map, on yes, and
not before (#1124); NONE for a multiplayer map) */
static short network_game_server_mcc_confirm_difficulty = NONE;
/* (the co-op pick in progress: the difficulty the question carries, if the
map change asks; NONE otherwise) */
static short network_game_server_mcc_choosing_difficulty = NONE;

static void network_game_server_mcc_confirm_answer(
	boolean yes)
{
	struct network_game_server *server = global_network_game_server_get();
	short difficulty = network_game_server_mcc_confirm_difficulty;

	network_game_server_mcc_asking = FALSE;
	network_game_server_mcc_confirm_difficulty = NONE;
	if (!yes || !server || server->state != _network_game_server_state_pregame ||
		!network_game_server_mcc_confirm_map[0] || server != network_game_server_mcc_confirm_server ||
		network_game_server_mcc_confirm_session != network_game_server_mcc_session)
	{
		network_event("the lobby's map stays: the host kept its players");
		return;
	}
	network_game_server_mcc_confirmed = TRUE;
	main_set_multiplayer_map_name(network_game_server_mcc_confirm_map);
	/* (a map that then waits for its package check takes its co-op
	settings when the check passes: mcc_ui_network_hold_cooperative) */
	if (network_game_server_change_map_name(server, network_game_server_mcc_confirm_map) && difficulty != NONE &&
		!mcc_ui_network_hold_cooperative(server, difficulty))
	{
		network_game_server_port_cooperative_apply(server, difficulty);
	}
	network_game_server_mcc_confirmed = FALSE;
}

/* whether the map's change waits for the host's answer (asked here) */
static boolean network_game_server_mcc_confirm(
	struct network_game_server *server,
	char const *map_name)
{
	extern void invite_prompt_ask(char const *title, char const *question, char const *detail,
		void (*answer_function)(boolean yes));
	char detail[96];
	long count;

	if (network_game_server_mcc_confirmed || !(count = network_game_server_mcc_would_drop(server, map_name)))
		return FALSE;
	network_game_server_mcc_confirm_server = server;
	network_game_server_mcc_confirm_session = network_game_server_mcc_session;
	network_game_server_mcc_confirm_difficulty = network_game_server_mcc_choosing_difficulty;
	network_game_server_mcc_asking = TRUE;
	csstrncpy(network_game_server_mcc_confirm_map, map_name, sizeof(network_game_server_mcc_confirm_map) - 1);
	network_game_server_mcc_confirm_map[sizeof(network_game_server_mcc_confirm_map) - 1] = 0;
	snprintf(detail, sizeof(detail), "%ld player%s without MCC maps will leave.", count, count == 1 ? "" : "s");
	invite_prompt_ask("MAP", mcc_level_name(map_name) ? "Switch to this MCC map?" : "Switch away from MCC?",
		detail, network_game_server_mcc_confirm_answer);
	network_event("asking the host before the lobby's map changes to %s (%ld would leave)", map_name, count);
	return TRUE;
}
#else
/* (no MCC maps in this build: HALO_MCC) */
#define network_game_server_mcc_version(map_name) ((void)sizeof(map_name))
#define network_game_server_mcc_confirm(server, map_name) ((void)sizeof(server), (void)sizeof(map_name), FALSE)
void network_game_server_mcc_playlist_changed(void) {}
static boolean const network_game_server_mcc_asking = FALSE;
static short network_game_server_mcc_choosing_difficulty = NONE;
#endif

/* port: the server's co-op settings for a campaign level it is on: the
difficulty (and co-op's most players), and a gametype with no game engine,
which is what makes a network game co-op (game.c, players.c) */
static void network_game_server_port_cooperative_apply(
	struct network_game_server *server,
	short difficulty)
{
	struct game_variant variant;

	csmemset(&variant, 0, sizeof(variant));
	ustrncpy(variant.human_readable_game_description, L"Co-op",
		NUMBEROF(variant.human_readable_game_description) - 1);
	main_set_difficulty(difficulty);
	network_game_server_port_set_cooperative(server, difficulty);
	network_game_server_change_game_variant(server, &variant);
}

/* port: a campaign level chosen for co-op (the Xbox campaign's or an MCC
package's, both level selects: ui_widget.c, ui_widget_event_handler_functions.c):
the level, and its co-op settings with it. When the move to or from an MCC
map asks the host first (network_game_server_mcc_confirm), nothing changes
until it answers yes: a no leaves the lobby as it was, on its map and
gametype (#1124). FALSE when the level was refused. */
boolean network_game_server_port_change_cooperative_level(
	struct network_game_server *server,
	char const *map_name,
	short difficulty)
{
	boolean changed;

	if (!server || server->state != _network_game_server_state_pregame || !map_name || !map_name[0] ||
		difficulty < 0 || difficulty >= NUMBER_OF_GAME_DIFFICULTY_LEVELS)
	{
		return FALSE;
	}
	main_set_multiplayer_map_name(map_name);
	network_game_server_mcc_choosing_difficulty = difficulty;
	changed = network_game_server_change_map_name(server, map_name);
	network_game_server_mcc_choosing_difficulty = NONE;
	if (!changed)
		return FALSE;
	/* (asked: the map and the co-op settings on yes) */
	if (network_game_server_mcc_asking)
		return TRUE;
	/* (an MCC map waiting for its package check: the co-op settings go on
	when it passes; a failed check leaves the lobby on its map and its
	gametype, #1124) */
	if (mcc_ui_network_hold_cooperative(server, difficulty))
		return TRUE;
	network_game_server_port_cooperative_apply(server, difficulty);
	return TRUE;
}

void network_game_server_dispose(
	struct network_game_server *server)
{
	mcc_ui_network_server_dispose(server);
#if defined(HALO_MCC) && HALO_MCC
	/* (a question about this lobby's map is taken back, and a yes to it
	changes nothing) */
	{
		extern void invite_prompt_ask_cancel(void (*answer_function)(boolean yes));

		invite_prompt_ask_cancel(network_game_server_mcc_confirm_answer);
		network_game_server_mcc_session++;
		network_game_server_mcc_confirm_map[0] = 0;
		network_game_server_mcc_asking = FALSE;
		network_game_server_mcc_confirm_difficulty = NONE;
	}
	/* (the usual number again; a dedicated server keeps its playlist's) */
	if (!dedicated_server_active())
	{
		if (network_game_server_mcc_asked > 0)
			delta_legacy_host_game_at(0);
		network_game_server_mcc_asked = -1;
	}
#endif
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x120, server);

	/* port: a won co-op round's next level belongs to this server alone */
	network_game_server_cooperative_next_map[0] = 0;
	/* port: hosting ends, and with it the hold on the number announced (a
newer one the legacy table proves is taken: port/linux/src/delta.c) */
	delta_legacy_hold(FALSE);

	switch (server->state)
	{
	case _network_game_server_state_pregame:
	{
		/* (the Xbox game sent it uninitialised: stack bytes to every machine) */
		struct message_server_graceful_game_exit_pregame message_packet = { 0 };
		struct network_message *message;

		message = create_network_game_message(
			_message_server_graceful_game_exit_pregame,
			&message_packet,
			sizeof(message_packet));
		if (message != NULL)
		{
			if (network_game_server_send_message_to_all_machines(server, message))
				network_event("notified all clients that we are going down");
			else
				network_event("failed to notify all clients that we are going down");
		}
		else
		{
			network_event(
				"failed to create a _message_type_server_graceful_game_exit_pregame message");
		}

		break;
	}

	case _network_game_server_state_ingame:
		break;

	case _network_game_server_state_postgame:
	{
		struct message_server_graceful_game_exit_postgame message_packet = { 0 };
		struct network_message *message;

		message = create_network_game_message(
			_message_server_graceful_game_exit_postgame,
			&message_packet,
			sizeof(message_packet));
		if (message != NULL)
		{
			if (network_game_server_send_message_to_all_machines(server, message))
				network_event("notified all clients that we are going down");
			else
				network_event("failed to notify all clients that we are going down");
		}
		else
		{
			network_event(
				"failed to create a _message_type_server_graceful_game_exit_postgame message");
		}

		break;
	}
	}

	/* port: no longer waiting for the machines to load: a machine dropped
	below, the last the others waited for, or the last to say it has loaded,
	would start the game, whose local client (and its loaded game) is gone;
	and no longer open */
	server->time_of_first_client_loading_completion = 0;
	server->sent_start_game_message = FALSE;
	SET_FLAG(server->flags, _network_game_server_game_open_bit, FALSE);
	if (!network_game_server_handle_client_machines(server))
	{
		error(
			_error_silent,
			"network_game_server_handle_client_machines() failed inside network_game_server_dispose()");
	}

	if (server->connection)
		network_connection_delete(server->connection);
	/* port: and its damage tables and its late joiners' players */
	network_damage_host_tables_free();
	network_game_server_late_joiners_free();

#ifdef xbox
	/* port: native transports flush before closing sockets, and unregistering
	an XNet key is a stub. The original grace period stays on a console on
	the XDK's XNet (halo_console_features.h). */
#ifdef HALO_CONSOLE_SERVER_CLOSE_GRACE
	SleepEx(MILLISECONDS_PER_SECOND, FALSE);
#endif
	transport_server_terminate();
#endif

	csmemset(server, 0, sizeof(*server));

	match_assert(
		NETWORK_SERVER_MANAGER_FILE,
		0x171,
		network_game_server_memory_do_not_use_directly_in_use);
	network_game_server_memory_do_not_use_directly_in_use = FALSE;

	p2p_set_game_player_counts(0, 0);
#ifdef HALO_GAME_BROWSER
	p2p_set_game_population(-1, 0);
	delta_peer_game_stop(TRUE);
#endif
	network_event("network server disposed");

	return;
}

/* port: whether the host's network is gone: at once but in a game, where a
link that comes back within NETWORK_GAME_SERVER_CLIENT_TIMEOUT (an address
renewed, a wifi drop) goes on (a check more than two seconds after the last
starts the count over) */
static boolean network_game_server_network_lost(
	struct network_game_server *server)
{
	static unsigned long down_time;
	static unsigned long checked_time;
	static boolean asked;
	static boolean available_asked;
	static unsigned long asked_time;
	unsigned long now = system_milliseconds();
	boolean in_game = server->state == _network_game_server_state_ingame ||
		server->state == _network_game_server_state_postgame;
	boolean recent = checked_time && now - checked_time <= 2000;
	boolean available;

	/* (asked once a second: each asking lists the machine's interfaces) */
	if (!asked || now - asked_time >= 1000)
	{
		available_asked = transport_network_available();
		asked_time = now;
		asked = TRUE;
	}
	available = available_asked;

	checked_time = now;
	if (available)
	{
		down_time = 0;
		return FALSE;
	}
	if (!in_game)
		return TRUE;
	if (!down_time || !recent)
		down_time = now;
	return now - down_time > NETWORK_GAME_SERVER_CLIENT_TIMEOUT;
}

/* port: wide text as the listing has it: ASCII, a Latin letter with a mark
its plain letter ('?' for the rest: player_name_character_ascii, as the
server browser validates the name as a player's) */
static void listing_text(char *text, int size, wchar_t const *wide, int length)
{
	int index;

	for (index = 0; index < size - 1 && index < length && wide[index]; index++)
		text[index] = player_name_character_ascii(wide[index]);
	text[index] = 0;
}

/* port: a listing's game type: the variant's own name, and a co-op game's
difficulty after it ("" for a variant without a name: a built-in's), at
most as long as the name (as OpenCE's listing has always had it: "Co-op
Legend") */
#define NETWORK_GAME_SERVER_LISTING_GAMETYPE_SIZE \
	(NUMBEROF(((struct game_variant *)0)->human_readable_game_description) + 1)

static void listing_gametype(struct network_game const *game, char *gametype, int size)
{
	listing_text(gametype, size, game->variant.human_readable_game_description,
		NUMBEROF(game->variant.human_readable_game_description));
	/* co-op: add the difficulty */
	if (!game->variant.game_engine_index && game->difficulty >= 0 && game->difficulty < 4)
	{
		static char const *const difficulty_names[] = { "Easy", "Normal", "Heroic", "Legendary" };
		size_t length = strlen(gametype);

		snprintf(gametype + length, (size_t)size - length, " %s", difficulty_names[game->difficulty]);
	}
}

#ifdef HALO_GAME_BROWSER
/* port: the hosted game's players who are bots, the multiplayer bots' and a
dedicated server's (the machines Delta's roster marks with its bot flag,
0x08), for its listing */
static int network_game_server_listing_bots(
	struct network_game_server *server)
{
	int bots = 0;
	long index;

	for (index = 0; index < MAXIMUM_NETWORK_PLAYER_COUNT; index++)
	{
		struct network_player const *player = &server->game.players[index];

		if (!network_player_is_valid(player) || !VALID_INDEX(player->machine_index, MAXIMUM_NETWORK_MACHINE_COUNT))
			continue;
#if HALO_MPBOTS
		{
			int mpbots_machine_is_bot(long machine_index);

			if (mpbots_machine_is_bot(player->machine_index))
			{
				bots++;
				continue;
			}
		}
#endif
		SERVER_BOTS(if (server_bots_machine_is_bot(player->machine_index)) bots++;)
	}
	return bots;
}

/* port: the listing's map format (p2p.h's P2P_MAP_*): an MCC map's 3, a
Custom Edition map's 2, an Xbox map's 1; 0, not said, for HaloMD's, Halo
PC's and a pack's, which OpenCE's browsers have no format for */
static int network_game_server_listing_map_format(
	char const *map_name)
{
	short family;

	if (!map_name || !*map_name)
		return 0;
	if (mcc_level_name(map_name))
		return 3;
	family = map_family_parse(map_name, NULL, 0);
	return family == _map_family_custom_edition ? 2 : family == _map_family_xbox ? 1 : 0;
}
#endif

/* port: the server browser's listing of the game (shown only if hosted
for the internet and public: p2p_lobby.c), as its advertisement has it
(network_server_message_handler.c) */
static void network_game_server_list(
	struct network_game_server *server)
{
	struct network_game *game = &server->game;
	short state = network_game_server_get_state(server, NULL);
	char name[NUMBEROF(game->name) + 1];
	char gametype[NETWORK_GAME_SERVER_LISTING_GAMETYPE_SIZE];
	boolean in_progress = state != _network_game_server_state_pregame || network_game_server_game_is_loading(server);
	boolean open = state == _network_game_server_state_ingame ? network_game_server_accepts_late_joins(server) :
		network_game_server_game_is_open(server) && network_game_has_free_player_slot(game);

	listing_text(name, sizeof(name), game->name, NUMBEROF(game->name));
	listing_gametype(game, gametype, sizeof(gametype));
	/* (the scenario's name, not its path: the listing has 32 characters) */
	p2p_set_game_listing(name, tag_name_strip_path(game->map.name), gametype, game->variant.game_engine_index, open,
		in_progress, game->variant.universal_variant.teams);
#ifdef HALO_GAME_BROWSER
	/* (and its kind, version 37: an OpenCE game type and Hardcore) */
	{
		/* (Headhunter's 4 on the King engine too, as OpenCE's hosts list it:
		it needs no mode of the machines) */
		unsigned char const *network_game_server_mode_options(void);

		p2p_set_game_kind(network_rules_kind_of(network_game_server_mode_options(),
			game->variant.game_engine_index, game->variant.universal_variant.teams != 0));
	}
	/* (and its bots and map's format, OpenCE's version 46: their browsers
	show people and bots apart, so a game with bots lists them as bots) */
	p2p_set_game_population(network_game_server_listing_bots(server),
		network_game_server_listing_map_format(game->map.name));
#endif
}

boolean network_game_server_idle(
	struct network_game_server *server)
{
	boolean success = TRUE;

	if (network_game_server_network_lost(server))
	{
		if (!network_game_is_splitscreen_local())
		{
			display_error_when_main_menu_loaded(_error_network_connection_lost);
			error(_error_silent, "network connection went down!");
			success = FALSE;
			goto exit;
		}
	}

	/* (not while an MCC map chosen waits for its check: the map in the
	record is still the one before) */
	if (server->state == _network_game_server_state_pregame && !server->sent_start_game_message &&
		!mcc_ui_network_map_pending(server))
	{
		network_game_server_mcc_version(server->game.map.name);
#if defined(HALO_MCC) && HALO_MCC
		/* (the record again, every 2 seconds for 20 after the number changed: by
		then its followers have HOST_NUMBER) */
		if (network_game_server_mcc_resends > 0 &&
			system_milliseconds() - network_game_server_mcc_resend_time > NETWORK_GAME_SERVER_MCC_RESEND_INTERVAL)
		{
			network_game_server_mcc_resends--;
			network_game_server_mcc_resend_time = system_milliseconds();
			network_game_server_send_game_data_pregame(server);
		}
#endif
	}
	mcc_ui_network_update_map(server); /* port: apply pending MCC selection after local admission */
	/* (what Discord shows of a game hosted for internet play, and the
	server browser's listing) */
	p2p_set_game_player_counts(server->game.player_count, server->game.maximum_players);
	network_game_server_list(server);
#ifdef HALO_GAME_BROWSER
	/* (port: OpenCE's lobby status to its clients of 46, in the lobby:
	opence_wire.h) */
	opence_wire_lobby_host_frame();
#endif
#ifdef HALO_GAME_BROWSER
	network_game_server_delta_frame(server);
#endif
	/* (the settings record to machines it waited for: network version 35's) */
	network_game_server_settings_frame(server);
	network_game_server_start_waiting_late_joiners(server);
	network_game_server_late_joiner_replies(server);

	if (network_game_server_game_is_valid(server))
	{
		struct network_connection *new_client_connection = NULL;

		success = network_connection_idle(
			server->connection,
			_connection_dont_timeout,
			&new_client_connection);
		if (success == TRUE)
		{
			if (new_client_connection)
			{
				success = network_game_server_add_new_client(
					server,
					new_client_connection);
				if (success == TRUE)
				{
					struct transport_address client_address;

					network_connection_get_address(
						new_client_connection,
						&client_address,
						NULL);
					network_event(
						"new client connected from ip %s (validation pending)",
						transport_address_to_string(&client_address));
				}
				else
				{
					network_event(
						"failed to add new client connection to the game");
					success = network_server_close_client_connection(
						server->connection,
						new_client_connection);
				}
			}

			success = network_game_server_handle_public_endpoint(server);
			if (success)
			{
				success = network_game_server_handle_client_machines(server);
				if (success)
				{
					switch (server->state)
					{
					case _network_game_server_state_pregame:
						success = network_game_server_idle_pregame_tasks(server);
						break;

					case _network_game_server_state_ingame:
						network_game_server_keep_late_joiners_alive(server);
						break;

					case _network_game_server_state_postgame:
						success = network_game_server_idle_postgame_tasks(server);
						break;

					default:
						network_event("unknown server state");
						success = FALSE;
						break;
					}
				}
				else
				{
					network_event(
						"network_game_server_handle_client_machines() failed");
				}
			}
			else
			{
				network_event(
					"network_game_server_handle_public_endpoint() failed");
			}
		}
		else
		{
			network_event("network_connection_idle() failed");
		}
	}
	else
	{
		network_event("the server's game is invalid");
	}

#ifdef HALO_GAME_BROWSER
	/* the game list (port/linux/src/browser.c): the
	game as its advertisement describes it
	(network_server_message_handler.c) */
	if (success && network_game_server_game_is_valid(server))
	{
		struct network_game *game = network_game_server_get_game(server);

		if (game)
		{
			/* (who is in it, for the list's roster) */
			static struct browser_roster_player roster[BROWSER_HOSTED_ROSTER];
			long roster_count = 0;
			long index;

			for (index = 0; index < (long)NUMBEROF(game->players) && roster_count < BROWSER_HOSTED_ROSTER; index++)
			{
				struct network_player const *player = &game->players[index];

				if (!network_player_is_valid(player))
					continue;
				csmemcpy(roster[roster_count].name, player->name, sizeof(roster[roster_count].name));
				roster[roster_count].team = game->variant.universal_variant.teams == TRUE ? (short)player->team_index : -1;
				roster_count++;
			}
			/* (an MCC map's Workshop item, for the listing) */
			{
				struct mcc_workshop_item item;
				char map_title[BROWSER_MAP_TITLE_LENGTH];

				/* (and the map's own name: its file may be just a number) */
				if (mcc_workshop_listing(game->map.name, &item))
				{
					short catalog = mcc_maps_find(game->map.name);

					if (!mcc_workshop_map_title(game->map.name, catalog != NONE ? mcc_maps_name(catalog) : NULL,
						item.title, map_title, sizeof(map_title)))
					{
						map_title[0] = 0;
					}
					browser_host_workshop(item.id, item.title, map_title);
				}
				else
					browser_host_workshop("", "", "");
			}
			/* (its game type's name, for the listing's "gametype"; a
			built-in without a name of its own, as the engine and teams
			name it: MCC Workshop playlists play "slayer" and "ctf") */
			{
				char gametype[NUMBEROF(game->variant.human_readable_game_description) + 1];

				listing_text(gametype, sizeof(gametype), game->variant.human_readable_game_description,
					NUMBEROF(game->variant.human_readable_game_description));
				browser_host_gametype(gametype, (short)game->variant.game_engine_index,
					game->variant.universal_variant.teams == TRUE,
					game->variant.game_engine_index ? -1 : (int)game->difficulty);
			}
			browser_host_update(
				(unsigned short const *)game->name,
				game->map.name,
				(short)game->variant.game_engine_index,
				game->player_count,
				game->maximum_players,
				network_game_server_get_state(server, NULL) == _network_game_server_state_ingame
					? network_game_server_accepts_late_joins(server)
					: network_game_server_game_is_open(server),
				/* port: (Shadowrun's game type) the rounds to win, its
				variant's score being unused */
				game->variant.game_engine_index == game_engine_shadowrun ?
					(short)game_engine_shadowrun_listed_rounds_to_win() :
					(short)game->variant.universal_variant.score_to_win,
				game->variant.universal_variant.teams == TRUE,
				roster,
				(int)roster_count);
		}
	}
#endif

exit:
	return success;
}

void countdown_timer_update(
	struct countdown_timer *timer)
{
	unsigned long update_time = system_milliseconds();
	/* (the time since, which the milliseconds' wrap leaves right: not
	which time is greater) */
	unsigned long elapsed_time = update_time - timer->last_update_time;

	if (elapsed_time < (unsigned long)timer->time_remaining)
		timer->time_remaining -= (long)elapsed_time;
	else
		timer->time_remaining = 0;

	timer->last_update_time = update_time;

	return;
}

long countdown_timer_get_time_remaining(
	struct countdown_timer *timer)
{
	long time_remaining;
	unsigned long update_time = system_milliseconds();
	unsigned long elapsed_time = update_time - timer->last_update_time;

	if (elapsed_time < (unsigned long)timer->time_remaining)
		timer->time_remaining -= (long)elapsed_time;
	else
		timer->time_remaining = 0;

	time_remaining = timer->time_remaining;
	timer->last_update_time = update_time;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x5F,
		timer->time_remaining >= 0);

	return time_remaining;
}

void countdown_timer_increment(
	struct countdown_timer *timer,
	long adjustment,
	long maximum)
{
	countdown_timer_update(timer);

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x68, adjustment >= 0);

	if (timer->time_remaining + adjustment < adjustment)
	{
		timer->time_remaining = maximum;
	}
	else
	{
		timer->time_remaining += adjustment;
		timer->time_remaining = MIN(timer->time_remaining, maximum);
	}

	match_assert(
		NETWORK_SERVER_MANAGER_FILE,
		0x75,
		timer->time_remaining >= 0);

	return;
}

void countdown_timer_decrement(
	struct countdown_timer *timer,
	long adjustment)
{
	unsigned long update_time = system_milliseconds();
	unsigned long elapsed_time = update_time - timer->last_update_time;

	if (elapsed_time < (unsigned long)timer->time_remaining)
		timer->time_remaining -= (long)elapsed_time;
	else
		timer->time_remaining = 0;

	timer->last_update_time = update_time;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x7E, adjustment >= 0);

	if (timer->time_remaining > adjustment)
		timer->time_remaining -= adjustment;
	else
		timer->time_remaining = 0;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x89,
		timer->time_remaining >= 0);

	return;
}

struct network_connection *network_game_server_get_client_connection(
	struct network_game_server_client_machine *client_machine)
{
	if (client_machine)
		return client_machine->connection;

	return NULL;
}

struct network_connection *network_game_server_get_connection(
	struct network_game_server *server)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x712, server);

	return server->connection;
}

struct network_game *network_game_server_get_game(
	struct network_game_server *server)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x769, server);

	return &server->game;
}

wchar_t *network_game_server_get_game_name(
	struct network_game_server *server)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x1E9, server);

	return server->game.name;
}

boolean network_game_server_set_game_name(
	struct network_game_server *server,
	wchar_t const *name)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x1DD, server);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x1DE, name);

	ustrncpy(server->game.name, name, NETWORK_GAME_NAME_LENGTH - 1);
	server->game.name[NETWORK_GAME_NAME_LENGTH - 1] = 0;

	return FALSE;
}

word network_game_server_get_state(
	struct network_game_server *server,
	short *substate)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x1F2, server);

	if (substate)
		*substate = 0;

	return server->state;
}

void network_game_server_open_game(
	struct network_game_server *server)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x1FC, server);

	SET_FLAG(server->flags, _network_game_server_game_open_bit, TRUE);
	network_server_allow_client_connections(server->connection, TRUE);
	network_event("opening game");

	return;
}

/* port: OpenCE's enemy vehicle entry decided as a round starts
(opence_wire.h): the host's decision (a dedicated server's override, else
the gametype's flag; never on a host that hosts no rules) written to the
round's settings, cooperative_flags bit 4, fixed for the round. With it on,
every joined machine but the host's own whose join did not offer the rule is
dropped as "version too old" first; the start waits for them to go (2
seconds at most), so none is sent the round's settings. Whether to wait */
static boolean network_game_server_opence_round_start(
	struct network_game_server *server)
{
	static unsigned long waiting_since;
	boolean on = (boolean)opence_wire_host_round_rule(&server->game.variant);
	boolean dropping = FALSE;
	long index;

	/* (co-op, a game of no engine, plays no rule) */
	if (server->game.variant.game_engine_index == game_engine_none)
		on = FALSE;
	if (TEST_FLAG(server->game.cooperative_flags, _network_game_cooperative_enemy_vehicle_entry_bit) != on)
		network_event("OpenCE's enemy vehicle entry %s for this round", on ? "on" : "off");
	SET_FLAG(server->game.cooperative_flags, _network_game_cooperative_enemy_vehicle_entry_bit, on);
	if (on)
	{
		for (index = 0; index < MAXIMUM_NETWORK_MACHINE_COUNT; index++)
		{
			struct network_game_server_client_machine *machine = &server->client_machines[index];

			if (machine->machine_index == NONE || !network_game_server_client_machine_is_joined_to_game(server, machine) ||
				network_game_server_client_machine_is_local(server, machine) ||
				!opence_wire_admission_refused(opence_wire_rule_join_bit(_opence_wire_rule_enemy_vehicle_entry),
					opence_wire_host_machine_features(machine->machine_index), FALSE))
			{
				continue;
			}
			if (network_game_server_drop_machine(machine->machine_index, _rejection_code_version_too_old))
			{
				network_event("dropping client machine %lx: the round plays OpenCE's enemy vehicle entry, which it did "
					"not offer", (long)machine->machine_index);
				dropping = TRUE;
			}
		}
	}
	if (!dropping)
	{
		waiting_since = 0;
		return FALSE;
	}
	if (!waiting_since)
		waiting_since = system_milliseconds() | 1;
	if (system_milliseconds() - waiting_since < 2000)
		return TRUE;
	waiting_since = 0;
	return FALSE;
}

/* port: a dedicated server says in its log how long each machine took to
load a game's map, counted from the start sent to the machines, then how long
the whole wait was and which machine the others waited for, and a machine
left out of the game for still loading. Nothing is sent: only the log says it */
static struct
{
	/* when the start was sent (system_milliseconds, 0: no wait timed) */
	unsigned long started;
	unsigned long slowest;
	/* the machine that took longest so far (NONE: none yet), and whether it
	was the server's own */
	long slowest_machine;
	boolean slowest_local;
} network_game_server_load_times = { 0, 0, NONE, FALSE };

static void network_game_server_load_times_start(
	void)
{
	network_game_server_load_times.started = system_milliseconds() | 1;
	network_game_server_load_times.slowest = 0;
	network_game_server_load_times.slowest_machine = NONE;
	network_game_server_load_times.slowest_local = FALSE;
}

static real network_game_server_load_times_seconds(
	unsigned long milliseconds)
{
	return (real)milliseconds / 1000.0f;
}

static unsigned long network_game_server_load_times_elapsed(
	void)
{
	return network_game_server_load_times.started ? system_milliseconds() - network_game_server_load_times.started : 0;
}

/* the machine's players' names, ", " between them, else "machine <n>" */
static void network_game_server_load_times_names(
	struct network_game_server *server,
	long machine_index,
	char *text,
	long size)
{
	long index;
	long length = 0;

	text[0] = 0;
	for (index = 0; index < MAXIMUM_NETWORK_PLAYER_COUNT && length < size - 1; index++)
	{
		struct network_player const *player = &server->game.players[index];
		char name[NETWORK_GAME_SERVER_NAME_TEXT_SIZE];
		int written;

		if (!network_player_is_valid(player) || player->machine_index != machine_index)
			continue;
		network_game_server_player_name_text(player, name, sizeof(name));
		written = snprintf(text + length, (size_t)(size - length), "%s%s", length ? ", " : "", name);
		if (written < 0)
			break;
		length += written;
	}
	if (!text[0])
		snprintf(text, (size_t)size, "machine %ld", machine_index);
}

static void network_game_server_load_times_machine_loaded(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine,
	long still_loading)
{
	unsigned long elapsed = network_game_server_load_times_elapsed();
	boolean local = network_game_server_client_machine_is_local(server, machine);
	char names[128];

	if (!network_game_server_load_times.started)
		return;
	/* (the slowest is weighed for every machine, the server's too, before
	anything is said) */
	if (network_game_server_load_times.slowest_machine == NONE || elapsed >= network_game_server_load_times.slowest)
	{
		network_game_server_load_times.slowest = elapsed;
		network_game_server_load_times.slowest_machine = machine->machine_index;
		network_game_server_load_times.slowest_local = local;
	}
	if (local)
		csstrncpy(names, "the server", sizeof(names) - 1);
	else
		network_game_server_load_times_names(server, machine->machine_index, names, sizeof(names));
	names[sizeof(names) - 1] = 0;
	if (local)
		network_event("load times: %s loaded the map in %.1f s%s", names,
			network_game_server_load_times_seconds(elapsed), still_loading ? "" : ", the last");
	else
		network_event("load times: %s (machine %ld) loaded the map in %.1f s%s", names, (long)machine->machine_index,
			network_game_server_load_times_seconds(elapsed), still_loading ? "" : ", the last");
}

static void network_game_server_load_times_done(
	struct network_game_server *server)
{
	char names[128] = "";

	if (!network_game_server_load_times.started)
		return;
	if (network_game_server_load_times.slowest_local)
		csstrncpy(names, "the server", sizeof(names) - 1);
	else if (network_game_server_load_times.slowest_machine != NONE)
		network_game_server_load_times_names(server, network_game_server_load_times.slowest_machine, names,
			sizeof(names));
	names[sizeof(names) - 1] = 0;
	network_event("load times: the machines took %.1f s to load%s%s%s",
		network_game_server_load_times_seconds(network_game_server_load_times_elapsed()),
		names[0] ? " (the slowest: " : "", names, names[0] ? ")" : "");
	network_game_server_load_times.started = 0;
}

static void network_game_server_load_times_left_out(
	struct network_game_server *server,
	long machine_index)
{
	char names[128];

	if (!network_game_server_load_times.started)
		return;
	network_game_server_load_times_names(server, machine_index, names, sizeof(names));
	network_event("load times: %s (machine %ld) still hadn't loaded the map after %.1f s: left out of the game",
		names, machine_index, network_game_server_load_times_seconds(network_game_server_load_times_elapsed()));
}

boolean network_game_server_start_network_game(
	struct network_game_server *server)
{
	boolean success = TRUE;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x2DE, server);
	/* port: an MCC check still in progress is a successful idle, not a failed
	connection. Keep the countdown pending until its validated settings are sent. */
	if (mcc_ui_network_map_pending(server)) return TRUE;

	/* port: OpenCE's optional rules decided for the round, before its
	settings go out; the machines that cannot play them dropped first
	(network_game_server_opence_round_start) */
	if (server->sent_start_game_message == FALSE && network_game_server_opence_round_start(server))
		return TRUE;
	if (server->sent_start_game_message == FALSE)
	{
		struct message_server_begin_game begin_game = { 0 };
		void *message;

		/* the settings record goes out in pieces */
		/* port: once the settings are out, the start is sent once: a machine
		that missed it (its connection failed, and is closed) is dropped, and
		sent again, the start reached those that loaded it already (which
		refuse a second start) and the wait for the others never began */
		if (network_game_server_send_game_settings_to_all_machines(server, &server->game, sizeof(server->game)) &&
			((message = create_network_game_message(
				_message_server_begin_game,
				&begin_game,
				sizeof(begin_game))) != NULL))
		{
			if (network_game_server_send_message_to_all_machines(server, message))
				network_event("signalling client machines to begin loading for network game");
			else
				network_event("signalling client machines to begin loading for network game (some machines missed it)");
			server->sent_start_game_message = TRUE;
			/* port: a dedicated server times each machine's load */
			if (dedicated_server_active())
				network_game_server_load_times_start();
			csmemcpy(network_game_server_start_players, server->game.players,
				sizeof(network_game_server_start_players));
			success = TRUE;
		}
		else
		{
			network_event("failed to signal client machines to begin loading for network game");
		}
	}

	server->next_update_number = 0;

	return success;
}

static void network_game_server_send_player_quit_messages_ingame(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	long player_index;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x267,
		_network_game_server_state_ingame == server->state);

	for (player_index = 0;
		player_index < MAXIMUM_NETWORK_PLAYER_COUNT;
		player_index++)
	{
		struct network_player *player = &server->game.players[player_index];

		if (network_player_is_valid(player) &&
			player->machine_index == machine->machine_index)
		{
			struct message_server_remove_player_ingame remove_player;
			void *message;

			remove_player.player = *player;
			remove_player.reason = game_time_get() + NETWORK_GAME_PLAYER_QUIT_DELAY;

			error(_error_silent, "sending quit out of game, time = %x", remove_player.reason);

			message = create_network_game_message(
				_message_server_remove_player_ingame,
				&remove_player,
				sizeof(remove_player));
			if (message &&
				!network_game_server_send_message_to_all_machines(server, message))
			{
				network_event(
					"network_game_server_send_message_to_all_machines() failed in network_game_server_handle_message_client_remove_player_request_ingame()");
			}
		}
	}

	return;
}

void network_game_server_switch_to_postgame(
	struct network_game_server *server)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x2FF, server);

	if (server->state == _network_game_server_state_ingame)
	{
		struct message_server_game_over game_over = { 0 };
		void *message;

		server->state = _network_game_server_state_postgame;

		message = create_network_game_message(
			_message_server_game_over,
			&game_over,
			sizeof(game_over));
		if (message)
		{
			if (network_game_server_send_message_to_all_machines(server, message))
				network_event("server sent message_game_over to all clients");
			else
				network_event("failed to signal all client machines to switch to postgame");
		}
		else
		{
			network_event("failed to create a _message_type_server_game_over message");
		}
	}

	return;
}

boolean network_game_server_graceful_shutdown(
	struct network_game_server *server)
{
	boolean success = FALSE;
	void *message = NULL;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x39F, server);

	switch (network_game_server_get_state(server, NULL))
	{
		case _network_game_server_state_pregame:
		{
			struct message_server_graceful_game_exit_pregame exit_pregame = { 0 };

			message = create_network_game_message(
				_message_server_graceful_game_exit_pregame,
				&exit_pregame,
				sizeof(exit_pregame));
			if (!message)
				network_event("failed to create a message_server_graceful_game_exit_pregame");
		}
		break;

		case _network_game_server_state_postgame:
		{
			struct message_server_graceful_game_exit_postgame exit_postgame = { 0 };

			message = create_network_game_message(
				_message_server_graceful_game_exit_postgame,
				&exit_postgame,
				sizeof(exit_postgame));
			if (!message)
				network_event("failed to create a message_server_graceful_game_exit_postgame");
		}
		break;
	}

	if (message)
	{
		success = network_game_server_send_message_to_all_machines(server, message);
		if (success == TRUE)
		{
			network_event(
				"server closing down; all client machines were properly informed");
		}
		else
		{
			network_event(
				"server going down, but failed to properly inform all client machines");
		}
	}

	return success;
}

void countdown_timer_set_time_remaining(
	struct countdown_timer *timer,
	long time_remaining)
{
	unsigned long update_time = system_milliseconds();

	timer->time_remaining = time_remaining;
	timer->last_update_time = update_time;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x95, timer->time_remaining >= 0);

	return;
}

void network_game_server_client_machine_is_precached(
	struct network_game_server *server,
	struct network_game_server_client_machine *client_machine,
	char const *map_name)
{
	char const *multiplayer_map_name = main_get_multiplayer_map_name();

	if (!csstrcmp(multiplayer_map_name, map_name))
		SET_FLAG(client_machine->flags, _network_client_machine_precached_bit, TRUE);

	return;
}

boolean network_game_server_game_is_open(
	struct network_game_server *server)
{
	boolean game_is_open;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x214, server);

	game_is_open = TEST_FLAG(server->flags, _network_game_server_game_open_bit);
	/* port: the game stays open in progress (a machine may join it), but
	not while the machines load it, nor once it is over */
	if ((server->state == _network_game_server_state_pregame && server->sent_start_game_message) ||
		server->state == _network_game_server_state_postgame)
	{
		game_is_open = FALSE;
	}

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x217,
		(TRUE == game_is_open) || (FALSE == game_is_open));

	return game_is_open;
}

/* port: whether the host's game is being played (not its lobby, before or
after one) */
boolean network_game_server_playing(
	struct network_game_server *server)
{
	return server->state == _network_game_server_state_ingame;
}

/* port: whether the machines are loading the game (its start sent, still
in the pregame) */
boolean network_game_server_game_is_loading(
	struct network_game_server *server)
{
	return server->state == _network_game_server_state_pregame && server->sent_start_game_message;
}

boolean network_game_server_game_is_valid(
	struct network_game_server *server)
{
	boolean game_is_valid;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x220, server);

	game_is_valid = TEST_FLAG(server->flags, _network_game_server_game_valid_bit);

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x223,
		(TRUE == game_is_valid) || (FALSE == game_is_valid));

	return game_is_valid;
}

/* port: why network_game_server_accept_client_machine_into_game last
refused a machine: a banned one's, or one dropped for cheating, is told it
is kept out (_rejection_code_blacklisted_machine); one past the limit on
the machines of one address, that its address has too many (OpenCE's code
for it, which network_client_manager.c says plainly); any other, that the
game is not open */
static short network_game_server_refusal_code = _rejection_code_game_is_closed;
#define NETWORK_GAME_SERVER_REJECTION_CODE_ADDRESS_FULL 13

short network_game_server_last_refusal_code(
	void)
{
	return network_game_server_refusal_code;
}

boolean network_game_server_accept_client_machine_into_game(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	boolean success = FALSE;
	long machine_index;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x3DA, server);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x3DB, machine);

	/* port: into its own slot (network_game_server_add_new_client numbered
	it by it), not the first free one: another connection's slot gave two
	machines one index */
	machine_index = machine->machine_index;
	network_game_server_refusal_code = _rejection_code_game_is_closed;
	/* port: not a machine of an address dropped for cheating */
	{
		struct transport_address address = { { { 0 } } };
		long index;

		network_connection_get_address(machine->connection, &address, FALSE);
		for (index = 0; index < MAXIMUM_KICKED_ADDRESSES && address.address.long_words[0]; index++)
		{
			if (network_game_server_kicked_addresses[index] == address.address.long_words[0])
			{
				network_event("refusing a machine @ %s: dropped from this game for cheating",
					transport_address_to_string(&address));
				network_game_server_refusal_code = _rejection_code_blacklisted_machine;
				return FALSE;
			}
		}
#ifdef HALO_GAME_BROWSER
		/* (and none while the host's joins are locked: sv_lock, host_rules.c;
		the host's own client is never kept out) */
		if (!network_game_server_client_machine_is_local(server, machine) &&
			address.address.long_words[0] != IPV4_LOOPBACK_ADDRESS && host_rules_joins_locked())
		{
			network_event("refusing a machine @ %s: joins are locked (sv_lock)", transport_address_to_string(&address));
			network_game_server_refusal_code = _rejection_code_game_is_closed;
			return FALSE;
		}
		/* (and, in a game with a password, none that came from the
		internet straight to the game's port, as a system link join does: the
		password is asked for by the invite, which an internet play peer
		came through, and a join request carries none. A LAN's machines, and
		a game without a password, as ever: network_rules.h) */
		if (!network_game_server_client_machine_is_local(server, machine) &&
			address.address.long_words[0] != IPV4_LOOPBACK_ADDRESS &&
			network_rules_join_password_refused((uint32_t)address.address.long_words[0],
				p2p_hosting_has_password()))
		{
			network_event("refusing a machine @ %s: the game has a password, and the machine did not come "
				"through its invite", transport_address_to_string(&address));
			network_game_server_refusal_code = _rejection_code_bad_password;
			return FALSE;
		}
#endif
		/* (and none in Stubbs mode, which hosts no online games yet:
		port/linux/game/stubbs_multiplayer.c) */
		if (stubbs_mode_active() && !network_game_server_client_machine_is_local(server, machine) &&
			address.address.long_words[0] != IPV4_LOOPBACK_ADDRESS && stubbs_multiplayer_remote_machine_refused())
		{
			network_game_server_refusal_code = _rejection_code_game_is_closed;
			return FALSE;
		}
#ifdef HALO_HALO2
		/* (and none in Halo 2 mode, which hosts no online games yet:
		port/linux/game/halo2_mode.c) */
		if (halo2_mode_active() && !network_game_server_client_machine_is_local(server, machine) &&
			address.address.long_words[0] != IPV4_LOOPBACK_ADDRESS && halo2_mode_remote_machine_refused((unsigned long)address.address.long_words[0]))
		{
			network_game_server_refusal_code = _rejection_code_game_is_closed;
			return FALSE;
		}
#endif
		/* (and not one the host banned: its address or hardware id in
		bans.txt) */
		/* (the host's own client, which connects from 127.0.0.1, never) */
		if (!network_game_server_client_machine_is_local(server, machine) &&
			address.address.long_words[0] != IPV4_LOOPBACK_ADDRESS &&
			network_distributed_banned(address.address.long_words[0],
				VALID_INDEX(machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) ?
					network_game_server_hardware_ids[machine_index] : ""))
		{
			network_event("refusing a machine @ %s: banned (bans.txt)", transport_address_to_string(&address));
			network_game_server_refusal_code = _rejection_code_blacklisted_machine;
			return FALSE;
		}
		/* (and not one past the limit on the machines of an address, by
		the address the internet has: internet play's stand-ins, one a
		peer, are counted by the peer's real one; a local network's never.
		A machine of the same stand-in, joining again, takes its old one's
		place below, and is not counted with it) */
		if (!network_game_server_client_machine_is_local(server, machine) &&
			address.address.long_words[0] != IPV4_LOOPBACK_ADDRESS &&
			network_distributed_address_limit() > 0)
		{
			unsigned long others[MAXIMUM_NETWORK_MACHINE_COUNT];
			short count = 0;
			long other_index;

			for (other_index = 0; other_index < MAXIMUM_NETWORK_MACHINE_COUNT; other_index++)
			{
				struct network_game_server_client_machine *other = &server->client_machines[other_index];

				if (other != machine &&
					network_game_server_client_machine_is_joined_to_game(server, other) &&
					!network_game_server_client_machine_is_local(server, other) &&
					network_game_server_client_machine_addresses[other_index] != address.address.long_words[0])
				{
					others[count++] = network_game_server_client_machine_addresses[other_index];
				}
			}
			if (network_distributed_address_full(address.address.long_words[0], others, count))
			{
				network_event("refusing a machine @ %s: %ld machines of its address are in the game already "
					"(network.max_machines_per_address)",
					transport_address_to_string(&address), network_distributed_address_limit());
				network_game_server_refusal_code = NETWORK_GAME_SERVER_REJECTION_CODE_ADDRESS_FULL;
				return FALSE;
			}
		}
	}
	/* port: OpenCE's optional rules (source/networking/opence_wire.h): while
	the game needs one (the next round's decision in the lobby, the round's
	once it starts), a machine whose join word did not offer it is refused
	as "version too old", as an OpenCE host of 45 does; the host's own
	machine never */
	if (opence_wire_host_admission_refused(machine_index, network_game_server_client_machine_is_local(server, machine)))
	{
		network_event("refusing a machine: the game plays OpenCE's enemy vehicle entry, which its join did not offer");
		network_game_server_refusal_code = _rejection_code_version_too_old;
		return FALSE;
	}
	/* (a kick asked for the slot's machine before is not this one's) */
	if (VALID_INDEX(machine_index, MAXIMUM_NETWORK_MACHINE_COUNT))
		network_game_server_kick_pending[machine_index] = _kick_none;
	if (VALID_INDEX(machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) &&
		machine == &server->client_machines[machine_index])
	{
		if (!network_machine_is_valid(&server->game.machines[machine_index]))
		{
			struct network_machine new_machine;

			csmemcpy(
				&new_machine,
				&server->game.machines[machine_index],
				sizeof(new_machine));
			new_machine.machine_index = (char)machine_index;

			success = network_game_add_machine(&server->game, &new_machine);
			if (success == TRUE)
			{
				struct transport_address address = { { { 0 } } };

				network_connection_get_address(
					machine->connection,
					&address,
					FALSE);

				network_event(
					"server added machine @ %s to the game at machine index #%d",
					transport_address_to_string(&address),
					machine_index);

				SET_FLAG(
					machine->flags,
					_network_client_machine_validated_bit,
					TRUE);
				machine->machine_index = (short)machine_index;

				/* port: a machine that joins again from its address before
				its old connection is found dead: the old one goes (the
				datagrams from the address are the new one's, and were taken
				for the old slot's). Two machines of one address are not in a
				game: the client's port is fixed, and internet play gives each
				machine its own address. */
				{
					long other_index;

					for (other_index = 0; other_index < MAXIMUM_NETWORK_MACHINE_COUNT; other_index++)
					{
						struct network_game_server_client_machine *other = &server->client_machines[other_index];

						if (other != machine &&
							/* (not on this computer's loopback, 127/8: copies
							of the game on the host's own computer, told
							apart by their ports, network_game_server_get_
							client_machine_at_datagram_source; nothing from
							elsewhere has such an address) */
							(address.address.long_words[0] >> 24) != 127 &&
							network_game_server_client_machine_is_joined_to_game(server, other) &&
							network_game_server_client_machine_addresses[other_index] == address.address.long_words[0] &&
							!network_game_server_client_machine_is_local(server, other) &&
							/* (not a virtual machine: a Custom Edition client
							of the same address, another machine) */
							!network_game_server_client_machine_is_virtual(other))
						{
							network_event("machine #%ld joined from the address of machine #%ld, which is dropped",
								machine_index, other_index);
							network_game_server_drop_client_machine(server, other);
						}
					}
				}
				network_game_server_client_machine_addresses[machine_index] = address.address.long_words[0];
				network_game_server_forget_datagram_port(machine_index);
				network_game_server_client_machine_join_times[machine_index] = system_milliseconds();
				network_game_server_late_joiner_pick_times[machine_index] = 0;
				network_game_server_late_joiner_reply_times[machine_index] = 0;
				network_game_server_late_joiner_reply_due[machine_index] = FALSE;
				network_distributed_lobby_budget_reset(machine_index);
			}
			else
			{
				network_event(
					"network_game_add_machine() failed in network_game_server_accept_client_machine_into_game()");
			}
		}
	}

	if (!success)
	{
		network_event(
			"network_game_server_accept_client_machine_into_game() failed to find an available opening for the new machine");
	}

	return success;
}

boolean network_game_server_client_machine_is_joined_to_game(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x3CD, server);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x3CE, machine);

	return TEST_FLAG(machine->flags, _network_client_machine_validated_bit);
}

boolean network_game_server_switch_machine_from_postgame_to_pregame(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x547, server && machine);

	network_event(
		"machine #%d has successfully switched to pregame",
		machine->machine_index);
	SET_FLAG(machine->flags, _network_client_machine_level_loaded_bit, FALSE);
	/* port: a new lobby, a new budget for its lobby messages */
	network_distributed_lobby_budget_reset(machine->machine_index);

	return TRUE;
}

void network_game_server_all_machines_have_loaded(
	struct network_game_server *server)
{
	long client_machine_index;

	network_event("all machines have successfully loaded");
	network_game_server_load_times_done(server);

	server->state = _network_game_server_state_ingame;
	server->time_of_first_client_loading_completion = 0;
	/* (the machines that loaded first waited in silence: their timeouts
	start now) */
	for (client_machine_index = 0;
		client_machine_index < MAXIMUM_NETWORK_MACHINE_COUNT;
		client_machine_index++)
	{
		struct network_game_server_client_machine *client_machine =
			&server->client_machines[client_machine_index];

		if (network_game_server_client_machine_is_joined_to_game(server, client_machine))
			network_game_server_client_machine_heard(server, client_machine);
		/* (the host's game update every tick for the game's first second) */
		network_game_server_frequent_updates_until[client_machine_index] =
			server->next_update_number + TICKS_PER_SECOND;
	}
	network_game_server_remove_players_gone_while_loading(server);
	server->game.local_data.game_objects_loaded = global_network_game_client_get()
		? network_game_client_get_game(global_network_game_client_get())->local_data.game_objects_loaded
		: FALSE;

	match_vassert(NETWORK_SERVER_MANAGER_FILE, 0x4E0, server->game.local_data.game_objects_loaded,
		"local game data not loaded");

	return;
}

void network_game_server_client_machine_game_loading_complete(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	boolean all_machines_loaded = TRUE;
	long client_machine_index;
	long loading_machine_count = 0;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x4ED, server);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x4EE, machine);

	/* port: not in the lobby, before the game starts: the wait for the
	others would have run out by the start */
	if (!server->sent_start_game_message)
	{
		network_event("ignoring machine #%d's load before the game started", machine->machine_index);
		return;
	}

	SET_FLAG(machine->flags, _network_client_machine_level_loaded_bit, TRUE);
	/* port: when, for its first frames' grace */
	network_game_server_client_machine_loaded_times[machine->machine_index] = system_milliseconds();
	network_game_server_client_machine_first_frames_begin(machine);
	if (!server->time_of_first_client_loading_completion)
		server->time_of_first_client_loading_completion = system_milliseconds();

	for (client_machine_index = 0;
		client_machine_index < MAXIMUM_NETWORK_MACHINE_COUNT;
		client_machine_index++)
	{
		struct network_game_server_client_machine *client_machine =
			&server->client_machines[client_machine_index];

		/* (the machines in the game: not a connection that has not joined) */
		if (network_game_server_client_machine_is_joined_to_game(server, client_machine) &&
			!TEST_FLAG(client_machine->flags, _network_client_machine_level_loaded_bit))
		{
			loading_machine_count++;
			all_machines_loaded = FALSE;
		}
	}

	/* a line per machine still loading, each time one finishes, is 8,000
	lines as 128 machines load, and the host writes its log a line at a time */
	if (loading_machine_count)
	{
		network_event("still waiting for machines to finish loading (%ld left)", loading_machine_count);
	}
	network_game_server_load_times_machine_loaded(server, machine, loading_machine_count);

	if (all_machines_loaded == TRUE)
		network_game_server_all_machines_have_loaded(server);

	return;
}

/* port: the machines still loading the game have gone (a machine that left,
the last it waited for, left it waiting out the wait for the others) */
static void network_game_server_check_loading_complete(
	struct network_game_server *server)
{
	long client_machine_index;

	if (server->state != _network_game_server_state_pregame ||
		!server->sent_start_game_message ||
		!server->time_of_first_client_loading_completion)
	{
		return;
	}
	for (client_machine_index = 0;
		client_machine_index < MAXIMUM_NETWORK_MACHINE_COUNT;
		client_machine_index++)
	{
		struct network_game_server_client_machine *client_machine =
			&server->client_machines[client_machine_index];

		if (network_game_server_client_machine_is_joined_to_game(server, client_machine) &&
			!TEST_FLAG(client_machine->flags, _network_client_machine_level_loaded_bit))
		{
			return;
		}
	}
	network_game_server_all_machines_have_loaded(server);
}

static boolean network_game_server_same_player(
	struct network_player const *player0,
	struct network_player const *player1);
static boolean network_game_server_player_among(
	struct network_player const *player,
	struct network_player *players,
	long count);

/* port: the players of the machines that left while the game loaded: every
machine spawned them from the settings the game started with, and none was
told they quit (the server was in the pregame, which sends no quit messages):
they quit now */
static void network_game_server_remove_players_gone_while_loading(
	struct network_game_server *server)
{
	long count = (long)NUMBEROF(server->game.players);
	long index;

	for (index = 0; index < count; index++)
	{
		struct network_player *player = &network_game_server_start_players[index];
		struct message_server_remove_player_ingame remove_player;
		void *message;

		if (!network_player_is_valid(player) || network_game_server_player_among(player, server->game.players, count))
			continue;
		remove_player.player = *player;
		remove_player.reason = game_time_get() + NETWORK_GAME_PLAYER_QUIT_DELAY;
		message = create_network_game_message(_message_server_remove_player_ingame, &remove_player,
			sizeof(remove_player));
		if (message && !network_game_server_send_message_to_all_machines(server, message))
			network_event("some machines missed the quit of a player gone while the game loaded");
		network_event("a player gone while the game loaded quits (machine #%d / controller #%d)",
			player->machine_index, player->controller_index);
	}
	csmemset(network_game_server_start_players, NONE, sizeof(network_game_server_start_players));
}

void network_game_server_handle_client_update_packet(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine,
	struct message_client_game_update *message_packet)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x51E, server);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x51F, machine);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x520, message_packet);

	/* (a client's out of sync, the update number's top bit, was the
	lockstep netcode's, and ended the game: the distributed netcode's machines
	are never in sync, and the host's game is the game) */
	if ((message_packet->update_number & CLIENT_UPDATE_SEQUENCE_NUMBER_MASK) <
		machine->last_received_update_sequence_number)
	{
		/* (a datagram overtaken by a newer: dropped without a line in the
		log for each, ten times a second from every machine) */
	}
	else if (message_packet->player_count < 0 ||
		message_packet->player_count > MAXIMUM_PLAYERS_PER_MACHINE)
	{
		network_event(
			"client update packet from machine #%d had a bad player count; ignoring",
			machine->machine_index);
	}
	else
	{
		struct player_action actions[MAXIMUM_PLAYERS_PER_MACHINE] = { 0 };
		long player_index;

		for (player_index = 0;
			player_index < message_packet->player_count;
			player_index++)
		{
			actions[player_index] = message_packet->actions[player_index];
		}

		update_server_handle_client_update(machine->machine_index, actions);

		machine->last_received_update_sequence_number =
			message_packet->update_number & CLIENT_UPDATE_SEQUENCE_NUMBER_MASK;
	}

	return;
}

boolean network_game_server_add_player_to_game(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine,
	struct network_player *player)
{
	boolean success;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x46C, server);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x46D, machine);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x46E, player);

	if (machine->machine_index == player->machine_index)
	{
		/* port: the smaller team (the Xbox game took turns with a counter of
		its own, which a failed add or an earlier game moved on) */
		{
			long player_count_by_team[NUMBER_OF_MULTIPLAYER_TEAMS] = { 0, 0 };
			long player_index;

			for (player_index = 0; player_index < MAXIMUM_NETWORK_PLAYER_COUNT; player_index++)
			{
				struct network_player *other_player = &server->game.players[player_index];

				if (network_player_is_valid(other_player) &&
					VALID_INDEX(other_player->team_index, NUMBER_OF_MULTIPLAYER_TEAMS))
				{
					player_count_by_team[other_player->team_index]++;
				}
			}
			player->team_index = player_count_by_team[1] < player_count_by_team[0] ? 1 : 0;
		}

		/* (the name comes from the wire) */
		player->name[NETWORK_PLAYER_NAME_LENGTH - 1] = 0;
		if (!player->name[0])
			get_unique_random_name(server, player);

		if (!player_name_is_unique(server, player->name))
			get_unique_random_name(server, player);

		if (player->primary_color_index == NONE)
			get_unique_random_color(server, player);

		/* (the host chooses the player's slot, which is its datum on every
		machine: network_game_add_player) */
		player->player_list_index = NONE;
		success = network_game_add_player(&server->game, player);
		if (success == TRUE)
		{
			network_event(
				"server added player from machine #%d at controller index #%d to the game",
				player->machine_index,
				player->controller_index);
		}
		else
		{
			network_event(
				"network_game_add_player() failed in network_game_server_add_player_to_game()");
		}
	}
	else
	{
		network_event(
			"client machine tried to add a player with a non-matching machine identifier");
		success = FALSE;
	}

	return success;
}

void network_game_server_update_ticks(
	struct network_game_server *server,
	short tick_count)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x553, server);

	/* port: (Shadowrun) its capacity in the log as it changes */
	network_game_server_capacity_log(server);
	switch (network_game_server_get_state(server, NULL))
	{
		case _network_game_server_state_ingame:
		{
			struct network_game_server_client_machine *client_machine = NULL;
			long client_machine_index;
			short tick_index;

			for (tick_index = 0; tick_index < tick_count; tick_index++)
			{
				struct message_server_game_update game_update;
				long update_number = server->next_update_number++;
				void *message;

				update_server_next_update();

				/* (the distributed netcode relays the actions unreliably, each
				tick's buttons with the next ticks', network_distributed.c: this
				update only keeps the clients' count of the host's ticks and
				gives them the host's time, which is all they read of it; with
				no players, none of its actions is sent or read) */
				game_update.update_number = update_number;
				game_update.random_seed = 0;
				game_update.game_time = game_time_get();
				game_update.unknown0C = 0;
				game_update.player_count = 0;

				message = create_network_game_message(
					_message_server_game_update,
					&game_update,
					sizeof(game_update));
				/* port: a machine takes only the update's number and time (its
				clock starts with the first, and follows the host's time), not a
				reliable message and its acknowledgement every tick: every tick
				for a machine's first second in the game, then once a second (a
				machine still loading the game in progress gets none, as it gets
				none of the game's messages) */
				if (message)
				{
					boolean sent = TRUE;

					for (client_machine_index = 0;
						client_machine_index < MAXIMUM_NETWORK_MACHINE_COUNT;
						client_machine_index++)
					{
						struct network_game_server_client_machine *machine =
							&server->client_machines[client_machine_index];

						if (network_game_server_client_machine_is_joined_to_game(server, machine) &&
							TEST_FLAG(machine->flags, _network_client_machine_level_loaded_bit) &&
							(update_number < network_game_server_frequent_updates_until[client_machine_index] ||
								update_number % TICKS_PER_SECOND == 0) &&
							/* (port: not a virtual machine's: it has none) */
							machine->connection && network_connection_active(machine->connection) &&
							!network_game_server_send_message_to_client_machine(server, machine, message))
						{
							sent = FALSE;
						}
					}
					if (!sent)
					{
						network_event(
							"server failed to send game update message to all machines; client machine may be out of sync");
					}
				}
			}

#ifdef HALO_GAME_BROWSER
			/* port: a Bomb game type, or a pack's map of an unlisted build,
			adds no player of a machine still in its Delta handshake's
			window: it loads nothing of the game until it is known to have
			what the game needs (else it is dropped,
			network_game_server_delta_refusals) */
			if (network_game_server_delta_only(server))
			{
				long machine_index = server->queued_player_valid ? server->queued_player.machine_index :
					server->waiting_player_count > 0 ? server->waiting_players[0].machine_index : NONE;

				if (VALID_INDEX(machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) &&
					delta_peer_game_machine_pending(machine_index))
				{
					break;
				}
			}
#endif
			if (!server->queued_player_valid && server->waiting_player_count > 0)
			{
				csmemcpy(&server->queued_player, &server->waiting_players[0], sizeof(server->queued_player));
				server->waiting_player_count--;
				csmemmove(
					&server->waiting_players[0],
					&server->waiting_players[1],
					server->waiting_player_count * sizeof(struct network_player));
				server->queued_player_valid = TRUE;
			}
			if (server->queued_player_valid)
			{
				/* (a machine's slot is its index; the handlers queued only a
				machine's own players) */
				client_machine_index = server->queued_player.machine_index;
				if (VALID_INDEX(client_machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) &&
					network_game_server_client_machine_is_joined_to_game(server,
						&server->client_machines[client_machine_index]))
				{
					client_machine = &server->client_machines[client_machine_index];
				}

				if (client_machine &&
					network_game_server_machine_may_add_player_ingame(server, client_machine_index) &&
					network_game_server_add_player_to_game(
						server,
						client_machine,
						&server->queued_player))
				{
					if (!network_game_server_client_machine_is_local(server, client_machine) &&
						!network_game_server_client_machine_is_virtual(client_machine))
					{
						short *count = network_game_server_ingame_addition_count(
							network_game_server_client_machine_addresses[client_machine_index], TRUE);

						if (count)
							(*count)++;
					}
					if (!network_game_server_send_player_joined_info_ingame(
						server,
						&server->queued_player))
					{
						network_event(
							"network_game_server_send_player_joined_info_ingame() failed in network_game_server_handle_message_client_add_player_request_ingame()");
					}
					/* a machine joining the game in progress, its players all in:
					it loads the game now */
					if (!TEST_FLAG(client_machine->flags, _network_client_machine_level_loaded_bit) &&
						!TEST_FLAG(client_machine->flags, _network_client_machine_started_late_bit) &&
						!network_game_server_machine_has_waiting_players(server, client_machine->machine_index))
					{
						network_game_server_start_late_joiner(server, client_machine);
					}
					/* port: one that waits for its other players (split screen)
					is sent its players, so its pregame screen shows the ones
					that joined, and they can change their profile and team
					there (network_game_server_late_joiner_player_settings) */
					network_game_server_show_late_joiner_players(server, client_machine);
				}
				else
				{
					network_event("server failed to add a network player in-game");
					/* port: a machine joining the game in progress whose last
					player could not join (the game is full): started with those
					that did, or refused, not left waiting for ever */
					if (client_machine &&
						!TEST_FLAG(client_machine->flags, _network_client_machine_level_loaded_bit) &&
						!TEST_FLAG(client_machine->flags, _network_client_machine_started_late_bit) &&
						!network_game_server_machine_has_waiting_players(server, client_machine->machine_index))
					{
						if (network_game_server_machine_has_players(server, client_machine->machine_index))
							network_game_server_start_late_joiner(server, client_machine);
						else
							network_game_server_refuse_late_joiner(server, client_machine, _rejection_code_game_is_full);
					}
				}

				server->queued_player_valid = FALSE;
			}
		}
		break;

		case _network_game_server_state_postgame:
			game_engine_update();
			break;
	}

	return;
}

/* ---------- joining a game in progress (the distributed netcode's)

A machine may join a distributed game in progress: the host keeps the game
open, accepts the machine's join as in the pregame, and adds its players as
it adds a player in game (every machine in the game spawns them, told by
_message_server_add_player_ingame). Then the host sends the machine alone
the settings and the start, with its game time, and the machine loads the
game and runs its clock from there; the distributed netcode gives it the
host's objects when it has loaded (network_objects.c). Until then the
machine hears none of the game's messages (network_game_server_send_message_to_all_machines),
which a machine in the pregame would refuse. */

boolean network_game_server_accepts_late_joins(
	struct network_game_server *server)
{
	/* (and a player can join it: a machine none of whose players can is
	refused, network_game_server_refuse_late_joiner) */
	return server->state == _network_game_server_state_ingame &&
		network_game_server_game_is_open(server) &&
		network_game_has_free_player_slot(&server->game);
}

/* port: (Shadowrun) why the host's game takes no more joins (NULL while it
takes them), and a line in the log whenever that, the game's most players,
its players or its machines change: the advertisement's open flag and the
join's admission read the same */
static char const *network_game_server_closed_reason(
	struct network_game_server *server)
{
	struct network_game *game = &server->game;

	if (server->state == _network_game_server_state_postgame)
		return "the game is over";
	if (network_game_server_game_is_loading(server))
		return "the machines are loading the game";
	if (!network_game_server_game_is_open(server))
		return "the host closed it";
	if (game->player_count >= game->maximum_players)
		return "the game's most players";
#ifdef HALO_CONSOLE_HOST_PLAYERS
	if (game->player_count >= HALO_CONSOLE_HOST_PLAYERS)
		return "the console's hosting limit";
#endif
	if (!network_game_has_free_player_slot(game))
		return "no free player slot";
	return NULL;
}

void network_game_server_capacity_log(
	struct network_game_server *server)
{
	static int last_open = -1, last_players = -1, last_machines = -1, last_maximum = -1;
	char const *reason;
	int open;

	if (!server || !shadowrun_mode_active())
		return;
	reason = network_game_server_closed_reason(server);
	open = reason == NULL;
	if (open == last_open && server->game.player_count == last_players &&
		server->game.machine_count == last_machines && server->game.maximum_players == last_maximum)
	{
		return;
	}
	last_open = open;
	last_players = server->game.player_count;
	last_machines = server->game.machine_count;
	last_maximum = server->game.maximum_players;
	network_event("capacity: %s, %d of %d players, %d machines (at most %d)%s%s",
		open ? "open" : "closed", last_players, last_maximum, last_machines,
		(int)MAXIMUM_NETWORK_MACHINE_COUNT, reason ? ": " : "", reason ? reason : "");
}

boolean network_game_server_client_machine_is_loaded(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	(void)server;
	return TEST_FLAG(machine->flags, _network_client_machine_level_loaded_bit);
}

/* whether players of the machine are still waiting to be added (after the
one being added) */
static boolean network_game_server_machine_has_waiting_players(
	struct network_game_server *server,
	long machine_index)
{
	long index;

	for (index = 0; index < server->waiting_player_count; index++)
	{
		if (server->waiting_players[index].machine_index == machine_index)
			return TRUE;
	}
	return FALSE;
}

/* whether players of the machine are in the game */
static boolean network_game_server_machine_has_players(
	struct network_game_server *server,
	long machine_index)
{
	long index;

	for (index = 0; index < MAXIMUM_NETWORK_PLAYER_COUNT; index++)
	{
		if (network_player_is_valid(&server->game.players[index]) &&
			server->game.players[index].machine_index == machine_index)
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* a machine joining the game in progress none of whose players could join
(the game filled up): told the game is full, and let go */
static void network_game_server_refuse_late_joiner(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine,
	word reason)
{
	struct message_server_machine_rejected rejection = { reason };
	struct network_message *message;

	network_event("refusing machine #%d: no player of it can join the game", machine->machine_index);
	message = create_network_game_message(_message_server_machine_rejected, &rejection, sizeof(rejection));
	if (message)
		network_game_server_send_message_to_client_machine(server, machine, message);
	network_game_server_drop_client_machine(server, machine);
}

/* the players in the settings each machine joining the game in progress
was started with (by machine index): those added and gone while it loaded
it, whose messages it did not hear, it is told of once it has. The host's
alone: allocated with the game (network_game_server_late_joiners_allocate,
from network_game_server_create), so that a machine that only joins doesn't
carry it; NULL otherwise, or if there was no memory for it in a
split-screen game (network_game_server_create hosts no other game without
it) */
static struct network_player (*late_joiner_players)[NUMBEROF(((struct network_game *)0)->players)];

static boolean network_game_server_late_joiners_allocate(
	void)
{
	unsigned long size = MAXIMUM_NETWORK_MACHINE_COUNT * sizeof(*late_joiner_players);

	if (late_joiner_players)
		return TRUE;
	late_joiner_players = system_malloc(size);
#ifdef HALO_XBOX_CONSOLE
	{ void xbox_memory_heap_allocation(char const *file, long line, unsigned long size, void const *address);
	  xbox_memory_heap_allocation("network_server_manager.c (late joiners)", 0, size, late_joiner_players); }
#endif
	if (!late_joiner_players)
	{
		error(_error_silent, "network server: no memory for the late joiners' players (%lu KB)", size / 1024);
		return FALSE;
	}
	csmemset(late_joiner_players, 0, size);
	return TRUE;
}

static void network_game_server_late_joiners_free(
	void)
{
	if (late_joiner_players)
		system_free(late_joiner_players);
	late_joiner_players = NULL;
}

static boolean network_game_server_same_player(
	struct network_player const *player0,
	struct network_player const *player1)
{
	return player0->machine_index == player1->machine_index &&
		player0->controller_index == player1->controller_index &&
		player0->player_list_index == player1->player_list_index;
}

/* whether the player is valid and one of the players */
static boolean network_game_server_player_among(
	struct network_player const *player,
	struct network_player *players,
	long count)
{
	long index;

	for (index = 0; index < count; index++)
	{
		if (network_player_is_valid(&players[index]) && network_game_server_same_player(&players[index], player))
			return TRUE;
	}
	return FALSE;
}

/* whether a valid one of the players is of the player's machine and
controller (a client finds the player to remove by those alone) */
static boolean network_game_server_player_seat_among(
	struct network_player const *player,
	struct network_player *players,
	long count)
{
	long index;

	for (index = 0; index < count; index++)
	{
		if (network_player_is_valid(&players[index]) &&
			players[index].machine_index == player->machine_index &&
			players[index].controller_index == player->controller_index)
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* port: a machine joining the game in progress after a player quit it: the
quitter's datum stays until the game ends (on the scoreboard, his kills and
deaths), but he was not in the settings the machine was started with, and
it lets go of the statistics of a player it does not have. So it is told of
him as a machine there at his quit was: added at his slot, and quit at once
(a later player in that slot takes it, network_game_spawn_player). Not one
whose machine and controller a player of the game or the joining machine
has now, whom the quit would name */
static void network_game_server_tell_late_joiner_of_quitters(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine,
	struct network_player *started,
	long count)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (!player_data || !player_data->valid)
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		struct network_player quitter = player->network_player_data;
		struct message_server_remove_player_ingame remove_player;
		void *message;

		if (slot >= count || player->quit_out_of_game_time == NONE ||
			network_player_is_valid(&server->game.players[slot]) ||
			!network_player_is_valid(&quitter) || quitter.machine_index == machine->machine_index ||
			network_game_server_player_seat_among(&quitter, server->game.players, count) ||
			network_game_server_player_seat_among(&quitter, started, count))
		{
			continue;
		}
		quitter.player_list_index = (char)slot;
		message = create_network_game_message(_message_server_add_player_ingame, &quitter, sizeof(quitter));
		if (!message || !network_game_server_send_message_to_client_machine(server, machine, message))
			continue;
		remove_player.player = quitter;
		remove_player.reason = player->quit_out_of_game_time;
		message = create_network_game_message(_message_server_remove_player_ingame, &remove_player,
			sizeof(remove_player));
		if (message)
			network_game_server_send_message_to_client_machine(server, machine, message);
		network_event("told machine #%d of a player who quit before it joined (slot %ld, machine #%d / controller #%d)",
			machine->machine_index, slot, quitter.machine_index, quitter.controller_index);
	}
}

/* port: machines joining the game in progress whose start waits for their
settings record's size (network version 35's longer record: a Delta host
that announces 35 or later waits for a joining machine's HELLO first,
network_server_message_handler.c); started by
network_game_server_start_waiting_late_joiners once it is known */
static boolean network_game_server_late_joiner_waiting[MAXIMUM_NETWORK_MACHINE_COUNT];
/* port: ... and for the rest of its players: a machine's first player joins
the game in progress, and its pregame screen stays up a few seconds more,
long enough for the players on its other controllers to press A and join
too (split screen); started at once when all four are in, and at once for
a machine that has no other players to wait for: a Custom Edition client's
or a bot's (virtual), one that joined a Delta host without Delta
(OpenCE's), or one whose HELLO says it has no more players to come
(network_game_server_late_joiner_expects_players: game issue #2067). When
its first player was added
(system_milliseconds, 0 for not yet) */
long config_integer(const char *name);
unsigned long config_changes(void);

/* (network.late_join_wait, in seconds, 0 to 30: read when Settings
changes it) */
static long network_game_server_late_join_wait_milliseconds(
	void)
{
	static long milliseconds = 5000;
	static unsigned long read_at = (unsigned long)-1;

	if (read_at != config_changes())
	{
		long seconds = config_integer("network.late_join_wait");

		read_at = config_changes();
		milliseconds = (seconds < 0 ? 0 : seconds > 30 ? 30 : seconds) * 1000;
	}
	return milliseconds;
}
static unsigned long network_game_server_late_joiner_first_added[MAXIMUM_NETWORK_MACHINE_COUNT];
#ifdef HALO_GAME_BROWSER
int delta_peer_game_machine_local_players(int machine_index); /* (port/linux/src/delta_peer_game.c) */
#else
#define delta_peer_game_machine_local_players(machine_index) ((void)(machine_index), 0)
#endif

/* the players of the machine in the game */
static short network_game_server_machine_player_count(
	struct network_game_server *server,
	long machine_index)
{
	long index;
	short count = 0;

	for (index = 0; index < MAXIMUM_NETWORK_PLAYER_COUNT; index++)
	{
		if (network_player_is_valid(&server->game.players[index]) &&
			server->game.players[index].machine_index == machine_index)
		{
			count++;
		}
	}
	return count;
}

/* whether a late joiner may still have players to come: its HELLO said how
many players it may play with (1 to 4: its first and each other controller
that could join), and it has fewer in the game; or it said nothing (a build
before it, or a HELLO not heard yet), and it is waited for as before.
Delta's HELLO, docs/delta/peer.md (#2067) */
static boolean network_game_server_late_joiner_expects_players(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	int said = delta_peer_game_machine_local_players(machine->machine_index);

	return said <= 0 || network_game_server_machine_player_count(server, machine->machine_index) < said;
}

/* the settings (with the machine's players) and the start, to the machine
alone, the start with the host's game time */
static void network_game_server_start_late_joiner(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	struct message_server_begin_game begin_game = { 0 };
	struct network_message *message;

	{
		long slot = machine - server->client_machines;
		unsigned long now = system_milliseconds();
		long wait_milliseconds = network_game_server_late_join_wait_milliseconds();

		/* (the time for its other players to join: above) */
		if (slot >= 0 && slot < MAXIMUM_NETWORK_MACHINE_COUNT)
		{
			if (!network_game_server_late_joiner_first_added[slot])
				network_game_server_late_joiner_first_added[slot] = now ? now : 1;
			if (wait_milliseconds > 0 &&
				!network_game_server_client_machine_is_virtual(machine) &&
				!network_game_server_machine_without_delta(server, machine) &&
				now - network_game_server_late_joiner_first_added[slot] < (unsigned long)wait_milliseconds &&
				network_game_server_machine_player_count(server, machine->machine_index) < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS &&
				network_game_server_late_joiner_expects_players(server, machine))
			{
				if (!network_game_server_late_joiner_waiting[slot])
				{
					network_game_server_late_joiner_waiting[slot] = TRUE;
					network_event("machine #%d joins the game in progress in %d seconds, or when its other players are in",
						machine->machine_index, wait_milliseconds / 1000);
				}
				return;
			}
		}
		if (network_game_server_settings_waiting(server, machine))
		{
			if (slot >= 0 && slot < MAXIMUM_NETWORK_MACHINE_COUNT && !network_game_server_late_joiner_waiting[slot])
			{
				network_game_server_late_joiner_waiting[slot] = TRUE;
				network_event("machine #%d joins the game in progress once its game settings record's size is known",
					machine->machine_index);
			}
			return;
		}
		if (slot >= 0 && slot < MAXIMUM_NETWORK_MACHINE_COUNT)
		{
			network_game_server_late_joiner_waiting[slot] = FALSE;
			network_game_server_late_joiner_first_added[slot] = 0;
		}
	}

	/* (the message carries 16 bits: the client has the rest from its first
	game update; never 0, which is a game starting) */
	begin_game.unused = (short)MAX(game_time_get() & 0xFFFF, 1);
	if (!network_game_server_send_game_settings_to_client_machine(server, machine, &server->game, sizeof(server->game)) ||
		!(message = create_network_game_message(_message_server_begin_game, &begin_game, sizeof(begin_game))) ||
		!network_game_server_send_message_to_client_machine(server, machine, message))
	{
		network_event("failed to start machine #%d in the game in progress", machine->machine_index);
		return;
	}
	/* (its players at the start are told apart from those of an earlier
	machine at its index by this: network_game_server_late_joiner_loaded) */
	SET_FLAG(machine->flags, _network_client_machine_started_late_bit, TRUE);
	machine->last_heard_time = system_milliseconds();
	if (late_joiner_players && machine->machine_index >= 0 && machine->machine_index < MAXIMUM_NETWORK_MACHINE_COUNT)
	{
		csmemcpy(late_joiner_players[machine->machine_index], server->game.players,
			sizeof(late_joiner_players[machine->machine_index]));
	}
	network_event("machine #%d joins the game in progress at game tick #%ld", machine->machine_index,
		(long)(unsigned short)begin_game.unused);
}

/* whether the machine is joining the game in progress and not started yet
(in its pregame screen: the wait for its other players, or for its
settings record's size) */
static boolean network_game_server_late_joiner_not_started(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	return server->state == _network_game_server_state_ingame &&
		network_game_server_client_machine_is_joined_to_game(server, machine) &&
		!TEST_FLAG(machine->flags, _network_client_machine_level_loaded_bit) &&
		!TEST_FLAG(machine->flags, _network_client_machine_started_late_bit);
}

/* port: the settings, with the machine's players, to a machine joining the
game in progress that has not started yet, alone: its pregame screen shows
the players that joined (X#83). The same record its start sends it; the
other machines, in the game, get none */
static void network_game_server_show_late_joiner_players(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	if (!network_game_server_late_joiner_not_started(server, machine))
		return;
	if (!network_game_server_send_game_settings_to_client_machine(server, machine, &server->game, sizeof(server->game)))
		network_event("failed to send machine #%d its players before it joins the game in progress", machine->machine_index);
}

long team_change_late_joiner(long list_index, short team);

/* port: a player of a machine joining the game in progress, not started
yet, changes their settings in its pregame screen (X#83): their team, as
the host's team rule takes a player who has not played yet
(team_change_late_joiner), one pick every few seconds a machine; a name or
color stays as the other machines were told when the player was added. The
machine is sent its players again either way, at most once a second. FALSE
if the machine is not such a one */
boolean network_game_server_late_joiner_player_settings(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine,
	struct network_player const *player)
{
	struct network_player const *record;
	unsigned long now;
	long slot;

	if (!network_game_server_late_joiner_not_started(server, machine))
		return FALSE;
	if (player->machine_index != machine->machine_index ||
		!VALID_INDEX(player->player_list_index, MAXIMUM_NETWORK_PLAYER_COUNT))
	{
		network_event("client machine #%d tried to update a player of another machine", machine->machine_index);
		return TRUE;
	}
	record = &server->game.players[player->player_list_index];
	if (!network_player_is_valid(record) || record->machine_index != machine->machine_index ||
		record->controller_index != player->controller_index)
	{
		network_event("client machine #%d tried to update a player of another machine", machine->machine_index);
		return TRUE;
	}
	slot = machine->machine_index;
	if (!VALID_INDEX(slot, MAXIMUM_NETWORK_MACHINE_COUNT))
		return TRUE;
	now = system_milliseconds();
	if (server->game.variant.universal_variant.teams && VALID_INDEX(player->team_index, NUMBER_OF_MULTIPLAYER_TEAMS) &&
		player->team_index != record->team_index)
	{
		char const *answer;

		/* (one pick every few seconds a machine: each would flip the
		teams and resend the record) */
		if (network_game_server_late_joiner_pick_times[slot] &&
			now - network_game_server_late_joiner_pick_times[slot] < (unsigned long)LATE_JOINER_PICK_INTERVAL)
		{
			answer = "too soon";
		}
		else if (team_change_late_joiner(player->player_list_index, player->team_index))
		{
			network_game_server_late_joiner_pick_times[slot] = now ? now : 1;
			answer = "taken";
		}
		else
		{
			answer = "refused";
		}
		network_event("machine #%d's player %d asked for team %d before joining the game in progress: %s",
			machine->machine_index, (int)player->player_list_index, (int)player->team_index, answer);
	}
	/* (its players again, so its screen shows what the host took; at most
	once a second, the last one after the wait: network_game_server_late_joiner_replies) */
	network_game_server_late_joiner_reply_due[slot] = TRUE;
	network_game_server_late_joiner_replies(server);
	return TRUE;
}

/* port: each frame, the answers to late joiners' settings requests that
waited for the limit above (one a second a machine) */
static void network_game_server_late_joiner_replies(
	struct network_game_server *server)
{
	unsigned long now = system_milliseconds();
	long slot;

	for (slot = 0; slot < MAXIMUM_NETWORK_MACHINE_COUNT; slot++)
	{
		struct network_game_server_client_machine *machine = server->client_machines + slot;

		if (!network_game_server_late_joiner_reply_due[slot])
			continue;
		if (!network_game_server_late_joiner_not_started(server, machine))
		{
			/* (started: its start sent the record) */
			network_game_server_late_joiner_reply_due[slot] = FALSE;
			continue;
		}
		if (network_game_server_late_joiner_reply_times[slot] &&
			now - network_game_server_late_joiner_reply_times[slot] < (unsigned long)LATE_JOINER_REPLY_INTERVAL)
		{
			continue;
		}
		network_game_server_late_joiner_reply_due[slot] = FALSE;
		network_game_server_late_joiner_reply_times[slot] = now ? now : 1;
		network_game_server_show_late_joiner_players(server, machine);
	}
}

/* port: each frame, the machines joining the game in progress whose start
waited for their settings record's size (above), once it is known */
static void network_game_server_start_waiting_late_joiners(
	struct network_game_server *server)
{
	long slot;

	for (slot = 0; slot < MAXIMUM_NETWORK_MACHINE_COUNT; slot++)
	{
		struct network_game_server_client_machine *machine = server->client_machines + slot;

		if (!network_game_server_late_joiner_waiting[slot])
			continue;
		if (server->state != _network_game_server_state_ingame ||
			!network_game_server_client_machine_is_joined_to_game(server, machine) ||
			TEST_FLAG(machine->flags, _network_client_machine_level_loaded_bit) ||
			TEST_FLAG(machine->flags, _network_client_machine_started_late_bit))
		{
			network_game_server_late_joiner_waiting[slot] = FALSE;
			network_game_server_late_joiner_first_added[slot] = 0;
			continue;
		}
		/* (a player of it still being added starts it when it is in) */
		if (!network_game_server_machine_has_waiting_players(server, machine->machine_index))
			network_game_server_start_late_joiner(server, machine);
	}
}

/* the machines joining the game in progress (in the pregame, or loading)
hear none of the game's messages, and drop a connection they hear nothing on
for 15 seconds: a pregame keep-alive every 5 */
static void network_game_server_keep_late_joiners_alive(
	struct network_game_server *server)
{
	unsigned long now = system_milliseconds();
	struct message_server_pregame_keep_alive message_packet = { 0 };
	long client_machine_index;

	if (now - server->time_of_last_keep_alive <= 5UL * MILLISECONDS_PER_SECOND)
		return;
	server->time_of_last_keep_alive = now;
	for (client_machine_index = 0; client_machine_index < MAXIMUM_NETWORK_MACHINE_COUNT; client_machine_index++)
	{
		struct network_game_server_client_machine *machine = &server->client_machines[client_machine_index];
		struct network_message *message;

		if (!network_game_server_client_machine_is_joined_to_game(server, machine) ||
			TEST_FLAG(machine->flags, _network_client_machine_level_loaded_bit))
		{
			continue;
		}
		message = create_network_game_message(_message_server_pregame_keep_alive, &message_packet,
			sizeof(message_packet));
		if (message)
			network_game_server_send_message_to_client_machine(server, machine, message);
	}
}

/* a machine that joined the game in progress has loaded it (or it loaded
it as the game ended: in the postgame, it is only loaded) */
void network_game_server_late_joiner_loaded(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	if (server->state == _network_game_server_state_ingame &&
		!TEST_FLAG(machine->flags, _network_client_machine_started_late_bit))
	{
		network_event("ignoring machine #%d's load of a game it was not started in", machine->machine_index);
		return;
	}
	SET_FLAG(machine->flags, _network_client_machine_level_loaded_bit, TRUE);
	machine->last_heard_time = system_milliseconds();
	/* port: when, for its first frames' grace, as a machine loaded in the
	pregame has (else the slot's last machine's time, long past) */
	network_game_server_client_machine_loaded_times[machine->machine_index] = system_milliseconds();
	network_game_server_client_machine_first_frames_begin(machine);
	network_event("machine #%d has loaded the game in progress", machine->machine_index);
	/* (the host's game update every tick for its first second, which sets
	its clock) */
	if (machine->machine_index >= 0 && machine->machine_index < MAXIMUM_NETWORK_MACHINE_COUNT)
	{
		network_game_server_frequent_updates_until[machine->machine_index] =
			server->next_update_number + TICKS_PER_SECOND;
	}
	if (server->state == _network_game_server_state_ingame && late_joiner_players &&
		machine->machine_index >= 0 && machine->machine_index < MAXIMUM_NETWORK_MACHINE_COUNT)
	{
		struct network_player *started = late_joiner_players[machine->machine_index];
		long count = (long)NUMBEROF(server->game.players);
		long index;

		/* the players who quit before it was started */
		network_game_server_tell_late_joiner_of_quitters(server, machine, started, count);
		/* the players gone while it loaded (first: a player's machine index
		may be a new machine's, which a player added is told apart from by
		that only) */
		for (index = 0; index < count; index++)
		{
			struct network_player *player = &started[index];
			struct message_server_remove_player_ingame remove_player;
			void *message;

			if (!network_player_is_valid(player) || network_game_server_player_among(player, server->game.players, count))
				continue;
			remove_player.player = *player;
			remove_player.reason = game_time_get();
			message = create_network_game_message(_message_server_remove_player_ingame, &remove_player,
				sizeof(remove_player));
			if (message)
				network_game_server_send_message_to_client_machine(server, machine, message);
			network_event("told machine #%d of a player gone while it loaded (machine #%d / controller #%d)",
				machine->machine_index, player->machine_index, player->controller_index);
		}
		/* and those added */
		for (index = 0; index < count; index++)
		{
			struct network_player *player = &server->game.players[index];
			struct network_player message_packet;
			void *message;

			if (!network_player_is_valid(player) || network_game_server_player_among(player, started, count))
				continue;
			message_packet = *player;
			message = create_network_game_message(_message_server_add_player_ingame, &message_packet,
				sizeof(message_packet));
			if (message)
				network_game_server_send_message_to_client_machine(server, machine, message);
			network_event("told machine #%d of a player added while it loaded (machine #%d / controller #%d)",
				machine->machine_index, player->machine_index, player->controller_index);
		}
	}
}

void network_game_server_queue_player_for_addition(
	struct network_game_server *server,
	struct network_player *player)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x5DE, server && player);

	/* port: a player already in the game or queued to join it, asked for
	again: the pregame screen asks every frame until its player is in the
	settings, which a machine joining the game in progress has only once
	started, and that waits for the machine's queued players (the repeats
	among them, which fail to join) */
	{
		long index;

		if (server->queued_player_valid &&
			server->queued_player.machine_index == player->machine_index &&
			server->queued_player.controller_index == player->controller_index)
		{
			return;
		}
		for (index = 0; index < server->waiting_player_count; index++)
		{
			if (server->waiting_players[index].machine_index == player->machine_index &&
				server->waiting_players[index].controller_index == player->controller_index)
			{
				return;
			}
		}
		for (index = 0; index < (long)NUMBEROF(server->game.players); index++)
		{
			if (network_player_is_valid(&server->game.players[index]) &&
				server->game.players[index].machine_index == player->machine_index &&
				server->game.players[index].controller_index == player->controller_index)
			{
				return;
			}
		}
	}
	if (!server->queued_player_valid && network_player_is_valid(player))
	{
		csmemcpy(&server->queued_player, player, sizeof(server->queued_player));
		server->queued_player_valid = TRUE;
	}
	else if (network_player_is_valid(player) &&
		server->waiting_player_count < MAXIMUM_NETWORK_PLAYER_COUNT)
	{
		csmemcpy(&server->waiting_players[server->waiting_player_count++], player, sizeof(struct network_player));
	}

	return;
}

boolean network_game_server_remove_player_from_game(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine,
	struct network_player *player)
{
	boolean success;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x4A0, server);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x4A1, machine);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x4A2, player);

	if (machine->machine_index == player->machine_index)
	{
		success = network_game_remove_player(&server->game, player);
		if (success == TRUE)
		{
			network_event(
				"server removed player from machine #%d at controller index #%d from the game",
				player->machine_index,
				player->controller_index);
		}
		else
		{
			network_event(
				"network_game_remove_player() failed in network_game_server_remove_player_from_game()");
		}
	}
	else
	{
		network_event(
			"client machine tried to remove a player with a non-matching machine identifier");
		success = FALSE;
	}

	return success;
}

boolean network_game_server_adjust_machine_settings(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine,
	struct network_machine *machine_description)
{
	boolean success = FALSE;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x4BF,
		server && machine && machine_description);

	if (machine->machine_index == machine_description->machine_index)
	{
		success = network_game_update_machine(&server->game, machine_description);
		if (success == TRUE)
		{
			network_event(
				"server updated machine #%d settings",
				machine_description->machine_index);
		}
		else
		{
			network_event(
				"network_game_update_machine() failed in network_game_server_adjust_machine_settings()");
		}
	}
	else
	{
		network_event(
			"client machine tried to update itself with a non-matching machine identifier");
	}

	return success;
}

void network_game_server_begin_game_start_countdown(
	struct network_game_server *server,
	long time_remaining)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x5ED, server);

	if (!server->countdown_state.active && !server->countdown_state.paused)
	{
		countdown_timer_set_time_remaining(
			&server->countdown_state.timer,
			time_remaining);
		server->countdown_state.adjusted_time_this_tick = FALSE;
		server->countdown_state.active = TRUE;
		network_game_server_countdown_started(server);
		network_event("server game start countdown started");
	}

	return;
}

/**
 * @brief Whether a team game lacks a player on one of its teams, which
 * holds back the start. Never with game.start_with_one_player, nor on a
 * dedicated server with Custom Edition players in.
 * @param server the server whose game is asked about
 * @return TRUE if the start has to wait for more players
 */
boolean server_needs_more_teams(
	struct network_game_server *server)
{
	boolean needs_more_teams = FALSE;

#ifdef HALO_SERVER
	{
		/* port: a dedicated server with Custom Edition players starts a team
		game with one team, as Custom Edition's own server plays its game
		whoever is in it: a Custom Edition client can't wait in a lobby (it
		gives up on its join in about 15 seconds), so the first one into an
		empty team game was turned away (port/common/server/host/server_ce.c) */
		boolean server_ce_players_present(void); SERVER_BOTS(if (server_bots_present()) return FALSE;)

		if (server_ce_players_present())
			return FALSE;
	}
#endif
	/* port: a game that may start alone waits for both teams too once it
	has two players: started on one team, it ended at once (an OpenCE
	client's first settings put its player on the host's team for a few
	seconds, and the start came then) */
	if (network_rules_lobby_needs_both_teams(server->game.variant.universal_variant.teams != 0,
		network_game_solo_game(), (long)server->game.player_count))
	{
		short player_count_by_team[NUMBER_OF_MULTIPLAYER_TEAMS] = { 0, 0 };
		long player_index;
		long team_index;

		for (player_index = 0;
			player_index < MAXIMUM_NETWORK_PLAYER_COUNT;
			player_index++)
		{
			struct network_player *player = &server->game.players[player_index];

			if (network_player_is_valid(player) &&
				player->team_index >= 0 &&
				player->team_index < NUMBER_OF_MULTIPLAYER_TEAMS)
			{
				player_count_by_team[player->team_index]++;
			}
		}

		for (team_index = 0;
			team_index < NUMBER_OF_MULTIPLAYER_TEAMS;
			team_index++)
		{
			if (player_count_by_team[team_index] == 0)
			{
				needs_more_teams = TRUE;
				break;
			}
		}
	}

	return needs_more_teams;
}

boolean server_has_a_player_on_each_machine(
	struct network_game_server *server)
{
	long client_machine_index;

	for (client_machine_index = 0;
		client_machine_index < MAXIMUM_NETWORK_MACHINE_COUNT;
		client_machine_index++)
	{
		struct network_game_server_client_machine *client_machine =
			&server->client_machines[client_machine_index];

		/* (the machines in the game: not a connection that has not joined) */
		if (network_game_server_client_machine_is_joined_to_game(server, client_machine))
		{
			boolean has_a_player = FALSE;
			long player_index;

			for (player_index = 0;
				player_index < MAXIMUM_NETWORK_PLAYER_COUNT;
				player_index++)
			{
				if (network_player_is_valid(&server->game.players[player_index]) &&
					server->game.players[player_index].machine_index ==
						client_machine->machine_index)
				{
					has_a_player = TRUE;
				}
			}

#ifdef HALO_GAME_BROWSER
			{
				/* (a dedicated server's own machine has none: port/common/server/host/dedicated.c) */
				boolean dedicated_server_active(void);

				if (!has_a_player && dedicated_server_active())
					continue;
			}
#endif
			if (!has_a_player)
				return FALSE;
		}
	}

	return TRUE;
}

/**
 * @brief Whether enough machines joined to start: two, or one for a
 * splitscreen game or with game.start_with_one_player.
 * @param server the server whose game is asked about
 * @return TRUE if the game may start with the machines that joined
 */
boolean server_has_enough_machines(
	struct network_game_server *server)
{
	boolean has_enough_machines;
	long minimum_machine_count =
		network_game_solo_game() ||
		network_game_is_splitscreen_local() ? 1 : 2;
	long machine_count = 0;
	long client_machine_index;

#ifdef HALO_SERVER
	{
		/* port: a dedicated server's Custom Edition players are machines of
		its own making (virtual machines, below): with one there no other
		machine is needed (port/common/server/host/server_ce.c) */
		boolean server_ce_players_present(void); SERVER_BOTS(if (server_bots_present()) minimum_machine_count = 1;)

		if (server_ce_players_present())
			minimum_machine_count = 1;
	}
	{
		/* port: a test's server, whose games start with nobody in them
		(HALO_DEDICATED_TEST_EMPTY_GAMES, port/common/server/host/dedicated.c) */
		boolean dedicated_test_empty_games(void);

		if (dedicated_test_empty_games())
			minimum_machine_count = 1;
	}
#endif
	for (client_machine_index = 0;
		client_machine_index < MAXIMUM_NETWORK_MACHINE_COUNT;
		client_machine_index++)
	{
		struct network_game_server_client_machine *client_machine =
			&server->client_machines[client_machine_index];

		if (network_game_server_client_machine_is_joined_to_game(server, client_machine))
		{
			machine_count++;
		}
	}

	has_enough_machines = machine_count >= minimum_machine_count;

	return has_enough_machines;
}

/* port: a machine joining or leaving is in the game before its player is.
The countdown used to stop for that, and then start over, so a lobby rarely
finished. The players already in the game decide. A machine with no player
can join the game in progress (a player on each machine is only logged). */
boolean server_ok_to_countdown(
	struct network_game_server *server)
{
	boolean enough_machines = server_has_enough_machines(server);
	boolean a_player_on_each = server_has_a_player_on_each_machine(server);
	boolean teams_full = !server_needs_more_teams(server);
	boolean enough_players = server->game.player_count >= server->game.minimum_players;
#ifdef HALO_GAME_BROWSER
	/* port: a Bomb game type, or a pack's map of an unlisted build, waits
	for its machines' Delta handshakes */
	boolean bomb_ready = network_game_server_delta_ready(server);
#else
	boolean bomb_ready = TRUE;
#endif
	boolean ok = enough_machines && teams_full && enough_players && bomb_ready;

	/* port: a host nobody watches leaves no trace of why its lobby does not
	start. The reason, logged as it changes (network_event is the engine's
	log, the host's debug.txt): one letter per condition that fails */
	{
		static int last_reason = -1;
		int reason = (enough_machines ? 0 : 1) | (a_player_on_each ? 0 : 2) |
			(teams_full ? 0 : 4) | (enough_players ? 0 : 8) | (bomb_ready ? 0 : 16);

		if (reason != last_reason)
		{
			last_reason = reason;
			network_event(
				"lobby countdown %s: machines %s, a player on each machine %s, teams %s, players %ld of %ld, paused %s%s%s%s%s",
				ok ? "ready" : "held",
				enough_machines ? "yes" : "NO",
				a_player_on_each ? "yes" : "NO",
				teams_full ? "yes" : "NO",
				(long)server->game.player_count, (long)server->game.minimum_players,
				server->countdown_state.paused ? "yes" : "no",
				!ok ? " (failed:" : "",
				(reason & 1) ? " machines" : "",
				(reason & 16) ? " bomb handshakes" : "",
				!ok ? ")" : "");
		}
	}

	return ok;
}

void network_game_server_invalidate_network_machine(
	struct network_machine *machine)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x6C9, machine);

	csmemset(machine, 0, sizeof(*machine));
	machine->machine_index = NONE;

	return;
}

void network_game_generate_join_game_token(
	byte join_token[NETWORK_JOIN_GAME_TOKEN_SIZE])
{
	byte join_token_initializer[] =
	{
		0x6D, 0x65, 0x73, 0x73, 0x61, 0x67, 0x65, 0x20,
		0x69, 0x6E, 0x20, 0x61, 0x20, 0x62, 0x6F, 0x74,
		0x74, 0x6C, 0x65
	};

	match_assert(NETWORK_SERVER_MANAGER_FILE, 1754, join_token);
	/* January and the supplied source both clear the decayed pointer's size. */
	memset(join_token, 0, sizeof(join_token));
	memcpy(join_token, join_token_initializer,
		MIN(NETWORK_JOIN_GAME_TOKEN_SIZE, sizeof(join_token_initializer)));

#ifndef DEBUG
	{
		char *build_timestamp = __DATE__ __TIME__;
		int i, j, length = strlen(build_timestamp);
		unsigned long tags_checksum = tag_groups_checksum();

		/* Release builds also incorporate compilation time and tag checksum. */
		for (i = 0; i < sizeof(join_token); i++)
		{
			for (j = 0; j < length; j++)
			{
				join_token[i] ^= build_timestamp[j];
			}
		}
		for (i = j = 0; i < sizeof(join_token); i++)
		{
			join_token[i] ^= ((byte *)&tags_checksum)[j++];
			if (j == sizeof(tags_checksum))
			{
				j = 0;
			}
		}
	}
#endif

	return;
}

struct network_machine *network_game_server_get_client_machine(
	struct network_game_server *server,
	struct network_game_server_client_machine *client_machine,
	long *machine_index)
{
	struct network_machine *machine;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x701, server && client_machine);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x702,
		client_machine->machine_index<MAXIMUM_NETWORK_MACHINE_COUNT);

	if (machine_index)
		*machine_index = NONE;

	/* port: none for a connection without a slot (NONE: the assert is not
	checked in release builds) */
	if (client_machine->machine_index < 0 || client_machine->machine_index >= MAXIMUM_NETWORK_MACHINE_COUNT)
		return NULL;

	machine = &server->game.machines[client_machine->machine_index];
	if (machine_index)
		*machine_index = machine->machine_index;

	return machine;
}

struct network_connection *network_game_server_get_machine_connection(
	struct network_game_server *server,
	struct network_machine *machine)
{
	struct network_connection *connection = NULL;
	long index;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x72F,
		server && network_machine_is_valid(machine));

	for (index = 0; index < MAXIMUM_NETWORK_MACHINE_COUNT; index++)
	{
		if (server->client_machines[index].machine_index == machine->machine_index)
		{
			connection = server->client_machines[index].connection;
			break;
		}
	}

	return connection;
}

struct network_game_server_client_machine *network_game_server_get_client_machine_at_index(
	struct network_game_server *server,
	long index)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x741,
		server && (index<MAXIMUM_NETWORK_MACHINE_COUNT));

	/* (port: and in release builds) */
	if (index < 0 || index >= MAXIMUM_NETWORK_MACHINE_COUNT)
		return NULL;

	return &server->client_machines[index];
}

struct network_game_server_client_machine *network_game_server_get_client_machine_at_address(
	struct network_game_server *server,
	unsigned long ip_address)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x74D, server && ip_address);

	return network_game_server_get_client_machine_at_datagram_source(server, ip_address, 0);
}

/* port: the machine in the game a datagram from this address and port
(0: not known) is from. The address alone was taken before (#2503): with
two machines of one address (a second game on the host's own computer; the
join rule drops a remote machine that shares a remote machine's address),
one's datagrams kept the other heard, and a frozen one was never dropped.
So a machine is matched by the port its datagrams came from, once a port
has proven its own (network_game_server_take_datagram_port: a datagram with
a forged source, or from another device behind the same carrier-grade NAT,
must neither keep a machine heard nor take its answers, #2521); a port not
proven is no machine's. Without a port, the machine of the address that is
not the host's own, as before. */
struct network_game_server_client_machine *network_game_server_get_client_machine_at_datagram_source(
	struct network_game_server *server,
	unsigned long ip_address,
	word port)
{
	struct network_game_server_client_machine *first = NULL;
	struct network_game_server_client_machine *local = NULL;
	long i;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x74D, server && ip_address);

	/* (from the addresses the machines joined from: every datagram asked
	each machine's connection for its address) */
	for (i = 0; i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
	{
		struct network_game_server_client_machine *machine = &server->client_machines[i];

		/* (a machine in the game: not a connection that has not joined;
		never a virtual machine: no datagram is its, though its client's
		address may be another machine's too) */
		if (network_game_server_client_machine_addresses[i] == ip_address &&
			network_game_server_client_machine_is_joined_to_game(server, machine) &&
			!network_game_server_client_machine_is_virtual(machine))
		{
			match_assert(NETWORK_SERVER_MANAGER_FILE, 0x755, machine->connection);

			/* (the one whose datagrams came from this port) */
			if (port && network_game_server_client_machine_datagram_ports[i] == port)
				return machine;
			if (network_game_server_client_machine_is_local(server, machine))
				local = machine;
			else if (!first)
				first = machine;
		}
	}

	/* (the port not known: the machine that is not the host's own, as
	before: a second game on the host's own computer has the host's own
	machine's address) */
	if (!port)
		return first ? first : local;
	/* (a port not proven, or a datagram from a machine not in the game:
	dropped without a line in the log for each) */
	return NULL;
}

/* port: whether a game update's number is one the machine could send now:
not before the last it sent, not past the host's own count, and not more
than DATAGRAM_UPDATE_NUMBER_BAND behind it (a machine that is there has the
host's latest update within a second or so; a frozen machine's number, sent
again by another, falls behind) */
boolean network_game_server_datagram_update_in_band(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine,
	unsigned long update_number)
{
	unsigned long latest;
	unsigned long earliest;

	if (server->next_update_number <= 0)
		return FALSE;
	latest = (unsigned long)server->next_update_number;
	earliest = latest > DATAGRAM_UPDATE_NUMBER_BAND ? latest - DATAGRAM_UPDATE_NUMBER_BAND : 0;
	if (earliest < machine->last_received_update_sequence_number)
		earliest = machine->last_received_update_sequence_number;
	update_number &= CLIENT_UPDATE_SEQUENCE_NUMBER_MASK;
	return update_number >= earliest && update_number <= latest;
}

/* port: a game update from a port no machine's datagrams are taken from:
the machine of the address it would be (the only one; of several, the
host's own machine's if its game sends from that port, else one with no
port yet) takes its datagrams from that port, and is returned, once the
port has proven its own; else NULL, and the datagram is dropped. Proven:
DATAGRAM_PORT_MOVE_UPDATES game updates from it, numbers in band
(network_game_server_datagram_update_in_band) and never going back; and to
move a machine whose datagrams came from another port before (a router that
gives a machine another port sends nothing from the old one, where a
machine still playing does), nothing in sequence from that port for
DATAGRAM_PORT_MOVE_SILENCE_MILLISECONDS and no move in the last
DATAGRAM_PORT_MOVE_INTERVAL_MILLISECONDS. Machines of a shared address
never move. Nothing on the wire changes: the number is the one every
client sends.

The number is no secret: it counts the host's ticks since the round began,
the same for every machine, so another player of the game, or a sender who
knows when the round began, can send good ones from a forged source or the
same NAT; and one who sees the machine's datagrams can send them again.
That takes a per-connection secret in the data path (a wire change). What
the rules above stop: datagrams from a port nobody proved, and numbers that
are stale or guessed wide; a machine nothing in band comes from is timed
out. */
struct network_game_server_client_machine *network_game_server_take_datagram_port(
	struct network_game_server *server,
	unsigned long ip_address,
	word port,
	unsigned long update_number)
{
	struct network_game_server_client_machine *machine = NULL;
	struct network_game_server_client_machine *local = NULL;
	struct network_game_server_client_machine *unproven = NULL;
	struct network_game_server_datagram_port_move *move;
	unsigned long now;
	long candidate_count = 0;
	long unproven_count = 0;
	long index;
	long i;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x74D, server && ip_address);

	if (!port)
		return NULL;
	for (i = 0; i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
	{
		struct network_game_server_client_machine *candidate = &server->client_machines[i];

		if (network_game_server_client_machine_addresses[i] == ip_address &&
			network_game_server_client_machine_is_joined_to_game(server, candidate) &&
			!network_game_server_client_machine_is_virtual(candidate))
		{
			candidate_count++;
			machine = candidate;
			if (!network_game_server_client_machine_is_local(server, candidate) &&
				!network_game_server_client_machine_datagram_ports[i])
			{
				unproven_count++;
			}
			if (network_game_server_client_machine_is_local(server, candidate))
				local = candidate;
			/* (of those with no port yet, the one proving this port,
			else one proving none, else the first) */
			else if (!network_game_server_client_machine_datagram_ports[i] &&
				(!unproven ||
					(network_game_server_datagram_port_moves[i].candidate_port == port &&
						network_game_server_datagram_port_moves[unproven - server->client_machines].candidate_port != port) ||
					(!network_game_server_datagram_port_moves[i].candidate_port &&
						network_game_server_datagram_port_moves[unproven - server->client_machines].candidate_port &&
						network_game_server_datagram_port_moves[unproven - server->client_machines].candidate_port != port)))
			{
				unproven = candidate;
			}
		}
	}
	if (candidate_count == 0)
		return NULL;
	if (candidate_count > 1)
	{
		/* the host's own machine's game sends from its client's port; if
		that isn't known, a port could be the host's own game's or the
		other's: neither's (the host's own machine is never timed out, and
		a second game unheard is dropped, rather than one kept heard by the
		other's) */
		machine = unproven;
		if (local)
		{
			struct network_game_client *client = global_network_game_client_get();
			word local_port = client ?
				network_connection_get_datagram_port(network_game_client_get_connection(client)) : 0;

			if (!local_port)
				return NULL;
			if (port == local_port)
				machine = local;
		}
		/* (of a shared address, only a first port) */
		if (!machine || network_game_server_client_machine_datagram_ports[machine - server->client_machines])
			return NULL;
	}
	index = (long)(machine - server->client_machines);

	/* (in sequence; one that isn't changes nothing, so a stray can't undo
	a port being proven) */
	move = &network_game_server_datagram_port_moves[index];
	update_number &= CLIENT_UPDATE_SEQUENCE_NUMBER_MASK;
	if (!network_game_server_datagram_update_in_band(server, machine, update_number) ||
		(move->candidate_port == port && update_number < move->candidate_update_number))
	{
		return NULL;
	}
	if (move->candidate_port != port)
	{
		move->candidate_port = port;
		move->candidate_updates = 0;
	}
	move->candidate_update_number = update_number;
	if (move->candidate_updates < DATAGRAM_PORT_MOVE_UPDATES)
		move->candidate_updates++;

	now = system_milliseconds();
	if (move->candidate_updates < DATAGRAM_PORT_MOVE_UPDATES)
		return NULL;
	if (network_game_server_client_machine_datagram_ports[index] &&
		(now - move->noted_port_time < DATAGRAM_PORT_MOVE_SILENCE_MILLISECONDS ||
			(move->moved && now - move->moved_time < DATAGRAM_PORT_MOVE_INTERVAL_MILLISECONDS)))
	{
		return NULL;
	}

	if (network_game_server_client_machine_datagram_ports[index])
	{
		move->moved_time = now;
		move->moved = TRUE;
		network_event("client machine #%d's datagrams moved to another port", machine->machine_index);
	}
	/* (two machines or more of one address with no port yet: only copies of
	the game on the host's own computer, 127/8, which the join rule lets
	share an address. Which of them a port is can't be told from its
	updates, which carry no machine's mark, nor from its connection (whose
	reliable port is another): one may take the other's port, and the two
	then have each other's datagrams. Remote machines never share an
	address: the join rule drops the earlier) */
	if (unproven_count > 1)
	{
		network_event("client machine #%d's datagrams taken from port %d of %ld machines of one address with no port yet "
			"(copies on this computer)", machine->machine_index, port, unproven_count);
	}
	network_game_server_client_machine_datagram_ports[index] = port;
	move->noted_port_time = now;
	move->candidate_port = 0;
	move->candidate_updates = 0;
	move->candidate_update_number = 0;
	return machine;
}

/* port: a game update in sequence of the machine came from this port of its
address, which its datagrams are taken from (the lookup or the take found
it): the port's latest proof that the machine is there
(network_game_server_take_datagram_port) */
void network_game_server_note_datagram_port(
	struct network_game_server *server,
	struct network_game_server_client_machine *client_machine,
	word port)
{
	long index = (long)(client_machine - server->client_machines);

	if (port && index >= 0 && index < MAXIMUM_NETWORK_MACHINE_COUNT)
	{
		network_game_server_client_machine_datagram_ports[index] = port;
		network_game_server_datagram_port_moves[index].noted_port_time = system_milliseconds();
	}
}

/* ... and the port to answer it at (0: none known, the client port) */
word network_game_server_get_datagram_port(
	struct network_game_server *server,
	struct network_game_server_client_machine *client_machine)
{
	long index = (long)(client_machine - server->client_machines);

	return index >= 0 && index < MAXIMUM_NETWORK_MACHINE_COUNT ?
		network_game_server_client_machine_datagram_ports[index] : 0;
}

boolean network_game_server_game_can_start(
	struct network_game_server *server)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x782, server);

	return server->state == 0 &&
		server->game.player_count >= server->game.minimum_players;
}

void network_game_server_pause_countdown(
	struct network_game_server *server,
	boolean pause_countdown)
{
	boolean was_counting;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x78C, server);

	was_counting = server->countdown_state.active;
	if (pause_countdown == TRUE)
		csmemset(&server->countdown_state, 0, sizeof(server->countdown_state));

	server->countdown_state.paused = pause_countdown;

	/* port: a countdown stopped here was never taken back from the clients
	(the countdown messages only go out while it runs), so every lobby,
	the host's own too, kept its last count: "Starting on ..." stayed up and
	the host's lobby could not start again (#1414). The clients are told it
	stopped with the count the game already sends when a countdown can't go
	on (NONE, network_game_server_idle_pregame_tasks) */
	if (pause_countdown == TRUE && was_counting &&
		server->state == _network_game_server_state_pregame)
	{
		struct message_server_pregame_countdown message_packet;
		struct network_message *message;

		message_packet.seconds_to_start = NONE;
		message = create_network_game_message(
			_message_server_pregame_countdown,
			&message_packet,
			sizeof(message_packet));
		if (message == NULL ||
			!network_game_server_send_message_to_all_machines(server, message))
		{
			network_event("failed to send a message_server_pregame_countdown to all clients");
		}
	}

	return;
}

/* port: FALSE when the map was refused (not installed on this machine,
#1106): the game stays on its map, and the caller skips to its next */
boolean network_game_server_change_map_name(
	struct network_game_server *server,
	char const *map_name)
{
	long client_machine_index;

	match_assert(
		NETWORK_SERVER_MANAGER_FILE,
		0x79B,
		server && map_name && map_name[0]);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x79C,
		server->state == _network_game_server_state_pregame);
	/* port: never a map this machine hasn't got (a playlist's or a test's
	next entry, a map named by hand): the host's own client would refuse
	the settings and leave, which ends the game for everyone (#1106). The
	game stays on its map; whatever chose the map skips to its next */
	if (!cache_files_map_installed(map_name))
	{
		network_event("not changing the game's map to '%s': it isn't installed on this machine", map_name);
		if (server->game.map.name[0])
		{
			main_set_multiplayer_map_name(server->game.map.name);
			game_engine_override_map_name(server->game.map.name);
		}
		return FALSE;
	}
	/* port: a lobby moving to or from an MCC map that would drop players
	asks the host first (network_game_server_mcc_confirm); the map stays
	until it answers yes */
	if (network_game_server_mcc_confirm(server, map_name))
	{
		if (server->game.map.name[0])
		{
			main_set_multiplayer_map_name(server->game.map.name);
			game_engine_override_map_name(server->game.map.name);
		}
		return TRUE;
	}
	/* port: an MCC map's game at the MCC number (network_game_server_mcc_version) */
	network_game_server_mcc_version(map_name);
	/* port: MCC package work waits for local admission; legacy selections remain immediate. */
	if (mcc_ui_network_defer_map(server, map_name)) return TRUE;

	for (client_machine_index = 0;
		client_machine_index < MAXIMUM_NETWORK_MACHINE_COUNT;
		client_machine_index++)
	{
		struct network_game_server_client_machine *client_machine =
			&server->client_machines[client_machine_index];

		if (client_machine->machine_index >= 0 &&
			client_machine->machine_index < MAXIMUM_NETWORK_MACHINE_COUNT &&
			/* (port: a virtual machine has every map: its client was let
			in only on a map it has, port/common/server/host/server_ce.c) */
			!network_game_server_client_machine_is_virtual(client_machine))
		{
			SET_FLAG(
				client_machine->flags,
				_network_client_machine_precached_bit,
				FALSE);
		}
	}

	csstrncpy(
		server->game.map.name,
		map_name,
		NETWORK_GAME_MAP_NAME_LENGTH - 1);
	server->game.map.name[NETWORK_GAME_MAP_NAME_LENGTH - 1] = 0;
	/* port: a Halo PC map by its own name, and its version, which says
	which file of that name it is (cache_files_map_choose) */
	server->game.map.version = (long)cache_files_map_choose(server->game.map.name, NETWORK_GAME_MAP_NAME_LENGTH);
	/* (renamed so: this machine plays it by that name too, the file of its
	version, as its clients do) */
	if (csstrcmp(server->game.map.name, map_name))
	{
		main_set_multiplayer_map_name(server->game.map.name);
		game_engine_override_map_name(server->game.map.name);
	}

	if (!network_game_server_send_game_data_pregame(server))
	{
		network_event(
			"network_game_server_change_map_name() failed to send updated game settings to clients");
	}

	return TRUE;
}

static void network_game_server_port_multiplayer_maximum(struct network_game_server *server);

void network_game_server_change_game_variant(
	struct network_game_server *server,
	struct game_variant *variant)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x7BE, server && variant);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x7BF,
		server->state == _network_game_server_state_pregame);

	/* port: a game hosted with no game type yet (a console's first game,
	before a game type was ever chosen: game_engine_playlist_next) took
	co-op's most players (COOPERATIVE_HOSTED_PLAYER_COUNT, 4 on the original
	Xbox); a multiplayer game type chosen for it takes the hosted game's
	most again, or a console left a fifth player's game closed. Shadowrun's
	games, and every game of a console with its own co-op limit
	(HALO_CONSOLE_COOP_PLAYERS) */
	if (
#ifndef HALO_CONSOLE_COOP_PLAYERS
		shadowrun_mode_active() &&
#endif
		server->game.variant.game_engine_index == game_engine_none &&
		variant->game_engine_index != game_engine_none)
	{
		network_game_server_port_multiplayer_maximum(server);
	}
	csmemcpy(&server->game.variant, variant, sizeof(server->game.variant));
	network_game_server_variant_options(&server->game.variant, &server->game.variant_options);

	if (!network_game_server_send_game_data_pregame(server))
	{
		network_event(
			"network_game_server_change_game_variant() failed to send updated game settings to clients");
	}

	return;
}

#ifdef HALO_GAME_BROWSER
/* port: the game lobby (port/common/ui/game/lobby_screen.c): a hosted game back
from a game with no game type (the next stage of a playlist the menus' game
hasn't) gets the menus' game type again, as the postgame map select's
gametype pick would set it */
void network_game_server_keep_menus_variant(
	struct network_game_server *server)
{
	struct game_variant chosen;

	if (!server || server->state != _network_game_server_state_pregame ||
		server->game.variant.game_engine_index > 0 ||
		!player_ui_game_variant_specified(&chosen) || chosen.game_engine_index <= 0)
	{
		return;
	}
	server->game.maximum_teams = chosen.universal_variant.teams ? 2 : 1;
	network_game_server_change_game_variant(server, &chosen);
}
#endif

boolean network_game_server_remove_client_machine_from_game(
	struct network_game_server *server,
	struct network_game_server_client_machine *client)
{
	boolean success = FALSE;
	int i;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x22F, server);
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x230, client);

	if (_network_game_server_state_ingame == server->state)
	{
		network_game_server_send_player_quit_messages_ingame(server, client);
	}
	/* port: a machine gone is told no checkpoint boundary (network_distributed.c) */
	network_distributed_machine_gone(client->machine_index);

	for (i = 0; i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
	{
		/* (not a slot no machine holds, for a client already removed) */
		if (client->machine_index != NONE &&
			server->game.machines[i].machine_index == client->machine_index)
		{
			if (!network_game_remove_machine(
				&server->game,
				&server->game.machines[i]))
			{
				error(
					_error_silent,
					"network_game_server_remove_client_machine_from_game() failed to remove the offending machine from the server's copy of the game");
			}
			break;
		}
	}

	for (i = 0; i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
	{
		if (&server->client_machines[i] == client)
		{
			if (server->client_machines[i].connection != NULL)
			{
				if (!network_server_close_client_connection(
					server->connection,
					server->client_machines[i].connection))
				{
					network_event("server failed to close a client's connection");
				}
			}

			{
				/* players this machine queued to join in game go with it: a
				machine that joins later may get its index */
				long waiting_index = 0;

				if (server->queued_player_valid &&
					server->queued_player.machine_index == client->machine_index)
				{
					server->queued_player_valid = FALSE;
				}
				while (waiting_index < server->waiting_player_count)
				{
					if (server->waiting_players[waiting_index].machine_index == client->machine_index)
					{
						server->waiting_player_count--;
						csmemmove(
							&server->waiting_players[waiting_index],
							&server->waiting_players[waiting_index + 1],
							(server->waiting_player_count - waiting_index) * sizeof(struct network_player));
					}
					else
					{
						waiting_index++;
					}
				}
			}
			server->client_machines[i].connection = NULL;
			server->client_machines[i].last_received_update_sequence_number = 0;
			server->client_machines[i].last_heard_time = 0;
			server->client_machines[i].machine_index = NONE;
			server->client_machines[i].flags = 0;
			network_game_server_client_machine_addresses[i] = 0;
			network_game_server_forget_datagram_port(i);
			success = TRUE;
			break;
		}
	}

	if (!success)
	{
		network_event(
			"network_game_server_remove_client_machine_from_game() failed to find the specified machine");
	}
	else
	{
		/* the machine may have been the last the others waited for */
		network_game_server_check_loading_complete(server);
	}

	return success;
}

/* a client machine gone: out of the game if it joined it, else (a
connection that never joined, whose machine the game does not have) only
its connection */
static boolean network_game_server_drop_client_machine(
	struct network_game_server *server,
	struct network_game_server_client_machine *client)
{
	if (network_game_server_client_machine_is_joined_to_game(server, client) &&
		network_game_server_remove_machine_from_game(server, &server->game.machines[client->machine_index]))
	{
		return TRUE;
	}
	if (client->machine_index == NONE)
	{
		return TRUE;
	}
	return network_game_server_remove_client_machine_from_game(server, client);
}

/* port: a machine that has loaded starts its first frames (above) */
static void network_game_server_client_machine_first_frames_begin(
	struct network_game_server_client_machine *machine)
{
	if (!VALID_INDEX(machine->machine_index, MAXIMUM_NETWORK_MACHINE_COUNT))
		return;
	network_game_server_client_machine_first_frames_over[machine->machine_index] = FALSE;
	network_game_server_client_machine_steady_since[machine->machine_index] = system_milliseconds();
}

void network_game_server_client_machine_heard(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	unsigned long now = system_milliseconds();
	short index = machine->machine_index;

	(void)server;
	/* port: a gap starts the steady time again; heard steadily long
	enough, its first frames are over (above) */
	if (VALID_INDEX(index, MAXIMUM_NETWORK_MACHINE_COUNT) &&
		TEST_FLAG(machine->flags, _network_client_machine_level_loaded_bit) &&
		!network_game_server_client_machine_first_frames_over[index])
	{
		if (now - machine->last_heard_time > NETWORK_GAME_SERVER_FIRST_FRAMES_GAP)
			network_game_server_client_machine_steady_since[index] = now;
		else if (now - network_game_server_client_machine_steady_since[index] >= NETWORK_GAME_SERVER_FIRST_FRAMES_STEADY)
			network_game_server_client_machine_first_frames_over[index] = TRUE;
	}
	machine->last_heard_time = now;
}

/* port: whether a machine in the game is still in its first frames (above) */
static boolean network_game_server_client_machine_in_first_frames(
	struct network_game_server_client_machine const *machine)
{
	return VALID_INDEX(machine->machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) &&
		TEST_FLAG(machine->flags, _network_client_machine_level_loaded_bit) &&
		!network_game_server_client_machine_first_frames_over[machine->machine_index] &&
		system_milliseconds() - network_game_server_client_machine_loaded_times[machine->machine_index] <
			NETWORK_GAME_SERVER_FIRST_FRAMES_WINDOW;
}

boolean network_game_server_client_machine_is_local(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	struct network_game_client *client = global_network_game_client_get();

	return client &&
		network_game_server_client_machine_is_joined_to_game(server, machine) &&
		network_game_client_get_machine_index(client) == machine->machine_index;
}

/* port: the lobby timeout (#4039). The original host idles every client's
connection with _connection_dont_timeout and times out none in its lobby, so
a machine gone silent there (frozen, its network gone) held its slot, and a
countdown waiting for a number of players, until its stream failed, about 15
minutes later. A machine in the lobby that has the map sends its precache
report every second (network_game_client_update_precache_status, as the
original client does, and Legacy's), so one that has said it has the map and
then is silent for network.lobby_timeout seconds (30 by default, twice the
15 the client gives its host in the lobby; at most an hour, 0 for never) is
dropped, as a machine that times out is. Not one still getting the map
ready (it sends nothing until it has it), nor any once the countdown is
over (the machines load the level then, silent; the load's own limits
hold), nor the host's own machine. The host sends nothing new. */
static unsigned long network_game_server_lobby_timeout_milliseconds(
	void)
{
	static unsigned long milliseconds = 30UL * MILLISECONDS_PER_SECOND;
	static unsigned long read_at = (unsigned long)-1;

	if (read_at != config_changes())
	{
		long seconds = config_integer("network.lobby_timeout");

		read_at = config_changes();
		milliseconds = (unsigned long)(seconds < 0 ? 0 : seconds > 3600 ? 3600 : seconds) * MILLISECONDS_PER_SECOND;
	}
	return milliseconds;
}

/* port: a connection that has not joined in time, or a machine in the game
gone silent (the lockstep netcode's stall timed it out; the distributed
netcode waits for no machine), or one in the lobby (above) */
static boolean network_game_server_client_machine_timed_out(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	unsigned long silence = system_milliseconds() - machine->last_heard_time;

	if (!network_game_server_client_machine_is_joined_to_game(server, machine))
		return silence > NETWORK_GAME_SERVER_JOIN_TIMEOUT;
	if (server->state == _network_game_server_state_pregame &&
		!server->sent_start_game_message &&
		TEST_FLAG(machine->flags, _network_client_machine_precached_bit) &&
		!network_game_server_client_machine_is_local(server, machine) &&
		!network_game_server_client_machine_is_virtual(machine) &&
		!NETWORK_GAME_SERVER_MACHINE_DOWNLOADING(machine->machine_index))
	{
		unsigned long timeout = network_game_server_lobby_timeout_milliseconds();

		return timeout && silence > timeout;
	}
	if (server->state != _network_game_server_state_ingame ||
		network_game_server_client_machine_is_local(server, machine) ||
		/* (port: a virtual machine is never heard from; its client's own
		connection times out, port/common/server/host/ce_transport.c) */
		network_game_server_client_machine_is_virtual(machine))
	{
		return FALSE;
	}
	if (TEST_FLAG(machine->flags, _network_client_machine_level_loaded_bit))
	{
		/* port: (every mode) a machine's first minute after it loaded:
		silent up to a minute. Its first frames make the map's pipelines,
		17 s on a software renderer or with no pipeline cache, after it
		said it was loaded; and until its first frames are over, silent up
		to three minutes at once: a Halo 3 level's took a software renderer
		94 s in one frame (network_rules.h, #4310) */
		return network_rules_first_frames_timed_out(silence,
			system_milliseconds() - network_game_server_client_machine_loaded_times[machine->machine_index],
			network_game_server_client_machine_first_frames_over[machine->machine_index],
			NETWORK_GAME_SERVER_CLIENT_TIMEOUT, NETWORK_GAME_SERVER_FIRST_FRAMES_GRACE,
			NETWORK_GAME_SERVER_FIRST_FRAMES_LIMIT, NETWORK_GAME_SERVER_FIRST_FRAMES_WINDOW);
	}
	/* (joining the game in progress: waiting for its players to be added,
	or loading; port: one that adds none in the time a machine has to in
	the pregame holds its slot for nothing) */
	if (!network_game_server_machine_has_players(server, machine->machine_index) &&
		!network_game_server_machine_has_waiting_players(server, machine->machine_index) &&
		system_milliseconds() - network_game_server_client_machine_join_times[machine->machine_index] >
			NETWORK_GAME_SERVER_PLAYERLESS_MACHINE_TIMEOUT &&
		/* (port: not while it downloads the map: map sharing) */
		!NETWORK_GAME_SERVER_MACHINE_DOWNLOADING(machine->machine_index))
	{
		return TRUE;
	}
	return silence > NETWORK_GAME_SERVER_LATE_JOINER_TIMEOUT;
}

boolean network_game_server_remove_machine_from_game(
	struct network_game_server *server,
	struct network_machine *machine)
{
	boolean success = FALSE;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x299, server);

	if (NONE == machine->machine_index)
	{
		network_event(
			"network_game_server_remove_machine_from_game called with a machine_index of NONE");
	}

	if (network_machine_is_valid(machine))
	{
		int i;

		for (i = 0; i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
		{
			if (server->client_machines[i].machine_index == machine->machine_index)
			{
				success = network_game_server_remove_client_machine_from_game(
					server,
					&server->client_machines[i]);
				if (!success)
				{
					network_event(
						"network_game_server_remove_client_machine_from_game() failed in network_game_server_remove_machine_from_game()");
				}
				break;
			}
		}

		if (i == MAXIMUM_NETWORK_MACHINE_COUNT)
		{
			network_event(
				"network_game_server_remove_machine_from_game() failed to find the specified machine");
		}

		if (machine->machine_index != NONE)
		{
			success = network_game_remove_machine(&server->game, machine);
			if (!success)
			{
				network_event(
					"network_game_remove_machine() failed in network_game_server_remove_machine_from_game()");
			}
		}

		/* (the lobby's: not to machines loading the game, which have the
		settings it started with, and are told of a player gone once it has
		loaded, network_game_server_remove_players_gone_while_loading) */
		if (network_game_server_lobby_is_open(server))
		{
			boolean sent_game_settings =
				network_game_server_send_game_data_pregame(server);
			if (!sent_game_settings)
			{
				network_event(
					"network_game_server_remove_machine_from_game() failed to send updated game settings to remaining clients");
			}
		}
	}
	else
	{
		network_event(
			"attempted to remove an invalid machine from the game in network_game_server_remove_machine_from_game()");
		network_event("machine name = <not implemented>");
		network_event("machine index = %x", machine->machine_index);
		network_game_server_dump(server);
	}

	return success;
}

static void dump_network_game_data(
	char *prefix,
	struct network_game *network_game_data)
{
#ifdef DEBUG
	network_event("%snetwork_game_data", prefix);
	network_event("%smachine_count %d", prefix, network_game_data->machine_count);
	{
		long itr;
		for (itr = 0; itr < MAXIMUM_NETWORK_MACHINE_COUNT; itr++)
		{
			/* the native builds log only the slots in use, a line each: each
			line reopens the log, and 128 empty slots took seconds */
			if (network_game_data->machines[itr].machine_index == NONE)
			{
				continue;
			}
			network_event(
				"\t%smachine %d %x",
				prefix,
				itr,
				network_game_data->machines[itr].machine_index);
		}
	}

	network_event("%splayer_count %d", prefix, network_game_data->player_count);
	{
		long itr;
		for (itr = 0; itr < MAXIMUM_NETWORK_PLAYER_COUNT; itr++)
		{
			if (network_game_data->players[itr].machine_index == NONE)
			{
				continue;
			}
			network_event("%splayer %d: machine_index %x controller_index %x team_index %x player_list_index %x",
				prefix,
				itr,
				network_game_data->players[itr].machine_index,
				network_game_data->players[itr].controller_index,
				network_game_data->players[itr].team_index,
				network_game_data->players[itr].player_list_index);
		}
	}

	network_event("%snetwork_game_random_seed %x", prefix,
		network_game_data->random_seed);
	network_event("%snumber_of_games_played %d", prefix,
		network_game_data->number_of_games_played);
#endif

	return;
}

static void network_game_server_dump(
	struct network_game_server *server)
{
#ifdef DEBUG
	long itr;

	network_event("*************BEGIN*************");
	network_event("\tconnection %x", server->connection);
	network_event("\tstate %x", server->state);
	network_event("\tflags %x", server->flags);
	dump_network_game_data("\t", &server->game);

	network_event("client_machines:");
	for (itr = 0; itr < MAXIMUM_NETWORK_MACHINE_COUNT; itr++)
	{
		struct network_game_server_client_machine *client_machine =
			server->client_machines + itr;
		char *connection_status = "no connection";

		if (client_machine->connection != NULL)
		{
			connection_status = network_connection_active(client_machine->connection)
				? "(active)" : "(dead)";
		}

		if (client_machine->connection == NULL && client_machine->machine_index == NONE)
		{
			continue;
		}
		network_event("\tclient %d: connection %x %s last_received_update_sequence_number %d last_heard_time %d machine_index %x flags %x",
			itr,
			client_machine->connection,
			connection_status,
			client_machine->last_received_update_sequence_number,
			client_machine->last_heard_time,
			client_machine->machine_index,
			client_machine->flags);
	}

	network_event("\tnext_update_number %d", server->next_update_number);
	network_event("\ttime_of_last_keep_alive %d", server->time_of_last_keep_alive);
	network_event("\ttime_of_first_client_loading_completion %d",
		server->time_of_first_client_loading_completion);
	network_event("*************END*************");
#endif

	return;
}

/**
 * @brief Starts, adjusts or stops the pregame countdown on an event.
 * With game.start_with_one_player a lone machine starts the countdown
 * without a remote client.
 * @param server the server, in the pregame state
 * @param countdown_event a _network_game_server_countdown_event_*
 */
void network_game_server_update_countdown(
	struct network_game_server *server,
	short countdown_event)
{
	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x66E,
		server && server->state == _network_game_server_state_pregame);

	if (server->countdown_state.paused == FALSE)
	{
		boolean ok_to_countdown = server_ok_to_countdown(server);

		if (ok_to_countdown ||
			countdown_event == _network_game_server_countdown_event_stop)
		{
			if (server->countdown_state.active == TRUE)
			{
				if (!server->countdown_state.adjusted_time_this_tick)
				{
					switch (countdown_event)
					{
						case _network_game_server_countdown_event_player_left:
							server->countdown_state.adjusted_time_this_tick = TRUE;
							countdown_timer_increment(
								&server->countdown_state.timer,
								NETWORK_GAME_COUNTDOWN_ADJUSTMENT,
								NETWORK_GAME_COUNTDOWN_TIME);
							break;

						case _network_game_server_countdown_event_player_joined:
							server->countdown_state.adjusted_time_this_tick = TRUE;
							if (countdown_timer_get_time_remaining(&server->countdown_state.timer) >
								NETWORK_GAME_MINIMUM_COUNTDOWN_TIME)
							{
								countdown_timer_decrement(
									&server->countdown_state.timer,
									NETWORK_GAME_COUNTDOWN_ADJUSTMENT);
								if (countdown_timer_get_time_remaining(&server->countdown_state.timer) <
									NETWORK_GAME_MINIMUM_COUNTDOWN_TIME)
								{
									countdown_timer_set_time_remaining(
										&server->countdown_state.timer,
										NETWORK_GAME_MINIMUM_COUNTDOWN_TIME);
								}
							}
							break;

						case _network_game_server_countdown_event_stop:
							server->countdown_state.active = FALSE;
							server->countdown_state.adjusted_time_this_tick = TRUE;
							break;

						case _network_game_server_countdown_event_start_immediately:
							server->countdown_state.adjusted_time_this_tick = TRUE;
							countdown_timer_set_time_remaining(&server->countdown_state.timer, 0);
							break;
					}
				}
			}
			else
			{
				unsigned long now = system_milliseconds();

				if (countdown_event == _network_game_server_countdown_event_start_immediately)
				{
					countdown_timer_set_time_remaining(&server->countdown_state.timer, 0);
					server->countdown_state.active = TRUE;
					server->countdown_state.adjusted_time_this_tick = FALSE;
					network_game_server_countdown_started(server);
				}
				else
				{
					boolean other_players = network_game_server_get_client_machine_count(server) > 1;

#ifdef HALO_SERVER
					{
						/* port: a dedicated server's Custom Edition players are
						on virtual machines, which have no connection to count
						(server_has_enough_machines): with them there, the
						lobby counts down without another machine, or a game
						with only them never starts (port/common/server/host/server_ce.c) */
						boolean server_ce_players_present(void); SERVER_BOTS(if (server_bots_present()) other_players = TRUE;)

						if (server_ce_players_present())
							other_players = TRUE;
					}
#endif
					if (network_game_should_accept_remote_connections() == FALSE ||
						network_game_solo_game() ||
						other_players)
					{
						unsigned long countdown;

						if (network_game_is_splitscreen_local())
							countdown = NETWORK_GAME_SPLITSCREEN_COUNTDOWN_TIME;
						else
							countdown = NETWORK_GAME_COUNTDOWN_TIME;

						server->countdown_state.active = TRUE;
						countdown_timer_set_time_remaining(
							&server->countdown_state.timer,
							countdown);
						server->countdown_state.adjusted_time_this_tick = FALSE;
						server->countdown_state.last_countdown_message_time = 0;
						network_game_server_countdown_started(server);
					}
				}
			}
		}
	}

	return;
}

/* port: the lobby takes changes (players, machines' and players' settings):
not once the game has started, which every machine loads from the settings
sent with its start */
boolean network_game_server_lobby_is_open(
	struct network_game_server *server)
{
	return server->state == _network_game_server_state_pregame && !server->sent_start_game_message;
}

/* port: a client machine's slower (the pregame screen's, adding time to the
countdown): once each countdown, and not in its last ten seconds (the Xbox
game took any number from any machine, which could hold the lobby for ever);
the host's own as often as it likes */
boolean network_game_server_client_machine_may_slow_countdown(
	struct network_game_server *server,
	struct network_game_server_client_machine *machine)
{
	if (!server->countdown_state.active ||
		network_game_server_client_machine_is_local(server, machine))
	{
		return TRUE;
	}
	if (!VALID_INDEX(machine->machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) ||
		network_game_server_countdown_slowed[machine->machine_index] ||
		countdown_timer_get_time_remaining(&server->countdown_state.timer) < 10 * MILLISECONDS_PER_SECOND)
	{
		return FALSE;
	}
	network_game_server_countdown_slowed[machine->machine_index] = TRUE;
	return TRUE;
}

/* ---------- private code */

static void network_game_server_countdown_started(
	struct network_game_server *server)
{
	(void)server;
	csmemset(network_game_server_countdown_slowed, 0, sizeof(network_game_server_countdown_slowed));
}

void get_unique_random_name(
	struct network_game_server *server,
	struct network_player *player)
{
	wchar_t const *name;
	long duplicate_count;
	long attempt_count = 0;

	do
	{
		long player_index;

		name = network_game_get_random_player_name();
		duplicate_count = 0;

		for (player_index = 0;
			player_index < MAXIMUM_NETWORK_PLAYER_COUNT;
			player_index++)
		{
			struct network_player *existing_player =
				&server->game.players[player_index];

			if (network_player_is_valid(existing_player) &&
				!ustrcmp(existing_player->name, name))
			{
				duplicate_count++;
			}
		}
	}
	while (duplicate_count != 0 && ++attempt_count < MAXIMUM_UNIQUE_NAME_ATTEMPTS);

	ustrncpy(player->name, name, NETWORK_PLAYER_NAME_LENGTH - 1);
	player->name[NETWORK_PLAYER_NAME_LENGTH - 1] = 0;

	/* every random name is taken: number this one ("Name2", "Name3", ...)
	until it is unique */
	if (duplicate_count != 0)
	{
		wchar_t base_name[NETWORK_PLAYER_NAME_LENGTH];
		long number;

		csmemcpy(base_name, player->name, sizeof(base_name));
		for (number = 2; number < 1000 && !player_name_is_unique(server, player->name); number++)
		{
			wchar_t digits[4];
			long digit_count = 0;
			long base_length = (long)ustrlen(base_name);
			long value;

			for (value = number; value; value /= 10)
			{
				digits[digit_count++] = (wchar_t)(L'0' + value % 10);
			}
			base_length = MIN(base_length, NETWORK_PLAYER_NAME_LENGTH - 1 - digit_count);
			csmemcpy(player->name, base_name, base_length * sizeof(wchar_t));
			while (digit_count > 0)
			{
				player->name[base_length++] = digits[--digit_count];
			}
			player->name[base_length] = 0;
		}
	}

	return;
}

void get_unique_random_color(
	struct network_game_server *server,
	struct network_player *player)
{
	long attempt_count = 0;
	long color_index;
	boolean unique;

	do
	{
		long player_index;

		color_index = attempt_count < MAXIMUM_GOOD_COLOR_ATTEMPTS
			? player_profile_get_random_good_color()
			: player_profile_get_random_color();

		unique = TRUE;

		for (player_index = 0;
			player_index < MAXIMUM_NETWORK_PLAYER_COUNT;
			player_index++)
		{
			if (network_player_is_valid(&server->game.players[player_index]) &&
				server->game.players[player_index].primary_color_index == color_index)
			{
				unique = FALSE;
				break;
			}
		}

		attempt_count++;
	}
	while (!unique && attempt_count < MAXIMUM_UNIQUE_COLOR_ATTEMPTS);

	player->primary_color_index = (short)color_index;

	return;
}

static boolean player_name_is_unique(
	struct network_game_server *server,
	wchar_t const *name)
{
	long player_index;

	for (player_index = 0;
		player_index < MAXIMUM_NETWORK_PLAYER_COUNT;
		player_index++)
	{
		struct network_player *player = &server->game.players[player_index];

		if (network_player_is_valid(player) && !ustrcmp(player->name, name))
			return FALSE;
	}

	return TRUE;
}

static short network_game_server_get_client_machine_count(
	struct network_game_server *server)
{
	short client_machine_count = 0;
	short client_machine_index;

	for (client_machine_index = 0;
		client_machine_index < MAXIMUM_NETWORK_MACHINE_COUNT;
		client_machine_index++)
	{
		if (server->client_machines[client_machine_index].connection &&
			network_game_server_client_machine_is_joined_to_game(server,
				&server->client_machines[client_machine_index]))
		{
			client_machine_count++;
		}
	}

	return client_machine_count;
}

/* port: the PC menus' server settings (port/linux/game/menu_functions.c):
the game's name and the most players it takes, every game the server sets
up; none (empty, 0) keeps the Xbox's (the machine's name, every player the
native builds hold) */
static struct
{
	wchar_t name[NETWORK_GAME_NAME_LENGTH];
	long maximum_players;
} network_game_server_port_settings;

#ifdef HALO_CONSOLE_ONLINE_HOST_PLAYERS
/* port: whether the games this console hosts are for the internet too (the
console port's: halo_console_features.h) */
boolean console_host_online(void);
#endif

static void network_game_server_port_settings_apply(
	struct network_game_server *server)
{
	if (network_game_server_port_settings.name[0])
	{
		ustrncpy(server->game.name, network_game_server_port_settings.name, NETWORK_GAME_NAME_LENGTH - 1);
		server->game.name[NETWORK_GAME_NAME_LENGTH - 1] = 0;
	}
	if (network_game_server_port_settings.maximum_players > 0)
	{
		server->game.maximum_players = (byte)PIN(network_game_server_port_settings.maximum_players, 2,
			MAXIMUM_HOSTED_PLAYER_COUNT);
	}
#ifdef HALO_CONSOLE_ONLINE_HOST_PLAYERS
	/* (a game the console hosts for the internet, never more than it
	hosts online) */
	if (console_host_online())
		server->game.maximum_players = (byte)MIN(server->game.maximum_players, HALO_CONSOLE_ONLINE_HOST_PLAYERS);
#endif
#ifdef HALO_CONSOLE_COOP_PLAYERS
	/* (a co-op game, a gametype with no game engine, never more than the
	console plays: network_game_server_port_set_cooperative) */
	if (server->game.variant.game_engine_index == game_engine_none)
		server->game.maximum_players = (byte)MIN(server->game.maximum_players, COOPERATIVE_HOSTED_PLAYER_COUNT);
#endif
}

/* port: the hosted multiplayer game's most players (the settings' own, or
the most this machine hosts), as a game leaving co-op takes them */
static void network_game_server_port_multiplayer_maximum(
	struct network_game_server *server)
{
	byte before = server->game.maximum_players;

	server->game.maximum_players = network_game_server_port_settings.maximum_players > 0 ?
		(byte)PIN(network_game_server_port_settings.maximum_players, 2, MAXIMUM_HOSTED_PLAYER_COUNT) :
		(byte)MAXIMUM_HOSTED_PLAYER_COUNT;
#ifdef HALO_CONSOLE_ONLINE_HOST_PLAYERS
	if (console_host_online())
		server->game.maximum_players = (byte)MIN(server->game.maximum_players, HALO_CONSOLE_ONLINE_HOST_PLAYERS);
#endif
	if (server->game.maximum_players != before)
	{
		network_event("capacity: a multiplayer game type, %d players at most (was %d, co-op's)",
			(int)server->game.maximum_players, (int)before);
	}
}

void network_game_server_port_set_settings(
	wchar_t const *name,
	long maximum_players)
{
	struct network_game_server *server = global_network_game_server_get();

	ustrncpy(network_game_server_port_settings.name, name ? name : L"", NETWORK_GAME_NAME_LENGTH - 1);
	network_game_server_port_settings.name[NETWORK_GAME_NAME_LENGTH - 1] = 0;
	network_game_server_port_settings.maximum_players = maximum_players;
	if (server)
		network_game_server_port_settings_apply(server);
}

/* port: a game a host runs afresh. A machine that asked to join as the last
game ended, before the server switched to the pregame, is left waiting behind
the one it holds (server->queued_player): the server refuses every later join
with "network_game_add_player() failed" and sits in the lobby for good
(network_test.c's host, which starts the next game by itself: the dedicated
servers). */
void network_game_server_port_clear_queued_players(
	struct network_game_server *server)
{
	if (server)
	{
		server->queued_player_valid = FALSE;
		server->waiting_player_count = 0;
	}
}

void network_game_server_port_cooperative_won(
	char const *next_map)
{
	struct network_game_server *server = global_network_game_server_get();

	if (!server)
		return;
	csstrncpy(network_game_server_cooperative_next_map, next_map ? next_map : server->game.map.name,
		sizeof(network_game_server_cooperative_next_map) - 1);
	network_game_server_cooperative_next_map[sizeof(network_game_server_cooperative_next_map) - 1] = 0;
	network_game_server_switch_to_postgame(server);
	/* Back to the lobby at once, with the next level set up there to start
	or change. Multiplayer leaves the postgame when the host presses a button
	on its scoreboard (game_engine.c); co-op has neither, and every machine
	was left on the level's last screen. */
	network_game_server_reset_to_pregame(server);
}

#ifdef HALO_CONSOLE_NETWORK_COOP
/* port: whether this machine hosts a network co-op game (a gametype with no
game engine, named as network_game_server_port_cooperative_apply names it;
a multiplayer game between rounds has no engine either): a console's host
goes back to its lobby after a level, not to Select Map (ui_widget.c's
network_game_reset_to_pregame_ui) */
boolean network_game_server_port_hosting_cooperative(
	void)
{
	struct network_game_server *server = global_network_game_server_get();
	wchar_t const *name;

	if (!server || server->game.variant.game_engine_index != game_engine_none)
		return FALSE;
	name = server->game.variant.human_readable_game_description;
	return name[0] == L'C' && name[1] == L'o' && name[2] == L'-' && name[3] == L'o' && name[4] == L'p';
}
#endif

/* port: the co-op host's RESTART LEVEL (main.c's main loop, from the pause
menu): the round ends for everyone and the lobby has the same level, as a won
level's does. Only while the game is on: a second request once the server is
back in the pregame would rebuild it from the multiplayer playlist */
void network_game_server_port_cooperative_restart(
	void)
{
	struct network_game_server *server = global_network_game_server_get();

	if (server && server->state == _network_game_server_state_ingame)
		network_game_server_port_cooperative_won(NULL);
}

/* port: reapply the co-op settings after a won round, since the playlist
the next round is set up from (network_game_server_setup_game_from_playlist)
has a multiplayer gametype and map */
static void network_game_server_cooperative_round(
	struct network_game_server *server)
{
	struct game_variant variant;
	short friendly_fire = server->game.variant_options.friendly_fire;

	if (!network_game_server_cooperative_next_map[0])
		return;
	csmemset(&variant, 0, sizeof(variant));
	ustrncpy(variant.human_readable_game_description, L"Co-op",
		NUMBEROF(variant.human_readable_game_description) - 1);
	csmemcpy(&server->game.variant, &variant, sizeof(server->game.variant));
	network_game_server_variant_options(&server->game.variant, &server->game.variant_options);
	/* (Server Setup's FRIENDLY FIRE, for every level of the game) */
	server->game.variant_options.friendly_fire = friendly_fire;
	csstrncpy(server->game.map.name, network_game_server_cooperative_next_map, sizeof(server->game.map.name) - 1);
	server->game.map.name[sizeof(server->game.map.name) - 1] = 0;
	server->game.map.version = (long)cache_files_map_choose(server->game.map.name, sizeof(server->game.map.name));
	main_set_multiplayer_map_name(server->game.map.name);
	server->game.maximum_teams = 1;
#ifdef HALO_CONSOLE_COOP_PLAYERS
	/* (the playlist's game took the multiplayer most again) */
	server->game.maximum_players = (byte)MIN(server->game.maximum_players, COOPERATIVE_HOSTED_PLAYER_COUNT);
#endif
	network_game_server_cooperative_next_map[0] = 0;
}

void network_game_server_port_set_cooperative(
	struct network_game_server *server,
	short difficulty)
{
	if (!server || server->state != _network_game_server_state_pregame)
		return;
#if defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_NETWORK_COOP)
	/* port: no network co-op on the console (port/xbox/game/xbox_coop.c) */
	(void)difficulty;
	return;
#endif
	server->game.difficulty = difficulty;
	/* (Server Setup's default for co-op, menu_functions.c's
	COOPERATIVE_DEFAULT_PLAYERS, until it sets its own; a console's own
	most, HALO_CONSOLE_COOP_PLAYERS, which a fifth player's join on the
	original Xbox finds full: network_game_manager.c) */
	server->game.maximum_players = COOPERATIVE_HOSTED_PLAYER_COUNT;
	if (!network_game_server_send_game_data_pregame(server))
		network_event("network_game_server_port_set_cooperative() failed to send updated game settings to clients");

	return;
}

void network_game_server_port_set_cooperative_friendly_fire(
	short friendly_fire)
{
	struct network_game_server *server = global_network_game_server_get();

	if (!server || friendly_fire < 0 || friendly_fire >= NUMBER_OF_FRIENDLY_FIRE_MODES)
		return;
	server->game.variant_options.friendly_fire = friendly_fire;
	if (server->state == _network_game_server_state_pregame && !network_game_server_send_game_data_pregame(server))
		network_event("network_game_server_port_set_cooperative_friendly_fire() failed to send updated game settings to clients");
}

void network_game_server_port_set_cooperative_player_collisions(
	boolean player_collisions)
{
	struct network_game_server *server = global_network_game_server_get();

	if (!server)
		return;
	SET_FLAG(server->game.cooperative_flags, _network_game_cooperative_no_player_collisions_bit, !player_collisions);
	if (server->state == _network_game_server_state_pregame && !network_game_server_send_game_data_pregame(server))
		network_event("network_game_server_port_set_cooperative_player_collisions() failed to send updated game settings to clients");
}

void network_game_server_port_set_cooperative_ally_damage(
	boolean ally_damage)
{
	struct network_game_server *server = global_network_game_server_get();

	if (!server)
		return;
	SET_FLAG(server->game.cooperative_flags, _network_game_cooperative_no_ally_damage_bit, !ally_damage);
	if (server->state == _network_game_server_state_pregame && !network_game_server_send_game_data_pregame(server))
		network_event("network_game_server_port_set_cooperative_ally_damage() failed to send updated game settings to clients");
}

/* port: the gametype's further options of the game this machine hosts (the
game modes layer's 16 bytes, source/game/game_modes.c; docs/modes.md),
beside the game record, whose size the game's wire fixes: the menus' when
the game is the menus' gametype, else none; sanitized, and never a mode
this build does not play (network_rules_mode_options_host). What a 35+
record carries (network_server_message_handler.c), and what the game plays
by (network_game_mode_options) */
static unsigned char network_game_server_mode_options_bytes[16];
static boolean network_game_server_mode_options_given = FALSE;

unsigned char const *network_game_server_mode_options(
	void)
{
	if (!network_game_server_mode_options_given)
	{
		network_rules_extended_options_default(network_game_server_mode_options_bytes);
		network_game_server_mode_options_given = TRUE;
	}
	return network_game_server_mode_options_bytes;
}

/* port: the further options the game plays by (network_game_manager.c, as
the game's variant is set): the host's own, else a client's from its host's
record (network_client_message_handler.c) */
unsigned char const *network_game_mode_options(
	void)
{
	unsigned char const *network_game_client_mode_options(void);

	if (global_network_game_server_get())
		return network_game_server_mode_options();
	return network_game_client_mode_options();
}

/* port: the modes the hosted game needs of every machine
(NETWORK_RULES_MODES_* bits; 0 for a game of no mode and no Hardcore) */
static unsigned network_game_server_modes_needed(
	struct network_game_server *server)
{
	return network_rules_modes_needed(network_game_server_mode_options(), server->game.variant.game_engine_index,
		server->game.variant.universal_variant.teams != 0);
}

/* port: a gametype's PC options: the menus' (player_ui_set_game_variant_options)
when it is the menus' gametype, else its defaults; and its further options
the same way */
static void network_game_server_variant_options(
	struct game_variant const *variant,
	struct game_variant_options *options)
{
	struct game_variant chosen;

	if (player_ui_game_variant_specified(&chosen) && !csmemcmp(&chosen, variant, sizeof(chosen)))
	{
		*options = *player_ui_get_game_variant_options();
		csmemcpy(network_game_server_mode_options_bytes, player_ui_get_game_mode_options(),
			sizeof(network_game_server_mode_options_bytes));
	}
	else
	{
		game_variant_options_default(variant, options);
		network_rules_extended_options_default(network_game_server_mode_options_bytes);
	}
	network_rules_mode_options_host(network_game_server_mode_options_bytes);
	network_game_server_mode_options_given = TRUE;
}

/**
 * @brief Opens the server's game for the stage its variant names. The
 * minimum player count is 1 with game.start_with_one_player, else 2.
 * @param server the server
 * @return TRUE if the game was opened; FALSE if the stage is not found
 * (probably a missing playlist)
 */
static boolean network_game_server_setup_game_from_playlist(
	struct network_game_server *server)
{
	boolean success = FALSE;

	if (mcc_ui_network_restart_settings(server)) return TRUE;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x961, server);

#ifdef HALO_HALO2
	/* port: Halo 3 mode's lobby keeps its map after a game. Its lobbies (the
	front end's, h3_net.c, and network_test.c's host) set the map on the
	server alone, so the playlist's stage still holds what it had when the
	game was hosted: with Halo's ui.map installed, the engine's default,
	carousel. Back from the scores, every joined machine was sent that map,
	which is in no Halo 3 files, and refused the lobby and left. */
	if (halo3_mode_active() && server->game.map.name[0])
		game_engine_override_map_name(server->game.map.name);
#endif
	network_event("setting up a net game");
	if (game_engine_get_current_stage(&server->game.variant, server->game.map.name))
	{
		wchar_t machine_name[MAXIMUM_MACHINE_NAME_LENGTH] = L"<unknown>";

		network_game_generate_local_machine_name(machine_name);
		ustrncpy(server->game.name, machine_name, NETWORK_GAME_NAME_LENGTH - 1);
		server->game.name[NETWORK_GAME_NAME_LENGTH - 1] = L'\0';
		server->game.map.version = (long)cache_files_map_choose(server->game.map.name, sizeof(server->game.map.name));
		server->game.minimum_players = network_game_solo_game() ? 1 : 2;
		server->game.maximum_players = MAXIMUM_HOSTED_PLAYER_COUNT;
		network_game_server_port_settings_apply(server);
		network_game_server_variant_options(&server->game.variant, &server->game.variant_options);

		if (server->game.variant.universal_variant.teams)
		{
			server->game.maximum_teams = 2;
		}
		else
		{
			server->game.maximum_teams = 1;
		}

		network_game_server_open_game(server);
		success = TRUE;
	}
	else
	{
		error(
			_error_silent,
			"network game setup failed; probably due to a missing playlist");
	}

	return success;
}

static boolean network_game_server_add_new_client(
	struct network_game_server *server,
	struct network_connection *new_connection)
{
	boolean success = FALSE;
	int i;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x7D4, server && new_connection);

	/* (open, if not to joins now: a machine that joins while the others
	load the game is told so, network_game_server_handle_message_client_join_game_request) */
	if (TEST_FLAG(server->flags, _network_game_server_game_open_bit))
	{
		for (i = 0; i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
		{
			if (server->client_machines[i].machine_index == NONE)
			{
				struct transport_address client_address = { 0 };

				network_connection_get_address(
					new_connection,
					&client_address,
					NULL);
				if (client_address.address.ipv4_address)
				{
					/* port: the connections of an address that have not joined
					yet (each holds a machine's slot until the join timeout):
					a few, so that one machine does not take them all */
					long waiting_count = 0;
					long other_index;
					/* port: the machines connected already (a game of this
					machine alone takes its own, the first) */
					long connected_count = 0;
					extern boolean determinism_check_active(void);

					for (other_index = 0; other_index < MAXIMUM_NETWORK_MACHINE_COUNT; other_index++)
					{
						if (server->client_machines[other_index].connection)
							connected_count++;
					}

					for (other_index = 0;
						other_index < MAXIMUM_NETWORK_MACHINE_COUNT &&
							client_address.address.ipv4_address != IPV4_LOOPBACK_ADDRESS;
						other_index++)
					{
						struct network_game_server_client_machine *other = &server->client_machines[other_index];
						struct transport_address other_address = { 0 };

						if (!other->connection || network_game_server_client_machine_is_joined_to_game(server, other))
							continue;
						network_connection_get_address(other->connection, &other_address, NULL);
						if (other_address.address.ipv4_address == client_address.address.ipv4_address)
							waiting_count++;
					}
					if (!network_game_should_accept_remote_connections() &&
						client_address.address.ipv4_address != IPV4_LOOPBACK_ADDRESS)
					{
						network_event(
							"remote system tried to join our server but we are not accepting remote connections: address= '%s'",
							transport_address_to_string(&client_address));
					}
					/* port: a game of this machine alone - a local (split
					screen) game, or a determinism check's - takes no machine
					past its own. Loopback is let in for the machine's own
					client, but another copy of the game on the same computer
					came in that way too: a phantom player in a split screen
					game, a player joined to a check's replay */
					else if (connected_count > 0 &&
						(!network_game_should_accept_remote_connections() || determinism_check_active()))
					{
						network_event(
							"another machine tried to join a game of this machine alone: address= '%s'",
							transport_address_to_string(&client_address));
					}
					else if (waiting_count >= MAXIMUM_WAITING_CONNECTIONS_PER_ADDRESS)
					{
						network_event(
							"refusing another connection from %s, which has not joined with those it has",
							transport_address_to_string(&client_address));
					}
					else
					{
						server->client_machines[i].connection = new_connection;
						network_game_invalidate_machine(&server->game, i);
						server->client_machines[i].machine_index = (short)i;
						server->client_machines[i].flags =
							FLAG(_network_client_machine_connected_bit);
						/* (it has until the join timeout to join) */
						server->client_machines[i].last_heard_time = system_milliseconds();
						success = network_connection_server_accept_client_connection(
							server->connection,
							new_connection);
						if (success == TRUE)
						{
							network_event(
								"new remote connection accepted from %s",
								transport_address_to_string(&client_address));
						}
						else
						{
							/* port: the caller closes the connection: the slot
							must not keep it */
							server->client_machines[i].connection = NULL;
							server->client_machines[i].last_heard_time = 0;
							server->client_machines[i].machine_index = NONE;
							server->client_machines[i].flags = 0;
						}
					}
				}
				else
				{
					network_event(
						"network_connection_get_address() failed to get a valid address in network_game_server_add_new_client()");
				}

				break;
			}
		}

		if (i == MAXIMUM_NETWORK_MACHINE_COUNT)
		{
			network_event(
				"failed to find an available machine slot in network_game_server_add_new_client()");
		}
	}
	else
	{
		network_event(
			"network_game_server_add_new_client() failed because the game is closed");
	}

	return success;
}

static boolean network_game_server_handle_public_endpoint(
	struct network_game_server *server)
{
	boolean success = TRUE;
	word datagram_buffer[DATAGRAM_MAXIMUM_SIZE / sizeof(word)];
	word *message = datagram_buffer;
	word datagram_size = sizeof(datagram_buffer);
	struct transport_address source_address;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x810, server);

	while (success && network_connection_read(
		server->connection,
		message,
		&datagram_size,
		&source_address))
	{
		if ((success = network_game_server_handle_datagram(
			server,
			message,
			datagram_size,
			&source_address)) == FALSE)
		{
			network_event(
				"network_game_server_handle_datagram() failed in network_game_server_handle_public_endpoint()");
		}

		datagram_size = sizeof(datagram_buffer);
	}

	return success;
}

static boolean network_game_server_handle_client_machines(
	struct network_game_server *server)
{
	boolean success = TRUE;
	int i;
	unsigned long start_time = system_milliseconds();

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x827, server);

	for (i = 0; success && i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
	{
		struct network_game_server_client_machine *client_machine = &server->client_machines[i];

		if (client_machine->machine_index == NONE)
			continue;

		/* port: a virtual machine has no connection to read or lose; one
		the host kicks or bans goes as its client does (port/common/server/host/server_ce.c
		drops that client and removes the machine) */
		if (network_game_server_client_machine_is_virtual(client_machine))
		{
			if (network_game_server_kick_pending[client_machine->machine_index] != _kick_none)
			{
				short machine_index = client_machine->machine_index;

				network_game_server_kick_pending[machine_index] = _kick_none;
#ifdef HALO_SERVER
				{
					void server_ce_machine_dropped(long machine_index);

					server_ce_machine_dropped(machine_index);
				}
#endif
				if (network_game_server_port_machine_is_virtual(machine_index))
					network_game_server_port_remove_virtual_machine(machine_index);
			}
			continue;
		}

		if (!network_connection_active(client_machine->connection))
		{
			short machine_index = client_machine->machine_index;

			/* (a connection that never joined goes too: it held its slot, and
			the lobby's start, for ever) */
			if (network_game_server_drop_client_machine(server, client_machine))
			{
				network_event("client machine %x removed from game", machine_index);
				/* the native builds skip the dump here: it lists every machine
				and player, and when many machines leave at once the dumps
				keep the host writing its log for minutes */
			}
			else
			{
				network_event("failed to remove client machine %x from game", machine_index);
				network_game_server_dump(server);
			}
		}
		else if (network_connection_idle(
			client_machine->connection,
			_connection_dont_timeout,
			NULL) &&
			network_connection_connected(client_machine->connection))
		{
			word message_buffer[MAXIMUM_NETWORK_MESSAGE_SIZE / sizeof(word)];
			word *message = message_buffer;
			word message_buffer_size = sizeof(message_buffer);
			unsigned long machine_start_time = system_milliseconds();

			while (success && network_connection_read(
				client_machine->connection,
				message,
				&message_buffer_size,
				NULL))
			{
				if (network_game_server_handle_client_message(
					server,
					client_machine,
					message,
					message_buffer_size))
				{
					/* the message may have taken the machine out of the game
					(its graceful exit): its connection is gone */
					if (client_machine->machine_index == NONE || client_machine->connection == NULL)
						break;
					/* (a connection that has not joined is timed from when it
					connected: what it sends before its join does not count) */
					if (network_game_server_client_machine_is_joined_to_game(server, client_machine))
						network_game_server_client_machine_heard(server, client_machine);
					message_buffer_size = sizeof(message_buffer);
					/* port: the rest next frame (MAXIMUM_MESSAGE_MILLISECONDS_PER_IDLE) */
					if (system_milliseconds() - machine_start_time >= MAXIMUM_MESSAGE_MILLISECONDS_PER_MACHINE ||
						system_milliseconds() - start_time >= MAXIMUM_MESSAGE_MILLISECONDS_PER_IDLE)
					{
						break;
					}
				}
				else
				{
					short machine_index = client_machine->machine_index;

					network_event(
						"network_game_server_handle_client_message() failed in network_game_server_handle_client_machines()");
					if (client_machine->machine_index != NONE &&
						!network_game_server_drop_client_machine(server, client_machine))
					{
						network_event("failed to remove client machine %x from game", machine_index);
					}
					else
					{
						network_event("client machine %x removed from game", machine_index);
					}
					break;
				}
			}

			if (client_machine->machine_index != NONE &&
				network_game_server_client_machine_timed_out(server, client_machine))
			{
				short machine_index = client_machine->machine_index;

				/* (port: how long, and in which step: joining, loading or
				playing, warthog-xbox #210) */
				network_event("client machine %x timed out: nothing heard for %lu ms (%s)", machine_index,
					system_milliseconds() - client_machine->last_heard_time,
					!network_game_server_client_machine_is_joined_to_game(server, client_machine) ? "joining" :
					server->state == _network_game_server_state_pregame ? "in the lobby, network.lobby_timeout" :
					network_game_server_client_machine_in_first_frames(client_machine) ? "in its first frames in the game" :
					TEST_FLAG(client_machine->flags, _network_client_machine_level_loaded_bit) ? "in the game" :
					"loading or joining the game in progress");
				if (!network_game_server_drop_client_machine(server, client_machine))
					network_event("failed to remove client machine %x from game", machine_index);
			}
			/* port: one the distributed netcode found cheating, or the host
			banned or kicked: told, and dropped; its address kept out but
			for a kick's (and one the dedicated server's commands drop: told
			why, and dropped) */
			else if (VALID_INDEX(client_machine->machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) &&
				network_game_server_kick_pending[client_machine->machine_index] != _kick_none)
			{
				short machine_index = client_machine->machine_index;
				struct message_server_machine_rejected rejection;
				struct network_message *message;
				unsigned long address = network_game_server_client_machine_addresses[machine_index];
				boolean kept_out = network_game_server_kick_pending[machine_index] == _kick_kept_out;

				rejection.reason = network_game_server_kick_rejection_codes[machine_index];
				network_game_server_kick_pending[machine_index] = _kick_none;
				if (kept_out && address && !network_game_server_client_machine_is_local(server, client_machine))
				{
					network_game_server_kicked_addresses[network_game_server_kicked_address_next++ %
						MAXIMUM_KICKED_ADDRESSES] = address;
				}
				message = create_network_game_message(_message_server_machine_rejected, &rejection, sizeof(rejection));
				if (message)
					network_game_server_send_message_to_client_machine(server, client_machine, message);
				if (!network_game_server_drop_client_machine(server, client_machine))
					network_event("failed to remove client machine %x from game", machine_index);
			}
		}
		else
		{
			short machine_index = client_machine->machine_index;

			if (network_game_server_drop_client_machine(server, client_machine))
				network_event("client machine %x removed from game", machine_index);
			else
				network_event("failed to remove client machine %x from game", machine_index);
		}
	}

	return success;
}

static void network_game_server_send_rejection_message(
	struct transport_endpoint *endpoint,
	word reason)
{
	struct message_server_machine_rejected farewell_message = { reason };
	message_header *message;

	match_assert(
		NETWORK_SERVER_MANAGER_FILE,
		0x878,
		endpoint && (reason < NUMBER_OF_SERVER_REJECTION_CODES));

	message = create_network_game_message(
		_message_server_machine_rejected,
		&farewell_message,
		sizeof(farewell_message));
	if (message != NULL)
	{
		int length = GET_MESSAGE_SIZE(*message);
		int bytes_written;

		byte_swap_message_header(message, _byte_order_network);
		bytes_written = write_endpoint(endpoint, message, length);
		if (bytes_written != length)
		{
			network_event(
				"error sending rejection message to client; transport error= '%s'",
				transport_error_to_string(bytes_written));
		}
	}
	else
	{
		network_event(
			"failed to create a message_server_machine_rejected message in network_game_server_send_rejection_message");
	}

	return;
}

static void network_game_server_reject_connection_game_is_full(
	struct transport_endpoint *endpoint)
{
	network_event("client connection refused; game is full");
	network_game_server_send_rejection_message(
		endpoint,
		_rejection_code_game_is_full);

	return;
}

static boolean network_game_server_idle_postgame_tasks(
	struct network_game_server *server)
{
	unsigned long now = system_milliseconds();
	boolean success = TRUE;

	/* (the time since, which the milliseconds' wrap leaves right) */
	if (now - (unsigned long)server->time_of_last_keep_alive > 5UL * MILLISECONDS_PER_SECOND)
	{
		struct message_server_postgame_keep_alive message_packet = { 0 };
		struct network_message *message;

		message = create_network_game_message(
			_message_server_postgame_keep_alive,
			&message_packet,
			sizeof(message_packet));
		network_game_server_send_message_to_all_machines(server, message);

		server->time_of_last_keep_alive = (long)now;
	}

	return success;
}

/* port: whether a machine let into the lobby moments ago has not asked for
its players yet. The start goes to every machine in the game, so one that
joined as the countdown ended loaded the game before its players were in,
and sat in it with none (#837); a machine that adds none for longer (a map
fetch, a server monitor) holds the start no more than the wait */
static boolean network_game_server_joiner_players_due(
	struct network_game_server *server)
{
	unsigned long now = system_milliseconds();
	long i;

	for (i = 0; i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
	{
		struct network_game_server_client_machine *machine = server->client_machines + i;
		short machine_index = machine->machine_index;

		if (network_game_server_client_machine_is_joined_to_game(server, machine) &&
			VALID_INDEX(machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) &&
			!network_game_server_client_machine_is_local(server, machine) &&
			!network_game_server_client_machine_is_virtual(machine) &&
			!network_game_server_machine_has_players(server, machine_index) &&
			!network_game_server_machine_has_waiting_players(server, machine_index) &&
			now - network_game_server_client_machine_join_times[machine_index] <
				(unsigned long)NETWORK_GAME_SERVER_JOINER_PLAYERS_WAIT)
		{
			return TRUE;
		}
	}
	return FALSE;
}

static boolean network_game_server_have_all_machines_have_precached(
	struct network_game_server *server)
{
	long i;
	boolean all_machines_have_precached = TRUE;

	for (i = 0; i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
	{
		struct network_game_server_client_machine *machine =
			server->client_machines + i;

		if (network_game_server_client_machine_is_joined_to_game(server, machine))
		{
			boolean client_has_precached;

			/* port: a machine with no player is joining or leaving. Its map
			does not hold the start (one that just joined holds it for its
			players a moment: network_game_server_joiner_players_due) */
			if (!network_game_server_machine_has_players(server, machine->machine_index))
				continue;
			client_has_precached = TEST_FLAG(
				server->client_machines[i].flags,
				_network_client_machine_precached_bit);

			if (!client_has_precached)
			{
				all_machines_have_precached = FALSE;
				break;
			}
		}
	}

	match_assert(
		NETWORK_SERVER_MANAGER_FILE,
		0x8C8,
		!all_machines_have_precached ||
			cache_files_precache_map_loaded(main_get_multiplayer_map_name()));

	return all_machines_have_precached;
}

/* port: the pregame load timeout. Once the countdown is over, the game
starts when every machine with a player has said it has the map loaded
(its precache report, network_game_server_client_machine_is_precached). A
machine that never says so held the lobby for good: one that had joined
the game before in progress held a dedicated server's lobby for 45 minutes,
until it left (#1049). After network.pregame_load_timeout seconds past the
countdown's end (90 by default, at most an hour, 0 for no limit), each
machine still not loaded is dropped, as a machine that times out is, and the
game starts with the others. The host's own machine is never dropped. */
static unsigned long network_game_server_pregame_load_held_since;

static unsigned long network_game_server_pregame_load_timeout_milliseconds(
	void)
{
	static unsigned long milliseconds = 90UL * MILLISECONDS_PER_SECOND;
	static unsigned long read_at = (unsigned long)-1;

	if (read_at != config_changes())
	{
		long seconds = config_integer("network.pregame_load_timeout");

		read_at = config_changes();
		milliseconds = (unsigned long)(seconds < 0 ? 0 : seconds > 3600 ? 3600 : seconds) * MILLISECONDS_PER_SECOND;
	}
	return milliseconds;
}

/* each frame of the pregame's countdown: held, whether it is over (and not
paused), so that the start waits for the machines' precache reports (or a
machine's settings record, network_game_server_settings_owed, which it
needs before it can precache) */
static void network_game_server_pregame_load_timeout(
	struct network_game_server *server,
	boolean held)
{
	unsigned long now = system_milliseconds();
	unsigned long timeout = network_game_server_pregame_load_timeout_milliseconds();
	long i;

	if (!held || !timeout || network_game_server_have_all_machines_have_precached(server))
	{
		network_game_server_pregame_load_held_since = 0;
		return;
	}
	if (!network_game_server_pregame_load_held_since)
	{
		network_game_server_pregame_load_held_since = now ? now : 1;
		return;
	}
	if (now - network_game_server_pregame_load_held_since < timeout)
		return;
	network_game_server_pregame_load_held_since = 0;
	for (i = 0; i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
	{
		struct network_game_server_client_machine *machine = server->client_machines + i;
		short machine_index = machine->machine_index;

		/* (the machines have_all_machines_have_precached waits for) */
		if (!network_game_server_client_machine_is_joined_to_game(server, machine) ||
			network_game_server_client_machine_is_local(server, machine) ||
			!network_game_server_machine_has_players(server, machine_index) ||
			TEST_FLAG(machine->flags, _network_client_machine_precached_bit))
		{
			continue;
		}
		/* (its index, never its address: the log may be shared) */
		network_event("machine #%d has not loaded the map %lu seconds after the countdown ended; "
			"dropping it (network.pregame_load_timeout)", machine_index, timeout / MILLISECONDS_PER_SECOND);
		if (!network_game_server_drop_client_machine(server, machine))
			network_event("failed to remove client machine %x from game", machine_index);
	}
}

static boolean network_game_server_idle_pregame_tasks(
	struct network_game_server *server)
{
	long now = (long)system_milliseconds();
	boolean success = TRUE;

	if (server->sent_start_game_message == FALSE)
	{
		long itr;

#ifdef HALO_GAME_BROWSER
		/* port: a party kept on one team where the teams stay even
		(port/linux/game/party_teams.c; the Guide's parties) */
		if (party_teams_pregame(&server->game))
			network_game_server_send_game_data_pregame(server);
		/* port: a matchmaking server's players on their tickets' teams
		(port/common/server/host/server_matchmaking.c) */
		if (server_matchmaking_pregame(&server->game))
			network_game_server_send_game_data_pregame(server);
#endif
		/* port: the gametype's auto team balance (game_variant_options):
		the lobby's teams kept within a player of each other, the bigger
		team's last player moved. Not on a matchmaking server: its teams
		are its tickets', the site's, which keep a party on one team (a
		party of 3 against 1 before the bots are in would lose a member to
		the other team, then get them back on the next frame) */
		if (server->game.variant.universal_variant.teams && server->game.variant_options.auto_team_balance
#ifdef HALO_GAME_BROWSER
			&& !server_matchmaking_active()
#endif
			)
		{
			for (;;)
			{
				short count[2] = { 0, 0 };
				long last[2] = { NONE, NONE };
				short bigger;

				for (itr = 0; itr < MAXIMUM_NETWORK_PLAYER_COUNT; itr++)
				{
					struct network_player *player = &server->game.players[itr];

					if (network_player_is_valid(player) && VALID_INDEX(player->team_index, 2))
					{
						count[player->team_index]++;
						last[player->team_index] = itr;
					}
				}
				if (ABS(count[0] - count[1]) <= 1)
					break;
				bigger = count[0] > count[1] ? 0 : 1;
				server->game.players[last[bigger]].team_index = 1 - bigger;
				network_game_server_send_game_data_pregame(server);
			}
		}

		/* send the lobby changes collected since the last settings update */
		network_game_server_flush_game_data_pregame(server);

		for (itr = 0; itr < MAXIMUM_NETWORK_MACHINE_COUNT; itr++)
		{
			struct network_game_server_client_machine *client_machine =
				server->client_machines + itr;

			if (client_machine->connection != NULL &&
				!network_connection_active(client_machine->connection))
			{
				network_event("booting dead client machine %d", itr);
				network_game_server_remove_client_machine_from_game(
					server,
					client_machine);
			}
			/* port: a machine that joined and adds no player (the lobby filled
			after it joined, or it never adds one) is refused, so it does not
			stay in the lobby */
			else if (network_game_server_client_machine_is_joined_to_game(server, client_machine) &&
				!network_game_server_client_machine_is_local(server, client_machine) &&
				!network_game_server_client_machine_is_virtual(client_machine) &&
				!network_game_server_machine_has_players(server, client_machine->machine_index) &&
				/* (port: not while it downloads the map: map sharing) */
				!NETWORK_GAME_SERVER_MACHINE_DOWNLOADING(client_machine->machine_index) &&
				(!network_game_has_free_player_slot(&server->game) ||
					system_milliseconds() - network_game_server_client_machine_join_times[client_machine->machine_index] >
						NETWORK_GAME_SERVER_PLAYERLESS_MACHINE_TIMEOUT))
			{
				network_game_server_refuse_late_joiner(server, client_machine,
					network_game_has_free_player_slot(&server->game) ? _rejection_code_game_is_closed :
						_rejection_code_game_is_full);
			}
		}
		/* port: (Shadowrun) its capacity in the log as it changes */
		network_game_server_capacity_log(server);

		if (server->countdown_state.active == TRUE)
		{
			boolean send_countdown_update = FALSE;
			boolean ok_to_countdown;

			/* (port: a machine whose map never loads holds the start no
			longer than the pregame load timeout, above) */
			network_game_server_pregame_load_timeout(server,
				countdown_timer_get_time_remaining(&server->countdown_state.timer) == 0 &&
				server->countdown_state.paused == FALSE);
			ok_to_countdown = server_ok_to_countdown(server);

			if (!ok_to_countdown)
			{
				csmemset(
					&server->countdown_state,
					0,
					sizeof(server->countdown_state));
				send_countdown_update = TRUE;
			}
			else if (countdown_timer_get_time_remaining(
				&server->countdown_state.timer) == 0 &&
				network_game_server_have_all_machines_have_precached(server) &&
				/* (port: and none still waits for its settings record) */
				!network_game_server_settings_owed(server) &&
				/* (port: nor for its players, having just joined) */
				!network_game_server_joiner_players_due(server) &&
				server->countdown_state.paused == FALSE)
			{
				/* (the game stays open: a machine may join it in progress,
				network_game_server_start_late_joiner) */
				if ((success = network_game_server_start_network_game(server)) != TRUE)
					network_event("network_game_server_start_network_game() failed");
			}
			else if ((long)((unsigned long)now -
				(unsigned long)server->countdown_state.last_countdown_message_time) >
				MILLISECONDS_PER_SECOND)
			{
				send_countdown_update = TRUE;
			}

			if (send_countdown_update == TRUE)
			{
				struct message_server_pregame_countdown message_packet;
				struct network_message *message;

				server->countdown_state.adjusted_time_this_tick = FALSE;

				if (ok_to_countdown)
				{
					long time_remaining = countdown_timer_get_time_remaining(
						&server->countdown_state.timer);

					message_packet.seconds_to_start =
						(short)(time_remaining / MILLISECONDS_PER_SECOND);
				}
				else
				{
					message_packet.seconds_to_start = NONE;
				}

				message = create_network_game_message(
					_message_server_pregame_countdown,
					&message_packet,
					sizeof(message_packet));
				if (message != NULL)
				{
					if (network_game_server_send_message_to_all_machines(server, message))
					{
						server->countdown_state.last_countdown_message_time = now;
					}
					else
					{
						network_event(
							"failed to send a message_server_pregame_countdown to all clients");
					}
				}
			}
		}
		else
		{
			network_game_server_pregame_load_timeout(server, FALSE);
			if ((unsigned long)now - (unsigned long)server->time_of_last_keep_alive >
				5UL * MILLISECONDS_PER_SECOND)
			{
				struct message_server_pregame_keep_alive message_packet = { 0 };
				struct network_message *message;

				message = create_network_game_message(
					_message_server_pregame_keep_alive,
					&message_packet,
					sizeof(message_packet));
				network_game_server_send_message_to_all_machines(server, message);

				server->time_of_last_keep_alive = now;
			}
		}
	}
	else if (server->time_of_first_client_loading_completion)
	{
		/* machines that have loaded wait for the others in silence, and a
		client drops a connection it hears nothing on for 15 seconds, less than
		the wait for the others: keep their connections alive (a client in game
		ignores a pregame keep-alive) */
		if ((unsigned long)now - (unsigned long)server->time_of_last_keep_alive >
			5UL * MILLISECONDS_PER_SECOND)
		{
			struct message_server_pregame_keep_alive message_packet = { 0 };
			struct network_message *message;

			message = create_network_game_message(
				_message_server_pregame_keep_alive,
				&message_packet,
				sizeof(message_packet));
			if (message)
			{
				network_game_server_send_message_to_all_machines(server, message);
			}

			server->time_of_last_keep_alive = now;
		}
		if (system_milliseconds() - server->time_of_first_client_loading_completion >=
			NETWORK_GAME_SERVER_MAXIMUM_WAIT_TIME_FOR_LEVEL_LOADING)
		{
			int i;

			for (i = 0; i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
			{
				if (TEST_FLAG(
					server->client_machines[i].flags,
					_network_client_machine_connected_bit) &&
					!TEST_FLAG(
						server->client_machines[i].flags,
						_network_client_machine_level_loaded_bit))
				{
					char ascii_name[MAXIMUM_MACHINE_NAME_LENGTH];
					boolean removed;

					network_event(
						"forcibly removing client system '%s' due to timeout while loading for game",
						wide_to_ascii(
							server->game.machines[
								server->client_machines[i].machine_index].name,
							ascii_name,
							sizeof(ascii_name))
							? ascii_name
							: "<unknown name>");
					network_game_server_load_times_left_out(server, server->client_machines[i].machine_index);
					removed = network_game_server_remove_client_machine_from_game(
						server,
						&server->client_machines[i]);
					match_assert(NETWORK_SERVER_MANAGER_FILE, 0x94E, removed);
				}
			}

			/* (the last removal may have started it) */
			if (server->state == _network_game_server_state_pregame)
				network_game_server_all_machines_have_loaded(server);
		}
	}

	return success;
}

boolean network_game_server_reset_to_pregame(
	struct network_game_server *server)
{
	boolean success = FALSE;
	struct message_server_switch_to_pregame message_packet = { 0 };
	struct network_message *message;
	int i;

	match_assert(NETWORK_SERVER_MANAGER_FILE, 0x324, server);

	csmemset(&server->countdown_state, 0, sizeof(server->countdown_state));
	server->next_update_number = 0;
	server->time_of_first_client_loading_completion = 0;
	server->sent_start_game_message = FALSE;
	server->queued_player_valid = FALSE;
	server->waiting_player_count = 0;
	csmemset(network_game_server_ingame_additions, 0, sizeof(network_game_server_ingame_additions));
	network_game_server_pregame_load_held_since = 0;
	/* Preserve January's 32-bit wrap without overflowing signed arithmetic.
	 * VC7 converts the unsigned result back to the same signed bit pattern.
	 */
	server->game.number_of_games_played =
		(long)((unsigned long)server->game.number_of_games_played + 1);

	if (server->state == _network_game_server_state_postgame)
	{
		message = create_network_game_message(
			_message_server_switch_to_pregame,
			&message_packet,
			sizeof(message_packet));
		/* port: the machines are switched whether or not the message reached
		every one: those it did are in the pregame already (the host's own
		too), and one it did not (its connection failed, and is closed) is
		dropped; the server kept to the postgame for good, and a second try
		switched the others again, which refuse it. Only the machines that
		were in the game: one joining it in progress and not yet started is
		in the pregame already (it refuses the switch), and has the settings
		below. */
		if (message)
		{
			boolean sent = TRUE;

			for (i = 0; i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
			{
				struct network_game_server_client_machine *machine = &server->client_machines[i];

				if (network_game_server_client_machine_is_joined_to_game(server, machine) &&
					(TEST_FLAG(machine->flags, _network_client_machine_level_loaded_bit) ||
						TEST_FLAG(machine->flags, _network_client_machine_started_late_bit)) &&
					/* (port: not a virtual machine's: it has none) */
					machine->connection && network_connection_active(machine->connection) &&
					!network_game_server_send_message_to_client_machine(server, machine, message))
				{
					sent = FALSE;
				}
			}
			if (sent)
				network_event("server resetting to pregame");
			else
				network_event("server resetting to pregame (some machines missed it)");

			if (server->game.variant.universal_variant.teams)
			{
				for (i = 0; i < MAXIMUM_NETWORK_PLAYER_COUNT; i++)
				{
					if (network_player_is_valid(&server->game.players[i]))
					{
						switch (server->game.players[i].team_index)
						{
						case _team_red:
							server->game.players[i].team_index = _team_blue;
							break;
						case _team_blue:
							server->game.players[i].team_index = _team_red;
							break;
						}
					}
				}
			}

			for (i = 0; i < MAXIMUM_NETWORK_MACHINE_COUNT; i++)
			{
				/* (port: a virtual machine stays loaded and precached: it has
				nothing to load, its client loads the map on its own) */
				if (network_game_server_client_machine_is_virtual(&server->client_machines[i]))
					continue;
				SET_FLAG(
					server->client_machines[i].flags,
					_network_client_machine_level_loaded_bit,
					FALSE);
				SET_FLAG(
					server->client_machines[i].flags,
					_network_client_machine_started_late_bit,
					FALSE);
				/* port: and the rest of a machine's state of the last game,
				a machine that joined it in progress the same as one there
				from its start (#1049): its precache report is of the last
				map until it says it has the next (network_game_server_change_map_name
				clears it only when the map changes), its late join's wait is
				over, and a new lobby is a new budget for its lobby messages
				(a machine that says it switched did so already,
				network_game_server_switch_machine_from_postgame_to_pregame) */
				SET_FLAG(
					server->client_machines[i].flags,
					_network_client_machine_precached_bit,
					FALSE);
				network_game_server_late_joiner_waiting[i] = FALSE;
				network_game_server_late_joiner_first_added[i] = 0;
				if (network_game_server_client_machine_is_joined_to_game(server, &server->client_machines[i]))
					network_distributed_lobby_budget_reset(server->client_machines[i].machine_index);
				server->client_machines[i].last_received_update_sequence_number = 0;
				network_game_server_forget_datagram_port_candidate(i);
			}

			network_game_reset_for_next_round(&server->game, FALSE);
			if (network_game_server_setup_game_from_playlist(server))
			{
				network_game_server_cooperative_round(server);
				/* the settings record goes out in pieces */
				/* (the pregame whatever a machine missed: the machines are in it,
				and the pregame's flush sends the settings again) */
				if (!network_game_server_send_game_settings_to_all_machines(server, &server->game, sizeof(server->game)))
					network_event("some machines missed the game settings; they are sent again in the pregame");
				server->state = _network_game_server_state_pregame;
				success = TRUE;
			}
			else
			{
				struct message_server_graceful_game_exit_pregame shutdown_message = { 0 };

				message = create_network_game_message(
					_message_server_graceful_game_exit_pregame,
					&shutdown_message,
					sizeof(shutdown_message));
				if (message &&
					network_game_server_send_message_to_all_machines(server, message) &&
					network_game_server_handle_client_machines(server))
				{
					network_event("the playlist has ended - server going down");
				}
				else
				{
					network_event(
						"the playlist has ended - server going down, but failed to alert client machines");
				}
			}
		}
		else
		{
			network_event("failed to create a _message_type_server_switch_to_pregame message");
		}
	}
	else
	{
		success = network_game_server_setup_game_from_playlist(server);

		if (server->game.variant.universal_variant.teams)
		{
			for (i = 0; i < MAXIMUM_NETWORK_PLAYER_COUNT; i++)
			{
				if (network_player_is_valid(&server->game.players[i]))
				{
					switch (server->game.players[i].team_index)
					{
					case _team_red:
						server->game.players[i].team_index = _team_blue;
						break;
					case _team_blue:
						server->game.players[i].team_index = _team_red;
						break;
					}
				}
			}
		}
	}

	return success;
}

#ifdef HALO_GAME_BROWSER
/* the dedicated server's countdown (port/common/server/host/dedicated.c): the pregame
screen's players start it (a game start request, network_server_message_handler.c),
and the dedicated server has none of its own; started as a joining player's
would, once it may run */
void network_game_server_dedicated_start_countdown(
	struct network_game_server *server)
{
	if (server &&
		server->state == _network_game_server_state_pregame &&
		!server->countdown_state.paused &&
		!server->countdown_state.active &&
		server_ok_to_countdown(server))
	{
		network_game_server_update_countdown(server, _network_game_server_countdown_event_player_joined);
	}

	return;
}

/* the dedicated server's lobby skipped (HALO_DEDICATED_SKIP_LOBBY): a short
countdown, when one may run; TRUE if it started */
boolean network_game_server_dedicated_start_countdown_now(
	struct network_game_server *server,
	long milliseconds)
{
	if (!server ||
		server->state != _network_game_server_state_pregame ||
		server->countdown_state.paused ||
		server->countdown_state.active ||
		!server_ok_to_countdown(server))
	{
		return FALSE;
	}
	network_game_server_begin_game_start_countdown(server, milliseconds);

	return server->countdown_state.active;
}
#endif

#ifdef HALO_GAME_BROWSER
#include "memory/byte_swapping.h"

/* the IPv4 address a client machine is connected from, in network byte
order (the game keeps its addresses swapped, transport_endpoint_winsock.c):
an internet player's virtual address (port/linux/src/p2p.c); 0 for the
host's own or one not connected (the game list's confirmed players,
game_engine.c) */
unsigned long network_game_server_machine_ipv4_address(
	struct network_game_server *server,
	short machine_index)
{
	long index;

	if (!server)
		return 0;
	for (index = 0; index < MAXIMUM_NETWORK_MACHINE_COUNT; index++)
	{
		struct network_game_server_client_machine *machine = &server->client_machines[index];

		if (machine->machine_index == machine_index && machine->connection &&
			!network_game_server_client_machine_is_local(server, machine))
		{
			struct transport_address reliable, unreliable;

			csmemset(&reliable, 0, sizeof(reliable));
			csmemset(&unreliable, 0, sizeof(unreliable));
			network_connection_get_address(machine->connection, &reliable, &unreliable);
			return NETWORK_SWAP4(reliable.address.ipv4_address);
		}
	}

	return 0;
}
#endif

#ifdef HALO_GAME_BROWSER
#include "../../port/linux/src/delta_peer.h"

/* Delta Peer's view of the hosted game (port/linux/src/delta_peer.h): its
machines joined (the host's own, and each other's address, as
network_game_server_machine_ipv4_address gives it) and each player's
machine. Nothing of the game changes here */
static void network_game_server_delta_frame(
	struct network_game_server *server)
{
	static struct delta_peer_game_machine machines[MAXIMUM_NETWORK_MACHINE_COUNT];
	static signed char player_machines[DELTA_PEER_MAXIMUM_PLAYERS];
	int count = 0;
	long index;

	for (index = 0; index < MAXIMUM_NETWORK_MACHINE_COUNT && count < DELTA_PEER_MAXIMUM_MACHINES; index++)
	{
		struct network_game_server_client_machine *machine = &server->client_machines[index];
		boolean local;

		if (!network_game_server_client_machine_is_joined_to_game(server, machine) ||
			machine->machine_index < 0 || machine->machine_index >= DELTA_PEER_MAXIMUM_MACHINES)
		{
			continue;
		}
		local = network_game_server_client_machine_is_local(server, machine);
		machines[count].machine_index = (unsigned char)machine->machine_index;
		machines[count].local = (unsigned char)local;
		machines[count].ipv4 = local ? 0 :
			(delta_u32)network_game_server_machine_ipv4_address(server, machine->machine_index);
		if (local || machines[count].ipv4)
			count++;
	}
	for (index = 0; index < DELTA_PEER_MAXIMUM_PLAYERS; index++)
	{
		player_machines[index] = (signed char)(index < MAXIMUM_NETWORK_PLAYER_COUNT &&
			network_player_is_valid(&server->game.players[index]) ? server->game.players[index].machine_index : -1);
	}
	/* a Bomb game type's player traits, to the machines that agreed to bomb
(none for any other game) */
	game_engine_bomb_host_traits(&server->game.variant);
	delta_peer_game_host_frame(machines, count, player_machines);
	/* (port: the test of a console host's link, shadowrun_network.c) */
	if (shadowrun_network_console_host())
	{
		unsigned char link_indices[DELTA_PEER_MAXIMUM_MACHINES];
		unsigned long link_addresses[DELTA_PEER_MAXIMUM_MACHINES];
		int link_count = 0;

		for (index = 0; index < count; index++)
		{
			if (machines[index].local)
				continue;
			link_indices[link_count] = machines[index].machine_index;
			link_addresses[link_count] = (unsigned long)machines[index].ipv4;
			link_count++;
		}
		shadowrun_network_console_link_host_frame(link_indices, link_addresses, link_count);
	}
	network_game_server_delta_refusals(server);
}

void network_distributed_host_notice(char const *text);
void distributed_send_notice_to_machine(long machine_index, char const *text);

/* whether the game is played only between Delta machines: a Bomb game type,
or a pack's map of a build the cache files do not list (cache_files.c,
cache_files_map_needs_delta) */
static boolean network_game_server_delta_only(
	struct network_game_server *server)
{
	return server->game.variant.game_engine_index == game_engine_bomb ||
		cache_files_map_needs_delta(server->game.map.name) ||
		/* (an MCC map: its Delta machines must have mcc_maps) */
		mcc_level_name(server->game.map.name) ||
		/* (an OpenSauce map hosted for the internet: its machines must have
		the host's file, opensauce_maps.h) */
		opensauce_maps_host_needs_delta(server->game.map.name) ||
		/* (Shadowrun mode's host: its machines must have its game type's
		capability, shadowrun_mode.c) */
		shadowrun_mode_active() ||
		/* (a game of the game modes layer: its machines must have the mode,
		or be OpenCE's at a number that carries it: docs/modes.md) */
		network_game_server_modes_needed(server) != 0;
}

/* Bomb game types (docs/bomb.md) are played only between machines that agree
to Delta Peer's bomb capability: an OpenCE machine (or an older build of
ours) would read the game as Race and refuse its state. A pack's map of a
build the cache files do not list (NHE's, say) is played only between Delta
machines: each checks that its file is the host's (the game record's
fingerprint, Delta Peer's MAP), where an OpenCE machine cannot say which
file it has, and one of other tags would desync (the object and damage
messages name definitions by tag index). Every Delta build offers the
platform capability, consoles' too. Such a machine is dropped once its
handshake's window is over, in the lobby or a game in progress (it may join
again: the next game may be another), with a notice; the host plays on.
Nothing happens in any other game, but to a Delta machine whose HELLO is
under its platform's floor in the legacy table in use (delta.h, "platform
floors"), which is dropped the same way in any game */
/* port: (Shadowrun mode) whether a machine is a 64 MB Xbox (its Delta
key's memory class) while the 2005 build's content is merged into the
arenas (shadowrun_content.c, unless HALO_SHADOWRUN_CONTENT=2004): more than
its memory loads */
static boolean network_game_server_shadowrun_memory_short(
	long machine_index)
{
	char const *content = getenv("HALO_SHADOWRUN_CONTENT");
	int memory_class = delta_peer_game_machine_memory_class((int)machine_index);

	return !(content && !strcmp(content, "2004")) &&
		delta_peer_game_machine_platform((int)machine_index) == _delta_platform_xbox &&
		memory_class && memory_class < 7 ? TRUE : FALSE;
}

static void network_game_server_delta_refusals(
	struct network_game_server *server)
{
	static unsigned long refused_addresses[MAXIMUM_NETWORK_MACHINE_COUNT];
	long index;

	for (index = 0; index < MAXIMUM_NETWORK_MACHINE_COUNT; index++)
	{
		struct network_game_server_client_machine *machine = &server->client_machines[index];
		unsigned long address;
		/* (port: a Delta machine whose HELLO is under its platform's floor
		in the legacy table in use (docs/delta/versioning.md, "Platform
		floors"), in any game: judged by that alone) */
		boolean under_floor = network_game_server_client_machine_is_joined_to_game(server, machine) &&
			!network_game_server_client_machine_is_local(server, machine) &&
			machine->machine_index >= 0 && machine->machine_index < MAXIMUM_NETWORK_MACHINE_COUNT &&
			delta_peer_game_machine_under_floor(machine->machine_index);
		boolean bomb = !under_floor && server->game.variant.game_engine_index == game_engine_bomb;
		boolean mcc_map = !under_floor && !bomb && mcc_level_name(server->game.map.name);
		boolean pack_map = !under_floor && !bomb && !mcc_map && cache_files_map_needs_delta(server->game.map.name);
		/* (port: an OpenSauce map hosted for the internet, played only
		between Delta machines, each of which checks that its file is the
		host's (Delta Peer's MAP) and leaves if it is not: an OpenSauce map
		that asks for something is read only by this game, and an OpenCE
		machine cannot say which file it has: opensauce_maps.h) */
		boolean opensauce_map = !under_floor && !bomb && !mcc_map && !pack_map &&
			opensauce_maps_host_needs_delta(server->game.map.name);
		/* (port: the number the game is played at changed since the machine
		joined, as an MCC map's game at the MCC number does: only a Delta machine with
		mcc_maps follows it, HOST_NUMBER; any other leaves with a notice) */
		unsigned joined_number = network_game_server_machine_joined_number(server, machine);
		boolean number_changed = !under_floor && joined_number && joined_number != (unsigned)delta_legacy_announce();
		/* (port: a game of the game modes layer (SWAT, Hardcore: docs/
		modes.md): a Delta machine without the capability or the mode, or a
		machine without Delta at a number before 35, cannot play it) */
		unsigned modes_needed = bomb || under_floor ? 0 : network_game_server_modes_needed(server);
		int mode_refusal = NETWORK_RULES_MODE_PLAYS;
		/* (port: Shadowrun mode's host: only a machine that agreed to the
		Shadowrun capability (Delta bit 31) plays it; a Legacy machine, or a
		build without the mode, is dropped with one line) */
		boolean shadowrun = !under_floor && shadowrun_mode_active() && !shadowrun_network_console_host();

		if (shadowrun)
		{
			if (!network_game_server_client_machine_is_joined_to_game(server, machine) ||
				network_game_server_client_machine_is_local(server, machine) ||
				network_game_server_client_machine_is_virtual(machine) ||
				machine->machine_index < 0 || machine->machine_index >= MAXIMUM_NETWORK_MACHINE_COUNT ||
				delta_peer_game_machine_pending(machine->machine_index) ||
				(!delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_shadowrun) &&
				!network_game_server_shadowrun_memory_short(machine->machine_index)))
			{
				refused_addresses[index] = 0;
				continue;
			}
			address = (unsigned long)network_game_server_machine_ipv4_address(server, machine->machine_index);
			if (refused_addresses[index] == address && address)
				continue;
			refused_addresses[index] = address;
			{
				boolean memory_short = !delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_shadowrun);

				distributed_send_notice_to_machine(machine->machine_index, memory_short ?
					SHADOWRUN_MODE_NEEDS_128_MB_XBOX : SHADOWRUN_MODE_NEEDS_XBOX_BUILD);
				if (network_game_server_drop_machine(machine->machine_index, _rejection_code_version_too_old))
				{
					network_event("shadowrun: client machine #%ld %s: dropped", (long)machine->machine_index,
						memory_short ? "is a 64 MB Xbox, and the 2005 content is merged" :
						"lacks the Shadowrun capability");
				}
			}
			continue;
		}
		if ((!under_floor && !bomb && !pack_map && !mcc_map && !opensauce_map && !number_changed && !modes_needed) ||
			!network_game_server_client_machine_is_joined_to_game(server, machine) ||
			network_game_server_client_machine_is_local(server, machine) ||
			/* (port: nor a virtual machine, a Custom Edition client's: it
			never says HELLO, and its slot's record of the number it joined
			at may be a machine's before it; its client is let in by
			port/common/server/host/server_ce.c's own rules, as when it was a seat of
			this machine) */
			network_game_server_client_machine_is_virtual(machine) ||
			machine->machine_index < 0 || machine->machine_index >= MAXIMUM_NETWORK_MACHINE_COUNT)
		{
			refused_addresses[index] = 0;
			continue;
		}
		/* (a machine still in its handshake's window may yet say HELLO: not
		judged before it) */
		if (modes_needed && !number_changed && !delta_peer_game_machine_pending(machine->machine_index))
		{
			mode_refusal = network_rules_mode_refusal(modes_needed,
				!delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_platform),
				!delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_game_modes),
				delta_peer_game_machine_modes(machine->machine_index), (unsigned)delta_legacy_announce());
			/* (a machine that plays the mode goes on to the other checks, or
			stays, when there are none) */
			if (mode_refusal == NETWORK_RULES_MODE_PLAYS && !pack_map && !mcc_map && !opensauce_map)
				continue;
		}
		/* (still in its window, with only the mode to judge: wait for it; an
		OpenCE machine never says HELLO and is judged by the number once the
		window is over) */
		else if (modes_needed && !number_changed && !pack_map && !mcc_map && !opensauce_map)
		{
			continue;
		}
		if (number_changed && !delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_platform) &&
			!delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_mcc_maps))
		{
			number_changed = FALSE;
			/* (a mode game's: judged by the mode too, as above) */
			if (modes_needed)
			{
				mode_refusal = network_rules_mode_refusal(modes_needed, TRUE,
					!delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_game_modes),
					delta_peer_game_machine_modes(machine->machine_index), (unsigned)delta_legacy_announce());
			}
			if (!bomb && !pack_map && !mcc_map && !opensauce_map && mode_refusal == NETWORK_RULES_MODE_PLAYS)
				continue;
		}
		/* (bomb_traits: a Grifball test build 2 or 3 says TRAITS as 18) */
		if (!number_changed && bomb && !delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_bomb) &&
			!delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_bomb_traits))
		{
			continue;
		}
		if (!number_changed && pack_map && mode_refusal == NETWORK_RULES_MODE_PLAYS &&
			!delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_platform))
		{
			continue;
		}
		/* (an OpenSauce map: a Delta machine stays, and checks its file
		itself, delta_peer_game.c) */
		if (!number_changed && opensauce_map && mode_refusal == NETWORK_RULES_MODE_PLAYS &&
			!delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_platform))
		{
			continue;
		}
		/* (an MCC map: a machine without Delta, OpenCE's own, plays it by its own
		MCC support; a Delta machine needs mcc_maps: docs/delta/registry.md, bit 24) */
		if (!number_changed && mcc_map && mode_refusal == NETWORK_RULES_MODE_PLAYS &&
			(delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_platform) ||
			!delta_peer_game_machine_lacks(machine->machine_index, _delta_capability_mcc_maps)))
		{
			continue;
		}
		address = (unsigned long)network_game_server_machine_ipv4_address(server, machine->machine_index);
		/* (once: the drop takes effect when the server next looks at its
		machines) */
		if (refused_addresses[index] == address && address)
			continue;
		refused_addresses[index] = address;
		/* (an OpenSauce map's: the machine's player told why, in its own
		chat, as the host's notice every client shows, before it goes) */
		if (opensauce_map && !number_changed && mode_refusal == NETWORK_RULES_MODE_PLAYS)
			distributed_send_notice_to_machine(machine->machine_index, OPENSAUCE_MAPS_NEEDS_CHUPATHINGY);
		if (network_game_server_drop_machine(machine->machine_index, _rejection_code_version_too_old))
		{
			char names[96];
			char notice[160];
			long length = 0;
			long player_index;

			names[0] = 0;
			for (player_index = 0; player_index < MAXIMUM_NETWORK_PLAYER_COUNT; player_index++)
			{
				struct network_player const *player = &server->game.players[player_index];
				short character;

				if (!network_player_is_valid(player) || player->machine_index != machine->machine_index)
					continue;
				if (length && length + 2 < (long)sizeof(names))
				{
					names[length++] = ',';
					names[length++] = ' ';
				}
				for (character = 0; character < NUMBEROF(player->name) && player->name[character] &&
					length < (long)sizeof(names) - 1; character++)
				{
					names[length++] = player->name[character] >= 0x20 && player->name[character] < 0x7F ?
						(char)player->name[character] : '?';
				}
				names[length] = 0;
			}
			if (under_floor)
			{
				snprintf(notice, sizeof(notice), "%s left: needs a newer build for their platform",
					names[0] ? names : "A player");
				network_event("client machine #%ld says network version %d, under its platform's floor (%d): dropped",
					(long)machine->machine_index, delta_peer_game_machine_legacy_version(machine->machine_index),
					delta_platform_floor(delta_peer_game_machine_platform(machine->machine_index)));
			}
			else if (number_changed)
			{
				snprintf(notice, sizeof(notice), "%s left: %s", names[0] ? names : "A player",
					mcc_map ? "Needs MCC maps (this game now plays an MCC map)" :
						"this game now plays at another version");
				network_event("client machine #%ld joined at network version %u, and the game is now at %d: dropped",
					(long)machine->machine_index, joined_number, delta_legacy_announce());
			}
			else if (mode_refusal != NETWORK_RULES_MODE_PLAYS)
			{
				char const *mode_name = network_rules_modes_name(modes_needed);

				if (mode_refusal == NETWORK_RULES_MODE_REFUSE_VERSION)
				{
					snprintf(notice, sizeof(notice), "%s can't play %s: it needs network version %d or later",
						names[0] ? names : "A player", mode_name, NETWORK_RULES_MODES_VERSION);
					network_event("modes: client machine #%ld has no Delta and the host announces %d, before %d: "
						"it would read a record without the mode: dropped", (long)machine->machine_index,
						delta_legacy_announce(), NETWORK_RULES_MODES_VERSION);
				}
				else
				{
					snprintf(notice, sizeof(notice), "%s can't play %s: their build doesn't have it",
						names[0] ? names : "A player", mode_name);
					network_event("modes: client machine #%ld lacks game_modes or the mode (%s): dropped",
						(long)machine->machine_index, mode_name);
				}
			}
			else if (mcc_map)
			{
				snprintf(notice, sizeof(notice), "%s cannot play this MCC map: it plays only with copies that "
					"have MCC maps (Chupathingy 0.9.1 or later on a computer)", names[0] ? names : "A player");
				network_event("mcc: client machine #%ld is a Delta machine without mcc_maps: dropped",
					(long)machine->machine_index);
			}
			else if (opensauce_map)
			{
				char file[64];

				map_family_parse(server->game.map.name, file, sizeof(file));
				snprintf(notice, sizeof(notice), "%s cannot play %s: this map needs Chupathingy",
					names[0] ? names : "A player", file);
				network_event("map: client machine #%ld is not a Delta machine, and %s is an OpenSauce map: dropped",
					(long)machine->machine_index, server->game.map.name);
			}
			else if (pack_map)
			{
				char file[64];

				map_family_parse(server->game.map.name, file, sizeof(file));
				snprintf(notice, sizeof(notice), "%s cannot play %s: this map plays only with Chupathingy players",
					names[0] ? names : "A player", file);
				network_event("map: client machine #%ld is not a Delta machine, and %s is a pack's map of an "
					"unlisted build: dropped", (long)machine->machine_index, server->game.map.name);
			}
			/* (the game type's own name, in ASCII: Bomb, Grifball) */
			else
			{
				char gametype[16];
				short character;

				for (character = 0; character < 12 && server->game.variant.human_readable_game_description[character];
					character++)
				{
					wchar_t wide = server->game.variant.human_readable_game_description[character];

					gametype[character] = wide >= 0x20 && wide < 0x7F ? (char)wide : '?';
				}
				gametype[character] = 0;
				snprintf(notice, sizeof(notice), "%s cannot play %s: it is played only between Chupathingy builds with Bomb",
					names[0] ? names : "A player", gametype[0] ? gametype : "Bomb");
				network_event("bomb: client machine #%ld has no bomb capability (OpenCE, or an older build): dropped",
					(long)machine->machine_index);
			}
			network_distributed_host_notice(notice);
		}
	}
}

/* whether a lobby played only between Delta machines (a Bomb game type, a
pack's map of an unlisted build) may count down: no machine still in its
Delta handshake's window (it may yet be one to drop) */
static boolean network_game_server_delta_ready(
	struct network_game_server *server)
{
	long index;

	if (!network_game_server_delta_only(server))
		return TRUE;
	for (index = 0; index < MAXIMUM_NETWORK_MACHINE_COUNT; index++)
	{
		struct network_game_server_client_machine *machine = &server->client_machines[index];

		if (network_game_server_client_machine_is_joined_to_game(server, machine) &&
			!network_game_server_client_machine_is_local(server, machine) &&
			machine->machine_index >= 0 && machine->machine_index < MAXIMUM_NETWORK_MACHINE_COUNT &&
			delta_peer_game_machine_pending(machine->machine_index))
		{
			return FALSE;
		}
	}
	return TRUE;
}
#endif

#ifdef HALO_GAME_BROWSER
/* port: map sharing's view of the host's game (port/linux/game/map_share_host.c) */

/* the game's map, as this port names it, and its version; whether it is in
progress: FALSE with no host */
boolean network_game_server_map_share_game(
	char *map_name,
	long size,
	unsigned long *version,
	boolean *in_progress)
{
	struct network_game_server *server = global_network_game_server_get();

	if (!server || size <= 0)
		return FALSE;
	csstrncpy(map_name, server->game.map.name, size - 1);
	map_name[size - 1] = 0;
	*version = (unsigned long)server->game.map.version;
	*in_progress = server->state == _network_game_server_state_ingame;
	return TRUE;
}
#endif

#if defined(HALO_GAME_BROWSER) || (defined(HALO_MCC) && HALO_MCC)
/* a client machine that joined the game (not the host's own): the address
its connection comes from (IPv4, first byte highest). Map sharing's, and
MCC's admission's (network_distributed.c), which a build without the game
browser has too */
boolean network_game_server_map_share_machine(
	long machine_index,
	unsigned long *address)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game_server_client_machine *machine;
	struct transport_address transport = { { { 0 } } };

	if (!server || machine_index < 0 || machine_index >= MAXIMUM_NETWORK_MACHINE_COUNT)
		return FALSE;
	machine = &server->client_machines[machine_index];
	if (!machine->connection || machine->machine_index != machine_index ||
		!network_game_server_client_machine_is_joined_to_game(server, machine) ||
		network_game_server_client_machine_is_local(server, machine))
	{
		return FALSE;
	}
	network_connection_get_address(machine->connection, &transport, NULL);
	*address = transport.address.ipv4_address;
	return *address != 0;
}
#endif
/* Independent MCC pause-menu round restart. */
#if defined(HALO_MCC) && HALO_MCC
#include "mcc_ui_network.inl"
#endif

long network_game_server_machine_count(
	struct network_game_server *server)
{
	return server ? (long)server->game.machine_count : 0;
}

/* ---------- virtual machines (port)

A dedicated server's Custom Edition client is a machine of the game of its
own (port/common/server/host/server_ce.c): one player, at controller 0, on a machine
slot with no connection. Every other machine is told of it as of any other
machine and player (the settings record, the in-game add and quit
messages): nothing new on the wire. The host runs its player from its
client's input (update_server_handle_distributed_input). */

static boolean network_game_server_client_machine_is_virtual(
	struct network_game_server_client_machine const *machine)
{
	return TEST_FLAG(machine->flags, _network_client_machine_virtual_bit);
}

boolean network_game_server_port_machine_is_virtual(
	long machine_index)
{
	struct network_game_server *server = global_network_game_server_get();

	return server && VALID_INDEX(machine_index, MAXIMUM_NETWORK_MACHINE_COUNT) &&
		server->client_machines[machine_index].machine_index == machine_index &&
		network_game_server_client_machine_is_virtual(&server->client_machines[machine_index]);
}

#ifdef HALO_CONSOLE_HOST_ALONE_TICKS
/* whether the game this machine hosts has no other machine in it: its own
client, and the virtual machines (a server's own player, the bots'), which
run here. Nobody else's clock follows this host's then (game_time.c's
HALO_CONSOLE_HOST_ALONE_TICKS) */
boolean network_game_server_port_alone(
	void)
{
	struct network_game_server *server = global_network_game_server_get();
	long index, connected = 0;

	if (!server)
		return FALSE;
	for (index = 0; index < MAXIMUM_NETWORK_MACHINE_COUNT; index++)
	{
		if (server->client_machines[index].machine_index == index &&
			!network_game_server_client_machine_is_virtual(&server->client_machines[index]))
		{
			connected++;
		}
	}
	return connected <= 1;
}
#endif

/* a new virtual machine in the lowest free slot (as a connection takes
one), named, at the address its client comes from (host byte order, for
the address limit and the log); its index, or NONE: no free slot, the game
closed or full */
long network_game_server_port_add_virtual_machine(
	wchar_t const *name,
	unsigned long address)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_machine new_machine;
	long index;

	if (!server || !TEST_FLAG(server->flags, _network_game_server_game_open_bit) ||
		!network_game_has_free_player_slot(&server->game))
	{
		return NONE;
	}
	for (index = 0; index < MAXIMUM_NETWORK_MACHINE_COUNT; index++)
	{
		if (server->client_machines[index].machine_index == NONE &&
			!network_machine_is_valid(&server->game.machines[index]))
		{
			break;
		}
	}
	if (index == MAXIMUM_NETWORK_MACHINE_COUNT)
		return NONE;
	csmemset(&new_machine, 0, sizeof(new_machine));
	ustrncpy(new_machine.name, name, NUMBEROF(new_machine.name) - 1);
	new_machine.name[NUMBEROF(new_machine.name) - 1] = 0;
	new_machine.machine_index = (char)index;
	if (!network_game_add_machine(&server->game, &new_machine))
		return NONE;
	server->client_machines[index].connection = NULL;
	server->client_machines[index].last_received_update_sequence_number = 0;
	server->client_machines[index].last_heard_time = system_milliseconds();
	server->client_machines[index].machine_index = (short)index;
	server->client_machines[index].flags = FLAG(_network_client_machine_validated_bit) |
		FLAG(_network_client_machine_level_loaded_bit) | FLAG(_network_client_machine_precached_bit) |
		FLAG(_network_client_machine_virtual_bit);
	network_game_server_kick_pending[index] = _kick_none;
	network_game_server_hardware_ids[index][0] = 0;
	network_game_server_client_machine_addresses[index] = address;
	network_game_server_forget_datagram_port(index);
	network_game_server_client_machine_join_times[index] = system_milliseconds();
	network_game_server_late_joiner_pick_times[index] = 0;
	network_game_server_late_joiner_reply_times[index] = 0;
	network_game_server_late_joiner_reply_due[index] = FALSE;
	network_event("server added virtual machine #%ld to the game", index);
	return index;
}

/* the virtual machine's player (controller 0): in the lobby at once, with
the settings sent; in game queued, as a joining machine's player is, and
every machine told once it is in. FALSE: not added (the game full) */
boolean network_game_server_port_add_virtual_player(
	long machine_index,
	wchar_t const *name,
	short primary_color_index)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_player player;

	if (!network_game_server_port_machine_is_virtual(machine_index))
		return FALSE;
	csmemset(&player, 0, sizeof(player));
	ustrncpy(player.name, name, NETWORK_PLAYER_NAME_LENGTH - 1);
	player.name[NETWORK_PLAYER_NAME_LENGTH - 1] = 0;
	player.primary_color_index = primary_color_index;
	player.icon_index = NONE;
	player.machine_index = (char)machine_index;
	player.controller_index = 0;
	player.team_index = NONE;
	player.player_list_index = NONE;
	if (network_game_server_lobby_is_open(server))
	{
		if (!network_game_server_add_player_to_game(server, &server->client_machines[machine_index], &player))
			return FALSE;
		if (!network_game_server_send_game_data_pregame(server))
			network_event("server failed to send pregame game data for virtual machine #%ld", machine_index);
		return TRUE;
	}
	if (network_game_server_get_state(server, NULL) == _network_game_server_state_ingame)
	{
		network_game_server_queue_player_for_addition(server, &player);
		return TRUE;
	}
	return FALSE;
}

/* the virtual machine out of the game, its player with it (every machine
told it quit, in game; the lobby's settings sent again) */
void network_game_server_port_remove_virtual_machine(
	long machine_index)
{
	struct network_game_server *server = global_network_game_server_get();

	if (!network_game_server_port_machine_is_virtual(machine_index))
		return;
	network_event("server removes virtual machine #%ld from the game", machine_index);
	if (!network_game_server_remove_machine_from_game(server, &server->game.machines[machine_index]))
		network_game_server_remove_client_machine_from_game(server, &server->client_machines[machine_index]);
	network_game_server_client_machine_addresses[machine_index] = 0;
	network_game_server_kick_pending[machine_index] = _kick_none;
}

/* port: how many machines in the game this machine hosts lack a Delta
capability (a machine without Delta lacks them all): 0 when it hosts no
game. OpenSauce's biped seats ask it (port/common/modes/opensauce/game/opensauce_units.c) */
long network_game_server_machines_lacking(
	short capability)
{
	struct network_game_server *server = global_network_game_server_get();
	long index, count = 0;

	if (!server)
		return 0;
	for (index = 0; index < MAXIMUM_NETWORK_MACHINE_COUNT; index++)
	{
		struct network_game_server_client_machine *machine = &server->client_machines[index];

		if (!network_game_server_client_machine_is_joined_to_game(server, machine) ||
			network_game_server_client_machine_is_local(server, machine) ||
			machine->machine_index < 0 || machine->machine_index >= MAXIMUM_NETWORK_MACHINE_COUNT)
		{
			continue;
		}
#if defined(HALO_MCC) && HALO_MCC
		if (!delta_peer_game_machine_lacks(machine->machine_index, capability))
			continue;
#else
		/* (a build without Delta's game hooks: no machine agreed to anything) */
		(void)capability;
#endif
		count++;
	}
	return count;
}

#ifdef HALO_HALO2
/* ---------- port: a game taken over from its host (Halo 3 mode's host
migration, port/linux/game/halo2/h3_host_migration.c; no other game calls
these)

The machine that was a client of the game makes this server and gives it
the game as its client has it. The server is in the game at once: no lobby,
no countdown, no start message. Every machine with a player in that game
gets its old slot as a machine with no connection (as a bot's virtual
machine is kept), until its connection arrives and says which machine it is
(network_game_server_port_adopt_connection), or it is given up on
(network_game_server_port_remove_virtual_machine). Machine and player
indices stay as they were. */

boolean network_game_server_port_adopt_game(
	struct network_game const *game,
	long update_number,
	short client_state)
{
	/* (the state the client that takes the game over is in: the lobby, the
	game, the scores after it - network_client_manager.c's third to fifth) */
	boolean lobby = client_state == 2, scores = client_state == 4;
	struct network_game_server *server = global_network_game_server_get();
	long player_index;
	long index;

	if (!server || !game || server->state != _network_game_server_state_pregame)
		return FALSE;
	csmemcpy(&server->game, game, sizeof(server->game));
	if (!lobby)
		server->game.local_data.game_objects_loaded = TRUE;
	server->game.machine_count = 0;
	for (index = 0; index < MAXIMUM_NETWORK_MACHINE_COUNT; index++)
	{
		struct network_machine *machine = &server->game.machines[index];
		boolean has_players = FALSE;

		for (player_index = 0; player_index < (long)NUMBEROF(server->game.players); player_index++)
		{
			if (network_player_is_valid(&server->game.players[player_index]) &&
				server->game.players[player_index].machine_index == index)
			{
				has_players = TRUE;
			}
		}
		if (!has_players)
		{
			machine->machine_index = NONE;
			machine->name[0] = 0;
			continue;
		}
		/* (a machine that joined the game in progress has no record on a client) */
		if (machine->machine_index != index)
			machine->name[0] = 0;
		machine->machine_index = (char)index;
		server->game.machine_count++;
		server->client_machines[index].connection = NULL;
		server->client_machines[index].last_received_update_sequence_number = 0;
		server->client_machines[index].last_heard_time = system_milliseconds();
		server->client_machines[index].machine_index = (short)index;
		server->client_machines[index].flags = FLAG(_network_client_machine_validated_bit) |
			(lobby ? 0 : FLAG(_network_client_machine_level_loaded_bit)) | FLAG(_network_client_machine_precached_bit) |
			FLAG(_network_client_machine_virtual_bit);
		network_game_server_kick_pending[index] = _kick_none;
		network_game_server_hardware_ids[index][0] = 0;
		network_game_server_client_machine_addresses[index] = 0;
		network_game_server_forget_datagram_port(index);
		network_game_server_client_machine_join_times[index] = system_milliseconds();
		network_game_server_late_joiner_pick_times[index] = 0;
		network_game_server_late_joiner_reply_times[index] = 0;
		network_game_server_late_joiner_reply_due[index] = FALSE;
		network_game_server_frequent_updates_until[index] = 0;
	}
	/* (the lobby: the server stays in its pregame, no game started) */
	if (!lobby)
		server->state = scores ? _network_game_server_state_postgame : _network_game_server_state_ingame;
	SET_FLAG(server->flags, _network_game_server_game_open_bit, TRUE);
	server->sent_start_game_message = !lobby;
	server->next_update_number = update_number;
	server->time_of_first_client_loading_completion = 0;
	server->queued_player_valid = FALSE;
	server->waiting_player_count = 0;
	network_event("server took over a game %s: %d machines, %d players, update #%ld",
		lobby ? "in its lobby" : scores ? "at its scores" : "in progress",
		(int)server->game.machine_count, (int)server->game.player_count, update_number);
	return TRUE;
}

/* a connection that has not joined says it is the machine at machine_index
of the game taken over: it takes that machine's slot, if the slot still
waits for its connection. The slot the connection was accepted in is free
again. FALSE: not such a machine (the caller drops the connection) */
boolean network_game_server_port_adopt_connection(
	struct network_game_server_client_machine *connected,
	long machine_index,
	short client_state)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game_server_client_machine *slot;
	long connected_index;

	if (!server || !connected ||
		!connected->connection || network_game_server_client_machine_is_joined_to_game(server, connected) ||
		!network_game_server_port_machine_is_virtual(machine_index))
	{
		return FALSE;
	}
	connected_index = (long)(connected - server->client_machines);
	if (connected_index < 0 || connected_index >= MAXIMUM_NETWORK_MACHINE_COUNT || connected_index == machine_index)
		return FALSE;
	slot = &server->client_machines[machine_index];
	slot->connection = connected->connection;
	slot->last_received_update_sequence_number = 0;
	slot->last_heard_time = system_milliseconds();
	slot->flags = FLAG(_network_client_machine_connected_bit) | FLAG(_network_client_machine_validated_bit) |
		(server->state == _network_game_server_state_pregame ? 0 : FLAG(_network_client_machine_level_loaded_bit)) |
		FLAG(_network_client_machine_precached_bit);
	{
		struct transport_address address = { 0 };

		network_connection_get_address(slot->connection, &address, NULL);
		network_game_server_client_machine_addresses[machine_index] = address.address.long_words[0];
	}
	network_game_server_forget_datagram_port(machine_index);
	network_game_server_client_machine_join_times[machine_index] = system_milliseconds();
	network_game_server_client_machine_loaded_times[machine_index] = system_milliseconds();
	network_game_server_frequent_updates_until[machine_index] = server->next_update_number + TICKS_PER_SECOND;
	connected->connection = NULL;
	connected->last_received_update_sequence_number = 0;
	connected->last_heard_time = 0;
	connected->machine_index = NONE;
	connected->flags = 0;
	network_game_server_client_machine_addresses[connected_index] = 0;
	network_game_server_forget_datagram_port(connected_index);
	network_event("machine #%ld of the game taken over is connected again", machine_index);
	/* (the game went on to its scores, or back to its lobby, while the
	machine was on its way - client_state is its client's, the game's 3, the
	scores' 4 -: it is told what the machines that were here were told) */
	if (client_state == 3 && server->state != _network_game_server_state_ingame)
	{
		struct message_server_game_over game_over = { 0 };
		void *message = create_network_game_message(_message_server_game_over, &game_over, sizeof(game_over));

		if (message)
			network_game_server_send_message_to_client_machine(server, slot, message);
	}
	if ((client_state == 3 || client_state == 4) && server->state == _network_game_server_state_pregame)
	{
		struct message_server_switch_to_pregame switch_to_pregame = { 0 };
		void *message = create_network_game_message(_message_server_switch_to_pregame, &switch_to_pregame,
			sizeof(switch_to_pregame));

		if (message)
			network_game_server_send_message_to_client_machine(server, slot, message);
	}
	/* (the lobby: the settings as this host has them, to every machine that has come) */
	if (server->state == _network_game_server_state_pregame && !network_game_server_send_game_data_pregame(server))
		network_event("the lobby taken over: its settings did not reach every machine");
	return TRUE;
}

/* the address the host has a machine of its game at (0: none) */
unsigned long network_game_server_port_machine_address(
	long machine_index)
{
	struct network_game_server *server = global_network_game_server_get();

	if (!server || machine_index < 0 || machine_index >= MAXIMUM_NETWORK_MACHINE_COUNT ||
		server->client_machines[machine_index].machine_index != machine_index ||
		!server->client_machines[machine_index].connection)
	{
		return 0;
	}
	return network_game_server_client_machine_addresses[machine_index];
}
#endif
