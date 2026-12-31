/*
UI_WIDGET.C

symbols in this file:
000D32C0 0020:
	_code_000d32c0 (0000)
000D32E0 0020:
	_code_000d32e0 (0000)
000D3300 0030:
	_event_controller_index_compatible_with_widget (0000)
000D3330 0030:
	_set_ui_plasma_effect_color (0000)
000D3360 00a0:
	_ui_widgets_initialize (0000)
000D3400 0010:
	_ui_widgets_safe_to_load (0000)
000D3410 0010:
	_ui_widgets_set_fade_value (0000)
000D3420 0010:
	_ui_widget_debug_show_path (0000)
000D3430 0020:
	_widget_instance_count_children (0000)
000D3450 0050:
	_widget_instance_get_nth_child (0000)
000D34A0 0030:
	_ui_widget_realloc (0000)
000D34D0 0020:
	_widget_free (0000)
000D34F0 0030:
	_ui_widgets_active (0000)
000D3520 0070:
	_ui_widgets_active_for_local_player (0000)
000D3590 0050:
	_ui_widgets_inhibit_processing (0000)
000D35E0 0020:
	_code_000d35e0 (0000)
000D3600 0490:
	_draw_bitmap_in_rect (0000)
000D3A90 0020:
	_widget_instance_get_topmost_parent (0000)
000D3AB0 0040:
	_widget_instance_get_child_index_from_parent (0000)
000D3AF0 0060:
	_widget_instance_set_visibility_recursive (0000)
000D3B50 0010:
	_main_menu_active (0000)
000D3B60 0010:
	_main_menu_is_active (0000)
000D3B70 0030:
	_main_menu_screen_is_active (0000)
000D3BA0 0050:
	_ui_set_next_level (0000)
000D3BF0 0010:
	_ui_widget_load_progress_widget (0000)
000D3C00 0010:
	_filesystem_check_thread_is_active (0000)
000D3C10 0040:
	_code_000d3c10 (0000)
000D3C50 0030:
	_display_error_when_main_menu_loaded (0000)
000D3C80 0090:
	_display_error_deferred (0000)
000D3D10 0040:
	_display_error_abort_to_dashboard_deferred (0000)
000D3D50 0070:
	_ui_start_main_menu_music (0000)
000D3DC0 0060:
	_ui_stop_main_menu_music (0000)
000D3E20 0010:
	_ui_main_menu_music_active (0000)
000D3E30 0040:
	_ui_widgets_disable_pause_game (0000)
000D3E70 0080:
	_code_000d3e70 (0000)
000D3EF0 0060:
	_code_000d3ef0 (0000)
000D3F50 0030:
	_code_000d3f50 (0000)
000D3F80 0090:
	_code_000d3f80 (0000)
000D4010 0080:
	_code_000d4010 (0000)
000D4090 0050:
	_code_000d4090 (0000)
000D40E0 0020:
	_code_000d40e0 (0000)
000D4100 0080:
	_code_000d4100 (0000)
000D4180 0040:
	_code_000d4180 (0000)
000D41C0 0040:
	_code_000d41c0 (0000)
000D4200 0050:
	_code_000d4200 (0000)
000D4250 01a0:
	_code_000d4250 (0000)
000D43F0 0070:
	_code_000d43f0 (0000)
000D4460 0060:
	_code_000d4460 (0000)
000D44C0 0060:
	_code_000d44c0 (0000)
000D4520 0130:
	_remap_sticks_for_local_player (0000)
000D4650 0030:
	_code_000d4650 (0000)
000D4680 0010:
	_code_000d4680 (0000)
000D4690 0010:
	_code_000d4690 (0000)
000D46A0 0170:
	_code_000d46a0 (0000)
000D4810 00d0:
	_code_000d4810 (0000)
000D48E0 0020:
	_code_000d48e0 (0000)
000D4900 01d0:
	_code_000d4900 (0000)
000D4AD0 0030:
	_code_000d4ad0 (0000)
000D4B00 0040:
	_code_000d4b00 (0000)
000D4B40 0020:
	_code_000d4b40 (0000)
000D4B60 0060:
	_code_000d4b60 (0000)
000D4BC0 00a0:
	_code_000d4bc0 (0000)
000D4C60 0050:
	_get_ui_rgb_white (0000)
000D4CB0 0060:
	_get_ui_argb_white (0000)
000D4D10 0050:
	_code_000d4d10 (0000)
000D4D60 0040:
	_modulate_pixel32_by_real_alpha (0000)
000D4DA0 02a0:
	_ui_widget_delete (0000)
000D5040 0050:
	_ui_widgets_close_all (0000)
000D5090 0090:
	_ui_widgets_close_all_for_local_player (0000)
000D5120 0040:
	_ui_widgets_delete_history (0000)
000D5160 0060:
	_ui_widgets_pop_stack (0000)
000D51C0 0070:
	_main_screen_shell_begin_fade (0000)
000D5230 0060:
	_ui_play_audio_feedback_sound (0000)
000D5290 02a0:
	_code_000d5290 (0000)
000D5530 0030:
	_code_000d5530 (0000)
000D5560 0360:
	_draw_string_and_hack_in_icons (0000)
000D58C0 0310:
	_code_000d58c0 (0000)
000D5BD0 0440:
	_code_000d5bd0 (0000)
000D6010 0050:
	_code_000d6010 (0000)
000D6060 00a0:
	_code_000d6060 (0000)
000D6100 00e0:
	_code_000d6100 (0000)
000D61E0 0050:
	_ui_widgets_dispose (0000)
000D6230 0200:
	_widget_event_function_list_widget_goto_next_item (0000)
000D6430 0220:
	_widget_event_function_list_widget_goto_previous_item (0000)
000D6650 04f0:
	_code_000d6650 (0000)
000D6B40 02f0:
	_code_000d6b40 (0000)
000D6E30 00b0:
	_code_000d6e30 (0000)
000D6EE0 0180:
	_render_ui_widgets_postgame (0000)
000D7060 0230:
	_render_ui_widgets (0000)
000D7290 01f0:
	_code_000d7290 (0000)
000D7480 07e0:
	_code_000d7480 (0000)
000D7C60 0220:
	_ui_widget_load_by_name_or_tag (0000)
000D7E80 0130:
	_main_screen_shell_load (0000)
000D7FB0 00e0:
	_network_game_reset_to_pregame_ui (0000)
000D8090 0380:
	_display_error (0000)
000D8410 0090:
	_display_error_abort_to_dashboard (0000)
000D84A0 0090:
	_display_error_damaged_media (0000)
000D8530 0070:
	_display_errors_deferred_until_cinematic_stop (0000)
000D85A0 0260:
	_display_scenario_help (0000)
000D8800 02a0:
	_code_000d8800 (0000)
000D8AA0 0130:
	_code_000d8aa0 (0000)
000D8BD0 03c0:
	_process_ui_widgets (0000)
00271380 0012:
	??_C@_1BC@GEHLELKL@?$AAc?$AAu?$AAs?$AAt?$AAo?$AAm?$AA?9?$AA8?$AA?$AA@ (0000)
00271394 0012:
	??_C@_1BC@DMBIFLPN@?$AAc?$AAu?$AAs?$AAt?$AAo?$AAm?$AA?9?$AA7?$AA?$AA@ (0000)
002713A8 0012:
	??_C@_1BC@IEKEDMJI@?$AAc?$AAu?$AAs?$AAt?$AAo?$AAm?$AA?9?$AA6?$AA?$AA@ (0000)
002713BC 0012:
	??_C@_1BC@JGBBJDHG@?$AAc?$AAu?$AAs?$AAt?$AAo?$AAm?$AA?9?$AA5?$AA?$AA@ (0000)
002713D0 0012:
	??_C@_1BC@COKNPEBD@?$AAc?$AAu?$AAs?$AAt?$AAo?$AAm?$AA?9?$AA4?$AA?$AA@ (0000)
002713E4 0012:
	??_C@_1BC@LDHKMMKK@?$AAc?$AAu?$AAs?$AAt?$AAo?$AAm?$AA?9?$AA3?$AA?$AA@ (0000)
002713F8 0012:
	??_C@_1BC@LMGKLMP@?$AAc?$AAu?$AAs?$AAt?$AAo?$AAm?$AA?9?$AA2?$AA?$AA@ (0000)
0027140C 0012:
	??_C@_1BC@BJHDAECB@?$AAc?$AAu?$AAs?$AAt?$AAo?$AAm?$AA?9?$AA1?$AA?$AA@ (0000)
00271420 000a:
	??_C@_19MLOAAMON@?$AAl?$AAo?$AAo?$AAk?$AA?$AA@ (0000)
0027142C 000a:
	??_C@_19OACEEDLD@?$AAm?$AAo?$AAv?$AAe?$AA?$AA@ (0000)
00271438 000a:
	??_C@_19LHGBOOBH@?$AAb?$AAa?$AAc?$AAk?$AA?$AA@ (0000)
00271444 000e:
	??_C@_1O@CNPOHNDJ@?$AAa?$AAc?$AAc?$AAe?$AAp?$AAt?$AA?$AA@ (0000)
00271454 000a:
	??_C@_19MEDLKCJO@?$AAz?$AAo?$AAo?$AAm?$AA?$AA@ (0000)
00271460 000e:
	??_C@_1O@KCCHFBLA@?$AAc?$AAr?$AAo?$AAu?$AAc?$AAh?$AA?$AA@ (0000)
00271470 0020:
	??_C@_1CA@KFDCIJKK@?$AAr?$AAo?$AAt?$AAa?$AAt?$AAe?$AA?9?$AAg?$AAr?$AAe?$AAn?$AAa?$AAd?$AAe?$AAs?$AA?$AA@ (0000)
00271490 001e:
	??_C@_1BO@POELNCJG@?$AAr?$AAo?$AAt?$AAa?$AAt?$AAe?$AA?9?$AAw?$AAe?$AAa?$AAp?$AAo?$AAn?$AAs?$AA?$AA@ (0000)
002714B0 001c:
	??_C@_1BM@IKPPIMCO@?$AAu?$AAs?$AAe?$AA?9?$AAe?$AAq?$AAu?$AAi?$AAp?$AAm?$AAe?$AAn?$AAt?$AA?$AA@ (0000)
002714CC 000a:
	??_C@_19OBFFCANM@?$AAj?$AAu?$AAm?$AAp?$AA?$AA@ (0000)
002714D8 0022:
	??_C@_1CC@OGCINJG@?$AAi?$AAn?$AAt?$AAe?$AAg?$AAr?$AAa?$AAt?$AAe?$AAd?$AA?9?$AAl?$AAi?$AAg?$AAh?$AAt?$AA?$AA@ (0000)
002714FC 0020:
	??_C@_1CA@BEHOBGA@?$AAp?$AAr?$AAi?$AAm?$AAa?$AAr?$AAy?$AA?9?$AAt?$AAr?$AAi?$AAg?$AAg?$AAe?$AAr?$AA?$AA@ (0000)
0027151C 001c:
	??_C@_1BM@HECBOACM@?$AAt?$AAh?$AAr?$AAo?$AAw?$AA?9?$AAg?$AAr?$AAe?$AAn?$AAa?$AAd?$AAe?$AA?$AA@ (0000)
00271538 000e:
	??_C@_1O@HCAHPFFC@?$AAa?$AAc?$AAt?$AAi?$AAo?$AAn?$AA?$AA@ (0000)
00271548 0018:
	??_C@_1BI@IAFIHGKJ@?$AAr?$AAi?$AAg?$AAh?$AAt?$AA?9?$AAs?$AAt?$AAi?$AAc?$AAk?$AA?$AA@ (0000)
00271560 0016:
	??_C@_1BG@GNIACJFB@?$AAl?$AAe?$AAf?$AAt?$AA?9?$AAs?$AAt?$AAi?$AAc?$AAk?$AA?$AA@ (0000)
00271578 0018:
	??_C@_1BI@KFEEPENO@?$AAr?$AAi?$AAg?$AAh?$AAt?$AA?9?$AAt?$AAh?$AAu?$AAm?$AAb?$AA?$AA@ (0000)
00271590 0016:
	??_C@_1BG@EIJMKLCG@?$AAl?$AAe?$AAf?$AAt?$AA?9?$AAt?$AAh?$AAu?$AAm?$AAb?$AA?$AA@ (0000)
002715A8 0018:
	??_C@_1BI@KIILCNEB@?$AAb?$AAa?$AAc?$AAk?$AA?9?$AAb?$AAu?$AAt?$AAt?$AAo?$AAn?$AA?$AA@ (0000)
002715C0 001a:
	??_C@_1BK@CFIHHNDP@?$AAs?$AAt?$AAa?$AAr?$AAt?$AA?9?$AAb?$AAu?$AAt?$AAt?$AAo?$AAn?$AA?$AA@ (0000)
002715DC 0016:
	??_C@_1BG@CGEEKDJO@?$AAd?$AAp?$AAa?$AAd?$AA?9?$AAr?$AAi?$AAg?$AAh?$AAt?$AA?$AA@ (0000)
002715F4 0014:
	??_C@_1BE@LFENLMOB@?$AAd?$AAp?$AAa?$AAd?$AA?9?$AAl?$AAe?$AAf?$AAt?$AA?$AA@ (0000)
00271608 0014:
	??_C@_1BE@MAHEIGBI@?$AAd?$AAp?$AAa?$AAd?$AA?9?$AAd?$AAo?$AAw?$AAn?$AA?$AA@ (0000)
0027161C 0010:
	??_C@_1BA@CNADAJOL@?$AAd?$AAp?$AAa?$AAd?$AA?9?$AAu?$AAp?$AA?$AA@ (0000)
0027162C 001c:
	??_C@_1BM@DNLFOGBJ@?$AAr?$AAi?$AAg?$AAh?$AAt?$AA?9?$AAt?$AAr?$AAi?$AAg?$AAg?$AAe?$AAr?$AA?$AA@ (0000)
00271648 001a:
	??_C@_1BK@IONNGAAO@?$AAl?$AAe?$AAf?$AAt?$AA?9?$AAt?$AAr?$AAi?$AAg?$AAg?$AAe?$AAr?$AA?$AA@ (0000)
00271664 001a:
	??_C@_1BK@DHOCGHBB@?$AAw?$AAh?$AAi?$AAt?$AAe?$AA?9?$AAb?$AAu?$AAt?$AAt?$AAo?$AAn?$AA?$AA@ (0000)
00271680 001a:
	??_C@_1BK@JINDKLEA@?$AAb?$AAl?$AAa?$AAc?$AAk?$AA?9?$AAb?$AAu?$AAt?$AAt?$AAo?$AAn?$AA?$AA@ (0000)
0027169C 0012:
	??_C@_1BC@JDEDLPGE@?$AAy?$AA?9?$AAb?$AAu?$AAt?$AAt?$AAo?$AAn?$AA?$AA@ (0000)
002716B0 0012:
	??_C@_1BC@HMBBAJIF@?$AAx?$AA?9?$AAb?$AAu?$AAt?$AAt?$AAo?$AAn?$AA?$AA@ (0000)
002716C4 0012:
	??_C@_1BC@EADHJABC@?$AAb?$AA?9?$AAb?$AAu?$AAt?$AAt?$AAo?$AAn?$AA?$AA@ (0000)
002716D8 0012:
	??_C@_1BC@KKLBENHA@?$AAa?$AA?9?$AAb?$AAu?$AAt?$AAt?$AAo?$AAn?$AA?$AA@ (0000)
002716EC 000f:
	??_C@_0P@OHNLNAJA@levels?2d40?2d40?$AA@ (0000)
002716FC 000f:
	??_C@_0P@IAIGJJBI@levels?2d20?2d20?$AA@ (0000)
0027170C 000f:
	??_C@_0P@HAMJOBDA@levels?2c40?2c40?$AA@ (0000)
0027171C 000f:
	??_C@_0P@BHJEKILI@levels?2c20?2c20?$AA@ (0000)
0027172C 000f:
	??_C@_0P@CEDKAMHM@levels?2c10?2c10?$AA@ (0000)
0027173C 000f:
	??_C@_0P@ENPIGML@levels?2b40?2b40?$AA@ (0000)
0027174C 000f:
	??_C@_0P@MEDHKOMA@levels?2b30?2b30?$AA@ (0000)
0027175C 000f:
	??_C@_0P@DPFAEPEF@levels?2a50?2a50?$AA@ (0000)
0027176C 000f:
	??_C@_0P@FIANAGMN@levels?2a30?2a30?$AA@ (0000)
0027177C 000f:
	??_C@_0P@MMBGMDIK@levels?2a10?2a10?$AA@ (0000)
0027178C 0013:
	??_C@_0BD@CKKOGMCD@widget_memory_pool?$AA@ (0000)
002717A0 0008:
	__one_over_255 (0000)
	_SECONDS_PER_MILLISECOND (0004)
002717A8 0025:
	??_C@_0CF@BFKKDAFO@c?3?2halo?2SOURCE?2interface?2ui_widg@ (0000)
002717D0 0007:
	??_C@_06KLKLDLLI@widget?$AA@ (0000)
002717D8 0024:
	??_C@_0CE@JONHIOKA@expected?5a?5valid?5local_player_in@ (0000)
002717FC 001b:
	??_C@_0BL@IGOIGKAA@widget_globals?4initialized?$AA@ (0000)
00271818 0004:
	__real@38026b7e (0000)
0027181C 0004:
	__real@43490000 (0000)
00271820 0004:
	__real@38150d23 (0000)
00271824 0004:
	__real@37e0c670 (0000)
00271828 0004:
	__real@439b8000 (0000)
0027182C 0004:
	__real@3806dd76 (0000)
00271830 000e:
	??_C@_0O@CJGPHCNG@the_main_menu?$AA@ (0000)
00271840 000e:
	??_C@_0O@LGOJGHAO@unknown?5level?$AA@ (0000)
00271850 0048:
	??_C@_0EI@DFLNAEDH@the?5old?5loading?5progress?5screen?5@ (0000)
00271898 0059:
	??_C@_0FJ@HLIPNJGE@there?5is?5already?5an?5error?5messag@ (0000)
002718F8 0051:
	??_C@_0FB@JEKLNNGC@there?5is?5already?5a?5deferred?5erro@ (0000)
0027194C 0036:
	??_C@_0DG@OLDDPPAF@?$CIindex?$DO?$DN0?$CJ?5?$CG?$CG?5?$CIindex?$DMMAXIMUM_NUM@ (0000)
00271988 0047:
	??_C@_0EH@LLPKBLA@there?5is?5already?5a?5deferred?5dash@ (0000)
002719D0 001a:
	??_C@_0BK@LDNBEGIO@title?5music?5tag?5not?5found?$AA@ (0000)
002719EC 0019:
	??_C@_0BJ@DOPIPCPC@starting?5main?5menu?5music?$AA@ (0000)
00271A08 001a:
	??_C@_0BK@GFHNHPPO@sound?2music?2title1?2title1?$AA@ (0000)
00271A24 0019:
	??_C@_0BJ@OPCCAOJF@stopping?5main?5menu?5music?$AA@ (0000)
00271A40 0012:
	??_C@_0BC@MKLFKPBF@duration_ticks?$DO?$DN0?$AA@ (0000)
00271A54 0034:
	??_C@_0DE@HOKJOLHA@out?5of?5memory?$CB?5the?5UI?5screen?5his@ (0000)
00271A88 000c:
	??_C@_0M@EABMFPBO@top?5?$CG?$CG?5data?$AA@ (0000)
00271A94 0019:
	??_C@_0BJ@FOOJDKHD@tail_child?9?$DOnext?5?$DN?$DN?5NULL?$AA@ (0000)
00271AB0 0033:
	??_C@_0DD@MMOLGAOL@?$CIchild?9?$DOprevious?5?$DN?$DN?5NULL?$CJ?5?$CG?$CG?5?$CIch@ (0000)
00271AE4 0018:
	??_C@_0BI@LBDKLIFA@next?9?$DOprevious?5?$DN?$DN?5child?$AA@ (0000)
00271AFC 0018:
	??_C@_0BI@LBKIDJB@child?9?$DOprevious?5?$DN?$DN?5NULL?$AA@ (0000)
00271B18 0041:
	??_C@_0EB@BEJBEEHM@initial_indent?$DM0?5in?5render_state@ (0000)
00271B5C 001d:
	??_C@_0BN@EEMEPEOK@31?5?$DN?$DN?5get_icon_type?$CIL?$CClook?$CC?$CJ?$AA@ (0000)
00271B7C 0024:
	??_C@_0CE@DPIKLLNB@17?5?$DN?$DN?5get_icon_type?$CIL?$CCright?9stic@ (0000)
00271BA0 001d:
	??_C@_0BN@GOCJIAID@30?5?$DN?$DN?5get_icon_type?$CIL?$CCmove?$CC?$CJ?$AA@ (0000)
00271BC0 0023:
	??_C@_0CD@BJHDPKGJ@16?5?$DN?$DN?5get_icon_type?$CIL?$CCleft?9stick@ (0000)
00271BE8 0041:
	??_C@_0EB@PKGKIBFB@?$CD?$CD?$CDWARNING?3?5possible?5memory?5leak@ (0000)
00271C2C 0022:
	??_C@_0CC@MHEDEDIP@widget?5pause?5counter?5out?5of?5whac@ (0000)
00271C50 0025:
	??_C@_0CF@EFHCMBNF@event?5handler?5failed?5to?5spawn?5wi@ (0000)
00271C78 004b:
	??_C@_0EL@BONJAKAK@a?5?8widget?5deleted?8?5event?5handler@ (0000)
00271CC4 0025:
	??_C@_0CF@OIBDABJ@widget?5?$CG?$CG?5widget_globals?4initial@ (0000)
00271CEC 001a:
	??_C@_0BK@EFAHKEKA@sound?2sfx?2ui?2flag_failure?$AA@ (0000)
00271D08 0012:
	??_C@_0BC@LFDBPFAD@sound?2sfx?2ui?2back?$AA@ (0000)
00271D1C 0015:
	??_C@_0BF@FGMCPHMP@sound?2sfx?2ui?2forward?$AA@ (0000)
00271D34 0014:
	??_C@_0BE@EOGFPNHD@sound?2sfx?2ui?2cursor?$AA@ (0000)
00271D48 003a:
	??_C@_0DK@MJICNCDL@invalid?5controller?5index?5specifi@ (0000)
00271D88 005d:
	??_C@_0FN@LKLJLEJ@_list_items_generated_from_strin@ (0000)
00271DE8 0069:
	??_C@_0GJ@EGCLHEFN@no?5child?5widget?5references?5are?5n@ (0000)
00271E58 0063:
	??_C@_0GD@BFCMHBJK@_list_items_generated_from_strin@ (0000)
00271EBC 0026:
	??_C@_0CG@GCOFCMPN@icon_index?$DO?$DN0?5?$CG?$CG?5icon_index?$DMNUM_@ (0000)
00271EE4 0006:
	??_C@_05MAJJAKPI@FALSE?$AA@ (0000)
00271EEC 0004:
	??_C@_13EJFHHPOP@?$AA?$CF?$AA?$AA@ (0000)
00271EF0 0047:
	??_C@_0EH@BDEOCECI@failed?5to?5render?5text?5box?5widget@ (0000)
00271F38 0042:
	??_C@_0EC@OINFLBMA@failed?5to?5render?5text?5box?5widget@ (0000)
00271F7C 0020:
	??_C@_1CA@EBMNPDDP@?$AA?$DM?$AAo?$AAu?$AAt?$AA?5?$AAo?$AAf?$AA?5?$AAm?$AAe?$AAm?$AAo?$AAr?$AAy?$AA?$DO?$AA?$AA@ (0000)
00271FA0 0049:
	??_C@_0EJ@ICFFKBCK@failed?5to?5render?5spinner?5list?5it@ (0000)
00271FF0 0044:
	??_C@_0EE@GFHAOED@failed?5to?5render?5spinner?5list?5it@ (0000)
00272034 0029:
	??_C@_0CJ@CLCMGDOK@failed?5to?5find?5event?5focus?5targe@ (0000)
00272060 0046:
	??_C@_0EG@GAAKHNIE@failed?5to?5spawn?5thread?5for?5files@ (0000)
002720A8 003c:
	??_C@_0DM@DBODFMFA@begining?5filesystem?5checks?5?$CG?5sav@ (0000)
002720E4 002b:
	??_C@_0CL@DAIOFIBL@widget_globals?4initialization_th@ (0000)
00272110 003d:
	??_C@_0DN@CLOOAICL@failed?5to?5set?5focus?5to?5the?5next?5@ (0000)
00272150 006d:
	??_C@_0GN@CDIJNPDM@spinner?5lists?5with?5more?5that?51?5v@ (0000)
002721C0 0033:
	??_C@_0DD@MMCOEHPE@spinner?5lists?5must?5be?5either?51?9?5@ (0000)
002721F8 0041:
	??_C@_0EB@HAOLGJEB@failed?5to?5set?5focus?5to?5the?5?$CD?$CFd?5l@ (0000)
0027223C 0034:
	??_C@_0DE@PKDHGMBO@calling?5a?5list?5widget?5function?5o@ (0000)
00272270 0016:
	??_C@_0BG@ENJMIAKH@widget?9?$DOfocused_child?$AA@ (0000)
00272288 0048:
	??_C@_0EI@GEFPBJMP@couldn?8t?5load?5conditional?5widget@ (0000)
002722D0 0029:
	??_C@_0CJ@FPJLGLJO@condition?5handler?5failed?5to?5spaw@ (0000)
00272300 0045:
	??_C@_0EF@JLKENOEN@failed?5to?5open?5widget?5because?5th@ (0000)
00272348 0019:
	??_C@_0BJ@KIDHBPBC@previous?9?$DOnext?5?$DN?$DN?5widget?$AA@ (0000)
00272364 0019:
	??_C@_0BJ@FGBHJFEB@next?9?$DOprevious?5?$DN?$DN?5widget?$AA@ (0000)
00272380 0044:
	??_C@_0EE@NFLPKLKO@failed?5to?5close?5widget?5because?5e@ (0000)
002723C8 0045:
	??_C@_0EF@EEMBCNDP@failed?5to?5reload?5widget?5because?5@ (0000)
00272410 004e:
	??_C@_0EO@PGEAPKEN@failed?5to?5give?5focus?5to?5a?5widget@ (0000)
00272460 001e:
	??_C@_0BO@HFOFCHPP@event?5handler?5function?5failed?$AA@ (0000)
00272480 002a:
	??_C@_0CK@GOFLJEI@failed?5to?5run?5ui?5widget?5event?5sc@ (0000)
002724AC 000c:
	??_C@_0M@EJOMDMOI@ui?2small_ui?$AA@ (0000)
002724B8 0016:
	??_C@_0BG@ELECBMPG@window_bounds?5?$CB?$DN?5NULL?$AA@ (0000)
002724D0 001f:
	??_C@_0BP@JAOAINDB@failed?5to?5load?5widget?5children?$AA@ (0000)
002724F0 009a:
	??_C@_0JK@BLPAHHHK@if?5the?5_widget_pass_handled_even@ (0000)
0027258C 0021:
	??_C@_0CB@BADDKMAA@widget?9?$DOlocal_player_index?$DN?$DNNONE@ (0000)
002725B0 0037:
	??_C@_0DH@DCPBMEID@widget?5?$CG?$CG?5definition?5?$CG?$CG?5event?5?$CG?$CG@ (0000)
002725E8 002c:
	??_C@_0CM@OJPOGECC@ui_widget_definition?5tag?5?8?$CFs?8?1?$CFd@ (0000)
00272614 002c:
	??_C@_0CM@MEFFCNMB@failed?5to?5create?5new?5widget?$DL?5out@ (0000)
00272640 0035:
	??_C@_0DF@PBOMEHIM@?$CIwidget_stack?$DO?$DN0?$CJ?5?$CG?$CG?5?$CIwidget_sta@ (0000)
00272678 0026:
	??_C@_0CG@GBPNNCLI@?$CIname?5?$CB?$DN?5NULL?$CJ?5?$HM?$HM?5?$CItag_index?5?$CB?$DN?5@ (0000)
002726A0 002a:
	??_C@_0CK@OFOHOPCB@failed?5to?5initialize?5the?5virtual@ (0000)
002726CC 0028:
	??_C@_0CI@EBHLJEJP@failed?5to?5load?5main?5screen?5shell@ (0000)
002726F4 001d:
	??_C@_0BN@PLHBGNEF@ui?2shell?2main_menu?2main_menu?$AA@ (0000)
00272714 0018:
	??_C@_0BI@HFFEIMKP@xbox?5command?5line?$DN?5?8?$CFs?8?$AA@ (0000)
0027272C 0006:
	??_C@_05GLGMCIFH@xdemo?$AA@ (0000)
00272734 002f:
	??_C@_0CP@FMNMOLIB@failed?5to?5load?5networked?5pregame@ (0000)
00272768 005b:
	??_C@_0FL@CANKNMEF@ui?2shell?2main_menu?2multiplayer_t@ (0000)
002727C4 002a:
	??_C@_0CK@BADOGGKF@failed?5to?5load?5map?5select?5postga@ (0000)
002727F0 0060:
	??_C@_0GA@GFIHBLPH@ui?2shell?2main_menu?2multiplayer_t@ (0000)
00272850 0035:
	??_C@_0DF@GJABDHAE@failed?5to?5load?5pregame?5screen?5af@ (0000)
00272888 0063:
	??_C@_0GD@HIMIFBNM@ui?2shell?2main_menu?2multiplayer_t@ (0000)
002728EC 0025:
	??_C@_0CF@GLGHHELH@widget?5pause?5counter?5is?5out?5of?5w@ (0000)
00272914 002f:
	??_C@_0CP@BGKPJLCC@expected?5a?5text?5box?5widget?5in?5th@ (0000)
00272944 0032:
	??_C@_0DC@JNAKMNPN@error?5screen?5widget?5tag?5not?5laye@ (0000)
00272978 0020:
	??_C@_0CA@PLEKCLAA@failed?5to?5display?5error?5message?$AA@ (0000)
00272998 0048:
	??_C@_0EI@MDMAJGJE@there?5is?5already?5an?5error?5messag@ (0000)
002729E0 0032:
	??_C@_0DC@JLPDPOMG@aborting?5to?5the?5main?5menu?5root?0?5@ (0000)
00272A18 0044:
	??_C@_0EE@HGHDGOBG@?$CIwidget_stack?$DO?$DN0?$CJ?5?$CG?$CG?5?$CIwidget_sta@ (0000)
00272A5C 001b:
	??_C@_0BL@ILOCFJOB@invalid?5local?5player?5count?$AA@ (0000)
00272A78 0028:
	??_C@_0CI@NLLLFMIK@ui?2shell?2error?2error_nonmodal_qt@ (0000)
00272AA0 0025:
	??_C@_0CF@IPCJKMOA@ui?2shell?2error?2error_modal_qtrsc@ (0000)
00272AC8 0029:
	??_C@_0CJ@MDGMGIIG@ui?2shell?2error?2error_nonmodal_ha@ (0000)
00272AF4 0026:
	??_C@_0CG@GOFPHCDA@ui?2shell?2error?2error_modal_halfs@ (0000)
00272B1C 0029:
	??_C@_0CJ@COJPHONK@ui?2shell?2error?2error_nonmodal_fu@ (0000)
00272B48 0026:
	??_C@_0CG@IDKMGEGM@ui?2shell?2error?2error_modal_fulls@ (0000)
00272B70 0059:
	??_C@_0FJ@LCJINDPJ@there?5is?5already?5a?5deferred?9for?9@ (0000)
00272BCC 001b:
	??_C@_0BL@DHJKOIEB@failed?5to?5load?5?8?$CFs?8?5widget?$AA@ (0000)
00272BE8 001b:
	??_C@_0BL@PIJOAKFD@expected?5a?5text?5box?5widget?$AA@ (0000)
00272C04 003b:
	??_C@_0DL@MFGPNPO@ui?2shell?2error?2error_abort_to_da@ (0000)
00272C40 0028:
	??_C@_0CI@JFEBNJBP@ui?2shell?2error?2error_abort_to_da@ (0000)
00272C68 0017:
	??_C@_0BH@FIKKMDKG@Noooooooooooooooooo?$CB?$CB?$CB?$AA@ (0000)
00272C80 003a:
	??_C@_0DK@KGMPEFEN@can?8t?5display?5scenario?5help?5beca@ (0000)
00272CBC 003d:
	??_C@_0DN@BOLHGMPP@can?8t?5display?5scenario?5help?$DL?5unk@ (0000)
00272CFC 0023:
	??_C@_0CD@DGCLPNFD@failed?5to?5load?5in?9game?5help?5dial@ (0000)
00272D20 002f:
	??_C@_0CP@ODEPBIAI@expected?5text?5box?5widget?5in?5play@ (0000)
00272D50 0036:
	??_C@_0DG@EMGDHLEG@ui?2shell?2solo_game?2player_help?2p@ (0000)
00272D88 0004:
	??_C@_03JGNLDLAI@d40?$AA@ (0000)
00272D8C 0036:
	??_C@_0DG@EIOOAHPE@ui?2shell?2solo_game?2player_help?2p@ (0000)
00272DC4 0004:
	??_C@_03JCFGEHLK@d20?$AA@ (0000)
00272DC8 0036:
	??_C@_0DG@NBLEEDPP@ui?2shell?2solo_game?2player_help?2p@ (0000)
00272E00 0004:
	??_C@_03LAMADLB@c40?$AA@ (0000)
00272E04 0036:
	??_C@_0DG@NFDJDPEN@ui?2shell?2solo_game?2player_help?2p@ (0000)
00272E3C 0004:
	??_C@_03PIBHPAD@c20?$AA@ (0000)
00272E40 0036:
	??_C@_0DG@NHHPIBBE@ui?2shell?2solo_game?2player_help?2p@ (0000)
00272E78 0004:
	??_C@_03NMHMBFK@c10?$AA@ (0000)
00272E7C 0036:
	??_C@_0DG@GJAICEJK@ui?2shell?2solo_game?2player_help?2p@ (0000)
00272EB4 0004:
	??_C@_03LDLAGENE@b40?$AA@ (0000)
00272EB8 0036:
	??_C@_0DG@GMEHDCBP@ui?2shell?2solo_game?2player_help?2p@ (0000)
00272EF0 0004:
	??_C@_03LGPPHCFB@b30?$AA@ (0000)
00272EF4 0036:
	??_C@_0DG@HKHPOBED@ui?2shell?2solo_game?2player_help?2p@ (0000)
00272F2C 0004:
	??_C@_03KAMHKBAN@a50?$AA@ (0000)
00272F30 0036:
	??_C@_0DG@HOPCJNPB@ui?2shell?2solo_game?2player_help?2p@ (0000)
00272F68 0004:
	??_C@_03KEEKNNLP@a30?$AA@ (0000)
00272F6C 0036:
	??_C@_0DG@HNHGEJJP@ui?2shell?2solo_game?2player_help?2p@ (0000)
00272FA4 0004:
	??_C@_03KHMOAJNB@a10?$AA@ (0000)
00272FA8 0010:
	??_C@_0BA@CDPMFNHN@string_index?$DO?$DN0?$AA@ (0000)
00272FB8 002d:
	??_C@_0CN@FAHAPHCM@failed?5to?5load?5full?5screen?5pause@ (0000)
00272FE8 0029:
	??_C@_0CJ@OJHKNGAB@ui?2shell?2solo_game?2pause_game?2pa@ (0000)
00273018 0053:
	??_C@_0FD@MJAJHNPK@the?5ui?5seems?5to?5be?5confused?4?4?4?5a@ (0000)
0027306C 002e:
	??_C@_0CO@LCDPHEGN@failed?5to?5load?5split?5screen?5paus@ (0000)
0027309C 0036:
	??_C@_0DG@NEJLJPFI@ui?2shell?2solo_game?2pause_game?2pa@ (0000)
002730D4 0030:
	??_C@_0DA@JLINLCDA@invalid?5local?5player?5count?5for?5m@ (0000)
00273104 0033:
	??_C@_0DD@CLAJLOAB@ui?2shell?2multiplayer_game?2pause_@ (0000)
00273138 0033:
	??_C@_0DD@NDMLPFLH@ui?2shell?2multiplayer_game?2pause_@ (0000)
0027316C 002d:
	??_C@_0CN@BIDFDGIG@failed?5to?5load?5multiplayer?5pause@ (0000)
0027319C 0033:
	??_C@_0DD@KPKKNAGM@ui?2shell?2multiplayer_game?2pause_@ (0000)
002731D0 002a:
	??_C@_0CK@MAHDJCLA@invalid?5widget?5controller?5index?5@ (0000)
002731FC 0037:
	??_C@_0DH@EDIJCICF@waiting?5for?5?$CFd?5ticks?5before?5disp@ (0000)
00301DA0 413c:
	_data_00301da0 (0000)
	_widget_memory_pool (4034)
	_dashboard_abort_error (403c)
00454240 08b0:
	_bss_00454240 (0000)
*/

/* ---------- headers */

struct widget_instance;

#include "mcc_hud_draw.h"
#include "cseries.h"
#include "errors.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "bink/bink_playback.h"
#include "bungie_net/common/thread.h"
#include "cache/cache_files.h"
#include "cache/texture_cache.h"
#include "cseries/cseries_windows.h"
#include "cutscene/cinematics.h"
#include "event_manager.h"
#include "game/game_engine.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "hs/hs.h"
#include "input/input.h"
#include "input/input_abstraction.h"
#include "interface/attract_mode.h"
#include "interface/hud.h"
#include "interface/hud_definitions.h"
#include "interface/hud_draw.h"
#include "bitmaps/bitmap_color_conversion.h"
#include "interface/interface.h"
#include "interface/player_ui.h"
#include "interface/progress_bar.h"
#include "interface/ui_widget_game_data_input_functions.h"
#include "mcc_maps.h"
#include "mcc_menu_preview.h" /* port: port/common/mcc/game/mcc_menu_preview.c */
#ifdef HALO_MAP_LIST
#include "../../port/linux/src/menu_text_fit.h" /* port: the map lists' names fitted to their boxes */
#endif
#include "interface/ui_widget_event_handler_functions.h"
#include "interface/ui_widget_text_search_and_replace_functions.h"
#include "interface/virtual_keyboard.h"
#include "main/main.h"
#include "memory/stack_memory_pool.h"
#include "networking/network_client_manager.h"
#include "networking/network_connection.h"
#include "networking/network_game_globals.h"
#include "networking/network_server_manager.h"
#include "network_coop.h" /* port: port/linux/game/network_coop.c */
#include "../../port/linux/game/hud_buttons.h" /* port: the HD HUD buttons' dim */
#ifdef HALO_CUSTOM_EDITION
#include "opensauce.h" /* port: port/common/modes/opensauce/game/opensauce_map.c */
#endif
#include "rasterizer/rasterizer.h"
#include "saved games/player_profile.h"
#include "saved games/playlist_profile.h"
#include "saved games/saved_game_files.h"
#include "scenario/scenario.h"
#include "shell/shell_xbox.h"
#include "sound/game_sound.h"
#include "sound/sound_definitions.h"
#include "sound/sound_manager.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include "text/text_group.h"
#include "text/unicode.h"
#include "ui_widget.h"
#ifdef HALO_64BIT
#include "interface/ui_widget_instance.h"
#endif
#ifdef HALO_MAP_LIST
#include "halo_ui_map_list.h"
#endif
#include "mcc_pause.h"
#include "mcc_pause_runtime.h"
#include "mcc_ui.h"
#include "mcc_ui_network.h"
#include "stubbs_mode.h" /* port: port/linux/game/stubbs_mode.c */
#include "shadowrun_mode.h" /* port: port/common/modes/shadowrun/game/shadowrun_mode.c */
boolean shadowrun_buy_menu_takes_start(short local_player_index); /* port/common/modes/shadowrun/game/shadowrun_buy_menu.c */
#include "spv3_mode.h" /* port: port/linux/game/spv3_mode.c */
#include "stubbs_multiplayer.h" /* port: port/linux/game/stubbs_multiplayer.c */
#include "stubbs_campaign.h" /* port: port/linux/game/stubbs_campaign.c */
#ifndef HALO_CONSOLE_NO_CONTROLS
/* port: Controller Buttons asking for a button (menu_functions.c) */
boolean pc_menu_controller_capture(void);
#endif
#if !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE)
/* port: the Konami code on the Chupathingy main menu (menu_functions.c): a
controller's press, whether the menu should not get it; and the keyboard's
B and A letters, each frame */
boolean pc_menu_konami_event(boolean button, short index, short value);
void pc_menu_konami_keys(void);
#endif
#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_ONLINE_GAMES)
/* the in-game server browser (port/linux/game/browser_screen.c; the
console's, port/xbox/game/xbox_browser_screen.c): a screen of code over the
widgets, as the virtual keyboard is */
boolean browser_screen_active(void);
void browser_screen_open(void);
boolean browser_screen_open_map_offer(void);
void browser_screen_process(void);
void browser_screen_render(void);
/* port: moderation on a dedicated server, and the host's own kick and ban
(port/linux/game/moderation_screen.c) */
boolean moderation_screen_active(void);
void moderation_screen_update(boolean menu_open);
void moderation_screen_process(void);
void moderation_screen_render(void);
/* port: the Chupathingy menus' game lobby over the Xbox's pregame screen
(port/common/ui/game/lobby_screen.c, the game list's builds) */
boolean lobby_screen_active(void);
void lobby_screen_update(boolean menu_open);
void lobby_screen_process(void);
void lobby_screen_render(void);
/* (the preview's ADD PLAYERS: System Link's SELECT PROFILE over it) */
boolean lobby_screen_adding_players(void);
boolean lobby_screen_add_players_finish(struct widget_instance *screen, short controller);
boolean lobby_screen_add_players_back(struct widget_instance *screen, short controller,
	struct widget_instance const *widget, boolean *widget_gone);
void lobby_screen_pointer(struct halo_ui_pointer const *pointer);
/* the menus' pointer, while it is up (its own taps and clicks) */
void browser_screen_pointer(struct halo_ui_pointer const *pointer);
#ifndef HALO_CONSOLE_NO_CONTROLS
/* port: the Controls screen (port/common/ui/game/controls_screen.c) */
boolean controls_screen_active(void);
void controls_screen_update(boolean menu_open);
void controls_screen_process(void);
void controls_screen_render(void);
void controls_screen_pointer(struct halo_ui_pointer const *pointer);
#endif
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
/* port: Delta Profile (port/linux/game/profile_screen.c): its screen of code
over the Xbox's and Gearbox's menus, and its dialogs over any */
#include "halo_profile_screen.h"
#endif
/* port: the question before joining a clipboard's invite
(port/linux/game/invite_prompt.c) */
boolean invite_prompt_active(void);
void invite_prompt_update(boolean menu_open);
void direct_join_update(void);
void invite_prompt_process(void);
void invite_prompt_pointer(struct halo_ui_pointer const *pointer);
/* moderation's screen: the same */
void moderation_screen_pointer(struct halo_ui_pointer const *pointer);
void invite_prompt_render(void);
#ifdef HALO_GUIDE
/* port: the Guide (port/common/ui/game/guide.c), over any screen */
boolean guide_active(void);
void guide_update(boolean menu_open);
void guide_process(void);
void guide_pointer(struct halo_ui_pointer const *pointer);
void guide_render(void);
/* the pause menu's DELTA with what waits in it ("DELTA 2"), for
its text's string list; NULL to leave it */
wchar_t const *guide_pause_label(long string_list_tag);
/* port: the Chupathingy menus' settings pages on the overlay
(port/common/ui/game/menu_screens.c), in place of their widgets' */
#include "halo_menu_screens.h"
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
/* port: the Forge menu (port/common/modes/forge/game/forge_menu.c): the Multiplayer
menu's FORGE lobby, and a Forge game's menu, in the Guide's way */
#include "../../port/linux/game/forge_menu.h"
boolean forge_offered(void);
#endif
/* (ONLINE GAMES, below: its list moves focus item by item) */
boolean ui_widget_online_games_list(struct widget_instance *widget);
#ifdef HALO_CONSOLE_MAP_BROWSER
boolean ui_widget_map_browser_item(struct widget_instance *widget);
#endif
#endif

/* ---------- constants */

enum
{
	/* port: 16 KB on the Xbox; the PC version's screens (port/assets/menus)
	have many more widgets. A console that shows only the Xbox's menus sets
	its own (halo_console_features.h) */
#ifdef HALO_CONSOLE_WIDGET_POOL_SIZE
	WIDGET_MEMORY_POOL_SIZE = HALO_CONSOLE_WIDGET_POOL_SIZE,
#else
	WIDGET_MEMORY_POOL_SIZE = 0x40000,
#endif
	MAXIMUM_WIDGET_MEMORY_POOL_BLOCKS = 4096
};

enum
{
	_ui_widget_type_container,
	_ui_widget_type_text_box,
	_ui_widget_type_spinner_list,
	_ui_widget_type_column_list,
	_ui_widget_type_game_model,
	_ui_widget_type_movie,
	_ui_widget_type_custom,
	NUMBER_OF_UI_WIDGET_TYPES
};

enum
{
	_ui_audio_feedback_none,
	_ui_audio_feedback_cursor,
	_ui_audio_feedback_forward,
	_ui_audio_feedback_back,
	_ui_audio_feedback_flag_failure,
	NUMBER_OF_UI_AUDIO_FEEDBACK_SOUNDS
};

enum
{
	_icon_a_button,
	_icon_b_button,
	_icon_x_button,
	_icon_y_button,
	_icon_black_button,
	_icon_white_button,
	_icon_left_trigger,
	_icon_right_trigger,
	_icon_dpad_up,
	_icon_dpad_down,
	_icon_dpad_left,
	_icon_dpad_right,
	_icon_start_button,
	_icon_back_button,
	_icon_left_thumb,
	_icon_right_thumb,
	_icon_left_stick,
	_icon_right_stick,
	_icon_action,
	_icon_throw_grenade,
	_icon_primary_trigger,
	_icon_integrated_light,
	_icon_jump,
	_icon_use_equipment,
	_icon_rotate_weapons,
	_icon_rotate_grenades,
	_icon_zoom,
	_icon_crouch,
	_icon_accept,
	_icon_back,
	_icon_move,
	_icon_look,
	_icon_custom_1,
	_icon_custom_2,
	_icon_custom_3,
	_icon_custom_4,
	_icon_custom_5,
	_icon_custom_6,
	_icon_custom_7,
	_icon_custom_8,
	NUMBER_OF_ICON_TYPES
};

enum
{
	/* only the icon types below _icon_action name a button bitmap of their own;
	the rest are resolved through the local player's control preferences */
	NUM_ICONS = _icon_action
};

enum
{
	_hud_icon_use_text_bit,
	_hud_icon_use_color_bit,
	_hud_icon_absolute_width_bit,
	NUMBER_OF_HUD_ICON_FLAGS
};

enum
{
	UI_WIDGET_DEFINITION_TAG = 'DeLa',
	FONT_GROUP_TAG = 'font'
};

enum
{
	_widget_controller0,
	_widget_controller1,
	_widget_controller2,
	_widget_controller3,
	_widget_controller_any,
	NUMBER_OF_WIDGET_CONTROLLERS
};

enum
{
	/* only the bits this file tests are named; when
	_widget_always_use_tag_controller_index_bit is set a definition asking for
	any player gets no controller at all, when it is clear the same request
	inherits the invoking widget's controller */
	_widget_pass_unhandled_events_to_children_bit = 0,
	_widget_pause_game_time_bit = 1,
	_widget_flash_background_bitmap_bit = 2,
	_widget_dpad_updown_tabs_thru_children_bit = 3,
	_widget_dpad_leftright_tabs_thru_children_bit = 4,
	_widget_dpad_updown_tabs_thru_list_items_bit = 5,
	_widget_dpad_leftright_tabs_thru_list_items_bit = 6,
	_widget_dont_focus_a_specific_child_bit = 7,
	_widget_pass_unhandled_events_to_all_children_bit = 8,
	_widget_render_regardless_of_controller_index_bit = 9,
	_widget_pass_handled_events_to_all_children_bit = 10,
	_widget_return_to_main_menu_if_no_history_bit = 11,
	_widget_always_use_tag_controller_index_bit = 12,
	_widget_always_render_with_nifty_fx_bit = 13,
	_widget_dont_push_history_data_bit = 14
};

enum
{
	_child_widget_use_custom_controller_index_bit = 0,
	NUMBER_OF_CHILD_WIDGET_FLAGS
};

enum
{
	_conditional_widget_load_if_event_handler_function_fails_bit = 0,
	NUMBER_OF_CONDITIONAL_WIDGET_FLAGS
};

enum
{
	_event_handler_close_current_widget_bit,
	_event_handler_close_other_widget_bit,
	_event_handler_close_all_widgets_bit,
	_event_handler_open_widget_bit,
	_event_handler_reload_self_bit,
	_event_handler_reload_widget_bit,
	_event_handler_give_focus_to_widget_bit,
	_event_handler_run_function_bit,
	_event_handler_replace_with_other_widget_bit,
	_event_handler_go_back_to_previous_widget_bit,
	_event_handler_run_scenario_script_bit,
	_event_handler_look_for_conditional_widget_on_failure_bit,
	NUMBER_OF_EVENT_HANDLER_FLAGS
};

enum
{
	_list_items_generated_in_code,
	_list_items_generated_from_string_list_tag,
	_list_items_only_one_tooltip_entry,
	_list_single_preview_box_no_scroll,
	NUMBER_OF_LIST_FLAGS
};

enum
{
	/* only the bit this file tests is named */
	_text_box_flashing_text_bit = 2
};

enum
{
	_text_justification_left,
	_text_justification_right,
	_text_justification_center,
	NUMBER_OF_TEXT_JUSTIFICATIONS
};

enum
{
	/* EVENT_MANAGER.C owns this enumeration and publishes none of it */
	_event_type_null,
	_event_type_left_stick,
	_event_type_right_stick,
	_event_type_button,
	NUMBER_OF_EVENT_TYPES
};

enum
{
	/* the button event types are the gamepad button indices; the enumeration
	runs 0..33 and only the types this file names are listed */
	_widget_event_b_button = _gamepad_analog_button_b,
	_widget_event_dpad_up = _gamepad_binary_button_dpad_up,
	_widget_event_dpad_down = _gamepad_binary_button_dpad_down,
	_widget_event_dpad_left = _gamepad_binary_button_dpad_left,
	_widget_event_dpad_right = _gamepad_binary_button_dpad_right,
	_widget_event_back_button = _gamepad_binary_button_back,
	_widget_event_left_stick_up = NUMBER_OF_GAMEPAD_BUTTONS,
	_widget_event_left_stick_down,
	_widget_event_left_stick_left,
	_widget_event_left_stick_right,
	_widget_event_right_stick_up,
	_widget_event_right_stick_down,
	_widget_event_right_stick_left,
	_widget_event_right_stick_right,
	_widget_event_created,
	_widget_event_deleted
};

enum
{
	/* a held dpad direction repeats no faster than this */
	DPAD_EVENT_REPEAT_MILLISECONDS = 250,
	NUMBER_OF_DPAD_DIRECTIONS =
		_widget_event_dpad_right - _widget_event_dpad_up + 1
};

enum
{
	/* deferred errors wait this long into a level before they are shown */
	DEFERRED_ERROR_DELAY_TICKS = 30
};

enum
{
	WIDGET_DELETED_PLAYER_CONTROL_INHIBIT_FLAGS = 0x0FFF
};

enum
{
	/* named for the errors each result raises; SAVED_GAME_FILES.H publishes no
	enumeration of its own */
	_file_system_check_result_none,
	_file_system_check_result_not_enough_free_space,
	_file_system_check_result_too_many_saved_games,
	NUMBER_OF_FILE_SYSTEM_CHECK_RESULTS
};

/* ---------- macros */

#define SIGN(n) ((n) >= 0 ? 1 : -1)

/* The public definition header intentionally exposes only the shared prefix;
this TU owns the complete January layout used below. */
#define ui_widget_definition_get(tag_index) \
	((struct ui_widget_definition *)tag_get(UI_WIDGET_DEFINITION_TAG, (tag_index)))

/* ---------- structures */

struct stack_memory_pool_block;

struct stack_memory_pool
{
	char const *name;
	byte *base_address;
	long size;
	long maximum_block_count;
	long next_block_index;
	long bytes_used;
	long maximum_bytes_used;
	unsigned long block_count;
	unsigned long maximum_block_count_used;
	long largest_block_size;
	boolean disable_compaction;
	byte unused29[3];
	struct stack_memory_pool_block *first_block;
	struct stack_memory_pool_block *last_block;
	struct stack_memory_pool_block *blocks[1];
};

struct stack_memory_pool_medium
{
	struct stack_memory_pool pool;
	struct stack_memory_pool_block *blocks[MAXIMUM_WIDGET_MEMORY_POOL_BLOCKS - 1];
};

typedef char verify_icon_hud_element_definition_size[
	sizeof(struct icon_hud_element_definition) == 0x10 ? 1 : -1];
typedef char verify_hud_globals_button_icons_offset[
	offsetof(struct hud_globals_definition, messaging.button_icons) == 0xC4 ? 1 : -1];
typedef char verify_interface_tag_references_definition_size[
	sizeof(struct game_globals_interface_tag_references) == 0x130 ? 1 : -1];
/* narrow views of the 'DeLa' widget definition tag and of the three block
elements this file walks; only the members this file reaches are named and
every other span is left explicitly unknown */

struct ui_widget_event_handler_reference
{
	long flags;
	short event_type;
	short function;
	struct tag_reference widget_tag;
	struct tag_reference sound_effect;
	char script[32];
};

struct ui_widget_child_reference
{
	struct tag_reference widget_tag;
	char name[32];
	long flags;
	short custom_controller_index;
	short vertical_offset;
	short horizontal_offset;
	byte unknown03A[0x50 - 0x3A];
};

struct ui_widget_conditional_reference
{
	struct tag_reference widget_tag;
	char name[32];
	long flags;
	short custom_controller_index;
	byte unknown036[0x50 - 0x36];
};

struct ui_widget_game_data_input_reference
{
	short function;
	byte unknown002[0x24 - 0x02];
};

struct ui_widget_search_and_replace_reference
{
	char search_string[32];
	short replace_function;
};

struct ui_widget_definition
{
	short type;
	short controller_index;
	char name[32];
	rectangle2d bounds;
	long flags;
	long milliseconds_to_auto_close;
	long auto_close_fade_time;
	struct tag_reference background_bitmap;
	struct tag_block game_data_inputs;
	struct tag_block event_handlers;
	struct tag_block search_and_replace_functions;
	byte unknown06C[0xEC - 0x6C];
	struct tag_reference text_label_string_list;
	struct tag_reference text_font;
	real_argb_color text_color;
	short justification;
	word text_box_flags;
	byte unknown120[0x12E - 0x120];
	short string_list_index;
	short horizontal_offset;
	short vertical_offset;
	byte unknown134[0x150 - 0x134];
	long list_flags;
	struct tag_reference list_header_bitmap;
	struct tag_reference list_footer_bitmap;
	rectangle2d list_header_bounds;
	rectangle2d list_footer_bounds;
	byte unknown184[0x1A4 - 0x184];
	struct tag_reference extended_description_widget;
	byte unknown1B4[0x2D4 - 0x1B4];
	struct tag_block conditional_widgets;
	byte unknown2E0[0x3E0 - 0x2E0];
	struct tag_block child_widgets;
};

typedef char verify_ui_widget_game_data_input_reference_size[
	sizeof(struct ui_widget_game_data_input_reference) == 0x24 ? 1 : -1];
typedef char verify_ui_widget_search_and_replace_reference_size[
	sizeof(struct ui_widget_search_and_replace_reference) == 0x22 ? 1 : -1];
typedef char verify_ui_widget_child_reference_size[
	sizeof(struct ui_widget_child_reference) == 0x50 ? 1 : -1];
typedef char verify_ui_widget_conditional_reference_size[
	sizeof(struct ui_widget_conditional_reference) == 0x50 ? 1 : -1];
typedef char verify_ui_widget_event_handler_reference_size[
	sizeof(struct ui_widget_event_handler_reference) == 0x48 ? 1 : -1];
typedef char verify_ui_widget_definition_bounds_offset[
	offsetof(struct ui_widget_definition, bounds) == 0x24 ? 1 : -1];
typedef char verify_ui_widget_definition_flags_offset[
	offsetof(struct ui_widget_definition, flags) == 0x2C ? 1 : -1];
typedef char verify_ui_widget_definition_game_data_inputs_offset[
	offsetof(struct ui_widget_definition, game_data_inputs) == 0x48 ? 1 : -1];
typedef char verify_ui_widget_definition_search_and_replace_offset[
	offsetof(struct ui_widget_definition, search_and_replace_functions) == 0x60 ? 1 : -1];
typedef char verify_ui_widget_definition_text_font_offset[
	offsetof(struct ui_widget_definition, text_font) == 0xFC ? 1 : -1];
typedef char verify_ui_widget_definition_text_color_offset[
	offsetof(struct ui_widget_definition, text_color) == 0x10C ? 1 : -1];
typedef char verify_ui_widget_definition_justification_offset[
	offsetof(struct ui_widget_definition, justification) == 0x11C ? 1 : -1];
typedef char verify_ui_widget_definition_text_box_flags_offset[
	offsetof(struct ui_widget_definition, text_box_flags) == 0x11E ? 1 : -1];
typedef char verify_ui_widget_definition_string_list_index_offset[
	offsetof(struct ui_widget_definition, string_list_index) == 0x12E ? 1 : -1];
typedef char verify_ui_widget_definition_horizontal_offset_offset[
	offsetof(struct ui_widget_definition, horizontal_offset) == 0x130 ? 1 : -1];
typedef char verify_ui_widget_definition_list_header_bitmap_offset[
	offsetof(struct ui_widget_definition, list_header_bitmap) == 0x154 ? 1 : -1];
typedef char verify_ui_widget_definition_list_header_bounds_offset[
	offsetof(struct ui_widget_definition, list_header_bounds) == 0x174 ? 1 : -1];
typedef char verify_ui_widget_definition_event_handlers_offset[
	offsetof(struct ui_widget_definition, event_handlers) == 0x54 ? 1 : -1];
typedef char verify_ui_widget_definition_background_bitmap_offset[
	offsetof(struct ui_widget_definition, background_bitmap) == 0x38 ? 1 : -1];
typedef char verify_ui_widget_definition_text_label_string_list_offset[
	offsetof(struct ui_widget_definition, text_label_string_list) == 0xEC ? 1 : -1];
typedef char verify_ui_widget_definition_list_flags_offset[
	offsetof(struct ui_widget_definition, list_flags) == 0x150 ? 1 : -1];
typedef char verify_ui_widget_definition_extended_description_offset[
	offsetof(struct ui_widget_definition, extended_description_widget) == 0x1A4 ? 1 : -1];
typedef char verify_ui_widget_definition_conditional_widgets_offset[
	offsetof(struct ui_widget_definition, conditional_widgets) == 0x2D4 ? 1 : -1];
typedef char verify_ui_widget_definition_child_widgets_offset[
	offsetof(struct ui_widget_definition, child_widgets) == 0x3E0 ? 1 : -1];
typedef char verify_ui_widget_definition_size[
	sizeof(struct ui_widget_definition) == 0x3EC ? 1 : -1];

struct ui_widget_deferred_error
{
	short error_code;
	short local_player_index;
	boolean modal;
	boolean pause_game_time;
};

struct ui_widget_deferred_cinematic_error
{
	short error_code;
	boolean modal;
	boolean pause_game_time;
};

struct widget_stack_data
{
	long previous_widget_tag;
	long focused_child_parent_widget_tag;
	short focused_child_index;
	short local_player_index;
};

struct widget_stack_node
{
	struct widget_stack_data data;
	struct widget_stack_node *next;
};

struct ui_widget_runtime_globals_prefix
{
	struct widget_instance *active_widgets[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	struct widget_stack_node *widget_stack[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	unsigned long current_system_milliseconds;
	long pause_disabled_ticks;
	short main_menu_deferred_error_code;
	short pause_game_time_count;
	real fade_to_black;
	struct ui_widget_deferred_error deferred_errors[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	short deferred_dashboard_error_code;
	boolean deferred_dashboard_optional;
	byte reserved004B;
	struct ui_widget_deferred_cinematic_error deferred_cinematic_errors[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	struct thread_reference *initialization_thread;
	short filesystem_check_result;
	boolean initialized;
	boolean dont_load_children_recursive;
	boolean debug_show_path;
	boolean processing_inhibited;
	boolean main_menu_music_active;
	boolean sound_paused;
};

struct ui_widget_bss_prefix
{
	wchar_t string_data[1024];
	struct ui_widget_runtime_globals_prefix widget_globals;
	boolean we_are_at_the_main_menu;
	byte unknown869[0x870 - 0x869];
	unsigned long dpad_event_times[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS][NUMBER_OF_DPAD_DIRECTIONS];
};

#ifndef HALO_64BIT
typedef char verify_ui_widget_fade_to_black_offset[
	offsetof(
		struct ui_widget_runtime_globals_prefix,
		fade_to_black) == 0x2C ? 1 : -1];
typedef char verify_ui_widget_pause_disabled_ticks_offset[
	offsetof(
		struct ui_widget_runtime_globals_prefix,
		pause_disabled_ticks) == 0x24 ? 1 : -1];
typedef char verify_ui_widget_main_menu_deferred_error_code_offset[
	offsetof(
		struct ui_widget_runtime_globals_prefix,
		main_menu_deferred_error_code) == 0x28 ? 1 : -1];
typedef char verify_ui_widget_deferred_dashboard_error_code_offset[
	offsetof(
		struct ui_widget_runtime_globals_prefix,
		deferred_dashboard_error_code) == 0x48 ? 1 : -1];
typedef char verify_ui_widget_deferred_dashboard_optional_offset[
	offsetof(
		struct ui_widget_runtime_globals_prefix,
		deferred_dashboard_optional) == 0x4A ? 1 : -1];
typedef char verify_ui_widget_initialization_thread_offset[
	offsetof(
		struct ui_widget_runtime_globals_prefix,
		initialization_thread) == 0x5C ? 1 : -1];
typedef char verify_ui_widget_initialized_offset[
	offsetof(
		struct ui_widget_runtime_globals_prefix,
		initialized) == 0x62 ? 1 : -1];
typedef char verify_ui_widget_debug_show_path_offset[
	offsetof(
		struct ui_widget_runtime_globals_prefix,
		debug_show_path) == 0x64 ? 1 : -1];
typedef char verify_ui_widget_processing_inhibited_offset[
	offsetof(
		struct ui_widget_runtime_globals_prefix,
		processing_inhibited) == 0x65 ? 1 : -1];
typedef char verify_ui_widget_main_menu_music_active_offset[
	offsetof(
		struct ui_widget_runtime_globals_prefix,
		main_menu_music_active) == 0x66 ? 1 : -1];
typedef char verify_ui_widget_runtime_globals_prefix_size[
	sizeof(struct ui_widget_runtime_globals_prefix) == 0x68 ? 1 : -1];
#endif
typedef char verify_ui_widget_globals_offset[
	offsetof(
		struct ui_widget_bss_prefix,
		widget_globals) == 0x800 ? 1 : -1];
#ifndef HALO_64BIT
typedef char verify_ui_widget_main_menu_active_offset[
	offsetof(
		struct ui_widget_bss_prefix,
		we_are_at_the_main_menu) == 0x868 ? 1 : -1];
typedef char verify_ui_widget_dpad_event_times_offset[
	offsetof(
		struct ui_widget_bss_prefix,
		dpad_event_times) == 0x870 ? 1 : -1];

struct widget_animation_data
{
	short current_frame_index;
	short first_frame_index;
	short last_frame_index;
	short number_of_sprite_frames;
};

struct widget_instance
{
	long definition_tag_index;
	char const *name;
	short local_player_index;
	short horizontal_offset;
	short vertical_offset;
	short type;
	boolean visible;
	boolean render_regardless_of_controller_index;
	boolean disabled;
	boolean pause_game_time;
	boolean delete_recursion_lock;
	boolean widget_is_error_dialog;
	boolean close_if_local_player_controller_present;
	byte pad17;
	long creation_time;
	unsigned long milliseconds_to_auto_close;
	unsigned long auto_close_fade_time;
	real alpha_modifier;
	struct widget_instance *previous;
	struct widget_instance *next;
	struct widget_instance *parent;
	struct widget_instance *child;
	struct widget_instance *focused_child;
	union
	{
		struct
		{
			wchar_t *text;
			short string_list_index;
		} text_box;
		struct
		{
			short selected_index;
			/* counted back toward zero one step per rendered frame; the two
			tab functions start it at +15 and -15 and the column list renderer
			clears it */
			short last_list_tab_direction;
			void *list_items;
			word number_of_items;
			struct widget_instance *extended_description;
			wchar_t *item_text;
		} list;
	} parameters;
	struct widget_animation_data animation;
};

typedef char verify_widget_instance_size[
	sizeof(struct widget_instance) == 0x58 ? 1 : -1];
typedef char verify_widget_instance_animation_offset[
	offsetof(struct widget_instance, animation) == 0x50 ? 1 : -1];

typedef char verify_widget_instance_creation_time_offset[
	offsetof(struct widget_instance, creation_time) == 0x18 ? 1 : -1];
typedef char verify_widget_instance_alpha_modifier_offset[
	offsetof(struct widget_instance, alpha_modifier) == 0x24 ? 1 : -1];
typedef char verify_widget_instance_next_offset[
	offsetof(struct widget_instance, next) == 0x2C ? 1 : -1];
typedef char verify_widget_instance_focused_child_offset[
	offsetof(struct widget_instance, focused_child) == 0x38 ? 1 : -1];
typedef char verify_widget_instance_text_box_string_list_index_offset[
	offsetof(struct widget_instance, parameters.text_box.string_list_index) == 0x40 ? 1 : -1];

#endif
/* ---------- prototypes */

static boolean transition_to_game_in_progress(
	void);
static __inline real compute_offset_coordinate(
	long time,
	real delta_per_second);
static short get_icon_type(
	wchar_t const *string);
static void render_state_text(
	rectangle2d *bounds,
	rectangle2d *cursor_bounds,
	wchar_t const *text);
static void render_state_bitmap(
	rectangle2d *bounds,
	rectangle2d *cursor_bounds,
	pixel32 color,
	struct icon_hud_element_definition *icon);
static boolean should_flip_sticks_for_local_player(
	short local_player_index);
static unsigned long __stdcall filesystem_initialization_thread_proc(
	void *input);
static void perform_filesystem_initialization(
	void);
static void ui_widget_delete_children_recursive(
	struct widget_instance *widget);
#ifndef HALO_XBOX_CONSOLE
static void ui_mouse_forget_widget(
	struct widget_instance *widget);
static void ui_mouse_forget_all(
	void);
#endif
static struct widget_instance *ui_widget_launch_widget(
	struct widget_instance *widget,
	long new_widget_tag_index);
static __inline boolean widget_instance_can_handle_events(
	struct widget_instance *widget);
static struct widget_instance *widget_instance_find_by_tag_index_recursive(
	struct widget_instance *widget,
	long tag_index);
static void widget_instance_give_focus_directly(
	struct widget_instance *widget,
	struct widget_instance *new_focus);
static void widget_instance_give_focus_by_tag(
	struct widget_instance *widget,
	long tag_index,
	short local_player_index);

static __inline struct widget_instance *widget_instance_get_tail_child_widget(
	struct widget_instance *widget);
static void ui_widget_add_child(
	struct widget_instance *parent,
	struct widget_instance *child);
static void push_widget(
	struct widget_stack_node **top,
	struct widget_stack_data *data);
static boolean widget_instance_can_receive_events(
	struct widget_instance *widget);
static void widget_instance_set_focused_child_by_index(
	long tag_index,
	struct widget_instance *widget,
	short child_index);
static void widget_instance_go_back_to_previous(
	struct widget_instance *widget);
static __inline struct widget_instance *widget_instance_find_by_tag_index(
	long tag_index);
static void widget_instance_reload_recursive(
	struct widget_instance *widget);
static void ui_widget_reload_by_tag(
	long tag_index);
static void event_handler_dispatch(
	struct widget_instance *widget,
	struct ui_widget_definition *definition,
	struct event_record *event,
	struct ui_widget_event_handler_reference *handler,
	boolean *calling_widget_deleted);
static boolean ui_widget_load_children_recursive(
	struct widget_instance *widget,
	struct ui_widget_definition *definition);
/* port: whether the tag is one of the menus' (port/linux/game/menu_tags.c) */
boolean pc_menu_tag(
	long tag_index);
#ifdef HALO_GUIDE
/* port: a screen of the menus' an Xbox screen's handler opens, which the
Chupathingy menus can draw on the overlay (System Link's DIRECT IP) */
static boolean ui_widget_port_opens_menus_screen(
	long widget_tag)
{
#ifdef HALO_GAME_BROWSER
	return widget_tag != NONE && widget_tag == pc_menus_direct_ip_screen();
#else
	(void)widget_tag;
	return FALSE;
#endif
}
#endif
/* port: where in its widget, and how large, the menus draw a frame of
ui.map's that they scale (port/linux/game/menu_tags.c) */
boolean pc_menu_frame_placement(
	struct bitmap_data const *bitmap,
	short *x,
	short *y,
	short *width,
	short *height,
	short *texel_y);
/* port: a picture of a controller's button in the menus' prompts drawn
as the keyboard's key cap instead, while the keyboard or mouse was used
last (port/linux/game/menu_tags.c): TRUE when it was */
boolean pc_menu_button_key_cap(
	long bitmap_tag_index,
	short x0,
	short y0,
	short x1,
	short y1,
	float alpha);
#ifdef HALO_GAME_BROWSER
/* port: the keyboard's key in a menu text's prompt ("[Enter]") drawn as a
key cap at x on the line from y0 to y1 (port/linux/game/menu_tags.c): its
width, or 0 when none is drawn (it is written as text then) */
short pc_menu_text_key_cap(
	wchar_t const *key_text,
	short x,
	short y0,
	short y1,
	float alpha);
#endif
#ifndef HALO_XBOX_CONSOLE
/* port: the left edge of the key cap pc_menu_button_key_cap draws in
these bounds, or x0 when it draws none (the original Xbox draws its own
pictures, and has no key caps to make room for) */
short pc_menu_button_key_cap_left(
	long bitmap_tag_index,
	short x0,
	short y0,
	short x1,
	short y1);
/* port: whether that key cap is the smaller one, a panel's prompt's (the
pause menu's, a question's) */
boolean pc_menu_button_key_cap_small(
	long bitmap_tag_index);
#endif
/* port: the row of the bitmap draw_bitmap_in_rect starts from (a frame the
menus place, pc_menu_frame_placement; a piece of the name entry's
picture, virtual_keyboard.c): 0 but while one is drawn */
short draw_bitmap_texel_y = 0;
/* ... and the column (the name entry's picture's sides on a wide screen,
and its pieces: virtual_keyboard.c) */
short draw_bitmap_texel_x = 0;
static void widget_instance_initialize(
	struct widget_instance *widget,
	struct widget_instance *parent,
	struct ui_widget_definition *definition,
	long tag_index,
	short local_player_index,
	short widget_stack);
static __inline real widget_instance_get_cumulative_alpha_modifier(
	struct widget_instance *widget);
static boolean widget_instance_text_box_is_focused(
	struct widget_instance *widget);
static boolean string_has_icons_to_draw(
	wchar_t *string);
static long search_and_replace(
	wchar_t *search,
	wchar_t *replace,
	wchar_t **string);
static void widget_instance_render_text_box(
	struct widget_instance *widget,
	struct ui_widget_definition *definition,
	rectangle2d *clip_rect,
	point2d offset,
	boolean focus);
static void widget_instance_render_spinner_list(
	struct widget_instance *widget,
	struct ui_widget_definition *definition,
	rectangle2d *clip_rect,
	point2d offset,
	boolean focus);
static void widget_instance_render_column_list(
	struct widget_instance *widget,
	struct ui_widget_definition *definition,
	rectangle2d *clip_rect,
	point2d offset,
	boolean focus);
static void widget_instance_render_recursive(
	struct widget_instance *widget,
	rectangle2d *clip_rect,
	point2d offset,
	boolean focus,
	boolean use_nifty_plasma_fx);
static __inline void widget_instance_update_animation_parameters(
	struct widget_instance *widget);
static __inline void spinner_list_update(
	struct widget_instance *widget);
static void column_list_update(
	struct widget_instance *widget,
	struct ui_widget_definition *definition);
static void widget_instance_tab_to_next_valid_widget(
	struct widget_instance *widget);
static void widget_instance_tab_to_previous_valid_widget(
	struct widget_instance *widget);
static void widget_instance_process_one_event_recursive(
	struct widget_instance *widget,
	struct ui_widget_definition *definition,
	struct event_record *event,
	boolean *return_widget_deleted);
static boolean ui_check_for_pause_game(
	void);
static long spinner_string_list_extra_count(
	long string_list_index);
static short spinner_string_list_extra_wider(
	long string_list_index);
static wchar_t *spinner_string_list_get_string(
	long string_list_index,
	short string_index);

/* ---------- globals */

/* port: text boxes' string list indices from here are the descriptions of
spinners' extra items (spinner_extras' descriptions), above the Custom
Edition maps' display indices (custom_edition_maps.c keeps them below 0x7000) */
#define SPINNER_EXTRA_DESCRIPTION_BASE 0x7000
/* ... and the pixels the kills to win spinner is wider (for three digits) */
#define SPINNER_EXTRA_WIDTH 12

/* port: the strings a spinner's string list has past the tag's own, as more
items: the higher kills to win of the Slayer game type editor
(ui_widget_event_handler_functions.c saves and loads them) */
static wchar_t const *const kills_to_win_extra_strings[] =
{
	L"75", L"100", L"150", L"200", L"250", L"500",
};

/* ... their descriptions, as a text box's string list index of
SPINNER_EXTRA_DESCRIPTION_BASE and up (ui_widget_spinner_extra_description) */
static wchar_t const *const kills_to_win_extra_descriptions[] =
{
	L"Seventy-five kills to win. Settle in for a long\r\nfight.",
	L"A hundred kills to win. Made for big games.",
	L"A hundred and fifty kills to win. Only a crowded\r\nserver gets there.",
	L"Two hundred kills to win. Bring friends. Lots of\r\nthem.",
	L"Two hundred and fifty kills to win.",
	L"Five hundred kills to win. You'll be here a while.",
};

#ifdef HALO_CONSOLE_NO_CONTROLS
/* port: a build without the Controls screen (port/linux/game/
controls_screen.c) offers Bumper Jumper in the profile's own Button
Layout, after the Xbox's five (player_ui.c sets it; the profile keeps it
as _button_preset_bumper_jumper, the sixth). The controller picture has
no frame for it, so the plain gamepad of the profile settings' list is
drawn in its place while the item is chosen (warthog-xbox #108) */
static wchar_t const *const button_config_extra_strings[] =
{
	L"BUMPER JUMPER",
};

static wchar_t const *const button_config_extra_descriptions[] =
{
	L"Jump with the white button, melee with the\r\nblack, as Bumper Jumper in the Master Chief\r\nCollection.",
};
#endif

/* port: what the list's picture shows for a spinner's extra items */
enum
{
	_spinner_extra_unpictured,
	/* a frame of the picture's own */
	_spinner_extra_pictured,
	/* the plain gamepad (ui_widget_plain_gamepad) */
	_spinner_extra_plain_gamepad,
};

/* port: the spinners' string lists with extra items, by tag name: their
strings, their descriptions, how much wider the spinner draws (to the
left), and what the list's picture shows for them */
static struct
{
	char const *tag_name;
	wchar_t const *const *strings;
	wchar_t const *const *descriptions;
	short count;
	short wider;
	short picture;
} const spinner_extras[] =
{
	{
		"ui\\shell\\main_menu\\settings_select\\multiplayer_setup\\playlist_edit\\slayer_edit\\var_kills_to_win",
		kills_to_win_extra_strings, kills_to_win_extra_descriptions, NUMBEROF(kills_to_win_extra_strings),
		SPINNER_EXTRA_WIDTH, _spinner_extra_pictured,
	},
#ifdef HALO_CONSOLE_NO_CONTROLS
	{
		"ui\\shell\\main_menu\\settings_select\\player_setup\\player_profile_edit\\controller_edit\\var_button_config",
		button_config_extra_strings, button_config_extra_descriptions, NUMBEROF(button_config_extra_strings),
		0, _spinner_extra_plain_gamepad,
	},
#endif
};

/* the extra descriptions' text box indices: SPINNER_EXTRA_DESCRIPTION_BASE,
then each list's in turn, SPINNER_EXTRA_DESCRIPTIONS_EACH apart */
#define SPINNER_EXTRA_DESCRIPTIONS_EACH 0x20

/* port: an error message of the port's own text (display_error_text_deferred):
the text waiting for its dialog, then the dialog's text box showing it */
static wchar_t const *ui_widget_port_error_pending_text = NULL;
static wchar_t const *ui_widget_port_error_text = NULL;
static struct widget_instance *ui_widget_port_error_text_box = NULL;
/* port: a text box shown in the port's words for now in place of its string
list's (a settings list's help line: port/linux/game/menu_functions.c,
ui_widget_port_text_override_set) */
static wchar_t const *ui_widget_port_override_text = NULL;
static struct widget_instance *ui_widget_port_override_box = NULL;

void ui_widget_port_text_override_set(struct widget_instance *box, wchar_t const *text)
{
	ui_widget_port_override_box = text ? box : NULL;
	ui_widget_port_override_text = box ? text : NULL;
}

void ui_widget_port_text_override_clear(struct widget_instance *box)
{
	if (box && box == ui_widget_port_override_box)
		ui_widget_port_text_override_set(NULL, NULL);
}

static struct ui_widget_bss_prefix ui_widget_globals_storage;

#define string_data ui_widget_globals_storage.string_data
#define widget_globals ui_widget_globals_storage.widget_globals
#define we_are_at_the_main_menu ui_widget_globals_storage.we_are_at_the_main_menu
#define dpad_event_times ui_widget_globals_storage.dpad_event_times
real_argb_color ui_plasma_effect_color;
short local_player_index_for_draw_string_and_hack_in_icons;
/* port: draw_string_and_hack_in_icons draws a widget's text (the menus'
keys for the buttons, not the game's: input_abstraction_port_icon_key) */
static boolean draw_string_icons_for_menus = FALSE;
/* port: and the keyboard's keys in them drawn as key caps (a menu text
box's text: widget_instance_render_text_box) */
static boolean draw_string_key_caps = FALSE;
#ifdef HALO_GAME_BROWSER
/* port: draw_string_and_hack_in_icons draws nothing, but adds up how much
wider its key caps make the text than the controller's buttons in their
place would (widget_instance_render_text_box centers a prompt by it) */
static boolean draw_string_measuring = FALSE;
static short draw_string_key_caps_wider = 0;
#endif
short draw_string_and_hack_in_icons_end_x = 0;
#ifndef HALO_XBOX_CONSOLE
/* port: the text box being drawn whose own gap holds a key cap, and how much
wider than the picture it stands for the cap is
(ui_widget_port_key_cap_shift, widget_instance_render_text_box) */
static struct widget_instance *ui_widget_port_key_cap_gap_widget = NULL;
static short ui_widget_port_key_cap_gap = 0;
#endif

/* port: draw_string_and_hack_in_icons draws the menus' keys for the buttons
from here on (the carnage report's prompt, which takes the buttons as the
menus do), or the game's again */
void draw_string_and_hack_in_icons_for_menus(
	boolean menus)
{
	draw_string_icons_for_menus = menus;
}

/* January defines this and never references it, as we do not */
real const _one_over_255 = 1.0f / 255.0f;
real const SECONDS_PER_MILLISECOND = 0.001f;

static struct stack_memory_pool_medium __medium_widget_memory_pool =
{
	{
		"widget_memory_pool",
		NULL,
		0,
		MAXIMUM_WIDGET_MEMORY_POOL_BLOCKS
	}
};

struct stack_memory_pool *widget_memory_pool = &__medium_widget_memory_pool.pool;

static boolean main_screen_shell_first_load = TRUE;

short dashboard_abort_error = NONE;

static char const *scenario_paths[10] =
{
	"levels\\a10\\a10",
	"levels\\a30\\a30",
	"levels\\a50\\a50",
	"levels\\b30\\b30",
	"levels\\b40\\b40",
	"levels\\c10\\c10",
	"levels\\c20\\c20",
	"levels\\c40\\c40",
	"levels\\d20\\d20",
	"levels\\d40\\d40"
};

/* port: a menu icon's sprite narrower than this many pixels is a placeholder
(the small icons' Start and Back: render_state_bitmap); the HUD's icon is
drawn at this scale when the two sheets' A buttons can't be compared */
#define PLACEHOLDER_ICON_WIDTH 8.0f
#define PLACEHOLDER_ICON_SCALE 0.69f

static boolean icon_is_special[NUM_ICONS] =
{
	FALSE,	/* a-button */
	FALSE,	/* b-button */
	FALSE,	/* x-button */
	FALSE,	/* y-button */
	FALSE,	/* black-button */
	FALSE,	/* white-button */
	TRUE,	/* left-trigger */
	TRUE,	/* right-trigger */
	FALSE,	/* dpad-up */
	FALSE,	/* dpad-down */
	FALSE,	/* dpad-left */
	FALSE,	/* dpad-right */
	FALSE,	/* start-button */
	FALSE,	/* back-button */
	TRUE,	/* left-thumb */
	TRUE,	/* right-thumb */
	TRUE,	/* left-stick */
	TRUE	/* right-stick */
};

static wchar_t const *icon_names[NUMBER_OF_ICON_TYPES] =
{
	L"a-button",
	L"b-button",
	L"x-button",
	L"y-button",
	L"black-button",
	L"white-button",
	L"left-trigger",
	L"right-trigger",
	L"dpad-up",
	L"dpad-down",
	L"dpad-left",
	L"dpad-right",
	L"start-button",
	L"back-button",
	L"left-thumb",
	L"right-thumb",
	L"left-stick",
	L"right-stick",
	L"action",
	L"throw-grenade",
	L"primary-trigger",
	L"integrated-light",
	L"jump",
	L"use-equipment",
	L"rotate-weapons",
	L"rotate-grenades",
	L"crouch",
	L"zoom",
	L"accept",
	L"back",
	L"move",
	L"look",
	L"custom-1",
	L"custom-2",
	L"custom-3",
	L"custom-4",
	L"custom-5",
	L"custom-6",
	L"custom-7",
	L"custom-8"
};

/* indexed by icon type - _icon_action.  The first ten entries are game control
indices for game_input_preferences.game_control_to_xbox_buttons (that enumeration
is private to INPUT_ABSTRACTION.C); the last four are icon types used directly
when the icon does not depend on the local player's control preferences. */
static char button_mappings[_icon_custom_1 - _icon_action] =
{
	2,		/* action -> action */
	6,		/* throw-grenade -> grenade */
	7,		/* primary-trigger -> primary trigger */
	5,		/* integrated-light -> flashlight */
	0,		/* jump -> jump */
	4,		/* use-equipment -> melee */
	3,		/* rotate-weapons -> switch weapons */
	1,		/* rotate-grenades -> switch grenades */
	11,		/* zoom -> zoom (port: zoom before crouch, as retail's tags and table) */
	10,		/* crouch -> crouch */
	_icon_a_button,		/* accept */
	_icon_b_button,		/* back */
	_icon_left_stick,	/* move */
	_icon_right_stick	/* look */
};

static real global_ui_white_red = 0.8f;
static real global_ui_white_green = 0.8f;
static real global_ui_white_blue = 0.8f;


/* ---------- public code */

void set_ui_plasma_effect_color(
	real alpha,
	real red,
	real green,
	real blue)
{
	ui_plasma_effect_color.alpha = alpha;
	ui_plasma_effect_color.red = red;
	ui_plasma_effect_color.green = green;
	ui_plasma_effect_color.blue = blue;

	return;
}

boolean event_controller_index_compatible_with_widget(
	struct event_record const *event,
	struct widget_instance const *widget)
{
	short widget_controller_index;

	widget_controller_index = widget->local_player_index;
	return widget_controller_index == NONE ||
		widget_controller_index == event->controller_index;
}

void ui_widgets_safe_to_load(
	boolean safe)
{
	return;
}

void ui_widgets_inhibit_processing(
	boolean inhibit)
{
	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		1174,
		widget_globals.initialized);
	widget_globals.processing_inhibited = inhibit;

	return;
}

static __inline real compute_offset_coordinate(
	long time,
	real delta_per_second)
{
	real scaled_delta = delta_per_second * 0.001f;

	return (real)fmod(
		scaled_delta * time,
		1.0);
}

void draw_bitmap_in_rect(
	struct bitmap_data *bitmap,
	rectangle2d *rect,
	rectangle2d *bitmap_rect,
	rectangle2d *clip_rect,
	pixel32 argb,
	struct rasterizer_dynamic_screen_geometry_parameters *multitexture_params,
	boolean no_plasma)
{
	if (bitmap && rect)
	{
		real_argb_color plasma_fade = ui_plasma_effect_color;
		real_rgb_color map_tint = { 0.9f, 0.9f, 0.9f };
		real map_fade = 0.9f;
		rectangle2d temp;
		real_point2d points[NUMBER_OF_POINTS_PER_RECTANGLE];
		struct dynamic_screen_vertex vertices[NUMBER_OF_POINTS_PER_RECTANGLE];
		struct rasterizer_dynamic_screen_geometry_parameters parameters;
		real bitmap_width;
		real bitmap_height;
		real texture_width;
		real texture_height;
		real_point2d map0_offset;
		real_point2d map1_offset;
		short rectangle_x0;
		short rectangle_y0;
		short rectangle_width;
		short rectangle_height;
		short source_width;
		short source_height;
		short vertex_index;

		if (!bitmap_rect)
		{
			temp.x0 = 0;
			temp.y0 = 0;
			temp.x1 = bitmap->width;
			temp.y1 = bitmap->height;
			bitmap_rect = &temp;
		}

		rectangle_width = rect->x1 - rect->x0;
		rectangle_height = rect->y1 - rect->y0;
		rectangle_x0 = rect->x0;
		rectangle_y0 = rect->y0;
		source_width = bitmap_rect->x1 - bitmap_rect->x0;
		source_height = bitmap_rect->y1 - bitmap_rect->y0;
		points[0].x = (real)rectangle_x0;
		points[0].y = (real)rectangle_y0;
		points[1].x = (real)(rectangle_x0 + rectangle_width);
		points[1].y = (real)rectangle_y0;
		points[2].x = (real)(rectangle_x0 + rectangle_width);
		points[2].y = (real)(rectangle_y0 + rectangle_height);
		points[3].x = (real)rectangle_x0;
		points[3].y = (real)(rectangle_y0 + rectangle_height);

#if !defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_ANAMORPHIC_SCREEN)
		/* port: a Halo PC map's menus (Custom Edition's, HaloMD's,
		OpenSauce's) on a screen wider than 640: a bitmap that covers the
		whole 640x480 is stretched to the screen's edges, as Chimera's
		widescreen fix draws it for Custom Edition's players (a menu's
		background, tint or fade), and the rest stays in the centered 640
		columns. The menus are drawn shifted right by half the extra width
		(halo_screen_ui_offset), so the bitmap reaches out that far each way.
		On an OpenSauce map, as OpenSauce's own widescreen scaling decides
		it: only a bitmap 640 wide or 480 tall is the screen's; any other
		stays in the centered columns, cut to its clip (SPV3's loadout
		heading, a 1640x1480 box cut to the screen) */
		{
			long extra = halo_screen_width() - 640;

			if (extra > 0 && CACHE_FILE_TAGS_ARE_CE() &&
				rect->x0 <= 1 && rect->x1 >= 639 && rect->y0 <= 1 && rect->y1 >= 479 &&
				(!clip_rect || (clip_rect->x0 <= 1 && clip_rect->x1 >= 639))
#ifdef HALO_CUSTOM_EDITION
				&& (!opensauce_map_active() || rectangle_width == 640 || rectangle_height == 480)
#endif
				)
			{
				points[0].x = points[3].x = (real)(rectangle_x0 - extra / 2);
				points[1].x = points[2].x = (real)(rectangle_x0 + rectangle_width + (extra - extra / 2));
				clip_rect = NULL;
			}
		}
#endif
		if (clip_rect)
		{
			if (clip_rect->x0 > rect->x0)
			{
				points[0].x = points[3].x = (real)clip_rect->x0;
			}
			if (clip_rect->x1 < rect->x1)
			{
				points[1].x = points[2].x = (real)clip_rect->x1;
			}
			if (clip_rect->y0 > rect->y0)
			{
				points[0].y = points[1].y = (real)clip_rect->y0;
			}
			if (clip_rect->y1 < rect->y1)
			{
				points[2].y = points[3].y = (real)clip_rect->y1;
			}
		}

		bitmap_width = MAX(1.0f, (real)bitmap->width);
		texture_width = MIN(
			(real)source_width / bitmap_width,
			1.0f);
		bitmap_height = MAX(1.0f, (real)bitmap->height);
		texture_height = MIN(
			(real)source_height / bitmap_height,
			1.0f);

		for (vertex_index = 0;
			vertex_index < NUMBER_OF_POINTS_PER_RECTANGLE;
			vertex_index++)
		{
			vertices[vertex_index].color = argb;
			vertices[vertex_index].texture_coordinates.x = draw_bitmap_texel_x / bitmap_width +
				((vertex_index % 3) ? texture_width : 0.0f);
			/* port: from the row the menus place it from (draw_bitmap_texel_y) */
			vertices[vertex_index].texture_coordinates.y = draw_bitmap_texel_y / bitmap_height +
				((vertex_index > 1) ? texture_height : 0.0f);
			vertices[vertex_index].position = points[vertex_index];
		}

		csmemset(&parameters, 0, sizeof(parameters));
		if (no_plasma)
		{
			parameters.map_texture_scale[0].j = 1.0f;
			parameters.map_texture_scale[0].i = 1.0f;
			parameters.map_scale[0].j = 1.0f;
			parameters.map_scale[0].i = 1.0f;
			parameters.map[0] = bitmap;
		}
		else
		{
			struct bitmap_data *plasma_bitmap = TAG_BLOCK_GET_ELEMENT(
				&bitmap_group_get(
					interface_get_tag_index(_interface_bitmap_iface_map3))->bitmaps,
				0,
				struct bitmap_data);
			long time = system_milliseconds();

			map0_offset.x =
				compute_offset_coordinate(time, 0.03215434f) * 311.0f;
			map0_offset.y =
				compute_offset_coordinate(time, 0.026795285f) * 311.0f;
			map1_offset.x =
				-compute_offset_coordinate(time, 0.035536603f);
			map1_offset.x *= 201.0f;
			map1_offset.y =
				-compute_offset_coordinate(time, 0.031094525f);
			map1_offset.y *= 201.0f;

			parameters.map[0] = plasma_bitmap;
			parameters.map0_to_1_blend_function = 5;
			parameters.map_scale[0].i = 1.0f;
			parameters.map_scale[0].j = 1.0f;
			parameters.map_wrapped[0] = TRUE;
			parameters.map_anchor_screen[0] = TRUE;
			parameters.map_texture_scale[0].i = 1.0f / 311.0f;
			parameters.map_texture_scale[0].j = 1.0f / 311.0f;
			parameters.map_tint[0] = &map_tint;
			parameters.map_fade[0] = &map_fade;
			parameters.map_offset[0] = &map0_offset;
			parameters.map[1] = plasma_bitmap;
			parameters.map1_to_2_blend_function = 0;
			parameters.map_scale[1].i = 1.0f;
			parameters.map_scale[1].j = 1.0f;
			parameters.map_wrapped[1] = TRUE;
			parameters.map_anchor_screen[1] = TRUE;
			parameters.map_texture_scale[1].i = 1.0f / 201.0f;
			parameters.map_texture_scale[1].j = 1.0f / 201.0f;
			parameters.map_tint[1] = &map_tint;
			parameters.map_fade[1] = &map_fade;
			parameters.map_offset[1] = &map1_offset;
			parameters.plasma_fade = plasma_fade;
			parameters.map_fade[2] = NULL;
			parameters.map_texture_scale[2].j = 1.0f;
			parameters.map_texture_scale[2].i = 1.0f;
			parameters.map_scale[2].j = 1.0f;
			parameters.map_scale[2].i = 1.0f;
			parameters.map[2] = bitmap;
			parameters.doing_plasma_effect = TRUE;
		}

		parameters.meter_parameters = NULL;
		parameters.point_sampled = FALSE;
		parameters.framebuffer_blend_function = 0;
		rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
	}

	return;
}

void ui_widgets_set_fade_value(
	real value)
{
	widget_globals.fade_to_black = value;

	return;
}

void ui_widget_debug_show_path(
	boolean show)
{
	widget_globals.debug_show_path = show;

	return;
}

int widget_instance_count_children(
	struct widget_instance *widget)
{
	int count;
	struct widget_instance *child;

	count = 0;
	if (widget)
	{
		for (child = widget->child; child; child = child->next)
			count++;
	}
	return count;
}

struct widget_instance *widget_instance_get_nth_child(
	struct widget_instance *widget,
	int n)
{
	int i;
	struct widget_instance *result;

	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		1050,
		widget);
	result = widget->child;
	for (i = 0; i < n && result; i++)
		result = result->next;

	return result;
}

void widget_instance_set_visibility_recursive(
	struct widget_instance *widget,
	boolean visible)
{
	struct widget_instance *child;

	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		1859,
		widget);
	widget->visible = visible;
	for (child = widget->child; child; child = child->next)
		widget_instance_set_visibility_recursive(child, visible);

	return;
}

void *ui_widget_realloc(
	void *pointer,
	word size,
	char const *file,
	unsigned long line)
{
	return pool_resize_pointer(
		widget_memory_pool,
		pointer,
		size,
		file,
		line);
}

#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
/* port: the Xbox menus' Select Map (a search alone, as close to the
console's screen as one fits): Y opens the on-screen keyboard, whose words
narrow the cards to the maps that match (ui_map_list_view_set: name, and an
MCC map's ModInfo.json and CampaignInfo.json); B with a search clears it
first. Its Show and Sort are the list's own: all of them, in its order.
On the Guide's builds the cards are one map set's (ui_map_list_set_view:
the Xbox's, Custom Edition's, each pack's...), the set of the map used last
when it opens, LB and RB the set before and after it (a search looks through
them all, and either clears it); the Chupathingy menus draw the list on the
overlay (menu_map_select.c), and the Xbox's menus the set's name and the
prompts over the cards */
#define XBOX_MAP_SELECT_LIST "ui\\shell\\main_menu\\multiplayer_type_select\\mp_map_select\\mp_map_select_list"
#define XBOX_MAP_SEARCH_LENGTH 32

static struct
{
	char search[XBOX_MAP_SEARCH_LENGTH];
	wchar_t keyboard_text[XBOX_MAP_SEARCH_LENGTH];
	boolean keyboard;
	unsigned long serial;
#ifdef HALO_GUIDE
	/* (the list just opened: on the set of its map chosen; a set just
	stepped to: on its first map) */
	boolean choose_set;
	boolean first_row;
#endif
} xbox_map_search;

static boolean xbox_map_select_list(struct widget_instance *widget)
{
	return widget && widget->definition_tag_index != NONE && !pc_menu_tag(widget->definition_tag_index) &&
		!strcmp(tag_get_name(widget->definition_tag_index), XBOX_MAP_SELECT_LIST);
}

/* the list, or a widget it is in (its screen, which takes a button before
the list does: a B the screen has no handler for goes back before the list
sees it) */
static boolean xbox_map_select_list_within(struct widget_instance *widget)
{
	struct widget_instance *child;

	if (xbox_map_select_list(widget))
		return TRUE;
	for (child = widget ? widget->child : NULL; child; child = child->next)
	{
		if (xbox_map_select_list_within(child))
			return TRUE;
	}
	return FALSE;
}

/* the list opened: all its maps again (another chooser's view let go of) */
void ui_widget_port_xbox_map_search_reset(void)
{
	xbox_map_search.search[0] = 0;
	xbox_map_search.keyboard = FALSE;
#ifdef HALO_GUIDE
	/* (all the maps while the list finds the one used last, then its set) */
	xbox_map_search.choose_set = TRUE;
	xbox_map_search.first_row = FALSE;
	ui_map_list_set_view(NONE);
#endif
#ifndef HALO_CONSOLE_NO_DEBUG_TOOLS
	/* (debug.menu_open's "#search=<words>": a search to start with, for
	screenshots) */
	{
		extern char const *config_string(char const *name);
		char const *debug = strstr(config_string("debug.menu_open"), "#search=");

		if (debug)
		{
			snprintf(xbox_map_search.search, sizeof(xbox_map_search.search), "%s", debug + 8);
			xbox_map_search.search[strcspn(xbox_map_search.search, "#")] = 0;
		}
	}
#endif
	ui_map_list_view_set(_ui_map_list_source_all, _ui_map_list_sort_default, xbox_map_search.search);
}

#ifdef HALO_GUIDE
#ifdef HALO_GAME_BROWSER
/* port/linux/game/menu_functions.c */
boolean pc_menus_host_cooperative_shown(void);
#endif

/* the sets the list offers, in LB and RB's order: the map sets, then the
campaign's levels when a co-op host may pick one; none in ONLINE CO-OP's
list (its levels alone) */
short ui_widget_port_map_select_sets(short *sets, short maximum)
{
	short count = 0, set;

	if (ui_map_list_coop_only_shown() || mcc_maps_first_item()[0])
		return 0;
	for (set = 0; set < ui_map_list_set_count() && count < maximum; set++)
		sets[count++] = set;
#ifdef HALO_GAME_BROWSER
	if (pc_menus_host_cooperative_shown() && count < maximum)
		sets[count++] = UI_MAP_LIST_SET_CAMPAIGN;
#endif
	return count;
}

/* the cards one set's (a search cleared), on its first map */
boolean ui_widget_port_map_select_set_choose(short set)
{
	short sets[32], count = ui_widget_port_map_select_sets(sets, (short)NUMBEROF(sets)), index;

	for (index = 0; index < count && sets[index] != set; index++)
		;
	if (index == count || (set == ui_map_list_set_viewed() && !xbox_map_search.search[0]))
		return FALSE;
	xbox_map_search.search[0] = 0;
	ui_map_list_view_set(_ui_map_list_source_all, _ui_map_list_sort_default, NULL);
	ui_map_list_set_view(set);
	xbox_map_search.first_row = TRUE;
	return TRUE;
}

/* LB (direction -1) and RB (1): the set before or after the one shown,
around (with a search, the one after the set it looked past) */
static void xbox_map_set_step(short direction)
{
	short sets[32], count = ui_widget_port_map_select_sets(sets, (short)NUMBEROF(sets)), index;
	short viewed = ui_map_list_set_viewed();

	for (index = 0; index < count && sets[index] != viewed; index++)
		;
	if (!count || (count == 1 && index == 0 && !xbox_map_search.search[0]))
	{
		ui_play_audio_feedback_sound(_ui_audio_feedback_flag_failure);
		return;
	}
	if (index == count)
		index = direction > 0 ? 0 : (short)(count - 1);
	else if (count > 1)
		index = (short)((index + direction + count) % count);
	if (ui_widget_port_map_select_set_choose(sets[index]))
		ui_play_audio_feedback_sound(_ui_audio_feedback_cursor);
}
#endif

/* Y and B on the list's screen (and LB and RB on the Guide's builds); TRUE
when taken */
static boolean xbox_map_search_event(struct widget_instance *widget, struct event_record *event)
{
	short index;

	if (event->type != _event_type_button || event->data.button.value != 1 || virtual_keyboard_active() ||
		!xbox_map_select_list_within(widget))
	{
		return FALSE;
	}
	if (event->data.button.index == _gamepad_analog_button_y)
	{
		for (index = 0; xbox_map_search.search[index] && index < XBOX_MAP_SEARCH_LENGTH - 1; index++)
			xbox_map_search.keyboard_text[index] = (wchar_t)(unsigned char)xbox_map_search.search[index];
		xbox_map_search.keyboard_text[index] = 0;
		xbox_map_search.keyboard = virtual_keyboard_launch_plain(xbox_map_search.keyboard_text,
			sizeof(xbox_map_search.keyboard_text), L"Search");
		return xbox_map_search.keyboard;
	}
	if (event->data.button.index == _widget_event_b_button && xbox_map_search.search[0])
	{
		xbox_map_search.search[0] = 0;
		ui_map_list_view_set(_ui_map_list_source_all, _ui_map_list_sort_default, NULL);
		ui_play_audio_feedback_sound(_ui_audio_feedback_back);
		return TRUE;
	}
#ifdef HALO_GUIDE
	if (event->data.button.index == _gamepad_analog_button_white ||
		event->data.button.index == _gamepad_analog_button_black)
	{
		xbox_map_set_step(event->data.button.index == _gamepad_analog_button_white ? -1 : 1);
		return TRUE;
	}
#endif
	return FALSE;
}

#ifdef HALO_GAME_BROWSER
/* port/linux/game/menu_functions.c */
boolean pc_menus_host_cooperative_shown(void);
#endif

/* the rows the list shows: the view's maps, and when this machine hosts
network co-op, the campaign's levels the search matches after them (as
ui_widget_event_handler_functions.c's list had them when it opened); in
ONLINE CO-OP's view (ui_map_list_coop_only) the levels alone */
static long xbox_map_list_rows(void)
{
	/* (ONLINE CO-OP's list: its levels alone) */
	if (ui_map_list_coop_only_shown())
		return ui_map_list_count_with_campaign();
#ifdef HALO_GAME_BROWSER
	if (pc_menus_host_cooperative_shown())
		return ui_map_list_count_with_campaign();
#endif
	return ui_map_list_count();
}

/* each frame the list shows (its cards' update): the keyboard's words
taken, and the list's rows the view's (a search that matches none is not
kept: the cards need one) */
void ui_widget_port_xbox_map_list_sync(struct widget_instance *list_widget)
{
	if (xbox_map_search.keyboard && !virtual_keyboard_active())
	{
		xbox_map_search.keyboard = FALSE;
		if (virtual_keyboard_last_exit_saved_text())
		{
			char before[XBOX_MAP_SEARCH_LENGTH];
			short index;

			snprintf(before, sizeof(before), "%s", xbox_map_search.search);
			for (index = 0; xbox_map_search.keyboard_text[index] && index < XBOX_MAP_SEARCH_LENGTH - 1; index++)
			{
				wchar_t character = xbox_map_search.keyboard_text[index];

				xbox_map_search.search[index] = character < 0x80 ? (char)character : '?';
			}
			xbox_map_search.search[index] = 0;
			ui_map_list_view_set(_ui_map_list_source_all, _ui_map_list_sort_default, xbox_map_search.search);
			if (!xbox_map_list_rows())
			{
				snprintf(xbox_map_search.search, sizeof(xbox_map_search.search), "%s", before);
				ui_map_list_view_set(_ui_map_list_source_all, _ui_map_list_sort_default, xbox_map_search.search);
				ui_play_audio_feedback_sound(_ui_audio_feedback_flag_failure);
			}
		}
	}
#ifdef HALO_GUIDE
	/* (the list just opened, on the map used last: that map's set) */
	if (xbox_map_search.choose_set && xbox_map_select_list(list_widget))
	{
		short sets[32], count = ui_widget_port_map_select_sets(sets, (short)NUMBEROF(sets)), index;
		short row = list_widget->parameters.list.selected_index;
		short set = row >= 0 && row < list_widget->parameters.list.number_of_items ? ui_map_list_row_set(row) : NONE;

		xbox_map_search.choose_set = FALSE;
		for (index = 0; index < count && sets[index] != set; index++)
			;
		if (!xbox_map_search.search[0] && index < count && list_widget->parameters.list.list_items)
		{
			char chosen[64];
			long found;

			snprintf(chosen, sizeof(chosen), "%s", ((char **)list_widget->parameters.list.list_items)[row]);
			ui_map_list_set_view(set);
			found = ui_map_list_find(chosen);
			list_widget->parameters.list.selected_index = (short)(found != NONE && found < xbox_map_list_rows() ? found : 0);
		}
		else if (!xbox_map_search.search[0] && count)
		{
			/* (no set's map: the first set's) */
			ui_map_list_set_view(sets[0]);
			list_widget->parameters.list.selected_index = 0;
		}
	}
#endif
	if (xbox_map_search.serial != ui_map_list_view_serial() && xbox_map_select_list(list_widget))
	{
		xbox_map_search.serial = ui_map_list_view_serial();
		list_widget->parameters.list.list_items = ui_map_list_names();
		list_widget->parameters.list.number_of_items = (short)xbox_map_list_rows();
		if (list_widget->parameters.list.selected_index >= list_widget->parameters.list.number_of_items)
			list_widget->parameters.list.selected_index = 0;
#ifdef HALO_GUIDE
		if (xbox_map_search.first_row)
			list_widget->parameters.list.selected_index = 0;
		xbox_map_search.first_row = FALSE;
#endif
	}
}

#ifdef HALO_GUIDE
/* port: Select Map's list for the overlay (menu_map_select.c): the list in
the screen up (NULL: Select Map isn't up), its rows (the cards' items), the
row chosen and choosing one, the search ("" none), and the bitmap the
cards' Xbox map pictures are frames of */
static struct widget_instance *map_select_list_in(struct widget_instance *widget)
{
	struct widget_instance *child, *list;

	if (!widget)
		return NULL;
	if (xbox_map_select_list(widget))
		return widget;
	for (child = widget->child; child; child = child->next)
	{
		if ((list = map_select_list_in(child)) != NULL)
			return list;
	}
	return NULL;
}

boolean ui_widget_port_map_select_up(void)
{
	struct widget_instance *list = map_select_list_in(widget_globals.active_widgets[0]);

	return list && list->parameters.list.list_items && list->parameters.list.number_of_items > 0;
}

short ui_widget_port_map_select_count(void)
{
	struct widget_instance *list = map_select_list_in(widget_globals.active_widgets[0]);

	return list ? (short)list->parameters.list.number_of_items : 0;
}

short ui_widget_port_map_select_chosen(void)
{
	struct widget_instance *list = map_select_list_in(widget_globals.active_widgets[0]);

	return list ? list->parameters.list.selected_index : NONE;
}

void ui_widget_port_map_select_choose(short row)
{
	struct widget_instance *list = map_select_list_in(widget_globals.active_widgets[0]);

	if (list && row >= 0 && row < (short)list->parameters.list.number_of_items)
		list->parameters.list.selected_index = row;
}

char const *ui_widget_port_map_select_search(void)
{
	return xbox_map_search.search;
}

long ui_widget_port_map_select_picture_tag(void)
{
	struct widget_instance *list = map_select_list_in(widget_globals.active_widgets[0]);
	struct widget_instance *picture = list && list->child && list->child->child ? list->child->child->next : NULL;

	return picture ? ui_widget_definition_get(picture->definition_tag_index)->background_bitmap.index : NONE;
}
#endif
#endif

/* (MCC maps offered in every game of a build that has them, offline and
hosted: a network game on one is hosted at the newest MCC-capable OpenCE
number over the usual wire, network_game_server_mcc_version) */
static boolean ui_widget_port_mcc_offered(void)
{
	return TRUE;
}

/* MCC maps are selected by their full namespaced path. They do not enter
the Xbox/CE multiplayer level-index list. */
boolean ui_widget_port_mcc_multiplayer_map_choose(char const *level_name)
{
	short index = mcc_maps_find(level_name);
	struct network_game_server *server = global_network_game_server_get();

	if (index == NONE || mcc_maps_campaign(index) || !ui_widget_port_mcc_offered())
		return FALSE;
	main_set_multiplayer_map_name(level_name);
	game_engine_override_map_name(level_name);
	if (server)
		network_game_server_change_map_name(server, level_name);
	saved_game_file_remember_last_used_multiplayer_map(level_name);
	return TRUE;
}

/* port: whether the Chupathingy menus are up (port/linux/game/menu_tags.c) */
boolean pc_menus_chupathingy(
	void);

/* the MCC catalog's campaign maps, after the campaign's ten levels in the
Xbox's level select (ui_widget_event_handler_functions.c), at most this
many: their level names, by row from 0 */
#define UI_WIDGET_PORT_MCC_CAMPAIGN_ROWS 64

short ui_widget_port_mcc_campaign_count(void)
{
	if (!ui_widget_port_mcc_offered())
		return 0;
	return (short)MIN(mcc_maps_type_count(TRUE), UI_WIDGET_PORT_MCC_CAMPAIGN_ROWS);
}

char const *ui_widget_port_mcc_campaign_level(short row)
{
	short index = ui_widget_port_mcc_offered() ? mcc_maps_type_index(row, TRUE) : NONE;

	return index != NONE ? mcc_maps_level_name(index) : NULL;
}

/* the rows after the campaign's ten levels in the level select: the MCC
catalog's campaign maps, then, in the Chupathingy menus, the other campaign
maps found (the maps folder's own, the map packs', Custom Edition's: the
menus' map list, ui_map_list.c), at most this many */
#define UI_WIDGET_PORT_CUSTOM_CAMPAIGN_ROWS 128

static short ui_widget_port_custom_campaign_count(void)
{
#ifdef HALO_MAP_LIST
	if (pc_menus_chupathingy())
		return (short)MIN(ui_map_list_custom_campaign_count(), UI_WIDGET_PORT_CUSTOM_CAMPAIGN_ROWS);
#endif
	return 0;
}

short ui_widget_port_campaign_maps_count(void)
{
	return (short)(ui_widget_port_mcc_campaign_count() + ui_widget_port_custom_campaign_count());
}

char const *ui_widget_port_campaign_maps_level(short row)
{
	short mcc_count = ui_widget_port_mcc_campaign_count();

	if (row < mcc_count)
		return ui_widget_port_mcc_campaign_level(row);
#ifdef HALO_MAP_LIST
	if (row - mcc_count < ui_widget_port_custom_campaign_count())
		return ui_map_list_custom_campaign_name(row - mcc_count);
#endif
	return NULL;
}

/* (the level and its co-op settings together, or nothing until the host
says yes to the MCC question: network_game_server_port_change_cooperative_level) */
boolean ui_widget_port_mcc_cooperative_level_choose(char const *level_name, short difficulty)
{
	struct network_game_server *server = global_network_game_server_get();

	if (!server || !ui_widget_port_mcc_offered() || !mcc_maps_level_campaign(level_name) ||
		difficulty < 0 || difficulty >= NUMBER_OF_GAME_DIFFICULTY_LEVELS)
		return FALSE;
	return network_game_server_port_change_cooperative_level(server, level_name, difficulty);
}

void widget_free(
	void *ptr)
{
	dispose_pointer(widget_memory_pool, ptr);

	return;
}

void main_menu_active(
	boolean active)
{
	we_are_at_the_main_menu = active;

	return;
}

boolean main_menu_is_active(
	void)
{
	return we_are_at_the_main_menu;
}

void ui_widget_load_progress_widget(
	void)
{
	error(
		_error_silent,
		"the old loading progress screen has been replaced with glowy halo gravy");

	return;
}

boolean filesystem_check_thread_is_active(
	void)
{
	return widget_globals.initialization_thread != NULL;
}

void display_error_when_main_menu_loaded(
	short error_code)
{
	if (widget_globals.main_menu_deferred_error_code == NONE)
	{
		widget_globals.main_menu_deferred_error_code = error_code;
		return;
	}

	error(
		_error_silent,
		"there is already an error message queued for display at the main menu; ignoring this one");
	return;
}

#ifdef HALO_HALO2
/* port: the error queued for the main menu, taken off it (NONE: none was):
Halo 3 mode's host migration (port/linux/game/halo2/h3_host_migration.c: the
game whose lost connection queued it goes on with another host), and a
join left for its Workshop map (port/linux/game/halo2/h2_workshop_join.c:
its front end's dialog says what happens instead) */
short ui_widget_port_take_main_menu_error(
	void)
{
	short error_code = widget_globals.main_menu_deferred_error_code;

	widget_globals.main_menu_deferred_error_code = NONE;
	return error_code;
}
#endif

/* port: an error of the port's own text (as display_error_text_deferred's)
shown when the main menu is next loaded, as display_error_when_main_menu_loaded
shows one of the game's: a network game left for a reason the game has no
error for (a map missing: cache_files.c). The text is copied, when no error
is queued already. */
void display_error_text_when_main_menu_loaded(
	wchar_t const *text)
{
	static wchar_t queued_text[512];

	if (widget_globals.main_menu_deferred_error_code != NONE)
	{
		error(_error_silent, "there is already an error message queued for display at the main menu; ignoring this one");
		return;
	}
	ustrncpy(queued_text, text, NUMBEROF(queued_text) - 1);
	queued_text[NUMBEROF(queued_text) - 1] = 0;
	ui_widget_port_error_pending_text = queued_text;
	widget_globals.main_menu_deferred_error_code = _error_cannot_create_saved_game_file_with_empty_name;

	return;
}

void display_error_abort_to_dashboard_deferred(
	short error_code,
	boolean optional)
{
	if (widget_globals.deferred_dashboard_error_code == NONE)
	{
		widget_globals.deferred_dashboard_error_code = error_code;
		widget_globals.deferred_dashboard_optional = optional;
		return;
	}

	error(
		_error_silent,
		"there is already a deferred dashbaord error queued; ignoring this one!");
	return;
}

boolean ui_main_menu_music_active(
	void)
{
	return widget_globals.main_menu_music_active;
}

void ui_widgets_disable_pause_game(
	long duration_ticks)
{
	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		2519,
		duration_ticks>=0);
	widget_globals.pause_disabled_ticks = duration_ticks;

	return;
}

struct widget_instance *widget_instance_get_topmost_parent(
	struct widget_instance *widget)
{
	while (widget->parent)
		widget = widget->parent;

	return widget;
}

int widget_instance_get_child_index_from_parent(
	struct widget_instance *widget)
{
	int result = NONE;

	if (widget->parent)
	{
		struct widget_instance *child = widget->parent->child;
		int index = 0;

		while (child)
		{
			if (child == widget)
			{
				result = index;
				break;
			}
			child = child->next;
			index++;
		}
	}

	return result;
}

pixel32 modulate_pixel32_by_real_alpha(
	pixel32 argb,
	real alpha)
{
	real modulated_alpha = (argb >> 24) * alpha;

	return (fast_ftol(modulated_alpha) << 24) | (argb & 0x00FFFFFF);
}

void ui_set_next_level(
	short level)
{
	long level_index = level;

	if (level_index != NONE)
	{
		if (level_index >= 0 && level_index <= 9)
		{
			main_set_map_name(main_get_solo_level_name(level));
			main_disallow_persistent_storage();
		}
		else
		{
			error(_error_silent, "unknown level");
			main_goto_main_menu();
		}
	}
	else
	{
		main_roll_credits();
	}

	return;
}

/* port: whether a screen of code is up over the widgets (Online Games, the
clipboard invite's question, moderation's screen, Controls, Delta Profile),
which takes the input as the menus do */
static boolean ui_widget_screens_of_code_active(
	void)
{
#ifdef HALO_GAME_BROWSER
	boolean active = invite_prompt_active() || browser_screen_active() || moderation_screen_active() ||
		lobby_screen_active();

#ifdef HALO_GUIDE
	active = active || guide_active() || menu_screens_active();
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
	active = active || forge_menu_active();
#endif

#ifndef HALO_CONSOLE_NO_CONTROLS
	active = active || controls_screen_active();
#endif
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
	active = active || profile_screen_active();
#endif

	return active;
#else
	return FALSE;
#endif
}

/* port: whether a menu, the virtual keyboard or a screen of code over them
takes the controllers' and the keyboard's input: the chat's keys and its
quick lines' d-pad wait meanwhile (port/linux/game/chat.c), as the pause
menu's and Game Setup's rows are moved through with them */
boolean ui_widgets_take_input(
	void)
{
	return ui_widgets_active() || virtual_keyboard_active() || ui_widget_screens_of_code_active();
}

#if defined(HALO_GUIDE) || defined(HALO_ANDROID)
/* port: the game paused (or let go) as a menu that pauses it does, for the
Guide over a game on this machine alone (port/common/ui/game/guide.c) and the
Android touch controls' Options (port/common/input/game/touch_game.c) */
void ui_widgets_port_pause_game(
	boolean pause)
{
	if (pause)
	{
		widget_globals.pause_game_time_count++;
		if (!game_time_get_paused())
			game_time_set_paused(TRUE);
		if (!widget_globals.sound_paused && !we_are_at_the_main_menu)
		{
			sound_pause(TRUE);
			widget_globals.sound_paused = TRUE;
		}
	}
	else if (widget_globals.pause_game_time_count > 0 && --widget_globals.pause_game_time_count == 0)
	{
		if (game_time_get_paused())
			game_time_set_paused(FALSE);
		if (widget_globals.sound_paused)
		{
			sound_pause(FALSE);
			widget_globals.sound_paused = FALSE;
		}
	}
}
#endif

boolean ui_widgets_active(
	void)
{
	boolean result = FALSE;

	if (widget_globals.initialized)
	{
		long local_player_index;

		for (local_player_index = 0;
			local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
			local_player_index++)
		{
			if (widget_globals.active_widgets[local_player_index])
			{
				result = TRUE;
				break;
			}
		}
	}

	return result;
}

/* port: whether the Chupathingy menus are up (port/linux/game/menu_tags.c) */
boolean pc_menus_chupathingy(
	void);

boolean main_menu_screen_is_active(
	void)
{
	if (we_are_at_the_main_menu == TRUE &&
		widget_globals.active_widgets[0] &&
		strcmp(widget_globals.active_widgets[0]->name, "the_main_menu") == 0)
	{
		return TRUE;
	}
	/* port: the Chupathingy menus' main menu (chupathingy/main_menu.xml) is
	named for its file, "main_menu", so attract mode, which starts only on
	the main menu, never found it */
	if (we_are_at_the_main_menu == TRUE &&
		widget_globals.active_widgets[0] &&
		pc_menus_chupathingy() &&
		pc_menu_tag(widget_globals.active_widgets[0]->definition_tag_index) &&
		strcmp(widget_globals.active_widgets[0]->name, "main_menu") == 0)
	{
		return TRUE;
	}

	return FALSE;
}

static void *pool_alloc(
	unsigned long size)
{
	return match_malloc("c:\\halo\\SOURCE\\interface\\ui_widget.c", 117, size);
}

static void pool_free(
	void *pointer)
{
	match_free("c:\\halo\\SOURCE\\interface\\ui_widget.c", 118, pointer);

	return;
}

void ui_widgets_initialize(
	void)
{
	boolean success = TRUE;
	byte *base_address;
	long local_player_index;

	base_address = pool_alloc(WIDGET_MEMORY_POOL_SIZE);
	if (base_address)
	{
		widget_memory_pool->base_address = base_address;
		widget_memory_pool->size = WIDGET_MEMORY_POOL_SIZE;
	}
	else
	{
		success = FALSE;
	}
	stack_memory_pool_reset(widget_memory_pool);

	memset(&widget_globals, 0, sizeof(widget_globals));
	widget_globals.main_menu_deferred_error_code = NONE;
	widget_globals.deferred_dashboard_error_code = NONE;
	for (local_player_index = 0;
		local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		local_player_index++)
	{
		widget_globals.deferred_errors[local_player_index].error_code = NONE;
		widget_globals.deferred_cinematic_errors[local_player_index].error_code = NONE;
	}
	widget_globals.initialized = success;
	widget_globals.fade_to_black = -1.0f;

	return;
}

void ui_widgets_dispose(
	void)
{
	ui_widgets_close_all();
#ifndef HALO_XBOX_CONSOLE
	ui_mouse_forget_all();
#endif
	if (widget_memory_pool->base_address)
		pool_free(widget_memory_pool->base_address);
	widget_memory_pool->base_address = NULL;
	widget_memory_pool->size = 0;
	memset(&widget_globals, 0, sizeof(widget_globals));

	return;
}

static void pop_widget(
	struct widget_stack_node **top,
	struct widget_stack_data *data)
{
	struct widget_stack_node *node;

	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		2556,
		top && data);
	node = *top;
	*data = node->data;
	*top = node->next;
	dispose_pointer(widget_memory_pool, node);

	return;
}

static void dispose_widget_stack(
	struct widget_stack_node **top)
{
	while (*top)
	{
		struct widget_stack_node *node = *top;

		*top = node->next;
		dispose_pointer(widget_memory_pool, node);
	}

	return;
}

/* port: SPV3's menus name a script on one 'widget deleted' handler without
the run-script flag, and only this one is run (by its name): closing the new
profile's "Creating profile" box sets the mission (lvl_spv3a10) before the
difficulty screen opens. It is the only thing that sets a new profile's first
mission: without it the mission stays unset and the difficulty screen's
LOADING never ends. SPV3 mode only (ui_widget_delete) */
static void ui_widget_port_deleted_handler_script(
	struct ui_widget_event_handler_reference const *handler)
{
#if !defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE)
	if (handler->event_type == _widget_event_deleted && !strcmp(handler->script, "lvl_spv3a10") &&
		!TEST_FLAG(handler->flags, _event_handler_run_scenario_script_bit) && spv3_mode_active() &&
		!hs_evaluate_by_name(handler->script))
	{
		error(_error_silent, "failed to run ui widget event script '%s'", handler->script);
	}
#else
	(void)handler;
#endif
}

void ui_widget_delete(
	struct widget_instance *widget)
{
	struct ui_widget_definition *definition;
	long handler_index;
	long widget_index;

	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		469,
		widget && widget_globals.initialized);
	if (widget->delete_recursion_lock)
		return;
	widget->delete_recursion_lock = TRUE;
	if (widget->local_player_index != NONE && !widget->parent)
		player_control_inhibit_buttons(
			widget->local_player_index,
			WIDGET_DELETED_PLAYER_CONTROL_INHIBIT_FLAGS,
			TRUE);
	definition = ui_widget_definition_get(widget->definition_tag_index);
	for (handler_index = 0;
		handler_index < definition->event_handlers.count;
		handler_index++)
	{
		struct ui_widget_event_handler_reference *handler =
			(struct ui_widget_event_handler_reference *)xbox_pointer(definition->event_handlers.address) + handler_index;

		if (handler->event_type == _widget_event_deleted &&
			TEST_FLAG(handler->flags, _event_handler_run_function_bit))
		{
			/* port: an event of nothing, not none: a map's widget may name a
			function for this handler that reads its event */
			static struct event_record no_event;
			boolean widget_deleted = FALSE;
			boolean handled;

			csmemset(&no_event, 0, sizeof(no_event));
			no_event.controller_index = NONE;
			handled = ui_widget_event_handler_function_invoke(
				widget,
				&no_event,
				handler->function,
				&widget_deleted);

			match_vassert(
				"c:\\halo\\SOURCE\\interface\\ui_widget.c",
				520,
				!widget_deleted,
				"a 'widget deleted' event handler tried to delete the widget being deleted!");
			if (handled == TRUE &&
				TEST_FLAG(handler->flags, _event_handler_open_widget_bit))
			{
				long new_widget_tag_index = handler->widget_tag.index;

#ifdef HALO_GUIDE
				/* port: a screen of the Chupathingy menus drawn on the overlay
				instead (PROFILES or SETTINGS after the first profile was
				made from the main menu: menu_screens.c) */
				if (new_widget_tag_index != NONE && pc_menu_tag(widget->definition_tag_index) &&
					menu_screens_open_in_place_of(tag_get_name(new_widget_tag_index)))
				{
					new_widget_tag_index = NONE;
				}
#endif
				if (new_widget_tag_index != NONE &&
					!ui_widget_launch_widget(widget, new_widget_tag_index))
				{
					error(_error_silent, "event handler failed to spawn widget");
				}
			}
		}
		/* port: (SPV3's one script on a 'widget deleted' handler) */
		ui_widget_port_deleted_handler_script(handler);
	}
	if (widget->pause_game_time == TRUE)
	{
		match_vassert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			544,
			widget_globals.pause_game_time_count > 0,
			"widget pause counter out of whack");
		if (--widget_globals.pause_game_time_count == 0)
		{
			if (game_time_get_paused())
			{
				game_time_set_paused(FALSE);
				if (we_are_at_the_main_menu)
				{
					main_menu_ensure_player_queues_exist();
					game_time_dispose_from_old_map();
					game_time_initialize_for_new_map();
					game_time_start();
				}
			}
			if (widget_globals.sound_paused == TRUE)
			{
				sound_pause(FALSE);
				widget_globals.sound_paused = FALSE;
			}
		}
	}
	ui_widget_delete_children_recursive(widget);
	if (widget->previous)
		widget->previous->next = widget->next;
	if (widget->next)
		widget->next->previous = widget->previous;
	if (widget->parent && widget->parent->child == widget)
		widget->parent->child = widget->next;
	switch (widget->type)
	{
	case _ui_widget_type_text_box:
		if (widget->parameters.text_box.text)
			dispose_pointer(widget_memory_pool, widget->parameters.text_box.text);
		if (widget == ui_widget_port_error_text_box)
		{
			ui_widget_port_error_text_box = NULL;
			ui_widget_port_error_text = NULL;
		}
		if (widget == ui_widget_port_override_box)
		{
			ui_widget_port_override_box = NULL;
			ui_widget_port_override_text = NULL;
		}
		break;
	case _ui_widget_type_spinner_list:
	case _ui_widget_type_column_list:
		if (widget->parameters.list.list_items)
		{
			error(
				_error_silent,
				"###WARNING: possible memory leak disposing of a list widget (%s)",
				definition->name ? definition->name : "<unknown>");
		}
		if (widget->parameters.list.item_text)
			dispose_pointer(widget_memory_pool, widget->parameters.list.item_text);
		if (widget->parameters.list.extended_description)
			ui_widget_delete(widget->parameters.list.extended_description);
		break;
	}
#ifndef HALO_XBOX_CONSOLE
	/* port: the pointer's targets must not keep it (#1498) */
	ui_mouse_forget_widget(widget);
#endif
#if defined(HALO_MAP_LIST) && (defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_NETWORK_COOP))
	/* port: a co-op game's Select Map list closing takes its view, the
	campaign's levels alone, with it (ui_widget_event_handler_functions.c) */
	{
		extern void ui_widget_port_level_list_deleted(struct widget_instance *widget);

		ui_widget_port_level_list_deleted(widget);
	}
#endif
	dispose_pointer(widget_memory_pool, widget);
	for (widget_index = 0;
		widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		widget_index++)
	{
		if (widget_globals.active_widgets[widget_index] == widget)
		{
			widget_globals.active_widgets[widget_index] = NULL;
			break;
		}
	}

	return;
}

static void ui_widget_delete_children_recursive(
	struct widget_instance *widget)
{
	struct widget_instance *child = widget->child;

	while (child)
	{
		struct widget_instance *next = child->next;

		match_assert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			2750,
			child->previous == NULL);
		if (next)
		{
			match_assert(
				"c:\\halo\\SOURCE\\interface\\ui_widget.c",
				2754,
				next->previous == child);
		}
		/* port: a child already being deleted (its recursion lock set) is
		the one whose 'widget deleted' handler replaced this screen, so this
		screen is being deleted from inside that child's deletion. Deleting
		it again here does nothing, and its links to this screen and to its
		next sibling would outlive them both: when its own deletion goes on,
		it would unlink itself from widgets freed here. So it is let go of
		now (this screen's first and focused child no longer name it) and
		finishes on its own, detached. Its previous sibling's link is already
		gone: the line below the delete clears it. */
		if (child->delete_recursion_lock)
		{
			if (widget->child == child)
				widget->child = next;
			if (widget->focused_child == child)
				widget->focused_child = NULL;
			child->parent = NULL;
			child->next = NULL;
		}
		else
		{
			ui_widget_delete(child);
		}
		if (next)
			next->previous = NULL;
		child = next;
	}

	return;
}

static struct widget_instance *ui_widget_launch_widget(
	struct widget_instance *widget,
	long new_widget_tag_index)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(new_widget_tag_index);
	struct widget_instance *root;
	struct widget_instance *new_widget;
	short local_player_index;

#ifndef HALO_XBOX_CONSOLE
	/* port: the menus of multiplayer with other machines (not split screen's
	or co-op's) open only on maps of a build that plays multiplayer with the
	others (cache_files.c, cache_files_multiplayer_region); otherwise the
	player is told why, and the menu stays */
	{
		static char const multiplayer_menus[] = "ui\\shell\\main_menu\\multiplayer_type_select\\connected\\";
		char const *name = tag_get_name(new_widget_tag_index);
		char build[0x20];

		if (name &&
			!csstrncmp(name, multiplayer_menus, sizeof(multiplayer_menus) - 1) &&
			!cache_files_multiplayer_region(build))
		{
			cache_files_show_multiplayer_unavailable(NULL, build);

			return NULL;
		}
	}
#endif

	if (TEST_FLAG(definition->flags, _widget_always_use_tag_controller_index_bit))
	{
		switch (definition->controller_index)
		{
		case _widget_controller0:
			local_player_index = 0;
			break;
		case _widget_controller1:
			local_player_index = 1;
			break;
		case _widget_controller2:
			local_player_index = 2;
			break;
		case _widget_controller3:
			local_player_index = 3;
			break;
		case _widget_controller_any:
			local_player_index = NONE;
			break;
		default:
			match_vassert(
				"c:\\halo\\SOURCE\\interface\\ui_widget.c",
				5380,
				FALSE,
				"invalid widget controller index specified");
			break;
		}
	}
	else
	{
		switch (definition->controller_index)
		{
		case _widget_controller0:
			local_player_index = 0;
			break;
		case _widget_controller1:
			local_player_index = 1;
			break;
		case _widget_controller2:
			local_player_index = 2;
			break;
		case _widget_controller3:
			local_player_index = 3;
			break;
		case _widget_controller_any:
			local_player_index = widget->local_player_index;
			break;
		default:
			match_vassert(
				"c:\\halo\\SOURCE\\interface\\ui_widget.c",
				5392,
				FALSE,
				"invalid widget controller index specified");
			break;
		}
	}
	root = widget_instance_get_topmost_parent(widget);
	new_widget = ui_widget_load_by_name_or_tag(
		NULL,
		new_widget_tag_index,
		NULL,
		local_player_index,
		root->definition_tag_index,
		widget->parent ? widget->parent->definition_tag_index : NONE,
		(short)widget_instance_get_child_index_from_parent(widget));
	if (!new_widget)
		error(_error_silent, "event handler failed to spawn widget");

	return new_widget;
}

static __inline boolean widget_instance_can_handle_events(
	struct widget_instance *widget)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(widget->definition_tag_index);

	if (!widget->disabled &&
		(definition->event_handlers.count > 0 ||
		widget->type == _ui_widget_type_spinner_list ||
		widget->type == _ui_widget_type_column_list))
	{
		return TRUE;
	}

	return FALSE;
}

/* port: a label in the PC version's lists (port/assets/menus): an item that
takes no events and has nothing in it that does, which its game passes over
(its rows of settings take none themselves, but their spinners do), or one
hidden (a list's rows past its items: port/linux/game/menu_functions.c) or
disabled (the server browser's column titles, which sort nothing) */
static boolean widget_instance_port_is_label(
	struct widget_instance *widget)
{
	return (!widget_instance_can_handle_events(widget) && !widget->child) || !widget->visible || widget->disabled;
}

/* port: an OpenSauce menu's list whose first item is a placeholder
(widget_instance_port_hide_opensauce_placeholder) */
static boolean widget_instance_port_has_opensauce_placeholder(
	struct widget_instance *widget)
{
#ifdef HALO_CUSTOM_EDITION
	return widget->type == _ui_widget_type_column_list && widget->child && !widget->child->visible &&
		opensauce_map_active();
#else
	return FALSE;
#endif
}

/* port: whether a list passes over its labels and hidden items: the PC
version's lists (port/assets/menus), and an OpenSauce menu's list over its
placeholder */
static boolean widget_instance_port_skips_labels(
	struct widget_instance *widget)
{
	return widget->type == _ui_widget_type_column_list &&
		(pc_menu_tag(widget->definition_tag_index) || widget_instance_port_has_opensauce_placeholder(widget));
}

/* port: SPV3's main menu list (an OpenSauce menu, ui.yelo) starts with an
unnamed second copy of its CAMPAIGN item, placed left of the others (the
older list of the same menu names it "blank gearbox hack"), and the list's
moving highlight (its extended description's picture, a frame for each
item) has a blank first frame for it. Halo PC with SPV3 3.3.0 shows only the
six centered items, opens on CONTINUE with the highlight behind it, and one
Down goes to CAMPAIGN. So, in an OpenSauce menu's list, a first item that
has no name and uses the widget of a later item, at another place across, is
hidden and passed over; the items keep their places in the list, so each
one's highlight frame stays its own. Any other menu is as it was. */
static void widget_instance_port_hide_opensauce_placeholder(
	struct widget_instance *widget,
	struct ui_widget_definition *definition)
{
#ifdef HALO_CUSTOM_EDITION
	struct ui_widget_child_reference *references;
	long child_index;

	if (widget->type != _ui_widget_type_column_list || !widget->child || definition->child_widgets.count < 2 ||
		!opensauce_map_active())
	{
		return;
	}
	references = (struct ui_widget_child_reference *)xbox_pointer(definition->child_widgets.address);
	if (references[0].name[0] || references[0].widget_tag.index == NONE)
		return;
	for (child_index = 1; child_index < definition->child_widgets.count; child_index++)
	{
		if (references[child_index].widget_tag.index == references[0].widget_tag.index &&
			references[child_index].horizontal_offset != references[0].horizontal_offset)
		{
			widget_instance_set_visibility_recursive(widget->child, FALSE);
			return;
		}
	}
#else
	(void)widget;
	(void)definition;
#endif
}

static struct widget_instance *widget_instance_find_by_tag_index_recursive(
	struct widget_instance *widget,
	long tag_index)
{
	struct widget_instance *result = NULL;

	if (widget->definition_tag_index == tag_index)
	{
		result = widget;
	}
	else
	{
		struct widget_instance *child;

		for (child = widget->child; child && !result; child = child->next)
		{
			if (child->definition_tag_index == tag_index)
				result = child;
			else
				result = widget_instance_find_by_tag_index_recursive(child, tag_index);
		}
	}

	return result;
}

/* port: a row that only passes its events on to its children (a settings
row, a lobby row) given the focus with no focused child of its own gets its
first child that takes events, as when its screen was loaded
(ui_widget_load_by_name_or_tag's focus). Giving focus clears the focused
child all along the old focus path: backing out of a screen loads it
focused on its first row and then moves to the row the player came from,
which left the first row with no child to pass the d-pad or keys to, and
only the mouse could change it */
static void widget_instance_port_focus_passed_on(
	struct widget_instance *widget)
{
	struct ui_widget_definition *definition;
	struct widget_instance *child;

	if (!widget || widget->focused_child || widget_instance_can_handle_events(widget))
		return;
	definition = ui_widget_definition_get(widget->definition_tag_index);
	if (!TEST_FLAG(definition->flags, _widget_pass_unhandled_events_to_children_bit) ||
		TEST_FLAG(definition->flags, _widget_dont_focus_a_specific_child_bit))
	{
		return;
	}
	for (child = widget->child; child; child = child->next)
	{
		if (widget_instance_can_handle_events(child))
		{
			widget->focused_child = child;
			break;
		}
	}

	return;
}

static void widget_instance_give_focus_directly(
	struct widget_instance *widget,
	struct widget_instance *new_focus)
{
	struct widget_instance *focused_child =
		widget_instance_get_topmost_parent(widget)->focused_child;
	struct widget_instance *focus;

	if (new_focus->disabled == TRUE)
	{
		struct widget_instance *substitute;

		for (substitute = new_focus->next; substitute; substitute = substitute->next)
		{
			if (widget_instance_can_handle_events(substitute))
				break;
		}
		if (!substitute && new_focus->parent)
		{
			for (substitute = new_focus->parent->child; substitute; substitute = substitute->next)
			{
				if (widget_instance_can_handle_events(substitute))
					break;
			}
			if (substitute == new_focus->parent->focused_child)
			{
				for (substitute = new_focus->previous; substitute; substitute = substitute->previous)
				{
					if (widget_instance_can_handle_events(substitute))
						break;
				}
			}
		}
		if (substitute)
			new_focus = substitute;
	}
	if (focused_child)
	{
		if (new_focus &&
			focused_child->parent == new_focus->parent &&
			focused_child->parent)
		{
			new_focus->parent->focused_child = new_focus;
			widget_instance_port_focus_passed_on(new_focus);

			return;
		}
		while (focused_child)
		{
			focused_child->parent->focused_child = NULL;
			focused_child = focused_child->focused_child;
		}
	}
	focus = new_focus;
	while (new_focus->parent)
	{
		new_focus->parent->focused_child = new_focus;
		new_focus = new_focus->parent;
	}
	widget_instance_port_focus_passed_on(focus);

	return;
}

static void widget_instance_give_focus_by_tag(
	struct widget_instance *widget,
	long tag_index,
	short local_player_index)
{
	struct widget_instance *root = widget_instance_get_topmost_parent(widget);
	struct widget_instance *new_focus = widget_instance_find_by_tag_index_recursive(root, tag_index);

	if (new_focus)
		widget_instance_give_focus_directly(root, new_focus);
	else
		error(_error_silent, "failed to find event focus target widget");

	return;
}

/* a list watched for the player stepping it with left/right (the Xbox-style
controls screen watches its layout spinner) */
struct widget_instance *g_list_widget_watched = NULL;
boolean g_list_widget_watched_stepped = FALSE;

boolean widget_event_function_list_widget_goto_next_item(
	struct widget_instance *widget,
	struct event_record *event,
	boolean *widget_deleted)
{
	struct ui_widget_definition *definition;
	struct widget_instance *child;
	long item_index;
	boolean result = TRUE;

	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		1230,
		widget);
	if (widget == g_list_widget_watched)
		g_list_widget_watched_stepped = TRUE;
	definition = ui_widget_definition_get(widget->definition_tag_index);
	match_vassert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		1233,
		widget->type == _ui_widget_type_spinner_list || widget->type == _ui_widget_type_column_list,
		"calling a list widget function on a non-list widget");
	if (widget->parameters.list.list_items && widget->parameters.list.number_of_items > 0)
	{
		item_index = widget->parameters.list.selected_index + 1;
		if (item_index >= widget->parameters.list.number_of_items)
			item_index = 0;
		if (widget->type == _ui_widget_type_column_list)
		{
			child = widget_instance_get_nth_child(widget, item_index);
			if (child)
			{
				#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_ONLINE_GAMES)
				/* (ONLINE GAMES shares System Link's tag: by tag, the first of the two
				would take the focus) */
				if (ui_widget_online_games_list(widget))
					widget_instance_give_focus_directly(widget, child);
				else
#endif
				widget_instance_give_focus_by_tag(
					widget,
					child->definition_tag_index,
					widget->local_player_index);
				widget->parameters.list.selected_index = (short)item_index;
			}
			else
			{
				error(
					_error_silent,
					"failed to set focus to the #%d list item of a column list widget",
					item_index);
				result = FALSE;
			}
		}
		else if (widget->type == _ui_widget_type_spinner_list)
		{
			if (definition->child_widgets.count > 1)
			{
				match_vassert(
					"c:\\halo\\SOURCE\\interface\\ui_widget.c",
					1268,
					definition->child_widgets.count == 3,
					"spinner lists must be either 1- or 3-wide... sorry");
				if (widget->focused_child == widget->child ||
					widget->focused_child == widget->child->next)
				{
					if (widget->focused_child->next)
						widget_instance_give_focus_directly(widget, widget->focused_child->next);
				}
			}
			widget->parameters.list.selected_index = (short)item_index;
		}
	}
	else
	{
		if (widget->type == _ui_widget_type_spinner_list)
		{
			match_vassert(
				"c:\\halo\\SOURCE\\interface\\ui_widget.c",
				1288,
				definition->child_widgets.count <= 1,
				"spinner lists with more that 1 visible item need to have code-generated lists associated with them... sorry.");
		}
		if (widget->type == _ui_widget_type_spinner_list &&
			TEST_FLAG(definition->list_flags, _list_items_generated_from_string_list_tag) &&
			definition->child_widgets.count == 0)
		{
			widget->parameters.list.selected_index++;
			if (widget->parameters.list.selected_index == widget->parameters.list.number_of_items)
				widget->parameters.list.selected_index = 0;
		}
		else
		{
			child = NULL;
			if (widget->focused_child)
			{
				item_index = widget->parameters.list.selected_index + 1;
				child = widget->focused_child->next;
				if (item_index == widget->parameters.list.number_of_items)
					child = NULL;
			}
			if (!child)
			{
				child = widget->child;
				item_index = 0;
			}
			/* port: the PC version's lists (port/assets/menus) pass over the
			children that take no events (their labels and lines), as its
			game does */
			if (child && widget_instance_port_skips_labels(widget))
			{
				long tries = 0;

				while (widget_instance_port_is_label(child) && tries++ < 256)
				{
					child = child->next;
					item_index++;
					if (!child)
					{
						child = widget->child;
						item_index = 0;
					}
				}
			}
			if (child)
			{
				#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_ONLINE_GAMES)
				/* (ONLINE GAMES shares System Link's tag: by tag, the first of the two
				would take the focus) */
				if (ui_widget_online_games_list(widget))
					widget_instance_give_focus_directly(widget, child);
				else
#endif
				widget_instance_give_focus_by_tag(
					widget,
					child->definition_tag_index,
					widget->local_player_index);
				widget->parameters.list.selected_index = (short)item_index;
			}
			else
			{
				error(
					_error_silent,
					"failed to set focus to the next list item of a column widget");
				result = FALSE;
			}
		}
	}
	if (result)
		widget->parameters.list.last_list_tab_direction = 15;

	return result;
}

boolean widget_event_function_list_widget_goto_previous_item(
	struct widget_instance *widget,
	struct event_record *event,
	boolean *widget_deleted)
{
	struct ui_widget_definition *definition;
	struct widget_instance *child;
	long item_index;

	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		1359,
		widget);
	if (widget == g_list_widget_watched)
		g_list_widget_watched_stepped = TRUE;
	definition = ui_widget_definition_get(widget->definition_tag_index);
	match_vassert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		1362,
		widget->type == _ui_widget_type_spinner_list || widget->type == _ui_widget_type_column_list,
		"calling a list widget function on a non-list widget");
	if (widget->parameters.list.list_items && widget->parameters.list.number_of_items > 0)
	{
		item_index = widget->parameters.list.selected_index - 1;
		if (item_index < 0)
			item_index = widget->parameters.list.number_of_items - 1;
		if (widget->type == _ui_widget_type_column_list)
		{
			child = widget_instance_get_nth_child(widget, item_index);
			if (child)
			{
				#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_ONLINE_GAMES)
				/* (ONLINE GAMES shares System Link's tag: by tag, the first of the two
				would take the focus) */
				if (ui_widget_online_games_list(widget))
					widget_instance_give_focus_directly(widget, child);
				else
#endif
				widget_instance_give_focus_by_tag(
					widget,
					child->definition_tag_index,
					widget->local_player_index);
				widget->parameters.list.selected_index = (short)item_index;
			}
			else
			{
				error(
					_error_silent,
					"failed to set focus to the #%d list item of a column list widget",
					item_index);

				return FALSE;
			}
		}
		else if (widget->type == _ui_widget_type_spinner_list)
		{
			if (definition->child_widgets.count > 1)
			{
				match_vassert(
					"c:\\halo\\SOURCE\\interface\\ui_widget.c",
					1396,
					definition->child_widgets.count == 3,
					"spinner lists must be either 1- or 3-wide... sorry");
				if (widget->focused_child != widget->child)
				{
					match_assert(
						"c:\\halo\\SOURCE\\interface\\ui_widget.c",
						1405,
						widget->focused_child);
					if (widget->focused_child->previous)
						widget_instance_give_focus_directly(widget, widget->focused_child->previous);
				}
			}
			widget->parameters.list.selected_index = (short)item_index;
		}
	}
	else
	{
		if (widget->type == _ui_widget_type_spinner_list)
		{
			match_vassert(
				"c:\\halo\\SOURCE\\interface\\ui_widget.c",
				1420,
				definition->child_widgets.count <= 1,
				"spinner lists with more that 1 visible item need to have code-generated lists associated with them... sorry.");
		}
		if (widget->type == _ui_widget_type_spinner_list &&
			TEST_FLAG(definition->list_flags, _list_items_generated_from_string_list_tag) &&
			definition->child_widgets.count == 0)
		{
			widget->parameters.list.selected_index--;
			if (widget->parameters.list.selected_index < 0)
				widget->parameters.list.selected_index = widget->parameters.list.number_of_items - 1;
		}
		else
		{
			child = NULL;
			if (widget->focused_child)
			{
				item_index = widget->parameters.list.selected_index - 1;
				child = widget->focused_child->previous;
			}
			if (!child)
			{
				child = widget->child;
				item_index = 0;
				while (child->next)
				{
					child = child->next;
					item_index++;
				}
			}
			/* port: as goto_next_item, over the PC version's labels */
			if (widget_instance_port_skips_labels(widget))
			{
				long tries = 0;

				while (widget_instance_port_is_label(child) && tries++ < 256)
				{
					child = child->previous;
					item_index--;
					if (!child)
					{
						child = widget->child;
						item_index = 0;
						while (child->next)
						{
							child = child->next;
							item_index++;
						}
					}
				}
			}
			#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_ONLINE_GAMES)
			/* (ONLINE GAMES shares System Link's tag: by tag, the first of the two
			would take the focus) */
			if (ui_widget_online_games_list(widget))
				widget_instance_give_focus_directly(widget, child);
			else
#endif
			widget_instance_give_focus_by_tag(
				widget,
				child->definition_tag_index,
				widget->local_player_index);
			widget->parameters.list.selected_index = (short)item_index;
		}
	}
	widget->parameters.list.last_list_tab_direction = -15;

	return TRUE;
}

void ui_widgets_close_all(
	void)
{
	long local_player_index;

#ifndef HALO_XBOX_CONSOLE
	/* port: the virtual keyboard goes with the widgets (while the widget
	whose text it edits is still there): left open, it drew on after a game
	loaded, with the menu map's font, which the game's tags no longer have
	(a player typing when the host started the game) */
	if (virtual_keyboard_active())
		virtual_keyboard_close();
#endif
	for (local_player_index = 0;
		local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		local_player_index++)
	{
		if (widget_globals.active_widgets[local_player_index])
			ui_widget_delete(widget_globals.active_widgets[local_player_index]);
		if (widget_globals.widget_stack[local_player_index])
			dispose_widget_stack(&widget_globals.widget_stack[local_player_index]);
	}
	/* Release only an editor opened by MCC after its widgets are gone. */
	{
		mcc_ui_settings_close(NONE);
	}

	return;
}

void ui_widgets_close_all_for_local_player(
	short local_player_index)
{
	long widget_index;

	match_vassert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		1154,
		local_player_index>=0 && local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS,
		"expected a valid local_player_index");
	for (widget_index = 0;
		widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		widget_index++)
	{
		struct widget_instance *widget = widget_globals.active_widgets[widget_index];

		if (widget && widget->local_player_index == local_player_index)
		{
			ui_widget_delete(widget);
			if (widget_globals.widget_stack[widget_index])
				dispose_widget_stack(&widget_globals.widget_stack[widget_index]);
		}
	}
	{
		mcc_ui_settings_close(local_player_index);
	}

	return;
}

void ui_widgets_delete_history(
	void)
{
	long local_player_index;

	for (local_player_index = 0;
		local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		local_player_index++)
	{
		if (widget_globals.widget_stack[local_player_index])
			dispose_widget_stack(&widget_globals.widget_stack[local_player_index]);
	}

	return;
}

void ui_widgets_pop_stack(
	short local_player_index)
{
	struct widget_stack_data data;

	if (local_player_index == NONE)
	{
		local_player_index = 0;
	}
	else
	{
		match_assert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			1204,
			(local_player_index>=0) && (local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS));
	}
	if (widget_globals.widget_stack[local_player_index])
		pop_widget(&widget_globals.widget_stack[local_player_index], &data);

	return;
}

void main_screen_shell_begin_fade(
	unsigned long fade_duration_milliseconds)
{
	long local_player_index;

	ui_stop_main_menu_music();
	for (local_player_index = 0;
		local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		local_player_index++)
	{
		if (widget_globals.active_widgets[local_player_index] &&
			!widget_globals.active_widgets[local_player_index]->widget_is_error_dialog)
		{
			widget_globals.active_widgets[local_player_index]->auto_close_fade_time = fade_duration_milliseconds;
			widget_globals.active_widgets[local_player_index]->milliseconds_to_auto_close =
				widget_globals.current_system_milliseconds -
				widget_globals.active_widgets[local_player_index]->creation_time + 100;
			if (widget_globals.widget_stack[local_player_index])
				dispose_widget_stack(&widget_globals.widget_stack[local_player_index]);
		}
	}

	return;
}

static void play_sound_tag(
	long sound_tag_index)
{
	if (sound_tag_index != NONE)
		unspatialized_impulse_sound_new(sound_tag_index, 1.0f);

	return;
}

void ui_play_audio_feedback_sound(
	short audio_feedback)
{
	HALO2({ extern boolean h2_menu_feedback_sound(short); /* port: Halo 2 mode's own interface sounds for this engine's screens (h2_menu.c) */ if (h2_menu_feedback_sound(audio_feedback)) return; })
	switch (audio_feedback)
	{
	case _ui_audio_feedback_cursor:
		play_sound_tag(tag_loaded(SOUND_DEFINITION_TAG, "sound\\sfx\\ui\\cursor"));
		break;
	case _ui_audio_feedback_forward:
		play_sound_tag(tag_loaded(SOUND_DEFINITION_TAG, "sound\\sfx\\ui\\forward"));
		break;
	case _ui_audio_feedback_back:
		play_sound_tag(tag_loaded(SOUND_DEFINITION_TAG, "sound\\sfx\\ui\\back"));
		break;
	case _ui_audio_feedback_flag_failure:
		play_sound_tag(tag_loaded(SOUND_DEFINITION_TAG, "sound\\sfx\\ui\\flag_failure"));
		break;
	}

	return;
}

static __inline struct widget_instance *widget_instance_get_tail_child_widget(
	struct widget_instance *widget)
{
	struct widget_instance *child = widget->child;

	if (child)
	{
		while (child->next)
			child = child->next;
	}

	return child;
}

static void ui_widget_add_child(
	struct widget_instance *parent,
	struct widget_instance *child)
{
	struct widget_instance *tail_child = NULL;
	struct widget_instance *sibling = parent->child;

	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		2719,
		(child->previous == NULL) && (child->next == NULL));
	while (sibling)
	{
		tail_child = sibling;
		sibling = sibling->next;
	}
	if (tail_child)
	{
		match_assert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			2729,
			tail_child->next == NULL);
		tail_child->next = child;
		child->previous = tail_child;
	}
	else
	{
		parent->child = child;
	}

	return;
}

static void push_widget(
	struct widget_stack_node **top,
	struct widget_stack_data *data)
{
	struct widget_stack_node *node = pool_new_pointer(
		widget_memory_pool,
		sizeof(struct widget_stack_node),
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		2532);

	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		2534,
		top && data);
	if (node)
	{
		node->data = *data;
		node->next = *top;
		*top = node;
	}
	else
	{
		match_vwarn(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			2544,
			FALSE,
			"out of memory! the UI screen history will be hosed.");
	}

	return;
}

static boolean widget_instance_can_receive_events(
	struct widget_instance *widget)
{
	if (widget->disabled)
		return FALSE;
	if (widget->parent)
	{
		/* NOTE January carries the parent's definition over from one ancestor to
		the next: the flags it tests belong to the ancestor BELOW the one whose
		type it tests, from the second iteration onward.  Reproduced, not
		repaired - the June 2011 rebuild of this function decompiles to the same
		carried-over definition pointer */
		struct ui_widget_definition *definition =
			ui_widget_definition_get(widget->parent->definition_tag_index);
		struct widget_instance *parent;
		boolean result = TRUE;

		for (parent = widget->parent; parent && result; parent = parent->parent)
		{
			struct ui_widget_definition *parent_definition =
				ui_widget_definition_get(parent->definition_tag_index);

			result = TEST_FLAG(definition->flags, _widget_pass_unhandled_events_to_children_bit) ||
				parent->type == _ui_widget_type_spinner_list ||
				parent->type == _ui_widget_type_column_list;
			definition = parent_definition;
		}

		return result;
	}

	return TRUE;
}

static void widget_instance_set_focused_child_by_index(
	long tag_index,
	struct widget_instance *widget,
	short child_index)
{
	struct widget_instance *parent;

	if (tag_index == NONE)
		return;
	parent = widget_instance_find_by_tag_index_recursive(widget, tag_index);
	if (!parent)
		return;
	if (child_index >= 0)
	{
		struct widget_instance *child;
		long index;

		for (child = parent->child, index = 0; child; child = child->next, index++)
		{
			if (child->type == _ui_widget_type_spinner_list &&
				ui_widget_definition_get(child->definition_tag_index)->child_widgets.count > 1)
			{
				return;
			}
			if (index == child_index)
			{
				widget_instance_give_focus_directly(widget, child);
				if (child->parent &&
					(child->parent->type == _ui_widget_type_spinner_list ||
					child->parent->type == _ui_widget_type_column_list))
				{
					child->parent->parameters.list.selected_index = (short)index;
				}

				return;
			}
		}
	}
	else
	{
		/* with no index the found widget takes the focus itself, unless it is a
		multiple-item spinner list, which owns the focus of its own items */
		if (widget_instance_can_receive_events(parent) &&
			!(parent->type == _ui_widget_type_spinner_list &&
			ui_widget_definition_get(parent->definition_tag_index)->child_widgets.count > 1))
		{
			widget_instance_give_focus_directly(widget, parent);
		}
	}

	return;
}

/* port: the map list a finished match opens on its own, after the menu
history was closed with the match */
static boolean widget_name_is_postgame_map_list(
	char const *name)
{
	return name &&
		(!csstrcmp(name, "ui\\shell\\main_menu\\multiplayer_type_select\\connected\\connected_map_select_postgame_wrapper") ||
		 !csstrcmp(name, "ui\\shell\\main_menu\\multiplayer_type_select\\split_screen\\splitscreen_map_select_postgame_wrapper"));
}

static void widget_instance_go_back_to_previous(
	struct widget_instance *widget)
{
	struct widget_stack_data data;
	short widget_stack = (widget->local_player_index == NONE) ? 0 : widget->local_player_index;
	short previous_local_player_index = NONE;
	long previous_widget_tag;
	struct widget_instance *top = widget_instance_get_topmost_parent(widget);
	char const *closed_name = top ? tag_get_name(top->definition_tag_index) : NULL;

	if (widget_globals.widget_stack[widget_stack])
	{
		pop_widget(&widget_globals.widget_stack[widget_stack], &data);
		previous_local_player_index = data.local_player_index;
		previous_widget_tag = data.previous_widget_tag;
	}
	else
	{
		previous_widget_tag = NONE;
	}
	ui_widget_delete(top);
	if (previous_widget_tag != NONE)
	{
		struct widget_instance *new_widget = ui_widget_load_by_name_or_tag(
			NULL,
			previous_widget_tag,
			NULL,
			previous_local_player_index,
			NONE,
			NONE,
			NONE);

		if (new_widget)
		{
			widget_instance_set_focused_child_by_index(
				data.focused_child_parent_widget_tag,
				new_widget,
				data.focused_child_index);
		}
	}
	/* port: that list has no screen before it. Back would leave the
	menu's world up with no buttons, logo or music. Any other screen
	with no history is left as it was. A network game returns through
	the main menu; the menu's own world loads its shell. A split screen
	game is a local server, but no network game: the wrapper's own "main
	menu if no history" flag takes it to the main menu, as on the Xbox
	(both of ui.map's postgame wrappers have it), instead of aborting it */
	else if (widget_name_is_postgame_map_list(closed_name) && !network_game_is_splitscreen_local())
	{
		if (global_network_game_server_get() || global_network_game_client_get())
			network_game_abort();
		else if (main_menu_is_active())
			main_goto_main_menu();
	}

	return;
}

static __inline struct widget_instance *widget_instance_find_by_tag_index(
	long tag_index)
{
	struct widget_instance *result = NULL;
	long widget_index;

	for (widget_index = 0;
		widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS && !result;
		widget_index++)
	{
		if (widget_globals.active_widgets[widget_index])
		{
			result = widget_instance_find_by_tag_index_recursive(
				widget_globals.active_widgets[widget_index],
				tag_index);
		}
	}

	return result;
}

#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_ONLINE_GAMES)
/* ---------- ONLINE GAMES

The Multiplayer menu's fourth item, after System Link: the game list's
screen (port/linux/game/browser_screen.c; on the original Xbox,
port/xbox/game/xbox_browser_screen.c, the list read only). The menu is the user
interface's tags, and has no such item: when the tags load, the menu's
list gets a copy of System Link's (its look, its tab into the description,
a row below it), and the items after it and the line under them move down
a row. The copy's
text, its A and Start, and its description are this code's: the item is
told apart by its place in the list. */

#define ONLINE_GAMES_LIST "ui\\shell\\main_menu\\multiplayer_type_select\\multiplayer_type_select_list"
#define ONLINE_GAMES_SCREEN "ui\\shell\\main_menu\\multiplayer_type_select\\multiplayer_type_select_screen"
#define ONLINE_GAMES_LINE "ui\\shell\\main_menu\\blueline"
#define ONLINE_GAMES_DESCRIPTION_TEXT "ui\\shell\\main_menu\\multiplayer_type_select\\multiplayer_options_txt"
/* (System Link's Y: a new game's map) */
#define ONLINE_GAMES_MAP_SELECT "ui\\shell\\main_menu\\multiplayer_type_select\\connected\\connected_map_select_wrapper"
/* (the lobby's CHANGE MAP: the map select of a game under way) */
#define ONLINE_GAMES_CHANGE_MAP \
	"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\connected_map_select_postgame_wrapper"
/* (split screen's SELECT PROFILE, which the Multiplayer menu's SPLIT SCREEN
opens: its game is made after it) */
#define SPLIT_SCREEN_PROFILE_SELECT \
	"ui\\shell\\main_menu\\multiplayer_type_select\\split_screen\\4way_profile_select\\4way_start2join_screen"

/* the Multiplayer menu's ONLINE CO-OP: the desktop's, with the Chupathingy
menus, and a console's that hosts network co-op */
#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_NETWORK_COOP)
#define UI_WIDGET_COOP_ITEM 1
#endif

enum
{
	/* (the Xbox's menu: System Link's item third of four; the list's own
	are online_games' system_link_shift and items_shift from these, the
	Shadowrun prototype's R6 menus' System Link alone) */
	ONLINE_GAMES_XBOX_SYSTEM_LINK = 2,
	ONLINE_GAMES_XBOX_MENU_ITEMS = 4,
#ifdef HALO_GUIDE
	/* FIND GAME, a copy right under ONLINE GAMES in every menu set:
	matchmaking's search (port/common/ui/game/menu_find_game.c, the Guide's
	PARTY's own); the builds with the Guide, which has it
	(FIND_GAME_POSITION) */
	ONLINE_GAMES_FIND_GAME_ADDED = 1,
#else
	ONLINE_GAMES_FIND_GAME_ADDED = 0,
#endif
#ifdef UI_WIDGET_COOP_ITEM
	/* ONLINE CO-OP, a copy under ONLINE GAMES (and FIND GAME) with the
	menus that have GAME SETUP (the Chupathingy menus, and the Xbox's on
	the desktop: menu_tags.c's pc_menus_host_setup), which host network
	co-op (as it is when the tags load: online_games.coop): the host flow,
	on the campaign
	(menu_functions.c's pc_menus_coop_online); and on a console that plays
	network co-op (HALO_CONSOLE_NETWORK_COOP), in the Xbox's menus it has */
	ONLINE_GAMES_COOP_MOST = 1,
#else
	ONLINE_GAMES_COOP_MOST = 0,
#endif
#ifdef HALO_CONSOLE_MAP_BROWSER
	/* MAP BROWSER, a second copy of System Link's, under ONLINE GAMES
	(port/xbox/game/xbox_maps_screen.c) */
	ONLINE_GAMES_MAP_BROWSER_ADDED = 1,
#else
	ONLINE_GAMES_MAP_BROWSER_ADDED = 0,
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
	/* FORGE (port/common/modes/forge/game/forge_menu.c), another copy, before DELTA,
	with game.forge and the Chupathingy menus (as they are when the tags
	load: online_games.forge) */
	ONLINE_GAMES_FORGE_MOST = 1,
#else
	ONLINE_GAMES_FORGE_MOST = 0,
#endif
#ifdef HALO_GUIDE
	/* DELTA (port/common/ui/game/guide.c), another copy, last, with
	delta.menu_item (as it is when the tags load: online_games.added) */
	ONLINE_GAMES_ITEMS_MOST = 2 + ONLINE_GAMES_FIND_GAME_ADDED + ONLINE_GAMES_MAP_BROWSER_ADDED + ONLINE_GAMES_COOP_MOST +
		ONLINE_GAMES_FORGE_MOST,
#else
	ONLINE_GAMES_ITEMS_MOST = 1 + ONLINE_GAMES_MAP_BROWSER_ADDED + ONLINE_GAMES_COOP_MOST,
#endif
	/* the items' spacing (their vertical offset, -33) */
	ONLINE_GAMES_ROW = 33,
};

static struct
{
	long list_tag;
	long description_text_tag;
	struct ui_widget_child_reference *children;
	boolean described;
#ifdef HALO_CONSOLE_MAP_BROWSER
	boolean map_browser_described;
#endif
#ifdef HALO_GUIDE
	boolean delta_described;
	/* the DELTA row is in the list */
	boolean delta;
	boolean find_game_described;
	/* the FIND GAME row is in the list (not in the Shadowrun prototype's
	menus, which get ONLINE GAMES alone: shadowrun_mode.c) */
	boolean find_game;
#endif
	/* the items added (ONLINE GAMES, FIND GAME, ONLINE CO-OP, MAP BROWSER,
	FORGE, DELTA) */
	short added;
	/* the ONLINE CO-OP row is in the list (the Chupathingy menus') */
	boolean coop;
	boolean coop_described;
	/* the FORGE row is in the list (game.forge) */
	boolean forge;
	boolean forge_described;
	/* the menu as its tags have it (the list's own items, the screen and
	its line), for the rows to be put in again: online_games_refresh */
	struct ui_widget_child_reference *original_children;
	long screen_tag;
	long line_tag;
	/* the list's System Link item and its count of items, from the Xbox's
	(0 for its menu: only the Shadowrun prototype's R6 menus differ) */
	short system_link_shift;
	short items_shift;
	/* the list's first items left out (the Shadowrun prototype's 2004 and
	2005 menus: COOPERATIVE PLAY and SPLIT SCREEN), the menu's descriptions
	still the tags' own, by their first place */
	short hidden;
} online_games = { NONE, NONE, NULL, FALSE };

#define ONLINE_GAMES_SYSTEM_LINK (ONLINE_GAMES_XBOX_SYSTEM_LINK + online_games.system_link_shift)
#define ONLINE_GAMES_POSITION (ONLINE_GAMES_SYSTEM_LINK + 1)
#define ONLINE_GAMES_MENU_ITEMS (ONLINE_GAMES_XBOX_MENU_ITEMS + online_games.items_shift)
#ifdef HALO_GUIDE
#define FIND_GAME_POSITION (ONLINE_GAMES_POSITION + 1)
#endif
#define ONLINE_GAMES_ITEMS_ADDED online_games.added
/* (the places after ONLINE GAMES: FIND GAME's first, then ONLINE CO-OP's,
if it is there) */
#ifdef UI_WIDGET_COOP_ITEM
#define COOP_ITEM_POSITION (ONLINE_GAMES_POSITION + 1 + ONLINE_GAMES_FIND_GAME_ADDED)
#endif
#define MAP_BROWSER_POSITION (ONLINE_GAMES_POSITION + 1 + ONLINE_GAMES_FIND_GAME_ADDED + online_games.coop)
#define FORGE_ITEM_POSITION (ONLINE_GAMES_POSITION + 1 + ONLINE_GAMES_FIND_GAME_ADDED + online_games.coop + \
	ONLINE_GAMES_MAP_BROWSER_ADDED)
#define DELTA_ITEM_POSITION (ONLINE_GAMES_POSITION + 1 + ONLINE_GAMES_FIND_GAME_ADDED + online_games.coop + \
	ONLINE_GAMES_MAP_BROWSER_ADDED + online_games.forge)

#ifdef HALO_GAME_BROWSER
static void ui_widget_setup_entry_tags_loaded(void);
#endif
#ifdef HALO_GUIDE
static void ui_widget_main_quit_tags_loaded(void);
#endif

/* the Multiplayer menu's list with the rows added: the items after ONLINE
GAMES as they are now (the tags' own list: ui_widget_online_games_tags_loaded
with each map, and online_games_refresh) */
static void online_games_items_add(
	long list_tag,
	long screen_tag,
	long line_tag)
{
	struct ui_widget_definition *list;
	struct ui_widget_child_reference *old_children;
	struct ui_widget_child_reference *children;
	long index;

	online_games.list_tag = NONE;
	online_games.original_children = NULL;
	if (list_tag == NONE)
		return;
	list = tag_get(UI_WIDGET_DEFINITION_TAG, list_tag);
	online_games.system_link_shift = 0;
	online_games.items_shift = 0;
	online_games.hidden = 0;
	/* (port: the Shadowrun prototype's R6 menus, Halo Classic Hub's: System
	Link alone in the list) */
	if (shadowrun_mode_active() && list->child_widgets.count == 1)
	{
		online_games.system_link_shift = -ONLINE_GAMES_XBOX_SYSTEM_LINK;
		online_games.items_shift = 1 - ONLINE_GAMES_XBOX_MENU_ITEMS;
	}
	/* (not the menu this was made for: left as it is) */
	if (list->child_widgets.count != ONLINE_GAMES_MENU_ITEMS)
		return;
	/* (the tags are loaded again with each map: the last copy goes) */
	if (online_games.children)
		system_free(online_games.children);
#ifdef HALO_GUIDE
	{
		/* (menu_tags.c's: delta.menu_item, the menus' DELTA rows) */
		extern boolean pc_menu_delta_item_offered(void);

		online_games.delta = pc_menu_delta_item_offered();
	}
	online_games.added = (short)(ONLINE_GAMES_ITEMS_MOST - (online_games.delta ? 0 : 1));
#else
	online_games.added = ONLINE_GAMES_ITEMS_MOST;
#endif
#ifdef HALO_GAME_BROWSER
	{
		/* (the menus with GAME SETUP, which co-op's host flow goes
		through: the Chupathingy menus', and the Xbox's on the desktop) */
		extern boolean pc_menus_host_setup(void);

		online_games.coop = pc_menus_host_setup();
		if (!online_games.coop)
			online_games.added--;
	}
#elif defined(HALO_CONSOLE_NETWORK_COOP)
	/* (the console's menus are the Xbox's: the row is always there) */
	online_games.coop = TRUE;
#endif
	online_games.forge = FALSE;
#ifdef HALO_GUIDE
	online_games.find_game = TRUE;
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
	/* (new UI is the Chupathingy menus': the Xbox's stay as shipped) */
	{
		extern boolean pc_menus_chupathingy(void);

		online_games.forge = forge_offered() && pc_menus_chupathingy();
	}
	if (!online_games.forge)
		online_games.added--;
#endif
	/* (port: the Shadowrun prototype's own menus, FASA's: ONLINE GAMES
	alone, its games the game list's Shadowrun ones, browser_screen.c) */
	if (shadowrun_mode_active())
	{
#ifdef HALO_GUIDE
		online_games.delta = FALSE;
		online_games.find_game = FALSE;
#endif
		online_games.coop = FALSE;
		online_games.forge = FALSE;
		online_games.added = 1;
	}
	children = system_malloc((ONLINE_GAMES_MENU_ITEMS + ONLINE_GAMES_ITEMS_MOST) * sizeof(*children));
	online_games.children = children;
	if (!children)
		return;
	old_children = (struct ui_widget_child_reference *)xbox_pointer(list->child_widgets.address);
	csmemcpy(children, old_children, ONLINE_GAMES_POSITION * sizeof(*children));
	children[ONLINE_GAMES_POSITION] = old_children[ONLINE_GAMES_SYSTEM_LINK];
#ifdef HALO_GUIDE
	if (online_games.find_game)
		children[FIND_GAME_POSITION] = old_children[ONLINE_GAMES_SYSTEM_LINK];
#endif
#ifdef UI_WIDGET_COOP_ITEM
	if (online_games.coop)
		children[COOP_ITEM_POSITION] = old_children[ONLINE_GAMES_SYSTEM_LINK];
#endif
#ifdef HALO_CONSOLE_MAP_BROWSER
	children[MAP_BROWSER_POSITION] = old_children[ONLINE_GAMES_SYSTEM_LINK];
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
	if (online_games.forge)
		children[FORGE_ITEM_POSITION] = old_children[ONLINE_GAMES_SYSTEM_LINK];
#endif
#ifdef HALO_GUIDE
	if (online_games.delta)
		children[DELTA_ITEM_POSITION] = old_children[ONLINE_GAMES_SYSTEM_LINK];
#endif
	csmemcpy(&children[ONLINE_GAMES_POSITION + ONLINE_GAMES_ITEMS_ADDED], &old_children[ONLINE_GAMES_POSITION],
		(ONLINE_GAMES_MENU_ITEMS - ONLINE_GAMES_POSITION) * sizeof(*children));
	/* (each item's place is its own tag's bounds: the copies, and the items
	after them, each a row lower than the last) */
	for (index = ONLINE_GAMES_POSITION; index < ONLINE_GAMES_MENU_ITEMS + ONLINE_GAMES_ITEMS_ADDED; index++)
		children[index].vertical_offset += ONLINE_GAMES_ROW * (short)MIN(index - ONLINE_GAMES_POSITION + 1, ONLINE_GAMES_ITEMS_ADDED);
	list->child_widgets.address = XBOX_ADDRESS(children);
	list->child_widgets.count = ONLINE_GAMES_MENU_ITEMS + ONLINE_GAMES_ITEMS_ADDED;
	online_games.list_tag = list_tag;
	online_games.original_children = old_children;
	online_games.screen_tag = screen_tag;
	online_games.line_tag = line_tag;

	/* (port: the Shadowrun prototype's Multiplayer menu without co-op and
	split screen, neither of which it is made for here: the items before
	System Link left out, the rest each in the place of the one that many
	before it, and the line under them as much higher) */
	if (shadowrun_mode_active() && ONLINE_GAMES_SYSTEM_LINK > 0)
	{
		short hidden = ONLINE_GAMES_SYSTEM_LINK;
		short count = (short)list->child_widgets.count;
		short rise = 0;
		short place[ONLINE_GAMES_XBOX_MENU_ITEMS + ONLINE_GAMES_ITEMS_MOST];

		for (index = 0; index < count; index++)
		{
			place[index] = (short)(ui_widget_definition_get(children[index].widget_tag.index)->bounds.y0 +
				children[index].vertical_offset);
		}
		for (index = 0; index + hidden < count; index++)
		{
			short y0 = ui_widget_definition_get(children[index + hidden].widget_tag.index)->bounds.y0;

			children[index] = children[index + hidden];
			children[index].vertical_offset = (short)(place[index] - y0);
		}
		rise = (short)(place[count - 1] - place[count - 1 - hidden]);
		list->child_widgets.count = count - hidden;
		online_games.hidden = hidden;
		online_games.system_link_shift = (short)(online_games.system_link_shift - hidden);
		online_games.items_shift = (short)(online_games.items_shift - hidden);
		if (screen_tag != NONE && line_tag != NONE)
		{
			struct ui_widget_definition *screen = tag_get(UI_WIDGET_DEFINITION_TAG, screen_tag);
			struct ui_widget_child_reference *screen_children =
				(struct ui_widget_child_reference *)xbox_pointer(screen->child_widgets.address);

			for (index = 0; index < screen->child_widgets.count; index++)
			{
				if (screen_children[index].widget_tag.index == line_tag)
					screen_children[index].vertical_offset -= rise;
			}
		}
		shadowrun_mode_log("menus: COOPERATIVE PLAY and SPLIT SCREEN left out of the Multiplayer menu");
	}

	/* the line under the items, a row lower */
	if (screen_tag != NONE && line_tag != NONE)
	{
		struct ui_widget_definition *screen = tag_get(UI_WIDGET_DEFINITION_TAG, screen_tag);
		struct ui_widget_child_reference *screen_children =
			(struct ui_widget_child_reference *)xbox_pointer(screen->child_widgets.address);

		for (index = 0; index < screen->child_widgets.count; index++)
		{
			if (screen_children[index].widget_tag.index == line_tag)
				screen_children[index].vertical_offset += ONLINE_GAMES_ROW * ONLINE_GAMES_ITEMS_ADDED;
		}
	}
}

void ui_widget_online_games_tags_loaded(
	void)
{
	online_games.description_text_tag = tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_DESCRIPTION_TEXT);
	/* (port: the Shadowrun prototype's menus are its ui.map's as they are,
	no SETUP, with one row of ours in the Multiplayer menu: ONLINE GAMES,
	port/common/modes/shadowrun/game/shadowrun_mode.c) */
	if (shadowrun_mode_active())
	{
		online_games.list_tag = NONE;
		online_games.original_children = NULL;
#if defined(HALO_GAME_BROWSER) && defined(HALO_GUIDE)
		/* (and EDIT PROFILE's PROTOTYPE SETTINGS) */
		ui_widget_setup_entry_tags_loaded();
		online_games_items_add(tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_LIST),
			tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_SCREEN), tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_LINE));
		{
			long list_tag = tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_LIST);

			shadowrun_mode_log("menus: ONLINE GAMES %s the Multiplayer menu (its list has %ld items)",
				online_games.list_tag != NONE ? "added to" : "not added to",
				list_tag != NONE ? (long)ui_widget_definition_get(list_tag)->child_widgets.count : -1L);
		}
#endif
		return;
	}
#ifdef HALO_GAME_BROWSER
	/* (and the Xbox's EDIT PROFILE SETTINGS' SETUP, below) */
	ui_widget_setup_entry_tags_loaded();
#endif
#ifdef HALO_GUIDE
	/* (and the Xbox's main menu's QUIT) */
	ui_widget_main_quit_tags_loaded();
#endif
	online_games_items_add(tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_LIST),
		tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_SCREEN), tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_LINE));
}

#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
/* the Multiplayer menu about to open (tag_index, a screen loaded): its FORGE
row put in or taken out again when game.forge changed since the tags
loaded, so the Guide's FORGE shows at once (no copy of the menu is up as it
opens). The tags' own list and line are put back, then the rows added as
they are now (DELTA's too) */
static void online_games_refresh(
	long tag_index)
{
	extern boolean pc_menus_chupathingy(void);
	extern void platform_log(char const *format, ...);
	struct ui_widget_definition *list;

	if (online_games.list_tag == NONE || !online_games.original_children || tag_index != online_games.screen_tag ||
		shadowrun_mode_active() || (forge_offered() && pc_menus_chupathingy()) == online_games.forge)
	{
		return;
	}
	list = tag_get(UI_WIDGET_DEFINITION_TAG, online_games.list_tag);
	list->child_widgets.address = XBOX_ADDRESS(online_games.original_children);
	list->child_widgets.count = ONLINE_GAMES_MENU_ITEMS;
	if (online_games.screen_tag != NONE && online_games.line_tag != NONE)
	{
		struct ui_widget_definition *screen = tag_get(UI_WIDGET_DEFINITION_TAG, online_games.screen_tag);
		struct ui_widget_child_reference *screen_children =
			(struct ui_widget_child_reference *)xbox_pointer(screen->child_widgets.address);
		long index;

		for (index = 0; index < screen->child_widgets.count; index++)
		{
			if (screen_children[index].widget_tag.index == online_games.line_tag)
				screen_children[index].vertical_offset -= ONLINE_GAMES_ROW * ONLINE_GAMES_ITEMS_ADDED;
		}
	}
	online_games_items_add(online_games.list_tag, online_games.screen_tag, online_games.line_tag);
	platform_log("menus: FORGE %s the Multiplayer menu", online_games.forge ? "added to" : "taken out of");
}
#endif

static short ui_widget_list_position(
	struct widget_instance *widget)
{
	struct widget_instance *child;
	short position = 0;

	for (child = widget->parent->child; child && child != widget; child = child->next)
		position++;
	return child ? position : NONE;
}

#ifdef HALO_GUIDE
/* ---------- the Xbox's main menu's QUIT (the desktop's)

The Xbox's main menu (CAMPAIGN, MULTIPLAYER, SETTINGS) gets a QUIT row
under SETTINGS on the desktop, as the Chupathingy menus' main menu has
one: its last row, GAME DEMOS (which the Xbox hid with no demos on the
disc, and the port never had), is shown with QUIT's picture (menu_tags.c's
main_menu_quit_patch), and its A is this code's (the question box,
port/common/ui/game/menu_quit.c). The Xbox's menus alone; not in a game's tags,
nor under a map pack's own menus. */

#define MAIN_QUIT_ROW "ui\\shell\\main_menu\\main_menu_item_game_demos"

static struct
{
	long row_tag;
} main_quit = { NONE };

static void ui_widget_main_quit_tags_loaded(
	void)
{
	extern short pc_menus_set(void);
	extern char const *map_pack_menus(void);

	main_quit.row_tag = pc_menus_set() == 0 && !map_pack_menus() ?
		tag_loaded(UI_WIDGET_DEFINITION_TAG, MAIN_QUIT_ROW) : NONE;
}

/* whether the Xbox's main menu's GAME DEMOS is QUIT (disable_widget_if_no_
xdemos leaves it shown) */
boolean ui_widget_main_quit_shown(
	void)
{
	return main_quit.row_tag != NONE;
}

static boolean ui_widget_main_quit_row(
	struct widget_instance *widget)
{
	return main_quit.row_tag != NONE && widget && widget->definition_tag_index == main_quit.row_tag;
}

static boolean ui_widget_main_quit_item(
	struct widget_instance *widget)
{
	return ui_widget_main_quit_row(widget);
}
#endif

#ifdef HALO_GAME_BROWSER
/* ---------- MORE SETTINGS and SETUP (the Xbox's menus)

Rows of the Xbox's EDIT PROFILE SETTINGS, after CHANGE COLOR: MORE
SETTINGS, the Guide's settings on MENU STYLE (the way back to the
Chupathingy menus, and to the settings the Xbox's menus have no screen for:
#1210), and SETUP, back to the setup screen (port/common/ui/host/launcher.c), as
the Chupathingy menus have it (port/assets/menus/chupathingy/setup_entry.xml).
When the menus' tags load, the list gets a copy of CHANGE COLOR's row for
each, a row under it and under each other, and SAVE CHANGES and the line
over it move down as many rows; the copies' text, their A and their
descriptions are this code's, told apart by their place. Not in a game's
tags; MORE SETTINGS with the Guide (HALO_GUIDE), SETUP unless
launcher.menu_entry is false (pc_menu_setup_offered). */

#define SETUP_ENTRY_LIST "ui\\shell\\main_menu\\settings_select\\player_setup\\player_profile_edit\\profile_edit_select_list"
#define SETUP_ENTRY_MAIN_MENU "ui\\shell\\main_menu\\main_menu"
#define SETUP_ENTRY_SCREEN "ui\\shell\\main_menu\\settings_select\\player_setup\\player_profile_edit\\player_profile_edit_screen"
#define SETUP_ENTRY_LINE "ui\\shell\\main_menu\\blueline"

enum
{
	/* the Xbox's rows: CHANGE NAME, CONTROLLER SETUP, ADVANCED SETUP,
	CHANGE COLOR, SAVE CHANGES */
	SETUP_ENTRY_ROWS = 5,
	SETUP_ENTRY_COPIED = 3,
	SETUP_ENTRY_SAVE = 4,
	SETUP_ENTRY_POSITION = 4,
	/* (the rows put in, in their order) */
	_setup_entry_more_settings = 0,
	_setup_entry_setup,
	/* (port: the Shadowrun prototype's menus' one row, PROTOTYPE SETTINGS:
	shadowrun_abilities.c's screen) */
	_setup_entry_prototype,
	NUMBER_OF_SETUP_ENTRIES,
};

static struct
{
	long list_tag;
	long description_text_tag;
	struct ui_widget_child_reference *children;
	/* the rows put in, in their order, and which one is described (NONE: none) */
	short count;
	short kinds[NUMBER_OF_SETUP_ENTRIES];
	short described;
} setup_entry = { NONE, NONE, NULL, 0, { 0 }, NONE };

static void ui_widget_setup_entry_tags_loaded(
	void)
{
	extern short pc_menus_set(void);
	extern boolean pc_menu_setup_offered(void);
	long list_tag = tag_loaded(UI_WIDGET_DEFINITION_TAG, SETUP_ENTRY_LIST);
	struct ui_widget_definition *list;
	struct ui_widget_child_reference *old_children;
	struct ui_widget_child_reference *children;
	long screen_tag = tag_loaded(UI_WIDGET_DEFINITION_TAG, SETUP_ENTRY_SCREEN);
	long line_tag = tag_loaded(UI_WIDGET_DEFINITION_TAG, SETUP_ENTRY_LINE);
	short row, count = 0;
	long index;

	setup_entry.list_tag = NONE;
	setup_entry.description_text_tag = NONE;
	if (shadowrun_mode_active())
		setup_entry.kinds[count++] = _setup_entry_prototype;
	else
	{
#ifdef HALO_GUIDE
		setup_entry.kinds[count++] = _setup_entry_more_settings;
#endif
		if (pc_menu_setup_offered())
			setup_entry.kinds[count++] = _setup_entry_setup;
	}
	setup_entry.count = count;
	/* (the Xbox's menus' alone, at the main menu's) */
	if (pc_menus_set() != 0 || !count || list_tag == NONE ||
		tag_loaded(UI_WIDGET_DEFINITION_TAG, SETUP_ENTRY_MAIN_MENU) == NONE)
	{
		return;
	}
	list = tag_get(UI_WIDGET_DEFINITION_TAG, list_tag);
	if (list->child_widgets.count != SETUP_ENTRY_ROWS)
	{
		if (shadowrun_mode_active())
			shadowrun_mode_log("menus: no PROTOTYPE SETTINGS (EDIT PROFILE's list has %ld rows)", (long)list->child_widgets.count);
		return;
	}
	if (setup_entry.children)
		system_free(setup_entry.children);
	setup_entry.children = NULL;
	old_children = (struct ui_widget_child_reference *)xbox_pointer(list->child_widgets.address);
	/* (a row: as far as CHANGE COLOR's is under the row before it) */
	row = (short)(ui_widget_definition_get(old_children[SETUP_ENTRY_COPIED].widget_tag.index)->bounds.y0 -
		ui_widget_definition_get(old_children[SETUP_ENTRY_COPIED - 1].widget_tag.index)->bounds.y0);
	if (row <= 0 || row > 60)
		return;
	children = system_malloc((SETUP_ENTRY_ROWS + count) * sizeof(*children));
	setup_entry.children = children;
	if (!children)
		return;
	csmemcpy(children, old_children, SETUP_ENTRY_POSITION * sizeof(*children));
	for (index = 0; index < count; index++)
	{
		children[SETUP_ENTRY_POSITION + index] = old_children[SETUP_ENTRY_COPIED];
		children[SETUP_ENTRY_POSITION + index].vertical_offset += (short)(row * (index + 1));
	}
	children[SETUP_ENTRY_POSITION + count] = old_children[SETUP_ENTRY_SAVE];
	children[SETUP_ENTRY_POSITION + count].vertical_offset += (short)(row * count);
	list->child_widgets.address = XBOX_ADDRESS(children);
	list->child_widgets.count = SETUP_ENTRY_ROWS + count;
	setup_entry.list_tag = list_tag;
	if (shadowrun_mode_active())
		shadowrun_mode_log("menus: PROTOTYPE SETTINGS added to EDIT PROFILE");
	/* the line over SAVE CHANGES, as many rows lower */
	if (screen_tag != NONE && line_tag != NONE)
	{
		struct ui_widget_definition *screen = tag_get(UI_WIDGET_DEFINITION_TAG, screen_tag);
		struct ui_widget_child_reference *screen_children =
			(struct ui_widget_child_reference *)xbox_pointer(screen->child_widgets.address);

		for (index = 0; index < screen->child_widgets.count; index++)
		{
			if (screen_children[index].widget_tag.index == line_tag)
				screen_children[index].vertical_offset += (short)(row * count);
		}
	}
}

static boolean ui_widget_setup_entry_list(
	struct widget_instance *widget)
{
	return setup_entry.list_tag != NONE && widget && widget->definition_tag_index == setup_entry.list_tag;
}

/* which row put in a widget is (_setup_entry_more_settings, _setup_entry_setup),
or NONE */
static short ui_widget_setup_entry_kind(
	struct widget_instance *widget)
{
	short position = 0;
	struct widget_instance *child;

	if (setup_entry.list_tag == NONE || !widget || !widget->parent ||
		widget->parent->definition_tag_index != setup_entry.list_tag)
	{
		return NONE;
	}
	for (child = widget->parent->child; child && child != widget; child = child->next)
		position++;
	if (!child || position < SETUP_ENTRY_POSITION || position >= SETUP_ENTRY_POSITION + setup_entry.count)
		return NONE;
	return setup_entry.kinds[position - SETUP_ENTRY_POSITION];
}

static boolean ui_widget_setup_entry_item(
	struct widget_instance *widget)
{
	return ui_widget_setup_entry_kind(widget) != NONE;
}

/* the row's words and its description's. The setup screen's row is SETUP
here: the Xbox's own third row is already ADVANCED SETUP (its controls), so
the Chupathingy menus' name for it would show twice */
static wchar_t const *ui_widget_setup_entry_label(
	short kind)
{
	if (kind == _setup_entry_prototype)
		return L"PROTOTYPE SETTINGS";
	return kind == _setup_entry_more_settings ? L"MORE SETTINGS" : L"SETUP";
}

static wchar_t const *ui_widget_setup_entry_words(
	short kind)
{
	if (kind == _setup_entry_prototype)
		return L"Looks, game options\r\nand extras.";
	return kind == _setup_entry_more_settings ? L"Menu style and the\r\nGuide's settings." :
		L"Opens the setup screen.\r\nChupathingy restarts.";
}

/* the list's description for its focused item (ui_widget_game_data_input_
functions.c): a row put in's words, the picture left as it was; SAVE
CHANGES' own after them */
short ui_widget_setup_entry_description(
	struct widget_instance *list_widget,
	short index)
{
	setup_entry.described = NONE;
	if (!ui_widget_setup_entry_list(list_widget) || index < SETUP_ENTRY_POSITION)
		return index;
	if (index >= SETUP_ENTRY_POSITION + setup_entry.count)
		return (short)(index - setup_entry.count);
	if (list_widget->parameters.list.extended_description && list_widget->parameters.list.extended_description->child &&
		list_widget->parameters.list.extended_description->child->next)
	{
		/* (its text, then its picture: player_profile_edit_select_menu_update_
		extended_description's) */
		setup_entry.description_text_tag =
			list_widget->parameters.list.extended_description->child->definition_tag_index;
	}
	setup_entry.described = setup_entry.kinds[index - SETUP_ENTRY_POSITION];
	return NONE;
}
#endif

boolean ui_widget_online_games_list(
	struct widget_instance *widget)
{
#ifdef HALO_GAME_BROWSER
	/* (SETUP's list too: a copied row, the same) */
	if (ui_widget_setup_entry_list(widget))
		return TRUE;
#endif
	return online_games.list_tag != NONE && widget && widget->definition_tag_index == online_games.list_tag;
}

boolean ui_widget_online_games_item(
	struct widget_instance *widget)
{
	return online_games.list_tag != NONE && widget && widget->parent &&
		widget->parent->definition_tag_index == online_games.list_tag &&
		ui_widget_list_position(widget) == ONLINE_GAMES_POSITION;
}

#ifdef UI_WIDGET_COOP_ITEM
/* the Multiplayer menu's ONLINE CO-OP (a copy of System Link's item) */
boolean ui_widget_coop_item(
	struct widget_instance *widget)
{
	return online_games.list_tag != NONE && online_games.coop && widget && widget->parent &&
		widget->parent->definition_tag_index == online_games.list_tag &&
		ui_widget_list_position(widget) == COOP_ITEM_POSITION;
}
#endif

#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
/* the Multiplayer menu's FORGE (a copy of System Link's item) */
static boolean ui_widget_forge_item(
	struct widget_instance *widget)
{
	return online_games.list_tag != NONE && online_games.forge && widget && widget->parent &&
		widget->parent->definition_tag_index == online_games.list_tag &&
		ui_widget_list_position(widget) == FORGE_ITEM_POSITION;
}
#endif

#ifdef HALO_GUIDE
/* the Multiplayer menu's FIND GAME (a copy of System Link's item) */
static boolean ui_widget_find_game_item(
	struct widget_instance *widget)
{
	return online_games.list_tag != NONE && online_games.find_game && widget && widget->parent &&
		widget->parent->definition_tag_index == online_games.list_tag &&
		ui_widget_list_position(widget) == FIND_GAME_POSITION;
}

/* the Multiplayer menu's DELTA (a copy of System Link's item) */
boolean ui_widget_delta_item(
	struct widget_instance *widget)
{
	return online_games.list_tag != NONE && online_games.delta && widget && widget->parent &&
		widget->parent->definition_tag_index == online_games.list_tag &&
		ui_widget_list_position(widget) == DELTA_ITEM_POSITION;
}
#endif

#ifdef HALO_CONSOLE_ONLINE_GAMES
#ifdef HALO_CONSOLE_MAP_BROWSER
boolean ui_widget_map_browser_item(
	struct widget_instance *widget)
{
	return online_games.list_tag != NONE && widget && widget->parent &&
		widget->parent->definition_tag_index == online_games.list_tag &&
		ui_widget_list_position(widget) == MAP_BROWSER_POSITION;
}
#endif

/* the menu's fonts, for the console's ONLINE GAMES screen
(port/xbox/game/xbox_browser_screen.c), so it reads as the menus do: the
items' (System Link's) for headings, the description's for the rest; NONE
before the tags load */
long ui_widget_online_games_font(
	boolean heading)
{
	if (heading && online_games.list_tag != NONE && online_games.children)
	{
		long item_tag = online_games.children[ONLINE_GAMES_SYSTEM_LINK].widget_tag.index;

		if (item_tag != NONE)
			return ui_widget_definition_get(item_tag)->text_font.index;
	}
	if (online_games.description_text_tag != NONE)
		return ui_widget_definition_get(online_games.description_text_tag)->text_font.index;
	return NONE;
}
#endif

#ifdef UI_WIDGET_COOP_ITEM
/* (ui_widget_event_handler_functions.c's) */
boolean ui_online_games_start_server(void);

/* Online Games' Y (browser_screen.c): a game of this machine's, as System
Link's Y makes one: on maps that play multiplayer with the others, the
server started, then the new game's map chosen, whose B goes back to the
Multiplayer menu (which ends the game, ui_widget_event_handler_functions.c) */
static boolean ui_widget_online_games_create_game_at(short position);

boolean ui_widget_online_games_create_game(
	void)
{
	return ui_widget_online_games_create_game_at(ONLINE_GAMES_POSITION);
}

#ifdef HALO_GAME_BROWSER
/* the game list's CREATE GAME (browser_screen.c's Y): B back out of the host
flow (Select Map, GAME SETUP) to the Multiplayer menu opens the game list
again, where CREATE GAME was pressed; the lobby opened (the game made), it
doesn't. (The builds with the Guide's menus, which have the screens to
follow: not the dedicated server) */
#if defined(HALO_GUIDE) && (!defined(HALO_MCC) || HALO_MCC)
#define ONLINE_GAMES_CREATE_BACK 1

static enum
{
	_create_back_none,
	/* (Select Map asked for, still to open over the Multiplayer menu) */
	_create_back_opening,
	_create_back_in_flow,
} online_games_create_back;

long ui_widget_port_active_screen_tag(void);
#endif

boolean ui_widget_online_games_create_game_from_list(
	void)
{
	boolean created = ui_widget_online_games_create_game();

#ifdef ONLINE_GAMES_CREATE_BACK
	online_games_create_back = created ? _create_back_opening : _create_back_none;
#endif
	return created;
}

#ifdef ONLINE_GAMES_CREATE_BACK
/* each frame, before the game list's own */
static void online_games_create_back_update(
	void)
{
	long up;

	if (online_games_create_back == _create_back_none || browser_screen_active())
		return;
	up = ui_widget_port_active_screen_tag();
	if (up == NONE)
		return;
	if (up == tag_loaded(UI_WIDGET_DEFINITION_TAG,
		"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\connected_pregame_screen"))
	{
		online_games_create_back = _create_back_none;
	}
	else if (up != tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_SCREEN))
		online_games_create_back = _create_back_in_flow;
	else if (online_games_create_back == _create_back_in_flow && !menu_screens_active())
	{
		online_games_create_back = _create_back_none;
		browser_screen_open();
	}
}
#endif
#endif

#ifdef UI_WIDGET_COOP_ITEM
/* ONLINE CO-OP's: the same, with the Multiplayer menu under it on ONLINE
CO-OP, which Select Map's B goes back to */
boolean ui_widget_online_games_create_coop_game(
	void)
{
#ifndef HALO_GAME_BROWSER
	/* (a console's: the lobby opens on the multiplayer map used last, else
	Derelict, which the game then leaves for the level chosen. Without that
	map, on the campaign's first level it has, so co-op needs the campaign's
	maps alone) */
	{
		char const *lobby_map = main_get_multiplayer_map_name();
		char const *level_name;
		short level;

		if (!lobby_map || !lobby_map[0])
			lobby_map = "levels\\test\\carousel\\carousel";
		for (level = 0; !cache_files_map_installed(lobby_map) && (level_name = main_get_solo_level_name(level)) != NULL;
			level++)
		{
			if (cache_files_map_installed(level_name))
			{
				main_set_multiplayer_map_name(level_name);
				break;
			}
		}
	}
#endif
	return ui_widget_online_games_create_game_at(online_games.coop ? COOP_ITEM_POSITION : ONLINE_GAMES_POSITION);
}

/* whether the map select opening is ONLINE CO-OP's: the screen under it in
the first player's history is the Multiplayer menu on ONLINE CO-OP, as on
the way in and back from GAME SETUP */
boolean ui_widget_port_map_select_over_coop(
	void)
{
	struct widget_stack_node *under = widget_globals.widget_stack[0];

	return online_games.coop && under && under->data.previous_widget_tag != NONE &&
		under->data.previous_widget_tag == tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_SCREEN) &&
		under->data.focused_child_index == COOP_ITEM_POSITION;
}
#endif

static boolean ui_widget_online_games_create_game_at(
	short position)
{
	long map_select = tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_MAP_SELECT);
	long screen = tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_SCREEN);
	char build[0x20];

	if (map_select == NONE || screen == NONE)
		return FALSE;
	if (!cache_files_multiplayer_region(build))
	{
		cache_files_show_multiplayer_unavailable(NULL, build);
		return FALSE;
	}
	if (!ui_online_games_start_server())
		return FALSE;
	return ui_widget_load_by_name_or_tag(NULL, map_select, NULL, NONE, screen, online_games.list_tag,
		position) != NULL;
}
#endif

/* the Multiplayer menu's description for its focused item
(ui_widget_game_data_input_functions.c): ONLINE GAMES shows System Link's
picture and its own words, and the items after it their own */
short ui_widget_online_games_description(
	struct widget_instance *list_widget,
	short index)
{
	online_games.described = FALSE;
#ifdef HALO_CONSOLE_MAP_BROWSER
	online_games.map_browser_described = FALSE;
#endif
#ifdef HALO_GUIDE
	online_games.delta_described = FALSE;
	online_games.find_game_described = FALSE;
#endif
	online_games.coop_described = FALSE;
	online_games.forge_described = FALSE;
	if (online_games.list_tag == NONE || list_widget->definition_tag_index != online_games.list_tag)
		return index;
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
	if (online_games.forge && index == FORGE_ITEM_POSITION)
	{
		online_games.forge_described = TRUE;
		return (short)(ONLINE_GAMES_SYSTEM_LINK + online_games.hidden);
	}
#endif
#ifdef UI_WIDGET_COOP_ITEM
	if (online_games.coop && index == COOP_ITEM_POSITION)
	{
		online_games.coop_described = TRUE;
		return (short)(ONLINE_GAMES_SYSTEM_LINK + online_games.hidden);
	}
#endif
	if (index == ONLINE_GAMES_POSITION)
	{
		online_games.described = TRUE;
		return (short)(ONLINE_GAMES_SYSTEM_LINK + online_games.hidden);
	}
#ifdef HALO_GUIDE
	if (online_games.find_game && index == FIND_GAME_POSITION)
	{
		online_games.find_game_described = TRUE;
		return (short)(ONLINE_GAMES_SYSTEM_LINK + online_games.hidden);
	}
#endif
#ifdef HALO_CONSOLE_MAP_BROWSER
	if (index == MAP_BROWSER_POSITION)
	{
		online_games.map_browser_described = TRUE;
		return (short)(ONLINE_GAMES_SYSTEM_LINK + online_games.hidden);
	}
#endif
#ifdef HALO_GUIDE
	if (online_games.delta && index == DELTA_ITEM_POSITION)
	{
		online_games.delta_described = TRUE;
		return (short)(ONLINE_GAMES_SYSTEM_LINK + online_games.hidden);
	}
#endif
	return (short)((index > ONLINE_GAMES_POSITION ? index - ONLINE_GAMES_ITEMS_ADDED : index) + online_games.hidden);
}
#endif

/* port: an event handler's "replace with other widget", the new widget
(loaded beside it) put in the widget's place among its parent and siblings,
the widget unlinked to be deleted; the Xbox's did it in
event_handler_dispatch, which still does, and ui_widget_port_replace too */
static void widget_instance_take_place_of(
	struct widget_instance *new_widget,
	struct widget_instance *widget)
{
	struct widget_instance *parent = widget->parent;
	struct widget_instance *next = widget->next;
	struct widget_instance *previous = widget->previous;
	long widget_index;

	if (new_widget->previous)
		new_widget->previous->next = NULL;
	new_widget->previous = NULL;
	new_widget->parent = NULL;
	new_widget->horizontal_offset += widget->horizontal_offset;
	new_widget->vertical_offset += widget->vertical_offset;
	if (parent)
	{
		new_widget->parent = parent;
		if (parent->child == widget)
			parent->child = new_widget;
		if (parent->focused_child == widget)
			parent->focused_child = new_widget;
	}
	if (next)
	{
		match_assert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			3721,
			next->previous == widget);
		next->previous = new_widget;
	}
	new_widget->next = next;
	if (previous)
	{
		match_assert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			3728,
			previous->next == widget);
		previous->next = new_widget;
	}
	new_widget->previous = previous;
	for (widget_index = 0;
		widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		widget_index++)
	{
		if (widget_globals.active_widgets[widget_index] == new_widget)
		{
			widget_globals.active_widgets[widget_index] = NULL;
			break;
		}
	}
	widget->previous = NULL;
	widget->next = NULL;
	widget->parent = NULL;
}

static void event_handler_dispatch(
	struct widget_instance *widget,
	struct ui_widget_definition *definition,
	struct event_record *event,
	struct ui_widget_event_handler_reference *handler,
	boolean *calling_widget_deleted)
{
	boolean widget_deleted = FALSE;
	boolean success = TRUE;
	boolean function_failed = FALSE;
	long audio_feedback = _ui_audio_feedback_none;
	boolean close_widget_after = FALSE;
	boolean close_current = FALSE;
	boolean close_all = FALSE;

#if defined(HALO_MAP_LIST) && !defined(HALO_GAME_BROWSER) && defined(HALO_CONSOLE_NETWORK_COOP)
	/* the difficulty screen of a console's ONLINE CO-OP: the co-op game on
	the level chosen (ui_widget_event_handler_functions.c) */
	{
		extern boolean ui_widget_port_console_cooperative_difficulty(struct widget_instance *widget,
			boolean *widget_deleted);

		if ((handler->event_type == _gamepad_analog_button_a || handler->event_type == _gamepad_binary_button_start) &&
			ui_widget_port_console_cooperative_difficulty(widget, calling_widget_deleted))
			return;
	}
#endif
#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_ONLINE_GAMES)
	/* ONLINE GAMES (System Link's item copied): the game list's screen, not
	System Link's */
	if (ui_widget_online_games_item(widget) &&
		(handler->event_type == _gamepad_analog_button_a || handler->event_type == _gamepad_binary_button_start))
	{
		ui_play_audio_feedback_sound(_ui_audio_feedback_forward);
		browser_screen_open();
		return;
	}
	/* (Gearbox's SERVER BROWSER too: one game list in every menu set, not
	Halo PC's own Server Browser screen. Its LAN and DIRECT LINK keep their
	Join Game screen) */
	if (widget->name && pc_menu_tag(widget->definition_tag_index) &&
		strstr(widget->name, "multiplayer_type_join_internet") &&
		(handler->event_type == _gamepad_analog_button_a || handler->event_type == _gamepad_binary_button_start))
	{
		ui_play_audio_feedback_sound(_ui_audio_feedback_forward);
		browser_screen_open();
		return;
	}
#ifdef UI_WIDGET_COOP_ITEM
	/* ONLINE CO-OP (System Link's item copied): Create Game's host flow, on
	the campaign's first level, none of System Link's other buttons */
	if (ui_widget_coop_item(widget))
	{
		if (handler->event_type == _gamepad_analog_button_a || handler->event_type == _gamepad_binary_button_start)
		{
#ifdef HALO_GAME_BROWSER
			extern boolean pc_menus_coop_online(void);

			if (pc_menus_coop_online())
				ui_play_audio_feedback_sound(_ui_audio_feedback_forward);
#else
			/* (a console's: the server started and Select Map on the
			campaign's levels, ui_widget_event_handler_functions.c) */
			ui_play_audio_feedback_sound(ui_widget_online_games_create_coop_game() ?
				_ui_audio_feedback_forward : _ui_audio_feedback_flag_failure);
#endif
		}
		return;
	}
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
	/* FORGE (System Link's item copied): the Forge lobby over the menu, and
	none of System Link's other buttons */
	if (ui_widget_forge_item(widget))
	{
		if (handler->event_type == _gamepad_analog_button_a || handler->event_type == _gamepad_binary_button_start)
		{
			ui_play_audio_feedback_sound(_ui_audio_feedback_forward);
			forge_menu_open_lobby();
		}
		return;
	}
#endif
#ifdef HALO_GUIDE
	/* FIND GAME (System Link's item copied): matchmaking's screen over the
	menu, when it can search or shows a search; else the error sound (its
	description says why), and none of System Link's other buttons */
	/* QUIT (the Xbox's main menu's SETTINGS copied): the question over the
	menu, as the Chupathingy menus' QUIT asks it; none of SETTINGS' buttons */
	if (ui_widget_main_quit_item(widget))
	{
		if (handler->event_type == _gamepad_analog_button_a || handler->event_type == _gamepad_binary_button_start)
		{
			extern boolean menu_quit_open(void);

			ui_play_audio_feedback_sound(menu_quit_open() ? _ui_audio_feedback_forward :
				_ui_audio_feedback_flag_failure);
		}
		return;
	}
	if (ui_widget_find_game_item(widget))
	{
		if (handler->event_type == _gamepad_analog_button_a || handler->event_type == _gamepad_binary_button_start)
		{
			extern boolean menu_find_game_open(void);

			ui_play_audio_feedback_sound(menu_find_game_open() ? _ui_audio_feedback_forward :
				_ui_audio_feedback_flag_failure);
		}
		return;
	}
	/* DELTA (System Link's item copied): DELTA over the menu, on PARTY */
	if (ui_widget_delta_item(widget) &&
		(handler->event_type == _gamepad_analog_button_a || handler->event_type == _gamepad_binary_button_start))
	{
		extern void guide_open_party(void);

		ui_play_audio_feedback_sound(_ui_audio_feedback_forward);
		guide_open_party();
		return;
	}
#endif
#ifdef HALO_GAME_BROWSER
	/* MORE SETTINGS and SETUP (CHANGE COLOR's row copied): the Guide's
	settings on MENU STYLE, or the setup screen; none of CHANGE COLOR's */
	if (ui_widget_setup_entry_item(widget))
	{
		if (handler->event_type == _gamepad_analog_button_a || handler->event_type == _gamepad_binary_button_start)
		{
			extern boolean pc_menu_setup_open(void);

			if (ui_widget_setup_entry_kind(widget) == _setup_entry_prototype)
			{
				extern boolean shadowrun_settings_open(void);

				ui_play_audio_feedback_sound(shadowrun_settings_open() ? _ui_audio_feedback_forward :
					_ui_audio_feedback_flag_failure);
				return;
			}
			ui_play_audio_feedback_sound(_ui_audio_feedback_forward);
#ifdef HALO_GUIDE
			if (ui_widget_setup_entry_kind(widget) == _setup_entry_more_settings)
			{
				extern void guide_open_setting(char const *key);

				guide_open_setting("display.menus");
			}
			else
#endif
				pc_menu_setup_open();
		}
		return;
	}
#endif
#ifdef HALO_CONSOLE_MAP_BROWSER
	/* MAP BROWSER (the same copy): its own screen, and none of System Link's
	other buttons */
	if (ui_widget_map_browser_item(widget))
	{
		if (handler->event_type == _gamepad_analog_button_a || handler->event_type == _gamepad_binary_button_start)
		{
			extern void maps_screen_open(void);

			ui_play_audio_feedback_sound(_ui_audio_feedback_forward);
			maps_screen_open();
			return;
		}
		if (handler->event_type == _gamepad_analog_button_y || handler->event_type == _gamepad_analog_button_x)
			return;
	}
#endif
#endif
	if (TEST_FLAG(handler->flags, _event_handler_run_scenario_script_bit) &&
		handler->script[0])
	{
		if (!hs_evaluate_by_name(handler->script) &&
			/* port: Stubbs mode's own (port/linux/game/stubbs_multiplayer.c) */
			!(stubbs_mode_active() && stubbs_multiplayer_widget_script(handler->script)))
		{
			error(_error_silent, "failed to run ui widget event script '%s'", handler->script);
		}
	}
	if (TEST_FLAG(handler->flags, _event_handler_run_function_bit) &&
		!widget_deleted &&
		!ui_widget_event_handler_function_invoke(
			widget,
			event,
			handler->function,
			&widget_deleted))
	{
		error(_error_silent, "event handler function failed");
		function_failed = TRUE;
	}
	else
	{
		if (TEST_FLAG(handler->flags, _event_handler_give_focus_to_widget_bit) &&
			!widget_deleted)
		{
			if (handler->widget_tag.index != NONE)
			{
				widget_instance_give_focus_by_tag(
					widget,
					handler->widget_tag.index,
					widget->local_player_index);
				audio_feedback = _ui_audio_feedback_cursor;
			}
			else
			{
				error(
					_error_silent,
					"failed to give focus to a widget because event_handler->ui_widget_tag == NONE");
				success = FALSE;
			}
		}
		if (TEST_FLAG(handler->flags, _event_handler_reload_self_bit) &&
			!widget_deleted)
		{
			widget_instance_reload_recursive(widget);
		}
		if (TEST_FLAG(handler->flags, _event_handler_reload_widget_bit) &&
			!widget_deleted)
		{
			if (handler->widget_tag.index != NONE)
			{
				ui_widget_reload_by_tag(handler->widget_tag.index);
			}
			else
			{
				error(
					_error_silent,
					"failed to reload widget because event_handler->ui_widget_tag == NONE");
				success = FALSE;
			}
		}
		if (TEST_FLAG(handler->flags, _event_handler_close_current_widget_bit) &&
			!widget_deleted)
		{
			close_widget_after = TRUE;
		}
		if (TEST_FLAG(handler->flags, _event_handler_close_other_widget_bit) &&
			!widget_deleted &&
			handler->widget_tag.index != NONE)
		{
			struct widget_instance *other_widget =
				widget_instance_find_by_tag_index(handler->widget_tag.index);

			if (other_widget)
			{
				if (other_widget == widget)
					close_current = TRUE;
				else
					ui_widget_delete(other_widget);
			}
			else
			{
				error(
					_error_silent,
					"failed to close widget because event_handler->ui_widget_tag == NONE");
				success = FALSE;
			}
		}
		if (TEST_FLAG(handler->flags, _event_handler_close_all_widgets_bit) &&
			!widget_deleted)
		{
			close_all = TRUE;
		}
		/* port: not from a widget its function deleted (it went back:
		menu_functions.c's profile_save_changes), which the Xbox's opened
		from regardless */
#ifdef HALO_GAME_BROWSER
		/* port: SELECT PROFILE over a game's preview (lobby_screen.c's ADD
		PLAYERS): its last A goes back to the preview, not on to System
		Link's game list */
		if (TEST_FLAG(handler->flags, _event_handler_open_widget_bit) &&
			!widget_deleted && lobby_screen_adding_players() &&
			handler->widget_tag.index != NONE &&
			handler->widget_tag.index == tag_loaded(UI_WIDGET_DEFINITION_TAG,
				"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\server_list\\server_list_screen"))
		{
			if (lobby_screen_add_players_finish(widget_instance_get_topmost_parent(widget),
				event ? event->controller_index : NONE))
			{
				ui_play_audio_feedback_sound(_ui_audio_feedback_forward);
				widget_instance_go_back_to_previous(widget);
				widget_deleted = TRUE;
			}
			*calling_widget_deleted = widget_deleted;
			return;
		}
#endif
		/* MCC New Game can synchronously close every widget. Finish the event
		with its deletion result before any navigation can reuse that tree. */
		{
			if (TEST_FLAG(handler->flags, _event_handler_open_widget_bit) &&
				!widget_deleted && handler->widget_tag.index != NONE &&
				mcc_ui_new_game(widget, &widget_deleted))
			{
				*calling_widget_deleted = widget_deleted;
				return;
			}
		}
#ifdef HALO_GUIDE
		/* port: a handler of the Chupathingy menus (or one they added to the
		Xbox's: System Link's X, DIRECT IP) that opens a screen drawn
		on the overlay (Video, Audio or Network Setup from SETTINGS' rows,
		QUIT from the main menu's row or its B), after its function ran:
		that screen instead, when display.menus_engine says so
		(menu_screens.c) */
		if (TEST_FLAG(handler->flags, _event_handler_open_widget_bit) &&
			!widget_deleted && handler->widget_tag.index != NONE &&
			(pc_menu_tag(widget->definition_tag_index) || ui_widget_port_opens_menus_screen(handler->widget_tag.index)) &&
			menu_screens_open_in_place_of(tag_get_name(handler->widget_tag.index)))
		{
			ui_play_audio_feedback_sound(_ui_audio_feedback_forward);
			*calling_widget_deleted = widget_deleted;
			return;
		}
#endif
		if (TEST_FLAG(handler->flags, _event_handler_open_widget_bit) &&
			!widget_deleted &&
			handler->widget_tag.index != NONE)
		{
			if (!ui_widget_launch_widget(widget, handler->widget_tag.index))
			{
				error(_error_silent, "event handler failed to spawn widget");
				success = FALSE;
			}
			else
			{
				if (audio_feedback == _ui_audio_feedback_none)
					audio_feedback = _ui_audio_feedback_forward;
				widget_deleted = TRUE;
			}
		}
		if (TEST_FLAG(handler->flags, _event_handler_replace_with_other_widget_bit) &&
			!widget_deleted &&
			handler->widget_tag.index != NONE)
		{
			struct widget_instance *new_widget = ui_widget_load_by_name_or_tag(
				NULL,
				handler->widget_tag.index,
				widget,
				widget->local_player_index,
				NONE,
				NONE,
				NONE);

			if (new_widget)
			{
				/* port: widget_instance_take_place_of, which
				ui_widget_port_replace shares */
				widget_instance_take_place_of(new_widget, widget);
				if (audio_feedback == _ui_audio_feedback_none)
					audio_feedback = _ui_audio_feedback_forward;
				close_current = TRUE;
			}
			else
			{
				error(
					_error_silent,
					"failed to open widget because the specified widget tag was not found");
				success = FALSE;
			}
		}
		if (TEST_FLAG(handler->flags, _event_handler_go_back_to_previous_widget_bit))
		{
			widget_instance_go_back_to_previous(widget);
			if (audio_feedback == _ui_audio_feedback_none)
				audio_feedback = _ui_audio_feedback_back;
			widget_deleted = TRUE;
		}
		if (handler->sound_effect.index != NONE)
			unspatialized_impulse_sound_new(handler->sound_effect.index, 1.0f);
		if (close_all)
		{
			long widget_index;

			for (widget_index = 0;
				widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
				widget_index++)
			{
				if (widget_globals.active_widgets[widget_index])
					ui_widget_delete(widget_globals.active_widgets[widget_index]);
				while (widget_globals.widget_stack[widget_index])
				{
					struct widget_stack_data data;

					pop_widget(&widget_globals.widget_stack[widget_index], &data);
				}
			}
			widget_deleted = TRUE;
		}
		else if (close_widget_after)
		{
			ui_widget_delete(widget_instance_get_topmost_parent(widget));
			widget_deleted = TRUE;
		}
		else if (close_current)
		{
			ui_widget_delete(widget);
			widget_deleted = TRUE;
		}
	}
	if (!success || function_failed)
	{
		if (TEST_FLAG(handler->flags, _event_handler_look_for_conditional_widget_on_failure_bit))
		{
			long conditional_index;

			for (conditional_index = 0;
				conditional_index < definition->conditional_widgets.count;
				conditional_index++)
			{
				struct ui_widget_conditional_reference *conditional =
					(struct ui_widget_conditional_reference *)xbox_pointer(definition->conditional_widgets.address) +
					conditional_index;

				if (function_failed == TRUE &&
					TEST_FLAG(
						conditional->flags,
						_conditional_widget_load_if_event_handler_function_fails_bit))
				{
					if (!widget_deleted)
					{
						if (conditional->widget_tag.index != NONE)
						{
							if (!ui_widget_launch_widget(widget, conditional->widget_tag.index))
								error(_error_silent, "condition handler failed to spawn widget");
							else
								widget_deleted = TRUE;
						}
					}
					else
					{
						error(
							_error_silent,
							"couldn't load conditional widget because the calling widget was deleted");
					}
				}
			}
		}
	}
	ui_play_audio_feedback_sound(audio_feedback);
	*calling_widget_deleted = widget_deleted;

	return;
}

static boolean ui_widget_load_children_recursive(
	struct widget_instance *widget,
	struct ui_widget_definition *definition)
{
	boolean result = TRUE;
	long child_index;

	if (TEST_FLAG(definition->list_flags, _list_items_generated_from_string_list_tag))
	{
		struct string_list *string_list;
		long string_index;

		match_vassert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			2592,
			widget->type == _ui_widget_type_spinner_list,
			"_list_items_generated_from_string_list_tag flag should only be set for 1-wide spinner list widgets");
		match_vassert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			2594,
			definition->child_widgets.count == 0,
			"no child widget references are needed to define list items when generating a list from a string list tag");
		match_vassert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			2596,
			definition->text_label_string_list.index != NONE,
			"_list_items_generated_from_string_list_tag flag was set but no string list tag was specified");
		string_list = unicode_string_list_definition_get(definition->text_label_string_list.index);
		widget_globals.dont_load_children_recursive = TRUE;
		for (string_index = 0;
			string_index < string_list->strings.count +
				spinner_string_list_extra_count(definition->text_label_string_list.index);
			string_index++)
		{
			struct widget_instance *child = ui_widget_load_by_name_or_tag(
				NULL,
				widget->definition_tag_index,
				widget,
				widget->local_player_index,
				NONE,
				NONE,
				NONE);

			if (!child)
			{
				result = FALSE;
				break;
			}
			ui_widget_add_child(widget, child);
			widget->parameters.list.number_of_items++;
		}
		widget_globals.dont_load_children_recursive = FALSE;
	}
	for (child_index = 0;
		child_index < definition->child_widgets.count;
		child_index++)
	{
		struct ui_widget_child_reference *reference =
			(struct ui_widget_child_reference *)xbox_pointer(definition->child_widgets.address) + child_index;
		short controller_index = widget->local_player_index;

		if (TEST_FLAG(reference->flags, _child_widget_use_custom_controller_index_bit))
		{
			if (reference->custom_controller_index >= 0 &&
				reference->custom_controller_index < MAXIMUM_GAMEPADS)
			{
				controller_index = reference->custom_controller_index;
			}
			else
			{
				error(
					_error_silent,
					"invalid controller index specified for child widget (#%d)",
					reference->custom_controller_index);
			}
		}
		if (reference->widget_tag.index != NONE)
		{
			struct widget_instance *child = ui_widget_load_by_name_or_tag(
				NULL,
				reference->widget_tag.index,
				widget,
				controller_index,
				NONE,
				NONE,
				NONE);

			if (!child)
			{
				result = FALSE;
				break;
			}
			child->horizontal_offset = reference->horizontal_offset + widget->horizontal_offset;
			child->vertical_offset = reference->vertical_offset + widget->vertical_offset;
			ui_widget_add_child(widget, child);
		}
	}
	widget_instance_port_hide_opensauce_placeholder(widget, definition);
	if (widget->type == _ui_widget_type_column_list &&
		definition->extended_description_widget.index != NONE)
	{
		widget->parameters.list.extended_description = ui_widget_load_by_name_or_tag(
			NULL,
			definition->extended_description_widget.index,
			widget,
			widget->local_player_index,
			NONE,
			NONE,
			NONE);
		if (widget->parameters.list.extended_description)
		{
			if (widget->parameters.list.extended_description->previous)
				widget->parameters.list.extended_description->previous->next = NULL;
			widget->parameters.list.extended_description->previous = NULL;
			widget->parameters.list.extended_description->parent = NULL;
		}
	}
	if (!TEST_FLAG(definition->flags, _widget_dont_focus_a_specific_child_bit))
	{
		boolean focus_a_child = FALSE;

		if (widget->type == _ui_widget_type_spinner_list ||
			widget->type == _ui_widget_type_column_list)
		{
			widget->parameters.list.selected_index = 0;
			widget->parameters.list.last_list_tab_direction = 0;
			focus_a_child = TRUE;
		}
		else if (TEST_FLAG(definition->flags, _widget_pass_unhandled_events_to_children_bit))
		{
			focus_a_child = TRUE;
		}
		if (focus_a_child)
		{
			struct widget_instance *child;
			/* port: the PC version's lists (port/assets/menus) start on their
			first child that takes events, past their labels */
			boolean skip_labels = widget_instance_port_skips_labels(widget);
			short index = 0;

			for (child = widget->child; child; child = child->next, index++)
			{
				/* port: (never an OpenSauce menu's placeholder, which takes
				events like the item it copies) */
				if (child == widget->child && widget_instance_port_has_opensauce_placeholder(widget))
					continue;
				if (((widget->type == _ui_widget_type_spinner_list ||
					widget->type == _ui_widget_type_column_list) &&
					(!skip_labels || !widget_instance_port_is_label(child))) ||
					widget_instance_can_handle_events(child))
				{
					widget->focused_child = child;
					if (skip_labels)
						widget->parameters.list.selected_index = index;
					break;
				}
			}
			if (!widget->focused_child && skip_labels)
				widget->focused_child = widget->child;
		}
	}

	return result;
}

static void widget_instance_initialize(
	struct widget_instance *widget,
	struct widget_instance *parent,
	struct ui_widget_definition *definition,
	long tag_index,
	short local_player_index,
	short widget_stack)
{
	long handler_index;

	memset(widget, 0, sizeof(struct widget_instance));
	if (TEST_FLAG(definition->list_flags, _list_items_generated_from_string_list_tag) &&
		parent &&
		tag_index == parent->definition_tag_index)
	{
		widget->type = _ui_widget_type_text_box;
	}
	widget->definition_tag_index = tag_index;
	widget->name = definition->name;
	widget->local_player_index = local_player_index;
	widget->type = definition->type;
	widget->visible = TRUE;
	widget->render_regardless_of_controller_index =
		TEST_FLAG(definition->flags, _widget_render_regardless_of_controller_index_bit);
	/* port: a network co-op game never pauses (it opens the campaign's pause
	screen, which would) */
	widget->pause_game_time = TEST_FLAG(definition->flags, _widget_pause_game_time_bit) &&
		!network_coop_active();
	widget->creation_time = widget_globals.current_system_milliseconds;
	widget->milliseconds_to_auto_close = MAX(definition->milliseconds_to_auto_close, 0);
	widget->auto_close_fade_time = MAX(definition->auto_close_fade_time, 0);
	widget->alpha_modifier = 1.0f;
	widget->parent = parent;
	switch (widget->type)
	{
	case _ui_widget_type_text_box:
		widget->parameters.text_box.string_list_index = NONE;
		break;
	}
	if (definition->background_bitmap.index != NONE)
	{
		widget->animation.number_of_sprite_frames = TAG_BLOCK_GET_ELEMENT(
			&bitmap_group_get(definition->background_bitmap.index)->sequences,
			0,
			struct bitmap_group_sequence)->bitmap_count;
	}
	if (!widget_globals.dont_load_children_recursive)
	{
		if (!ui_widget_load_children_recursive(widget, definition))
			error(_error_silent, "failed to load widget children");
	}
	for (handler_index = 0;
		handler_index < definition->event_handlers.count;
		handler_index++)
	{
		struct ui_widget_event_handler_reference *handler =
			(struct ui_widget_event_handler_reference *)xbox_pointer(definition->event_handlers.address) + handler_index;

		if (handler->event_type == _widget_event_created)
		{
			struct event_record event = {0};
			boolean widget_deleted;

			event.controller_index = widget->local_player_index;
			event_handler_dispatch(widget, definition, &event, handler, &widget_deleted);
		}
	}
	if (!widget->focused_child)
	{
		struct widget_instance *child;

		for (child = widget->child; child; child = child->next)
		{
			if (widget_instance_can_handle_events(child))
				widget_instance_give_focus_directly(widget, child);
		}
	}
	if (widget->pause_game_time == TRUE)
	{
		widget_globals.pause_game_time_count++;
		if (!game_time_get_paused())
			game_time_set_paused(TRUE);
		if (!widget_globals.sound_paused && !we_are_at_the_main_menu)
		{
			sound_pause(TRUE);
			widget_globals.sound_paused = TRUE;
		}
	}

	return;
}

/* port: the PC version's events that this engine never sends (its custom
activation), for the menus' functions (port/linux/game/menu_functions.c):
runs the widget's handlers for the event, else the first descendant's that
has any (depth first); FALSE if none has */
boolean ui_widget_port_dispatch_event(
	struct widget_instance *widget,
	short event_type,
	short controller_index,
	boolean *deleted)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(widget->definition_tag_index);
	struct widget_instance *child;
	boolean found = FALSE;
	long handler_index;

	/* (deleted: a handler deleted the widget's screen, opening another or
	going back; the callers' widgets are gone with it) */
	*deleted = FALSE;

	for (handler_index = 0; handler_index < definition->event_handlers.count; handler_index++)
	{
		struct ui_widget_event_handler_reference *handler =
			XBOX_POINTER(struct ui_widget_event_handler_reference, definition->event_handlers.address) + handler_index;

		if (handler->event_type == event_type)
		{
			struct event_record event = {0};
			boolean widget_deleted = FALSE;

			event.controller_index = controller_index;
			event_handler_dispatch(widget, definition, &event, handler, &widget_deleted);
			found = TRUE;
			if (widget_deleted)
			{
				*deleted = TRUE;
				return TRUE;
			}
		}
	}
	for (child = widget->child; child && !found; child = child->next)
	{
		found = ui_widget_port_dispatch_event(child, event_type, controller_index, deleted);
		if (*deleted)
			break;
	}
	return found;
}

#ifdef HALO_GAME_BROWSER
/* port: the widget replaced by the tag's, as an event handler's "replace
with other widget" does it (lobby_screen.c's ADD PLAYERS: a quarter of
SELECT PROFILE back to its "press A to join"): the new widget, or NULL
when the tag did not load and the widget is kept */
struct widget_instance *ui_widget_port_replace(
	struct widget_instance *widget,
	long tag_index)
{
	struct widget_instance *new_widget = ui_widget_load_by_name_or_tag(NULL, tag_index, widget,
		widget->local_player_index, NONE, NONE, NONE);

	if (!new_widget)
		return NULL;
	widget_instance_take_place_of(new_widget, widget);
	ui_widget_delete(widget);
	return new_widget;
}
#endif

/* port: the number of a list's focused item: among all its children, but
in the PC version's lists (port/assets/menus) among those that take events,
past their labels, as its game counts them */
short ui_widget_port_list_index(
	struct widget_instance *list_widget)
{
	boolean skip_labels = pc_menu_tag(list_widget->definition_tag_index);
	struct widget_instance *child;
	short index = 0;

	for (child = list_widget->child; child && child != list_widget->focused_child; child = child->next)
	{
		if (!skip_labels || !widget_instance_port_is_label(child))
			index++;
	}
	return index;
}

/* port: back to the screen before, for the menus' functions */
void ui_widget_port_go_back(
	struct widget_instance *widget)
{
	/* (port: NULL is the active screen - Halo 2 mode's lobby asks for that,
	h2_menu.c; with none, nothing to go back from) */
	if (!widget && widget_globals.initialized)
		widget = widget_globals.active_widgets[0];
	if (widget)
		widget_instance_go_back_to_previous(widget);
}

struct widget_instance *ui_widget_load_by_name_or_tag(
	char const *name,
	long tag_index,
	struct widget_instance *parent,
	short local_player_index,
	long invoking_widget_tag,
	long focused_child_parent_widget_tag,
	short focused_child_index)
{
	struct ui_widget_definition *definition;
	struct widget_instance *widget = NULL;
	short widget_stack = (local_player_index == NONE) ? 0 : local_player_index;

	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		377,
		widget_globals.initialized);
	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		378,
		(name != NULL) || (tag_index != NONE));
	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		379,
		(widget_stack>=0) && (widget_stack<MAXIMUM_GAMEPADS));
	if (tag_index == NONE)
		tag_index = tag_loaded(UI_WIDGET_DEFINITION_TAG, name);
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
	/* port: the Multiplayer menu as game.forge is now */
	if (tag_index != NONE && !parent)
		online_games_refresh(tag_index);
#endif
	if (tag_index != NONE)
	{
		definition = ui_widget_definition_get(tag_index);
		widget = pool_new_pointer(
			widget_memory_pool,
			sizeof(struct widget_instance),
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			395);
		if (widget)
		{
			if (!parent)
			{
				short previous_local_player_index;

				if (widget_globals.active_widgets[widget_stack])
				{
					previous_local_player_index =
						widget_globals.active_widgets[widget_stack]->local_player_index;
					ui_widget_delete(widget_globals.active_widgets[widget_stack]);
				}
				else
				{
					previous_local_player_index = NONE;
				}
				widget_globals.active_widgets[widget_stack] = widget;
				if (invoking_widget_tag != NONE &&
					!TEST_FLAG(
						ui_widget_definition_get(invoking_widget_tag)->flags,
						_widget_dont_push_history_data_bit))
				{
					struct widget_stack_data data;

					data.previous_widget_tag = invoking_widget_tag;
					data.focused_child_parent_widget_tag = focused_child_parent_widget_tag;
					data.focused_child_index = focused_child_index;
					data.local_player_index = previous_local_player_index;
					push_widget(&widget_globals.widget_stack[widget_stack], &data);
				}
			}
			if (local_player_index == NONE)
			{
				switch (definition->controller_index)
				{
				case _widget_controller0:
					local_player_index = 0;
					break;
				case _widget_controller1:
					local_player_index = 1;
					break;
				case _widget_controller2:
					local_player_index = 2;
					break;
				case _widget_controller3:
					local_player_index = 3;
					break;
				case _widget_controller_any:
					local_player_index = NONE;
					break;
				}
			}
			widget_instance_initialize(
				widget,
				parent,
				definition,
				tag_index,
				local_player_index,
				widget_stack);
		}
		else
		{
			error(_error_silent, "failed to create new widget; out of memory!");
		}
	}
	else
	{
		error(_error_silent, "ui_widget_definition tag '%s'/%d not loaded", name, NONE);
	}

	return widget;
}

static void render_state_text(
	rectangle2d *bounds,
	rectangle2d *cursor_bounds,
	wchar_t const *text)
{
	rectangle2d text_bounds;
	short initial_indent = cursor_bounds->x0 - bounds->x0;

	if (initial_indent < 0)
		error(_error_silent, "initial_indent<0 in render_state_text() and was about to explode");
	initial_indent = MAX(0, initial_indent);
	draw_string_set_indents(initial_indent, 0);
	draw_unicode_string_compute_bounds(bounds, text, &text_bounds, cursor_bounds);
	cursor_bounds->x0 -= HALO2_ELSE(__extension__ ({ boolean h2_font_is_halo2(long font_index); long draw_string_get_font(void); /* port: Halo 2's font gives back no pixels after a run of text, as hud_messaging.c's (h2_font.c): its spaces about a button kept */ h2_font_is_halo2(draw_string_get_font()) ? 0 : 3; }), 3);
	text_bounds.x0 = bounds->x0;
#ifdef HALO_GAME_BROWSER
	if (!draw_string_measuring)
#endif
	rasterizer_draw_unicode_string(&text_bounds, NULL, NULL, 0, text);
	bounds->y0 = cursor_bounds->y0;

	return;
}

static void render_state_bitmap(
	rectangle2d *bounds,
	rectangle2d *cursor_bounds,
	pixel32 color,
	struct icon_hud_element_definition *icon)
{
	struct game_globals *game_globals;
	struct game_globals_interface_tag_references *interface_tag_references;
	long bitmap_group_index;
	long frame_index;
	struct bitmap_data const *bitmap;
	real_rectangle2d const *clip;
	real scale;
	real glyph_scale;
	point2d point;

	global_scenario_get();
	game_globals = scenario_get_game_globals();
	interface_tag_references = game_globals->interface_tag_references.count
		? TAG_BLOCK_GET_ELEMENT(
			&game_globals->interface_tag_references,
			0,
			struct game_globals_interface_tag_references)
		: NULL;
	bitmap_group_index = interface_tag_references->interface_tag_references[_interface_bitmap_iface_map2].index;
	frame_index = 0;
	bitmap = NULL;
	clip = NULL;
	if (icon->frame_rate)
		frame_index = system_milliseconds() * 30 / 1000 / icon->frame_rate;
	hud_retrieve_bitmap_and_bounding_rect(
		bitmap_group_index,
		icon->sequence_index,
		frame_index,
		&bitmap,
		&clip);
	/* port: the menus' small icons (iface_map2) have no Start or Back: their
	sprites there are 4-pixel placeholders, as the Xbox's menus never showed
	those buttons, so "%start-button" drew a dot. A placeholder's button is
	drawn from the HUD messages' icons instead, at the small icons' size
	(their A's height to the HUD's A's). */
	glyph_scale = 1.0f;
	if (bitmap && clip && (clip->x1 - clip->x0) * bitmap->width < PLACEHOLDER_ICON_WIDTH &&
		hud_globals && hud_globals->messaging.messaging_icons.index != NONE &&
		hud_globals->messaging.button_icons.count > _icon_a_button)
	{
		long large_group_index = hud_globals->messaging.messaging_icons.index;
		short a_sequence = TAG_BLOCK_GET_ELEMENT(
			&hud_globals->messaging.button_icons,
			_icon_a_button,
			struct icon_hud_element_definition)->sequence_index;
		struct bitmap_data const *large = NULL;
		struct bitmap_data const *small_a = NULL;
		struct bitmap_data const *large_a = NULL;
		real_rectangle2d const *large_clip = NULL;
		real_rectangle2d const *small_a_clip = NULL;
		real_rectangle2d const *large_a_clip = NULL;

		hud_retrieve_bitmap_and_bounding_rect(large_group_index, icon->sequence_index, frame_index, &large, &large_clip);
		hud_retrieve_bitmap_and_bounding_rect(bitmap_group_index, a_sequence, 0, &small_a, &small_a_clip);
		hud_retrieve_bitmap_and_bounding_rect(large_group_index, a_sequence, 0, &large_a, &large_a_clip);
		if (large && large_clip)
		{
			glyph_scale = PLACEHOLDER_ICON_SCALE;
			if (small_a && small_a_clip && large_a && large_a_clip &&
				(large_a_clip->y1 - large_a_clip->y0) * large_a->height > 0.0f)
			{
				glyph_scale = PIN(
					(small_a_clip->y1 - small_a_clip->y0) * small_a->height /
						((large_a_clip->y1 - large_a_clip->y0) * large_a->height),
					0.4f, 1.0f);
			}
			bitmap = large;
			clip = large_clip;
		}
	}
	if (bitmap && _texture_cache_bitmap_get_hardware_format(
		(struct bitmap_data *)bitmap, FALSE, TRUE))
	{
#ifdef HALO_GAME_BROWSER
		/* (measured: draw_string_measuring) */
		if (!draw_string_measuring)
#endif
		if (mcc_hud_icon_draw(bitmap_group_index, bitmap, clip, cursor_bounds, color, icon, TRUE))
			return;
		scale = hud_globals_get_scale(local_player_count() > 1) * glyph_scale;
		point.x = (short)(HALO2_ELSE(__extension__ ({ boolean h2_font_is_halo2(long font_index); long draw_string_get_font(void); /* port: Halo 2's font: the button after its space, not pulled back over it (as hud_messaging.c's) */ h2_font_is_halo2(draw_string_get_font()) && icon->offset.x < 0 ? 0 : icon->offset.x; }), icon->offset.x) * scale + cursor_bounds->x0 + 1.0f);
		point.y = (short)(cursor_bounds->y1 - icon->offset.y * scale - 2.0f); HALO2({ /* port: Halo 2's font: the button's middle where Halo 2's button glyph's is on the line (h2_font.c), not Halo CE's icons' offsets', which sat it low */ boolean h2_font_button_middle(long font_index, rectangle2d const *cursor, real *middle); long draw_string_get_font(void); real middle; if (h2_font_button_middle(draw_string_get_font(), cursor_bounds, &middle)) point.y = (short)(middle + 0.5f * (clip ? clip->y1 - clip->y0 : 1.0f) * bitmap->height * scale + 0.5f); })
#ifdef HALO_GAME_BROWSER
		if (!draw_string_measuring)
#endif
		hud_draw_bitmap_direct(
			bitmap,
			_hud_anchor_bottom_left,
			&point,
			clip,
			scale,
			0.0f,
			TEST_FLAG(icon->flags, _hud_icon_use_color_bit) ? icon->color : color,
			FALSE);
		if (TEST_FLAG(icon->flags, _hud_icon_absolute_width_bit))
			cursor_bounds->x0 = icon->width_offset + point.x;
		else if (clip)
			cursor_bounds->x0 = (short)((clip->x1 - clip->x0) * bitmap->width * glyph_scale + icon->width_offset + point.x);
		else
			cursor_bounds->x0 = (short)(bitmap->width * glyph_scale + icon->width_offset + point.x); HALO2({ /* port: in Halo 2's font a button is a glyph of its own width, and the words after it keep their space, as Halo 2's hint text ("Hold [X] to pick up"): Halo CE's icons' width offsets, made for its font's 3 pixels given back after each run (render_state_text), put "to" on the button, "Hold [X]to swap" (h2_font.c) */ boolean h2_font_is_halo2(long font_index); long draw_string_get_font(void); short drawn_x1 = (short)(point.x + (clip ? clip->x1 - clip->x0 : 1.0f) * bitmap->width * scale + 1.0f); if (h2_font_is_halo2(draw_string_get_font()) && !TEST_FLAG(icon->flags, _hud_icon_absolute_width_bit) && cursor_bounds->x0 < drawn_x1) cursor_bounds->x0 = drawn_x1; })
	}

	return;
}

void draw_string_and_hack_in_icons(
	rectangle2d *bounds,
	rectangle2d *clip,
	point2d *cursor_reference,
	short height_adjust,
	wchar_t const *instring,
	boolean ignore_icon_color)
{
	wchar_t *current = string_data;
	rectangle2d cursor_bounds = *bounds;
	unsigned long length;

	/* port: no more than the buffer holds (the text is the map's: a string
	list's or a hud message's; retail strings are up to 398 characters of
	1024). A longer one is cut, said once. */
	for (length = 0; length < NUMBEROF(string_data) - 1 && instring[length]; length++)
		string_data[length] = instring[length];
	string_data[length] = 0;
	if (instring[length])
	{
		static boolean long_string_reported = FALSE;

		if (!long_string_reported)
		{
			long_string_reported = TRUE;
			error(
				_error_silent,
				"string of more than %d characters cut",
				(long)NUMBEROF(string_data) - 1);
		}
	}
	while (current)
	{
		wchar_t *icon_spec = wcschr(current, L'%');
		short icon_type;

		if (!icon_spec)
			break;
		*icon_spec = 0;
		icon_spec++;
		render_state_text(bounds, &cursor_bounds, current);
		current = icon_spec;
		icon_type = get_icon_type(icon_spec);
		if (icon_type == NONE)
		{
			render_state_text(bounds, &cursor_bounds, L"%");
		}
		else
		{
			short remapped_icon_type;
			short icon_index;
#ifdef HALO_GAME_BROWSER
			/* (draw_string_measuring: a key cap, the button in its place
			measured too) */
			boolean measured_cap = FALSE;
#endif

			current = icon_spec + wcslen(icon_names[icon_type]);
			/* port: the keyboard's key, "[E]", in place of the controller's
			button while the keyboard or mouse was used last (the menus'
			own keys in the menus: input_abstraction_port_icon_key) */
			{
				wchar_t key_text[48];

				if (icon_type <= _icon_look &&
					input_abstraction_port_icon_key(
						local_player_index_for_draw_string_and_hack_in_icons,
						icon_type,
						draw_string_icons_for_menus,
						key_text,
						NUMBEROF(key_text)))
				{
					short cap_width = 0;

#ifdef HALO_GAME_BROWSER
					/* (a menu's text: the key as a key cap, as the menus'
					footers draw theirs; measured: its width alone) */
					if (draw_string_key_caps)
					{
						real_argb_color text_color;

						draw_string_get_color(&text_color);
						cap_width = pc_menu_text_key_cap(
							key_text,
							(short)(cursor_bounds.x0 + 2),
							cursor_bounds.y0,
							cursor_bounds.y1,
							draw_string_measuring ? -1.0f : text_color.alpha);
					}
					/* (measured: the cap's width, less the button's measured in
					its place below) */
					if (cap_width > 0 && draw_string_measuring)
					{
						draw_string_key_caps_wider = (short)(draw_string_key_caps_wider + 2 + cap_width - 4);
						measured_cap = TRUE;
					}
					else
#endif
					{
						if (cap_width > 0)
							cursor_bounds.x0 = (short)(cursor_bounds.x0 + 2 + cap_width - 4);
						/* port: the carnage report's prompt (the menus' keys,
						drawn as text: no key caps there) names its keys bare,
						as Custom Edition's does: "BACKSPACE =quit" (#2495) */
						else if (draw_string_icons_for_menus && !draw_string_key_caps &&
							key_text[0] == L'[' && wcslen(key_text) > 2 && key_text[wcslen(key_text) - 1] == L']')
						{
							key_text[wcslen(key_text) - 1] = 0;
							render_state_text(bounds, &cursor_bounds, key_text + 1);
						}
						else
							render_state_text(bounds, &cursor_bounds, key_text);
						continue;
					}
				}
			}
			remapped_icon_type = remap_sticks_for_local_player(
				icon_type,
				local_player_index_for_draw_string_and_hack_in_icons);
			icon_index = NONE;
			if (remapped_icon_type > _icon_right_stick)
			{
				if (remapped_icon_type <= _icon_look)
				{
					if (remapped_icon_type <= _icon_accept)
					{
						struct game_input_preferences preferences;

						input_abstraction_get_local_player_preferences(
							local_player_index_for_draw_string_and_hack_in_icons,
							&preferences);
						icon_index = preferences.game_control_to_xbox_buttons[
							button_mappings[remapped_icon_type - _icon_action]];
					}
					else
					{
						icon_index = button_mappings[remapped_icon_type - _icon_action];
						switch (remapped_icon_type)
						{
						case _icon_accept:
							icon_index = _icon_start_button;
							break;
						case _icon_back:
							icon_index = _icon_back_button;
							break;
						case _icon_move:
							icon_index = _icon_left_stick;
							break;
						case _icon_look:
							icon_index = _icon_right_stick;
							break;
						}
					}
				}
				else
				{
					match_assert(
						"c:\\halo\\SOURCE\\interface\\ui_widget.c",
						4341,
						FALSE);
				}
			}
			else
			{
				icon_index = remapped_icon_type;
			}

			{
				struct icon_hud_element_definition *icon = TAG_BLOCK_GET_ELEMENT(
					&hud_globals->messaging.button_icons,
					icon_index,
					struct icon_hud_element_definition);
				byte saved_flags = icon->flags;
				short saved_width_offset = icon->width_offset;
				real_argb_color icon_color;
				real_argb_color text_color;
				long alpha;

				pixel32_to_real_argb_color(icon->color, &icon_color);
				icon->flags &= ~FLAG(_hud_icon_use_color_bit);
				match_assert(
					"c:\\halo\\SOURCE\\interface\\ui_widget.c",
					4362,
					icon_index>=0 && icon_index<NUM_ICONS);
				if (icon_is_special[icon_index])
				{
					icon->flags &= ~FLAG(_hud_icon_absolute_width_bit);
					icon->width_offset = -5;
				}
				draw_string_get_color(&text_color);
				alpha = (long)(text_color.alpha * 255.0f) << 24;
				if (icon->color == 0 || ignore_icon_color)
					icon_color = text_color;
				icon_color.red *= text_color.alpha;
				icon_color.green *= text_color.alpha;
				icon_color.blue *= text_color.alpha;
#ifdef HALO_GAME_BROWSER
				{
					short before = cursor_bounds.x0;
#endif
				render_state_bitmap(
					bounds,
					&cursor_bounds,
					(real_argb_color_to_pixel32(&icon_color) & 0x00ffffff) | alpha,
					icon);
#ifdef HALO_GAME_BROWSER
					if (measured_cap)
						draw_string_key_caps_wider = (short)(draw_string_key_caps_wider - (cursor_bounds.x0 - before));
				}
#endif
				bounds->x0++;
				icon->flags = saved_flags;
				icon->width_offset = saved_width_offset;
			}
		}
	}
	if (current)
		render_state_text(bounds, &cursor_bounds, current);
	draw_string_and_hack_in_icons_end_x = cursor_bounds.x0;
	draw_string_set_indents(0, 0);

	return;
}

/* The menu music is looked up by name every frame until it starts; a ui map
   without that tag (SPV3's ui.yelo starts its own music from its scenario
   script) logged the miss every frame. Say it once per map. */
static void ui_main_menu_music_missing(
	void)
{
	static long logged_scenario_index = NONE;

	if (logged_scenario_index != global_scenario_index)
	{
		logged_scenario_index = global_scenario_index;
		error(_error_silent, "title music tag not found");
	}

	return;
}

void ui_start_main_menu_music(
	void)
{ HALO2(extern int halo2_mode_menu_music_off(void); if (halo2_mode_menu_music_off()) return;)
	if (!widget_globals.main_menu_music_active && !main_menu_fade_active())
	{
		long sound_definition_index = tag_loaded(LOOPING_SOUND_DEFINITION_TAG, "sound\\music\\title1\\title1");

		if (sound_definition_index != NONE)
		{
			error(_error_silent, "starting main menu music");
			scripted_looping_sound_start(sound_definition_index, NONE, 1.0f);
			widget_globals.main_menu_music_active = TRUE;
		}
		else
		{
			ui_main_menu_music_missing();
		}
	}

	return;
}

void ui_stop_main_menu_music(
	void)
{
	if (widget_globals.main_menu_music_active == TRUE)
	{
		long sound_definition_index = tag_loaded(LOOPING_SOUND_DEFINITION_TAG, "sound\\music\\title1\\title1");

		if (sound_definition_index != NONE)
		{
			error(_error_silent, "stopping main menu music");
			scripted_looping_sound_stop(sound_definition_index);
		}
		else
		{
			ui_main_menu_music_missing();
		}
		widget_globals.main_menu_music_active = FALSE;
	}

	return;
}

void display_error_deferred(
	short error_code,
	short local_player_index,
	boolean modal,
	boolean pause_game_time)
{
	long index;

	if (local_player_index == NONE)
	{
		index = 0;
	}
	else
	{
		index = local_player_index;
		match_assert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			2288,
			(index>=0) && (index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS));
	}
	if (widget_globals.deferred_errors[index].error_code == NONE)
	{
		widget_globals.deferred_errors[index].error_code = error_code;
		widget_globals.deferred_errors[index].local_player_index = local_player_index;
		widget_globals.deferred_errors[index].modal = modal;
		widget_globals.deferred_errors[index].pause_game_time = pause_game_time;
	}
	else
	{
		error(
			_error_silent,
			"there is already a deferred error message for local player %d; ignoring this one",
			index);
	}

	return;
}

/* port: an error message of the port's own text (the maps have only the
Xbox's), in the dialog of an error whose text it takes the place of */
void display_error_text_deferred(
	wchar_t const *text,
	short local_player_index)
{
	short index = local_player_index == NONE ? 0 : local_player_index;

	if (!VALID_INDEX(index, MAXIMUM_NUMBER_OF_LOCAL_PLAYERS) || widget_globals.deferred_errors[index].error_code != NONE)
		return;
	ui_widget_port_error_pending_text = text;
	display_error_deferred(_error_cannot_create_saved_game_file_with_empty_name, local_player_index, TRUE, FALSE);

	return;
}

void display_errors_deferred_until_cinematic_stop(
	void)
{
	short local_player_index;

	match_vassert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		2367,
		!cinematic_in_progress(),
		"Noooooooooooooooooo!!!");
	for (local_player_index = 0;
		local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		local_player_index++)
	{
		struct ui_widget_deferred_cinematic_error *deferred_error =
			&widget_globals.deferred_cinematic_errors[local_player_index];

		if (deferred_error->error_code >= 0 && deferred_error->error_code < NUMBER_OF_ERROR_CODES)
		{
			display_error(
				deferred_error->error_code,
				local_player_index,
				deferred_error->modal,
				deferred_error->pause_game_time);
		}
		deferred_error->error_code = NONE;
	}

	return;
}

boolean ui_widgets_active_for_local_player(
	short local_player_index)
{
	boolean result = FALSE;

	match_vassert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		1110,
		local_player_index>=0 && local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS,
		"expected a valid local_player_index");
	if (widget_globals.initialized)
	{
		long widget_index;

		for (widget_index = 0;
			widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
			widget_index++)
		{
			if (widget_globals.active_widgets[widget_index] &&
				widget_globals.active_widgets[widget_index]->local_player_index == local_player_index)
			{
				result = TRUE;
				break;
			}
		}
	}

	return result;
}

void display_error(
	short error_code,
	short local_player_index,
	boolean modal,
	boolean pause_game_time)
{
	if (cinematic_in_progress())
	{
		if (local_player_index == NONE)
			local_player_index = 0;
		match_assert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			2077,
			local_player_index>=0 && local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS);
		if (widget_globals.deferred_cinematic_errors[local_player_index].error_code == NONE)
		{
			widget_globals.deferred_cinematic_errors[local_player_index].error_code = error_code;
			widget_globals.deferred_cinematic_errors[local_player_index].modal = modal;
			widget_globals.deferred_cinematic_errors[local_player_index].pause_game_time = pause_game_time;
		}
		else
		{
			error(_error_silent, "there is already a deferred-for-cinematic error queued for player #%d; ignoring this one", local_player_index);
		}
	}
	else
	{
		char const *widget_name = NULL;
		short error_local_player_index;
		short local_player_count;
		short widget_stack;
		boolean first_local_player = TRUE;
		struct widget_instance *top_widget;
		long top_widget_tag_index;
		struct widget_instance *widget;
		/* (port: the port's own text for this error, taken whether or not its
		dialog opens, so that it is never another's) */
		wchar_t const *port_text = NULL;

		if (error_code == _error_cannot_create_saved_game_file_with_empty_name)
		{
			port_text = ui_widget_port_error_pending_text;
			ui_widget_port_error_pending_text = NULL;
		}
		if (local_player_index != NONE)
		{
			short index;

			local_player_count = 0;
			error_local_player_index = NONE;
			for (index = local_player_get_next(NONE); index != NONE; index = local_player_get_next(index))
			{
				if (index == local_player_index)
				{
					error_local_player_index = local_player_index;
					if (local_player_count > 0)
						first_local_player = FALSE;
				}
				local_player_count++;
			}
		}
		else
		{
			error_local_player_index = NONE;
			local_player_count = 0;
		}
		if (error_local_player_index == NONE && !we_are_at_the_main_menu)
			local_player_index = NONE;
		switch (local_player_count)
		{
		case 0:
		case 1:
			widget_name = modal
				? "ui\\shell\\error\\error_modal_fullscreen"
				: "ui\\shell\\error\\error_nonmodal_fullscreen";
			break;
		case 2:
			widget_name = modal
				? "ui\\shell\\error\\error_modal_halfscreen"
				: "ui\\shell\\error\\error_nonmodal_halfscreen";
			break;
		case 3:
			if (first_local_player == TRUE)
			{
				widget_name = modal
					? "ui\\shell\\error\\error_modal_halfscreen"
					: "ui\\shell\\error\\error_nonmodal_halfscreen";
			}
			else
			{
				widget_name = modal
					? "ui\\shell\\error\\error_modal_qtrscreen"
					: "ui\\shell\\error\\error_nonmodal_qtrscreen";
			}
			break;
		case 4:
			widget_name = modal
				? "ui\\shell\\error\\error_modal_qtrscreen"
				: "ui\\shell\\error\\error_nonmodal_qtrscreen";
			break;
		default:
			match_vassert(
				"c:\\halo\\SOURCE\\interface\\ui_widget.c",
				2161,
				FALSE,
				"invalid local player count");
			break;
		}
		if (widget_name)
		{
			widget_stack = local_player_index == NONE ? 0 : local_player_index;
			match_assert(
				"c:\\halo\\SOURCE\\interface\\ui_widget.c",
				2168,
				(widget_stack>=0) && (widget_stack<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS));
			if (transition_to_game_in_progress())
			{
				error(_error_silent, "aborting to the main menu root, for safety's sake");
				main_screen_shell_load();
				main_defer_map_map_change();
				ui_widgets_set_fade_value(-1.0f);
			}
			top_widget = widget_globals.active_widgets[widget_stack];
			top_widget_tag_index = top_widget ? top_widget->definition_tag_index : NONE;
			if (top_widget && top_widget->widget_is_error_dialog == TRUE)
			{
				error(_error_silent, "there is already an error message displayed for this local player index");
				widget = NULL;
			}
			else
			{
				widget = ui_widget_load_by_name_or_tag(
					widget_name,
					NONE,
					NULL,
					local_player_index,
					top_widget_tag_index,
					NONE,
					NONE);
			}
			if (widget)
			{
				struct widget_instance *text_box;

				match_vassert(
					"c:\\halo\\SOURCE\\interface\\ui_widget.c",
					2206,
					widget->child && widget->child->child,
					"error screen widget tag not layed out as expected");
				text_box = widget->child->child;
				match_vassert(
					"c:\\halo\\SOURCE\\interface\\ui_widget.c",
					2208,
					text_box->type == _ui_widget_type_text_box,
					"expected a text box widget in the error widget");
				text_box->parameters.text_box.string_list_index = PIN(error_code, 0, NUMBER_OF_ERROR_CODES - 1);
				/* (port: the port's own text in place of the error's) */
				if (port_text)
				{
					ui_widget_port_error_text_box = text_box;
					ui_widget_port_error_text = port_text;
				}
				widget->widget_is_error_dialog = TRUE;
				if (!widget->pause_game_time)
				{
					widget->pause_game_time = pause_game_time;
					if (widget->pause_game_time == TRUE)
					{
						match_vassert(
							"c:\\halo\\SOURCE\\interface\\ui_widget.c",
							2217,
							widget_globals.pause_game_time_count>=0,
							"widget pause counter is out of whack");
						widget_globals.pause_game_time_count++;
						if (!game_time_get_paused())
							game_time_set_paused(TRUE);
						if (!widget_globals.sound_paused && !we_are_at_the_main_menu)
						{
							sound_pause(TRUE);
							widget_globals.sound_paused = TRUE;
						}
					}
				}
				switch (error_code)
				{
				case _error_controller_unplugged_start_to_continue:
					widget->milliseconds_to_auto_close = 0;
					widget->auto_close_fade_time = 0;
					break;
				case _error_controller_unplugged:
					widget->close_if_local_player_controller_present = TRUE;
					widget->milliseconds_to_auto_close = 0;
					widget->auto_close_fade_time = 0;
					break;
				default:
					widget->close_if_local_player_controller_present = FALSE;
					break;
				}
			}
			else
			{
				error(_error_silent, "failed to display error message");
			}
		}
	}

	return;
}

void display_error_abort_to_dashboard(
	short error_code,
	boolean optional)
{
	char const *widget_name;
	struct widget_instance *widget;

	if (optional == TRUE)
		widget_name = "ui\\shell\\error\\error_abort_to_dashboard";
	else
		widget_name = "ui\\shell\\error\\error_abort_to_dashboard_you_have_no_choice";
	if (!optional)
		ui_widgets_close_all();
	widget = ui_widget_load_by_name_or_tag(widget_name, NONE, NULL, NONE, NONE, NONE, NONE);
	if (widget)
	{
		match_vassert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			2319,
			widget->type == _ui_widget_type_text_box,
			"expected a text box widget");
		widget->parameters.text_box.string_list_index = error_code;
		widget->widget_is_error_dialog = TRUE;
		dashboard_abort_error = error_code;
	}
	else
	{
		error(_error_silent, "failed to load '%s' widget", widget_name);
	}

	return;
}

void display_error_damaged_media(
	void)
{
	display_error_abort_to_dashboard(_error_media_damaged, FALSE);
	input_frame_end();
	main_loop_of_death();

	return;
}

/* port: the damaged disc error's screen with the port's own text in place
of the error's (a Custom Edition map refused: cache_files_windows.c), as the
game has no error that names a map's problem */
void display_error_damaged_media_text(
	wchar_t const *text)
{
	static wchar_t error_text[512];
	struct widget_instance *widget;

	ui_widgets_close_all();
	widget = ui_widget_load_by_name_or_tag("ui\\shell\\error\\error_abort_to_dashboard_you_have_no_choice", NONE, NULL,
		NONE, NONE, NONE, NONE);
	if (widget && widget->type == _ui_widget_type_text_box)
	{
		widget->parameters.text_box.string_list_index = _error_media_damaged;
		widget->widget_is_error_dialog = TRUE;
		dashboard_abort_error = _error_media_damaged;
		if (text && text[0])
		{
			ustrncpy(error_text, text, NUMBEROF(error_text) - 1);
			error_text[NUMBEROF(error_text) - 1] = 0;
			ui_widget_port_error_text_box = widget;
			ui_widget_port_error_text = error_text;
		}
	}
	else
	{
		/* (the game's own, which says why it failed) */
		display_error_abort_to_dashboard(_error_media_damaged, FALSE);
	}
	input_frame_end();
	main_loop_of_death();

	return;
}

void network_game_reset_to_pregame_ui(
	void)
{
	ui_widgets_close_all();
	/* An MCC restart retains this round's settings and returns directly to
	 * the ready lobby. The ordinary host map picker pauses its countdown. */
	{
		if (mcc_ui_network_restart_pregame())
		{
			char const *screen = network_game_is_splitscreen_local() ?
				"ui\\shell\\main_menu\\multiplayer_type_select\\split_screen\\pregame\\splitscreen_pregame_wrapper_normal" :
				"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\connected_pregame_screen";
			if (!ui_widget_load_by_name_or_tag(screen, NONE, NULL, NONE, NONE, NONE, NONE))
				error(_error_silent, "mcc: failed to load restart pregame screen");
			return;
		}
	}
	if (network_game_is_splitscreen_local())
	{
#ifdef HALO_GAME_BROWSER
		/* port: the Chupathingy menus' split screen lands in its lobby too
		(its countdown held, CHANGE MAP there), as a hosted game's does */
		{
			boolean lobby_screen_host_returns_to_lobby(void);
			void lobby_screen_hosted_opened(void);

			if (lobby_screen_host_returns_to_lobby())
			{
				lobby_screen_hosted_opened();
				if (!ui_widget_load_by_name_or_tag(
					"ui\\shell\\main_menu\\multiplayer_type_select\\split_screen\\pregame\\splitscreen_pregame_wrapper_normal",
					NONE, NULL, NONE, NONE, NONE, NONE))
				{
					error(_error_silent, "failed to load split screen pregame screen");
				}
				return;
			}
		}
#endif
		if (network_game_is_quickstart_local())
		{
			if (!ui_widget_load_by_name_or_tag(
				"ui\\shell\\main_menu\\multiplayer_type_select\\split_screen\\pregame\\splitscreen_pregame_wrapper_normal",
				NONE, NULL, NONE, NONE, NONE, NONE))
			{
				error(_error_silent, "failed to load pregame screen after quickstart match");
			}
		}
		else
		{
			if (!ui_widget_load_by_name_or_tag(
				"ui\\shell\\main_menu\\multiplayer_type_select\\split_screen\\splitscreen_map_select_postgame_wrapper",
				NONE, NULL, NONE, NONE, NONE, NONE))
			{
				error(_error_silent, "failed to load map select postgame screen");
			}
		}
	}
	else
	{
		if (global_network_game_server_get())
		{
			network_game_server_pause_countdown(global_network_game_server_get(), TRUE);
#ifdef HALO_GAME_BROWSER
			/* port: the Chupathingy menus' host lands in its lobby (the
			countdown held, CHANGE MAP there), as Halo 2's does
			(port/common/ui/game/lobby_screen.c) */
			{
				boolean lobby_screen_host_returns_to_lobby(void);
				void lobby_screen_hosted_opened(void);

				if (lobby_screen_host_returns_to_lobby())
				{
					lobby_screen_hosted_opened();
					if (!ui_widget_load_by_name_or_tag(
						"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\connected_pregame_screen",
						NONE, NULL, NONE, NONE, NONE, NONE))
					{
						error(_error_silent, "failed to load networked pregame status screen");
					}
					return;
				}
			}
#endif
#ifdef HALO_CONSOLE_NETWORK_COOP
			/* port: a console's co-op host lands in its lobby, on the next
			level (or the same, restarted) the server set up already
			(network_game_server_port_cooperative_won): Select Map's
			multiplayer maps would end the co-op game */
			{
				extern boolean network_game_server_port_hosting_cooperative(void);

				if (network_game_server_port_hosting_cooperative())
				{
					if (!ui_widget_load_by_name_or_tag(
						"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\connected_pregame_screen",
						NONE, NULL, NONE, NONE, NONE, NONE))
					{
						error(_error_silent, "failed to load networked pregame status screen");
					}
					return;
				}
			}
#endif
			if (!ui_widget_load_by_name_or_tag(
				"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\connected_map_select_postgame_wrapper",
				NONE, NULL, NONE, NONE, NONE, NONE))
			{
				error(_error_silent, "failed to load map select postgame screen");
			}
		}
		else
		{
			if (!ui_widget_load_by_name_or_tag(
				"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\connected_pregame_screen",
				NONE, NULL, NONE, NONE, NONE, NONE))
			{
				error(_error_silent, "failed to load networked pregame status screen");
			}
		}
	}

	return;
}

void display_scenario_help(
	short string_index)
{
	char scenario_name[256];

	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		2407,
		string_index>=0);
	if (global_scenario_index != NONE)
	{
		char const *widget_name;
		short local_player_index;
		struct widget_instance *widget;

		csstrncpy(scenario_name, tag_get_name(global_scenario_index), sizeof(scenario_name) - 1);
		scenario_name[sizeof(scenario_name) - 1] = 0;
		strlwr(scenario_name);
		/* port: Stubbs mode's twelve levels, a screen each
		(port/linux/game/stubbs_campaign.c) */
		if (stubbs_mode_active())
			widget_name = stubbs_campaign_help_screen(scenario_name);
		else if (strstr(scenario_name, "a10"))
			widget_name = "ui\\shell\\solo_game\\player_help\\player_help_screen_a10";
		else if (strstr(scenario_name, "a30"))
			widget_name = "ui\\shell\\solo_game\\player_help\\player_help_screen_a30";
		else if (strstr(scenario_name, "a50"))
			widget_name = "ui\\shell\\solo_game\\player_help\\player_help_screen_a50";
		else if (strstr(scenario_name, "b30"))
			widget_name = "ui\\shell\\solo_game\\player_help\\player_help_screen_b30";
		else if (strstr(scenario_name, "b40"))
			widget_name = "ui\\shell\\solo_game\\player_help\\player_help_screen_b40";
		else if (strstr(scenario_name, "c10"))
			widget_name = "ui\\shell\\solo_game\\player_help\\player_help_screen_c10";
		else if (strstr(scenario_name, "c20"))
			widget_name = "ui\\shell\\solo_game\\player_help\\player_help_screen_c20";
		else if (strstr(scenario_name, "c40"))
			widget_name = "ui\\shell\\solo_game\\player_help\\player_help_screen_c40";
		else if (strstr(scenario_name, "d20"))
			widget_name = "ui\\shell\\solo_game\\player_help\\player_help_screen_d20";
		else if (strstr(scenario_name, "d40"))
			widget_name = "ui\\shell\\solo_game\\player_help\\player_help_screen_d40";
		else
			widget_name = NULL;
		if (!widget_name)
		{
			error(_error_silent, "can't display scenario help; unknown scenario is active '%s'", scenario_name);

			return;
		}
		local_player_index = player_ui_get_single_player_local_player_controller(0);
		widget = ui_widget_load_by_name_or_tag(
			widget_name,
			NONE,
			NULL,
			local_player_index,
			NONE,
			NONE,
			NONE);
		if (widget)
		{
			struct widget_instance *text_box;

			for (text_box = widget->child; text_box; text_box = text_box->next)
			{
				if (text_box->type == _ui_widget_type_text_box)
					break;
			}
			match_vassert(
				"c:\\halo\\SOURCE\\interface\\ui_widget.c",
				2438,
				text_box && text_box->type == _ui_widget_type_text_box,
				"expected text box widget in player help screen");
			text_box->parameters.text_box.string_list_index = string_index;
		}
		else
		{
			error(_error_silent, "failed to load in-game help dialog");
		}
	}
	else
	{
		error(_error_silent, "can't display scenario help because no scenario is loaded");
	}

	return;
}

static boolean transition_to_game_in_progress(
	void)
{
	if (
		we_are_at_the_main_menu &&
		widget_globals.fade_to_black <= 1.0f &&
		widget_globals.fade_to_black >= 0.0f)
	{
		return TRUE;
	}

	return FALSE;
}

static short get_icon_type(
	wchar_t const *string)
{
	short icon_index;

	for (icon_index = 0; icon_index < NUMBEROF(icon_names); icon_index++)
	{
		if (_wcsnicmp(string, icon_names[icon_index], wcslen(icon_names[icon_index])) == 0)
			break;
	}

	if (icon_index == NUMBEROF(icon_names))
		icon_index = NONE;

	return icon_index;
}

static boolean should_flip_sticks_for_local_player(
	short local_player_index)
{
	struct game_input_preferences preferences;

	if (local_player_index == NONE)
		local_player_index = local_player_get_next(NONE);
	memset(&preferences, 0, sizeof(preferences));
	if (local_player_index != NONE)
		input_abstraction_get_local_player_preferences(local_player_index, &preferences);
	switch (preferences.joystick_controls)
	{
	case _joystick_preset_south_paw:
	case _joystick_preset_legacy_south_paw:
		return TRUE;
	}

	return FALSE;
}

short remap_sticks_for_local_player(
	short icon,
	short local_player_index)
{
	switch (icon)
	{
	case _icon_left_stick:
	case _icon_move:
		match_assert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			4243,
			16 == get_icon_type(L"left-stick"));
		match_assert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			4244,
			30 == get_icon_type(L"move"));
		icon = should_flip_sticks_for_local_player(local_player_index) ? _icon_right_stick : _icon_left_stick;
		break;
	case _icon_right_stick:
	case _icon_look:
		match_assert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			4250,
			17 == get_icon_type(L"right-stick"));
		match_assert(
			"c:\\halo\\SOURCE\\interface\\ui_widget.c",
			4251,
			31 == get_icon_type(L"look"));
		icon = should_flip_sticks_for_local_player(local_player_index) ? _icon_left_stick : _icon_right_stick;
		break;
	}

	return icon;
}

static unsigned long __stdcall filesystem_initialization_thread_proc(
	void *input)
{
	widget_globals.filesystem_check_result = saved_game_perform_file_system_checks();
	if (!widget_globals.filesystem_check_result)
	{
		word number_of_profiles = 1;
		long profile_index;

		playlist_profiles_enumerate_available_to_local_player_index(NONE, &number_of_profiles, &profile_index);
		player_profiles_enumerate_available_to_local_player_index(NONE, &number_of_profiles, &profile_index, TRUE);
		player_ui_get_player1_last_used_profile_index();
	}

	return 0;
}

static void perform_filesystem_initialization(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		5439,
		widget_globals.initialization_thread==NULL);
	error(_error_silent, "begining filesystem checks & saved game file enumeration...");
	ui_widgets_inhibit_processing(TRUE);
	widget_globals.filesystem_check_result = 0;
	if (!create_thread(0, filesystem_initialization_thread_proc, NULL, &widget_globals.initialization_thread))
	{
		error(_error_silent, "failed to spawn thread for filesystem checks - running synchronously!");
		widget_globals.initialization_thread = NULL;
		filesystem_initialization_thread_proc(NULL);
		ui_widgets_inhibit_processing(FALSE);
	}

	return;
}

void main_screen_shell_load(
	void)
{
	boolean load_main_menu = TRUE;

	ui_widgets_inhibit_processing(FALSE);
	if (main_screen_shell_first_load == TRUE)
	{
		char const *command_line = shell_get_command_line();
		int config_boolean(char const *name);

		if (command_line && _stricmp(command_line, "xdemo") == 0)
		{
			error(_error_silent, "xbox command line= '%s'", command_line);
		}
		else if (config_boolean("display.skip_intro"))
		{
			load_main_menu = TRUE;
		}
		else
		{
			bink_playback_start(
				attract_mode_get_localized_movie_path(_bink_intro_movie),
				FLAG(_bink_playback_button_click_stops_movie_bit) |
					FLAG(_bink_playback_prevent_events_to_ui_bit) |
					FLAG(_bink_playback_return_to_main_menu_when_finished_bit) |
					FLAG(_bink_playback_dont_allow_skipping_if_filesystem_check_thread_is_active_bit) |
					FLAG(_bink_playback_eat_up_memory_like_a_goddamn_beaver_bit));
			load_main_menu = FALSE;
			if (!bink_playback_active())
				load_main_menu = TRUE;
		}
		perform_filesystem_initialization();
		input_abstraction_reset_controller_detection_timer();
		/* port: the MCC maps' catalog read now, behind the intro or the
		menus' loading, not in the frame of the first screen that asks for
		it (Online Games' first open, #2932). Read once; a rescan is as
		before */
		mcc_maps_count(FALSE);
	}
	if (load_main_menu)
	{
		attract_mode_reset_timer();
		ui_widgets_close_all();
		/* port: the menus' main menu, when they are there (port/linux/game/menu_tags.c) */
		{
			extern char const *pc_menus_root_name(void);

			if (HALO2(!__extension__ ({ boolean halo2_mode_shell_active(void); /* port: Halo 2 mode's main menu is its own (halo2_mode.c): no screen of this engine's over it */ halo2_mode_shell_active(); }) &&) !ui_widget_load_by_name_or_tag(pc_menus_root_name(), NONE, NULL, NONE, NONE, NONE, NONE))
				error(_error_silent, "failed to load main screen shell window");
		}
#ifdef HALO_GAME_BROWSER
		/* port: a join left for a Custom Edition map the player may
		download: Online Games offers it, and joins the game again
		(port/linux/game/browser_screen.c), in place of the map's error */
		if (browser_screen_open_map_offer())
		{
			widget_globals.main_menu_deferred_error_code = NONE;
			ui_widget_port_error_pending_text = NULL;
		}
#endif
		if (widget_globals.main_menu_deferred_error_code != NONE)
		{
			display_error(widget_globals.main_menu_deferred_error_code, NONE, TRUE, FALSE);
			widget_globals.main_menu_deferred_error_code = NONE;
		}
		if (!widget_globals.main_menu_music_active)
			ui_start_main_menu_music();
		reset_last_player1_profile_index();
	}
	if (!virtual_keyboard_initialize())
		error(_error_silent, "failed to initialize the virtual keyboard");
	main_screen_shell_first_load = FALSE;

	return;
}

static void widget_instance_reload_recursive(
	struct widget_instance *widget)
{
	return;
}

static void ui_widget_reload_by_tag(
	long tag_index)
{
	return;
}

real_rgb_color get_ui_rgb_white(
	void)
{
	real_rgb_color result;

	result = *global_real_rgb_white;
	result.red = global_ui_white_red;
	result.green = global_ui_white_green;
	result.blue = global_ui_white_blue;

	return result;
}

real_argb_color get_ui_argb_white(
	void)
{
	real_argb_color result;

	result = *global_real_argb_white;
	result.red = global_ui_white_red;
	result.green = global_ui_white_green;
	result.blue = global_ui_white_blue;

	return result;
}

static __inline real widget_instance_get_cumulative_alpha_modifier(
	struct widget_instance *widget)
{
	real alpha_modifier = widget->alpha_modifier;

	widget = widget->parent;
	while (widget)
	{
		alpha_modifier *= widget->alpha_modifier;
		widget = widget->parent;
	}

	return alpha_modifier;
}

static boolean widget_instance_text_box_is_focused(
	struct widget_instance *widget)
{
	struct widget_instance *parent = widget->parent;
	boolean focused = parent ? parent->focused_child == widget : TRUE;

	if (!focused && parent)
	{
		struct widget_instance *ancestor;

		do
		{
			ancestor = parent->parent;
			if (ancestor)
			{
				if (ancestor->focused_child != parent)
					break;
				focused = (ancestor->type == _ui_widget_type_spinner_list ||
					ancestor->type == _ui_widget_type_column_list) &&
					ancestor->focused_child == parent;
			}
			parent = ancestor;
		}
		while (ancestor);
	}

	return focused;
}

static boolean string_has_icons_to_draw(
	wchar_t *string)
{
	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		4181,
		string);
	while (string)
	{
		wchar_t *icon_spec = wcschr(string, L'%');

		if (!icon_spec)
			break;
		icon_spec++;
		if (get_icon_type(icon_spec) != NONE)
			return TRUE;
		string = icon_spec;
	}

	return FALSE;
}

static long search_and_replace(
	wchar_t *search,
	wchar_t *replace,
	wchar_t **string)
{
	long replacements = 0;

	if (string && *string)
	{
		wchar_t *buffer = *string;
		long search_length = ustrlen(search);
		long replace_length = ustrlen(replace);
		long length = ustrlen(buffer) + 1;
		long delta;
		wchar_t *match;

		if (replace_length <= search_length)
		{
			delta = search_length - replace_length;
			match = ustrstr(buffer, search);
			if (match)
			{
				do
				{
					replacements++;
					csmemcpy(match, replace, 2 * replace_length);
					if (delta > 0)
					{
						csmemmove(
							&match[replace_length],
							&match[search_length],
							2 * (length - (match - buffer) - replace_length));
						length -= delta;
					}
					match = ustrstr(buffer, search);
				}
				while (match);
			}
		}
		else
		{
			delta = replace_length - search_length;
			for (match = ustrstr(buffer, search);
				match;
				match = ustrstr(&match[search_length], search))
			{
				replacements++;
			}
			if (replacements > 0)
			{
				buffer = pool_resize_pointer(
					widget_memory_pool,
					buffer,
					2 * (delta * replacements + length),
					"c:\\halo\\SOURCE\\interface\\ui_widget.c",
					4994);
				if (!buffer)
				{
					replacements = NONE;
				}
				else
				{
					for (match = ustrstr(buffer, search);
						match;
						match = ustrstr(buffer, search))
					{
						csmemmove(
							&match[replace_length],
							&match[search_length],
							2 * (length - (match - buffer) - search_length));
						csmemcpy(match, replace, 2 * replace_length);
						length += delta;
					}
					*string = buffer;
				}
			}
		}
	}

	return replacements;
}


/* port: a text box's font and the width its lines have (its bounds less
its offset on each side), for port code that fits its own text to it
(menu_functions.c's About): FALSE when it has no font */
boolean ui_widget_port_text_box_room(
	struct widget_instance *widget,
	long *font_index,
	short *width)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(widget->definition_tag_index);

	if (definition->text_font.index == NONE)
		return FALSE;
	*font_index = definition->text_font.index;
	*width = (short)(definition->bounds.x1 - definition->bounds.x0 - 2 * definition->horizontal_offset);
	return TRUE;
}

#ifdef HALO_MAP_LIST
/* port: the width of the first `length` characters of `text` in the font the
draw mode has (menu_text_fit's measure: port/common/ui/host/menu_text_fit.c) */
static long ui_widget_port_text_measure(
	void *context,
	wchar_t const *text,
	long length)
{
	wchar_t line[MENU_TEXT_FIT_LENGTH];
	rectangle2d measure;
	rectangle2d ink;
	rectangle2d cursor;

	(void)context;
	length = MIN(length, (long)NUMBEROF(line) - 1);
	csmemcpy(line, text, length * sizeof(wchar_t));
	line[length] = 0;
	set_rectangle2d(&measure, 0, 0, SHORT_MAX, SHORT_MAX);
	draw_unicode_string_compute_bounds(&measure, line, &ink, &cursor);
	return MAX(cursor.x0, ink.x1);
}

/* port: `text` (a buffer of `size` characters) fitted to a text box's room
(ui_widget_port_text_box_room) in its font: a word wider than the box, which
would run past its edge and be clipped there, is cut with "..."
(menu_text_fit), and lines the box is not tall enough to show are left out.
For the names the port adds to the menus' map lists (a Custom Edition
file's, an MCC level's: ui_map_list.c, menu_functions.c); the game's own
strings fit their boxes. Leaves the draw mode as the box's font, left,
white. FALSE (the text as it was) when the box has no font. */
boolean ui_widget_port_text_box_fit(
	struct widget_instance *widget,
	wchar_t *text,
	long size)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(widget->definition_tag_index);
	real_argb_color white = { 1.0f, 1.0f, 1.0f, 1.0f };
	rectangle2d measure;
	rectangle2d ink;
	rectangle2d ink_two;
	rectangle2d one_line;
	rectangle2d two_lines;
	long font_index;
	short width;
	long line_height, height, lines = 0, y;

	if (!ui_widget_port_text_box_room(widget, &font_index, &width))
		return FALSE;
	draw_string_set_draw_mode(font_index, NONE, _text_justification_left, 0, &white);
	/* (the lines the box shows: each whose baseline is above its bottom, as
	draw_unicode_string draws them, at least one; the font's baseline from a
	capital's ink, its line height from a second line's cursor) */
	set_rectangle2d(&measure, 0, 0, SHORT_MAX, SHORT_MAX);
	draw_unicode_string_compute_bounds(&measure, L"X", &ink, &one_line);
	draw_unicode_string_compute_bounds(&measure, L"X\rX", &ink_two, &two_lines);
	line_height = two_lines.y1 - one_line.y1;
	height = definition->bounds.y1 - definition->bounds.y0 - definition->vertical_offset;
	for (y = ink.y1; line_height > 0 && y < height; y += line_height)
		lines++;
	menu_text_fit(text, size, width, MAX(lines, 1), ui_widget_port_text_measure, NULL);
	return TRUE;
}
#endif

/* port: the port's own error text (display_error_text_deferred), which may be
longer than a line of its dialog: broken at spaces (the strings' line break,
'\r') where a line would be wider than `width` in the font drawn with.
FALSE when a line is still wider (a word longer than a line). */
static boolean ui_widget_port_text_wrap(
	wchar_t *text,
	rectangle2d const *bounds,
	short width)
{
	long line_start = 0;
	long last_space = NONE;
	long index;
	boolean fits = TRUE;

	for (index = 0; ; index++)
	{
		wchar_t character = text[index];

		if (character == L'\r' || character == L'\n')
		{
			line_start = index + 1;
			last_space = NONE;
			continue;
		}
		if (character == L' ' || character == 0)
		{
			wchar_t line[256];
			long length = MIN(index - line_start, (long)NUMBEROF(line) - 1);
			rectangle2d text_bounds;
			rectangle2d cursor_bounds;

			csmemcpy(line, text + line_start, length * sizeof(wchar_t));
			line[length] = 0;
			draw_unicode_string_compute_bounds(bounds, line, &text_bounds, &cursor_bounds);
			if (cursor_bounds.x0 - bounds->x0 > width && last_space != NONE)
			{
				text[last_space] = L'\r';
				line_start = last_space + 1;
				/* (the line begun, the word just measured: wider alone?) */
				length = MIN(index - line_start, (long)NUMBEROF(line) - 1);
				csmemcpy(line, text + line_start, length * sizeof(wchar_t));
				line[length] = 0;
				draw_unicode_string_compute_bounds(bounds, line, &text_bounds, &cursor_bounds);
			}
			if (cursor_bounds.x0 - bounds->x0 > width)
				fits = FALSE;
			if (character == 0)
				break;
			last_space = index;
		}
	}

	return fits;
}

#ifndef HALO_XBOX_CONSOLE
/* port: text with its first gap (two spaces or more, where a picture sits)
wider by at least `width` in the font drawn with, in buffer; the text as it
is when it has no gap or the buffer is too small. The box's right edge moves
right by as much as the text grows: the text box was moved left by the
width (ui_widget_port_key_cap_shift) and the words after the gap stay where
they were, so a box as narrow as its text (the help screens' "PRESS  TO
CONTINUE") cut off its last letter (#2371) */
static wchar_t const *ui_widget_port_text_widen_gap(
	wchar_t const *text,
	rectangle2d *bounds,
	short width,
	wchar_t *buffer,
	long count)
{
	rectangle2d text_bounds;
	rectangle2d one;
	rectangle2d two;
	long start;
	long length = ustrlen(text);
	long spaces;
	long index;
	short space_width;

	for (start = 0; text[start] && !(text[start] == L' ' && text[start + 1] == L' '); start++)
		;
	if (!text[start])
		return text;
	draw_unicode_string_compute_bounds(bounds, L" ", &text_bounds, &one);
	draw_unicode_string_compute_bounds(bounds, L"  ", &text_bounds, &two);
	space_width = (short)(two.x0 - one.x0);
	if (space_width <= 0)
		return text;
	spaces = (width + space_width - 1) / space_width;
	if (length + spaces >= count)
		return text;
	csmemcpy(buffer, text, start * sizeof(wchar_t));
	for (index = 0; index < spaces; index++)
		buffer[start + index] = L' ';
	csmemcpy(buffer + start + spaces, text + start, (length - start + 1) * sizeof(wchar_t));
	bounds->x1 = (short)(bounds->x1 + spaces * space_width);
	return buffer;
}
#endif

/* a text box's text, in its own block of the widget pool, made as big as
the string needs. port: when the pool can't give it a bigger block, the text
box keeps the block and the text it had. The Xbox's code dropped the block
(never given back) and kept the "<out of memory>" string in its place, which
the next frame handed back to the pool as if it were a block of its own: a
halt in stack_memory_pool.c in builds that check (#1832) */
static void widget_instance_text_box_text_set(
	struct widget_instance *widget,
	wchar_t const *string,
	unsigned long length)
{
	wchar_t *text = pool_resize_pointer(
		widget_memory_pool,
		widget->parameters.text_box.text,
		2 * length + 2,
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		4421);

	if (text)
	{
		widget->parameters.text_box.text = text;
		csmemcpy(text, string, 2 * length);
		text[length] = 0;
	}

	return;
}

static void widget_instance_render_text_box(
	struct widget_instance *widget,
	struct ui_widget_definition *definition,
	rectangle2d *clip_rect,
	point2d offset,
	boolean focus)
{
	wchar_t **text;
	wchar_t const *drawn;
#ifndef HALO_XBOX_CONSOLE
	wchar_t gapped[256];
#endif
	long search_index;
	long font_index;
	short justification;
	real alpha_modifier;
	real color_alpha;
	real_argb_color color;
	rectangle2d bounds;
	rectangle2d clip;

	if (definition->text_label_string_list.index != NONE)
	{
		short string_list_index;
		wchar_t *string;
		unsigned long length;
#ifdef HALO_MAP_LIST
		wchar_t fitted[MENU_TEXT_FIT_LENGTH];
#endif

		if (widget->parameters.text_box.string_list_index == NONE)
			string_list_index = definition->string_list_index;
		else
			string_list_index = widget->parameters.text_box.string_list_index;
#ifdef HALO_MAP_LIST
		/* port: a string of the menus' map list's own, past ui.map's, fitted
		to the box (a name wider than a map card: ui_widget_port_text_box_fit) */
		string = (wchar_t *)ui_map_list_text(string_list_index);
		if (string)
		{
			ustrncpy(fitted, string, NUMBEROF(fitted) - 1);
			fitted[NUMBEROF(fitted) - 1] = 0;
			if (ui_widget_port_text_box_fit(widget, fitted, NUMBEROF(fitted)))
				string = fitted;
		}
		if (!string)
#endif
		string = widget == ui_widget_port_error_text_box && ui_widget_port_error_text ?
			(wchar_t *)ui_widget_port_error_text :
			unicode_string_list_get_string(definition->text_label_string_list.index, string_list_index);
#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_ONLINE_GAMES)
		/* (ONLINE GAMES' item and description share System Link's tags) */
		if (ui_widget_online_games_item(widget))
			string = L"ONLINE GAMES";
#ifdef UI_WIDGET_COOP_ITEM
		else if (ui_widget_coop_item(widget))
			string = L"ONLINE CO-OP";
		else if (online_games.coop_described && widget->definition_tag_index == online_games.description_text_tag)
			string = L"Host the campaign for friends\r\nto join from their own\r\nmachines.";
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
		else if (ui_widget_forge_item(widget))
			string = L"FORGE";
		else if (online_games.forge_described && widget->definition_tag_index == online_games.description_text_tag)
			string = L"Build a layout of a \r\nmultiplayer map, or play \r\none you saved.";
#endif
#ifdef HALO_GUIDE
		else if (ui_widget_find_game_item(widget))
			/* (the Chupathingy menus' without "(BETA)") */
			string = pc_menus_chupathingy() ? L"FIND GAME" : L"FIND GAME (BETA)";
		else if (online_games.find_game_described && widget->definition_tag_index == online_games.description_text_tag)
		{
			extern wchar_t const *menu_find_game_description(void);

			string = (wchar_t *)menu_find_game_description();
		}
		else if (ui_widget_delta_item(widget))
			string = L"DELTA";
		else if (online_games.delta_described && widget->definition_tag_index == online_games.description_text_tag)
			string = L"Start a party, invite your \r\nfriends and bring them to \r\nyour game.";
#endif
#ifdef HALO_GAME_BROWSER
		else if (ui_widget_setup_entry_item(widget))
			string = (wchar_t *)ui_widget_setup_entry_label(ui_widget_setup_entry_kind(widget));
		else if (setup_entry.described != NONE && widget->definition_tag_index == setup_entry.description_text_tag)
			string = (wchar_t *)ui_widget_setup_entry_words(setup_entry.described);
#endif
#ifdef HALO_CONSOLE_MAP_BROWSER
		else if (ui_widget_map_browser_item(widget))
			string = L"MAP BROWSER";
		else if (online_games.map_browser_described && widget->definition_tag_index == online_games.description_text_tag)
		{
			/* (the port's own words: it names where its maps come from) */
			extern wchar_t const *maps_screen_description(void);

			string = (wchar_t *)maps_screen_description();
		}
#endif
		else if (online_games.described && widget->definition_tag_index == online_games.description_text_tag)
			/* (broken in lines as the game's own: the text box does not wrap) */
#ifdef HALO_CONSOLE_ONLINE_GAMES
			string = L"See the games hosted over \r\nthe internet, on the \r\ncommunity's game list.";
#else
			string = L"Find and join games hosted \r\nover the internet, on the \r\ncommunity's game list.";
#endif
#endif
#ifdef HALO_GUIDE
		{
			/* port: the pause menu's DELTA, with a count ("DELTA 2") */
			wchar_t const *guide_label = guide_pause_label(definition->text_label_string_list.index);

			if (guide_label)
				string = (wchar_t *)guide_label;
		}
#endif
		/* port: the description of a spinner's extra item */
		if (string_list_index >= SPINNER_EXTRA_DESCRIPTION_BASE &&
			string_list_index < SPINNER_EXTRA_DESCRIPTION_BASE +
				(short)NUMBEROF(spinner_extras) * SPINNER_EXTRA_DESCRIPTIONS_EACH)
		{
			short extra = (short)((string_list_index - SPINNER_EXTRA_DESCRIPTION_BASE) / SPINNER_EXTRA_DESCRIPTIONS_EACH);
			short item = (short)((string_list_index - SPINNER_EXTRA_DESCRIPTION_BASE) % SPINNER_EXTRA_DESCRIPTIONS_EACH);

			if (item < spinner_extras[extra].count)
				string = (wchar_t *)spinner_extras[extra].descriptions[item];
		}
		if (widget == ui_widget_port_override_box && ui_widget_port_override_text)
			string = (wchar_t *)ui_widget_port_override_text;
		length = ustrlen(string);
		widget_instance_text_box_text_set(widget, string, length);
	}
	text = &widget->parameters.text_box.text;
	if (!*text || !**text)
		return;
	for (search_index = 0;
		search_index < definition->search_and_replace_functions.count;
		search_index++)
	{
		struct ui_widget_search_and_replace_reference *reference =
			(struct ui_widget_search_and_replace_reference *)
				xbox_pointer(definition->search_and_replace_functions.address) +
			search_index;

		if (reference && reference->search_string[0])
		{
			wchar_t search_string[32];
			wchar_t *replace = ui_widget_search_and_replace_invoke(
				widget,
				reference->replace_function);

			search_and_replace(
				ascii_to_wide(
					reference->search_string,
					search_string,
					sizeof(search_string)),
				replace,
				text);
		}
	}
	font_index = definition->text_font.index;
	if (font_index == NONE)
	{
		error(
			_error_silent,
			"failed to render text box widget because the font tag was invalid");

		return;
	}
	justification = definition->justification;
	if (justification < 0 || justification >= NUMBER_OF_TEXT_JUSTIFICATIONS)
	{
		error(
			_error_silent,
			"failed to render text box widget because the justification was invalid");

		return;
	}
	if (!widget->visible)
		return;
	alpha_modifier = widget_instance_get_cumulative_alpha_modifier(widget);
	bounds = definition->bounds;
	clip = clip_rect ? *clip_rect : definition->bounds;
	bounds.x1 += offset.x;
	bounds.y1 += offset.y;
	bounds.x0 += offset.x;
	bounds.y0 += offset.y;
	bounds.x0 += definition->horizontal_offset;
	bounds.y0 += definition->vertical_offset;
	if (focus)
	{
		color = get_ui_argb_white();
		color_alpha = definition->text_color.alpha;
	}
	else
	{
		color = definition->text_color;
		if (1.0f == color.red && 1.0f == color.green && 1.0f == color.blue)
		{
			color = get_ui_argb_white();
			color_alpha = definition->text_color.alpha;
		}
		else
		{
			color_alpha = color.alpha;
		}
	}
	/* port: a colour the PC menus give this text box (the lobby's players
	by team: menu_functions.c) */
	{
		extern boolean pc_menu_text_color(struct widget_instance const *widget, real_rgb_color *rgb);

		pc_menu_text_color(widget, &color.rgb);
	}
	color.alpha = alpha_modifier * color_alpha;
	if (TEST_FLAG(definition->text_box_flags, _text_box_flashing_text_bit))
	{
		color.alpha = (((real)cos(
			widget_globals.current_system_milliseconds *
				SECONDS_PER_MILLISECOND * 3.0f) + 1.5f) * 0.4f) * color.alpha;
	}
	draw_string_set_draw_mode(font_index, NONE, justification, 0, &color);
	/* port: the port's own error text, wrapped to its dialog: the box its
	background draws (narrower than the text box; its picture is padded to a
	power of two, so a margin of the text's offset on each side and as much
	again), and as tall as the text box less its offset above and as much
	below (the dialog's footer). Text that would be taller, or wider (a word
	longer than a line), is drawn in the menus' smaller font. */
	if (widget == ui_widget_port_error_text_box && ui_widget_port_error_text)
	{
		struct bitmap_data *background = definition->background_bitmap.index != NONE ?
			bitmap_group_get_bitmap_from_sequence(definition->background_bitmap.index, 0, 0) : NULL;
		short width = (short)(definition->bounds.x1 - definition->bounds.x0);
		short height = (short)(definition->bounds.y1 - definition->bounds.y0 - 2 * definition->vertical_offset);
		wchar_t wrapped[512];
		rectangle2d text_bounds;
		rectangle2d cursor_bounds;

		if (background && background->width > 0 && background->width < width)
			width = background->width;
		width = (short)(width - 4 * definition->horizontal_offset);
		ustrncpy(wrapped, *text, NUMBEROF(wrapped) - 1);
		wrapped[NUMBEROF(wrapped) - 1] = 0;
		if (!ui_widget_port_text_wrap(wrapped, &bounds, width) ||
			(draw_unicode_string_compute_bounds(&bounds, wrapped, &text_bounds, &cursor_bounds),
			cursor_bounds.y1 - bounds.y0 > height))
		{
			long small_font_index = tag_loaded('font', "ui\\small_ui");

			if (small_font_index != NONE)
			{
				font_index = small_font_index;
				draw_string_set_draw_mode(font_index, NONE, justification, 0, &color);
			}
		}
		ui_widget_port_text_wrap(*text, &bounds, width);
	}
	/* MCC owns these text boxes; wrap their instance copies to the panel
	 * width without changing the map's objective strings or other menus. */
	{
		if (mcc_pause_text_wrap_needed(widget->definition_tag_index))
		{
			ui_widget_port_text_wrap(*text, &bounds, (short)(bounds.x1 - bounds.x0));
			clip.x0 = MAX(clip.x0, bounds.x0);
			clip.y0 = MAX(clip.y0, bounds.y0);
			clip.x1 = MIN(clip.x1, bounds.x1);
			clip.y1 = MIN(clip.y1, bounds.y1);
		}
	}
	drawn = *text;
#ifndef HALO_XBOX_CONSOLE
	/* port: a key cap wider than the picture it stands for, set in a gap of
	this text (the help screens' "PRESS       TO CONTINUE"): the text moved
	left by as much for its words before the cap
	(ui_widget_port_key_cap_shift), and its gap is made that much wider, so
	the words after the cap stay where they were, clear of it */
	if (widget == ui_widget_port_key_cap_gap_widget && ui_widget_port_key_cap_gap > 0 &&
		justification == _text_justification_left)
	{
		drawn = ui_widget_port_text_widen_gap(*text, &bounds, ui_widget_port_key_cap_gap, gapped, NUMBEROF(gapped));
	}
#endif
	if (string_has_icons_to_draw(drawn))
	{
		draw_string_icons_for_menus = TRUE;
		draw_string_key_caps = TRUE;
#ifdef HALO_GAME_BROWSER
		/* port: a prompt whose words are set to sit centered with the
		controller's button in them (the split screen setup's "Press A to
		Join"): moved left by half of how much wider its key caps make it, so
		"Press ENTER to Join" is centered as "Press A to Join" is */
		{
			char const *prompt_name = tag_get_name(widget->definition_tag_index);
			size_t prompt_name_length = prompt_name ? strlen(prompt_name) : 0;
			static char const centered_prompt[] = "\\press_start_to_join";

			if (justification == _text_justification_left && prompt_name_length >= sizeof(centered_prompt) - 1 &&
				!csstrcmp(prompt_name + prompt_name_length - (sizeof(centered_prompt) - 1), centered_prompt))
			{
				rectangle2d measured = bounds;

				draw_string_measuring = TRUE;
				draw_string_key_caps_wider = 0;
				draw_string_and_hack_in_icons(&measured, &clip, NULL, 0, drawn, FALSE);
				draw_string_measuring = FALSE;
				if (draw_string_key_caps_wider > 0)
					bounds.x0 = (short)(bounds.x0 - draw_string_key_caps_wider / 2);
			}
		}
#endif
		draw_string_and_hack_in_icons(&bounds, &clip, NULL, 0, drawn, FALSE);
		draw_string_key_caps = FALSE;
		draw_string_icons_for_menus = FALSE;
	}
	else
		rasterizer_draw_unicode_string(&bounds, &clip, NULL, 0, drawn);

	return;
}

static void widget_instance_render_spinner_list(
	struct widget_instance *widget,
	struct ui_widget_definition *definition,
	rectangle2d *clip_rect,
	point2d offset,
	boolean focus)
{
	long header_frame_index = 0;
	long footer_frame_index = 0;
	real alpha_modifier = widget_instance_get_cumulative_alpha_modifier(widget);
	short last_list_tab_direction;
	struct bitmap_data *bitmap;
	rectangle2d bounds;

	if (!widget->visible)
		return;
	last_list_tab_direction = widget->parameters.list.last_list_tab_direction;
	if (last_list_tab_direction)
	{
		switch (SIGN(last_list_tab_direction))
		{
		case -1:
			widget->parameters.list.last_list_tab_direction =
				last_list_tab_direction + 1;
			header_frame_index = 1;
			break;

		case 1:
			widget->parameters.list.last_list_tab_direction =
				last_list_tab_direction - 1;
			footer_frame_index = 1;
			break;
		}
	}
	bitmap = bitmap_group_get_bitmap_from_sequence(
		definition->list_header_bitmap.index,
		0,
		header_frame_index);
	if (bitmap)
	{
		struct rasterizer_dynamic_screen_geometry_parameters parameters;
		long alpha = fast_ftol(alpha_modifier * 255.0f);

		csmemset(&parameters, 0, sizeof(parameters));
		bounds = definition->list_header_bounds;
		/* port: a spinner with extra items may be wider, to the left, its
		arrow with it */
		{
			short wider = spinner_string_list_extra_wider(definition->text_label_string_list.index);

			bounds.x0 -= wider;
			bounds.x1 -= wider;
		}
		bounds.x0 += offset.x;
		bounds.y0 += offset.y;
		bounds.x1 += offset.x;
		bounds.y1 += offset.y;
		draw_bitmap_in_rect(
			bitmap,
			&bounds,
			&bounds,
			clip_rect,
			(alpha << 24) | 0x00FFFFFF,
			&parameters,
			FALSE);
	}
	bitmap = bitmap_group_get_bitmap_from_sequence(
		definition->list_footer_bitmap.index,
		0,
		footer_frame_index);
	if (bitmap)
	{
		struct rasterizer_dynamic_screen_geometry_parameters parameters;
		long alpha = fast_ftol(alpha_modifier * 255.0f);

		csmemset(&parameters, 0, sizeof(parameters));
		bounds = definition->list_footer_bounds;
		bounds.x0 += offset.x;
		bounds.y0 += offset.y;
		bounds.x1 += offset.x;
		bounds.y1 += offset.y;
		draw_bitmap_in_rect(
			bitmap,
			&bounds,
			&bounds,
			clip_rect,
			(alpha << 24) | 0x00FFFFFF,
			&parameters,
			FALSE);
	}
	if (definition->child_widgets.count == 0)
	{
		wchar_t *item_text;

		if (definition->text_label_string_list.index != NONE)
		{
			short string_index = widget->parameters.list.selected_index;
			wchar_t *string = spinner_string_list_get_string(
				definition->text_label_string_list.index,
				string_index);
			unsigned long length = ustrlen(string);

			item_text = pool_new_pointer(
				widget_memory_pool,
				2 * length + 2,
				"c:\\halo\\SOURCE\\interface\\ui_widget.c",
				4610);
			if (item_text)
			{
				long search_index;

				csmemcpy(item_text, string, 2 * length);
				item_text[length] = 0;
				for (search_index = 0;
					search_index < definition->search_and_replace_functions.count;
					search_index++)
				{
					struct ui_widget_search_and_replace_reference *reference =
						(struct ui_widget_search_and_replace_reference *)
							xbox_pointer(definition->search_and_replace_functions.address) +
						search_index;

					if (reference && reference->search_string[0])
					{
						wchar_t search_string[32];
						wchar_t *replace = ui_widget_search_and_replace_invoke(
							widget,
							reference->replace_function);

						search_and_replace(
							ascii_to_wide(
								reference->search_string,
								search_string,
								sizeof(search_string)),
							replace,
							&item_text);
					}
				}
			}
		}
		else
		{
			item_text = widget->parameters.list.item_text;
		}
		if (item_text)
		{
			if (definition->text_font.index == NONE)
			{
				error(
					_error_silent,
					"failed to render spinner list item because the font tag was invalid");
			}
			else if (definition->justification < 0 ||
				definition->justification >= NUMBER_OF_TEXT_JUSTIFICATIONS)
			{
				error(
					_error_silent,
					"failed to render spinner list item because the justification was invalid");
			}
			else
			{
				real text_alpha_modifier =
					widget_instance_get_cumulative_alpha_modifier(widget);
				real color_alpha;
				real_argb_color color;
				rectangle2d clip = clip_rect ? *clip_rect : definition->bounds;

				bounds = definition->bounds;
				bounds.x1 += offset.x;
				bounds.y1 += offset.y;
				bounds.x0 += offset.x;
				bounds.y0 += offset.y;
				/* port: a spinner with extra items (three digits) may be wider, to
				the left */
				{
					short wider = spinner_string_list_extra_wider(definition->text_label_string_list.index);

					bounds.x0 -= wider;
					clip.x0 -= wider;
				}
				if (focus)
				{
					color.alpha = definition->text_color.alpha;
					color.rgb = get_ui_rgb_white();
					color_alpha = color.alpha;
				}
				else
				{
					color = definition->text_color;
					if (1.0f == color.red &&
						1.0f == color.green &&
						1.0f == color.blue)
					{
						color_alpha = definition->text_color.alpha;
					}
					else
					{
						color_alpha = color.alpha;
					}
				}
				color.alpha = text_alpha_modifier * color_alpha;
				if (TEST_FLAG(
						definition->text_box_flags,
						_text_box_flashing_text_bit))
				{
					color.alpha = (((real)sin(
						widget_globals.current_system_milliseconds *
							SECONDS_PER_MILLISECOND * 3.0f) + 1.0f) * 0.5f) *
						color.alpha;
				}
				draw_string_set_draw_mode(
					definition->text_font.index,
					NONE,
					definition->justification,
					0,
					&color);
				/* port: a value too long for the spinner scrolls left and back
				while its row has the focus
				(port/linux/game/menu_functions.c's pc_menu_text_marquee):
				still for a second at each end, 30 units a second between */
				{
					extern long pc_menu_text_marquee(struct widget_instance const *widget, boolean focus);
					long elapsed = pc_menu_text_marquee(widget, focus);

					if (elapsed != NONE)
					{
						rectangle2d measure = bounds;
						rectangle2d text_bounds;
						rectangle2d cursor_bounds;
						short width = (short)(bounds.x1 - bounds.x0);
						short text_width;

						measure.x1 = (short)(measure.x0 + 4000);
						draw_string_set_draw_mode(definition->text_font.index, NONE, 0, 0, &color);
						draw_unicode_string_compute_bounds(&measure, item_text, &text_bounds, &cursor_bounds);
						text_width = (short)(text_bounds.x1 - text_bounds.x0);
						if (text_width > width)
						{
							long travel = text_width - width + 4;
							long moving = travel * 1000 / 30;
							long cycle = elapsed % (2 * (1000 + moving));
							long shift = cycle < 1000 ? 0 :
								cycle < 1000 + moving ? (cycle - 1000) * 30 / 1000 :
								cycle < 2000 + moving ? travel : travel - (cycle - 2000 - moving) * 30 / 1000;

							clip = bounds;
							bounds.x0 = (short)(bounds.x0 + 2 - shift);
							bounds.x1 = (short)(bounds.x0 + text_width + 8);
						}
						else
						{
							draw_string_set_draw_mode(definition->text_font.index, NONE, definition->justification,
								0, &color);
						}
					}
				}
				rasterizer_draw_unicode_string(&bounds, &clip, NULL, 0, item_text);
			}
		}
		/* port: none to give back when the pool had no room for it (the
		Xbox's code gave back the NULL: an "invalid pointer" halt, #1832) */
		if (definition->text_label_string_list.index != NONE && item_text)
			dispose_pointer(widget_memory_pool, item_text);
	}

	return;
}

/* port: the width of the view the widgets are drawn in (render_ui_widgets'
window), in the screen's units; 0 outside a player's view. A quarter of three
or four players' split screen is narrower than the screen, and its menus'
dims widen to the quarter's edges, not the screen's (#1419) */
static long ui_widget_view_width = 0;

#ifndef HALO_XBOX_CONSOLE
#include "../../port/linux/src/ui_point.h"

/* ---------- the mouse (desktop builds)

The menus were made for a controller: the d-pad moves the focus through a
screen's items and A activates the focused one. With the mouse
(port/linux/include/halo_ui_pointer.h) the item under the pointer takes the
focus, a left click presses A on it (on a spinner list, left or right by the
half clicked), a right click presses B and the wheel the d-pad. The items and
where they are drawn are noted while the menus draw (ui_mouse_note_target),
for the next frame's processing (ui_widgets_process_mouse), which forgets
them: widgets can be deleted from then on. */

#define UI_MOUSE_MAXIMUM_TARGETS 96
/* a widget's left or top this far out is none (ui_mouse_note_target) */
#define UI_MOUSE_NO_EDGE -1000

enum ui_mouse_target_kind
{
	/* an item the d-pad moves the focus to: a click presses A on it */
	_ui_mouse_target_item,
	/* a list showing one value at a time: a click on either half steps it
	that way */
	_ui_mouse_target_value,
	/* one of the items a list shows side by side (profiles, levels): the
	list steps to it, and a click then presses A */
	_ui_mouse_target_list_slot,
	/* a button's icon and label in a screen's key: a click presses it */
	_ui_mouse_target_button,
	/* the band of a list's slot rows left of its first slot (a list showing
	several items): a click steps the list back by one */
	_ui_mouse_target_list_back,
	/* the band right of its last slot: a click steps it forward by one */
	_ui_mouse_target_list_forward,
	/* a setting's row around its value (ui_mouse_merge_setting_rows): the
	pointer gives the value the focus, and a click does nothing more */
	_ui_mouse_target_row,
	/* a tab of a screen of ours, which the d-pad never reaches (the
	Chupathingy menus' game type editor's, named tab_...): a click sends
	its A to it, which opens its page */
	_ui_mouse_target_tab,
	/* the mouse's player's box of the split screen setup's SELECT PROFILE
	(a box for each controller, the first player's the keyboard and mouse's):
	a click in it, but on its profile's name and arrows (a value), sends its
	A to it, which joins, picks the profile shown or starts the game (#852) */
	_ui_mouse_target_player_box
};

struct ui_mouse_target
{
	struct widget_instance *widget;
	rectangle2d bounds;
	short kind;
	short button_index;
	/* where a value splits into previous / next: the middle of its box
	before ui_mouse_widen_values widens it, so across the middle of the value
	as drawn, where its arrows are, and up and down the middle of its row once
	ui_mouse_merge_setting_rows has given it the row's height. A widened box
	that a neighbour or the screen's edge holds to one side keeps it */
	short split_x;
	short split_y;
	/* a button's parts, kept so its area can be settled once the whole frame's
	buttons are known (ui_mouse_fit_button_targets) */
	rectangle2d icon_bounds;
	struct widget_instance *label;
	rectangle2d label_bounds;
};

static struct ui_mouse_target ui_mouse_targets[UI_MOUSE_MAXIMUM_TARGETS];
static long ui_mouse_target_count = 0;
static boolean ui_mouse_noting_targets = FALSE;
/* the frame's targets are noted and settled (ui_mouse_fit_button_targets,
ui_mouse_merge_setting_rows, ui_mouse_widen_values) by one render only:
render_ui_widgets runs once per player's viewport, and once more for a
mirror (render.c), and a second render would note the same widgets again
and widen the values once more, which moves their split off the arrows.
Cleared with the targets, by ui_widgets_process_mouse */
static boolean ui_mouse_targets_settled = FALSE;

/* The presses the mouse makes, posted one a frame: the event queue keeps
only the latest event posted between two frames (queue_event). What they
lead to (the focus, a list's position) is only known once they have been
processed, so the pointer's next hover or click waits for them. */
#define UI_MOUSE_MAXIMUM_PRESSES 16

static short ui_mouse_presses[UI_MOUSE_MAXIMUM_PRESSES];
static long ui_mouse_press_count = 0;
static boolean ui_mouse_hover_pending = FALSE;
static boolean ui_mouse_click_pending = FALSE;
/* whether the pointer moved the focus last (the d-pad clears it): a list
then doesn't scroll on at its end, which the pointer, moving, would make it
do every frame (menu_functions.c) */
static boolean ui_mouse_focused_last = FALSE;
static short ui_mouse_hover_x, ui_mouse_hover_y;
static short ui_mouse_click_x, ui_mouse_click_y;
/* whether the latest pointer read was the touchscreen: the taller legend
areas are for a finger only, the desktop mouse keeps their original height */
static boolean ui_mouse_pointer_is_touch = FALSE;

/* ---------- the debug view of the targets (debug.touch_targets)

Drawn by render_ui_widgets in the pass that noted the targets: the list is
only valid from the render that noted them to the next
ui_widgets_process_mouse, which clears it. */

#define UI_DEBUG_MARK_MILLISECONDS 3000
#define UI_DEBUG_KEYBOARD_RECTANGLES 96

struct ui_debug_mark
{
	boolean shown;
	short x, y;
	unsigned long time;
};

static struct ui_debug_mark ui_debug_down_mark, ui_debug_tap_mark;
/* the frames ui_widgets_process_mouse has run, and the one the latest tap arrived in */
static long ui_debug_frame, ui_debug_click_frame;

void platform_log(char const *format, ...);
int config_boolean(char const *name);

/* whether debug.touch_targets is on; read once: settings do not change
while the game runs */
static boolean ui_debug_targets_enabled(
	void)
{
	static long enabled = NONE;

	if (enabled == NONE)
		enabled = config_boolean("debug.touch_targets") != 0;

	return enabled != 0;
}

/* outlines a rectangle, 2 menu pixels thick, in menu coordinates; the
caller has the menus' centering offset on (render.c sets
halo_screen_ui_offset(TRUE) around it; adding the offset inside would
double it) */
static void ui_debug_draw_outline(
	rectangle2d const *bounds,
	pixel32 color)
{
	rectangle2d edge;

	edge = *bounds;
	edge.y1 = edge.y0 + 2;
	draw_quad(&edge, color);
	edge = *bounds;
	edge.y0 = edge.y1 - 2;
	draw_quad(&edge, color);
	edge = *bounds;
	edge.x1 = edge.x0 + 2;
	draw_quad(&edge, color);
	edge = *bounds;
	edge.x0 = edge.x1 - 2;
	draw_quad(&edge, color);

	return;
}

/* draws a cross of about 8 menu pixels at a mark that is still within its 3 seconds */
static void ui_debug_draw_mark(
	struct ui_debug_mark const *mark,
	pixel32 color)
{
	rectangle2d arm;

	if (!mark->shown ||
		system_milliseconds() - mark->time > UI_DEBUG_MARK_MILLISECONDS)
	{
		return;
	}
	arm.x0 = mark->x - 4;
	arm.x1 = mark->x + 4;
	arm.y0 = mark->y - 1;
	arm.y1 = mark->y + 1;
	draw_quad(&arm, color);
	arm.x0 = mark->x - 1;
	arm.x1 = mark->x + 1;
	arm.y0 = mark->y - 4;
	arm.y1 = mark->y + 4;
	draw_quad(&arm, color);

	return;
}

/* outlines the targets the pointer code collected this frame and the last
finger-down and tap points; only for the render that notes the targets
(the first player's): a split-screen viewport that is not hit-tested shows
nothing or it would show outlines that no tap uses */
static void ui_debug_draw_targets(
	boolean first_players_render)
{
	long index;

	if (!first_players_render || !ui_debug_targets_enabled())
		return;
	if (virtual_keyboard_active())
	{
		rectangle2d rectangles[UI_DEBUG_KEYBOARD_RECTANGLES];
		long count = virtual_keyboard_target_rectangles(rectangles, UI_DEBUG_KEYBOARD_RECTANGLES);

		for (index = 0; index < count; index++)
			ui_debug_draw_outline(&rectangles[index], 0xc0ffffff);
	}
	else
	{
		for (index = 0; index < ui_mouse_target_count; index++)
		{
			/* in the order of enum ui_mouse_target_kind; the band's two sides
			share orange, which no other kind uses */
			static pixel32 const colors[] = { 0xc000ff00, 0xc04080ff, 0xc0ffff00, 0xc0ff0000, 0xc0ff8000, 0xc0ff8000,
				0x8000ffff, 0xc0ff00ff, 0x80ffffff };
			short kind = ui_mouse_targets[index].kind;

			if (kind == NONE)
				continue;
			ui_debug_draw_outline(&ui_mouse_targets[index].bounds, colors[PIN(kind, 0, 8)]);
		}
	}
	ui_debug_draw_mark(&ui_debug_down_mark, 0xffff00ff);
	ui_debug_draw_mark(&ui_debug_tap_mark, 0xff00ffff);

	return;
}

/* remembers a finger-down or tap point for the debug view, to show it
for 3 seconds */
static void ui_debug_set_mark(
	struct ui_debug_mark *mark,
	short x,
	short y)
{
	mark->shown = TRUE;
	mark->x = x;
	mark->y = y;
	mark->time = system_milliseconds();

	return;
}

static void ui_mouse_press(
	short button_index)
{
	if (ui_mouse_press_count < UI_MOUSE_MAXIMUM_PRESSES)
		ui_mouse_presses[ui_mouse_press_count++] = button_index;

	return;
}

/* the widget's place among its parent's children, or NONE */
static long ui_mouse_child_index(
	struct widget_instance *widget)
{
	struct widget_instance *child;
	long index = 0;

	for (child = widget->parent ? widget->parent->child : NULL; child; child = child->next, index++)
	{
		if (child == widget)
			return index;
	}

	return NONE;
}

static void ui_mouse_list_directions(
	struct widget_instance *widget,
	short *back,
	short *forward);

/* a list that shows several of its items at once */
static boolean ui_mouse_list_shows_several(
	struct widget_instance *widget)
{
	return widget->type == _ui_widget_type_spinner_list &&
		ui_widget_definition_get(widget->definition_tag_index)->child_widgets.count > 1;
}

/* the button a screen key's icon stands for ("a_butn" and so on), or NONE */
static short ui_mouse_key_button(
	struct widget_instance *widget)
{
	static struct
	{
		char const *name;
		short button_index;
	} const keys[] =
	{
		{ "a_butn", _gamepad_analog_button_a },
		{ "b_butn", _gamepad_analog_button_b },
		{ "x_butn", _gamepad_analog_button_x },
		{ "y_butn", _gamepad_analog_button_y },
		{ "black_butn", _gamepad_analog_button_black },
		{ "white_butn", _gamepad_analog_button_white },
		{ "start_butn", _gamepad_binary_button_start },
		{ "back_butn", _gamepad_binary_button_back },
	};
	long tag_indices[2];
	long tag;

	/* the widget's name (ui.map's prompts, "a_butn"), or its picture's (the
	Chupathingy menus' prompts are "chupathingy\\prompts\\a", drawn from
	"chupathingy\\prompts\\a_butn": chupathingy/prompts.xml) */
	tag_indices[0] = widget->definition_tag_index;
	tag_indices[1] = ui_widget_definition_get(widget->definition_tag_index)->background_bitmap.index;
	for (tag = 0; tag < NUMBEROF(tag_indices); tag++)
	{
		char const *name = tag_indices[tag] != NONE ? tag_get_name(tag_indices[tag]) : NULL;
		char const *leaf = name ? strrchr(name, '\\') : NULL;
		long key_index;

		leaf = leaf ? leaf + 1 : name;
		for (key_index = 0; leaf && key_index < NUMBEROF(keys); key_index++)
		{
			long length = (long)strlen(keys[key_index].name);

			/* and the smaller icons of the dialogs, "a_butn_sm" */
			if (!strncmp(leaf, keys[key_index].name, length) &&
				(leaf[length] == '\0' || leaf[length] == '_'))
			{
				return keys[key_index].button_index;
			}
		}
	}

	return NONE;
}

/* a label or a picture: nothing in it takes an event (a PC list's heading,
the sort arrows of a column's head) */
static boolean ui_mouse_widget_is_decoration(
	struct widget_instance *widget)
{
	struct widget_instance *child;

	if (widget_instance_port_is_label(widget))
		return TRUE;
	if (widget_instance_can_handle_events(widget))
		return FALSE;
	for (child = widget->child; child; child = child->next)
	{
		if (!ui_mouse_widget_is_decoration(child))
			return FALSE;
	}

	return TRUE;
}

/* whether the d-pad moves the focus to a widget: an item of a column list,
or a child its parent tabs through */
static boolean ui_mouse_widget_is_item(
	struct widget_instance *widget)
{
	struct widget_instance *parent = widget->parent;
	struct ui_widget_definition *definition;
	long index;

	if (!parent || parent->type == _ui_widget_type_spinner_list)
		return FALSE;
	index = ui_mouse_child_index(widget);
	if (index == NONE || !widget_instance_can_receive_events(widget))
		return FALSE;
	if (parent->type == _ui_widget_type_column_list)
	{
		/* (not a PC list's heading, which the d-pad passes over: "JOIN
		GAME" above its choices, nor a picture in a column's head) */
		if (pc_menu_tag(parent->definition_tag_index) && ui_mouse_widget_is_decoration(widget))
			return FALSE;
		return !parent->parameters.list.list_items ||
			index < parent->parameters.list.number_of_items;
	}
	definition = ui_widget_definition_get(parent->definition_tag_index);
	if (!TEST_FLAG(definition->flags, _widget_dpad_updown_tabs_thru_children_bit) &&
		!TEST_FLAG(definition->flags, _widget_dpad_leftright_tabs_thru_children_bit))
	{
		return FALSE;
	}
	definition = ui_widget_definition_get(widget->definition_tag_index);

	return definition->event_handlers.count > 0 ||
		TEST_FLAG(definition->flags, _widget_pass_unhandled_events_to_children_bit) ||
		widget->type == _ui_widget_type_spinner_list ||
		widget->type == _ui_widget_type_column_list;
}

/* whether a widget is a tab of a screen of ours (port/assets/menus): one
named tab_... with an A of its own, which the d-pad never gives the focus */
static boolean ui_mouse_widget_is_tab(
	struct widget_instance *widget)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(widget->definition_tag_index);
	long handler_index;

	if (!widget->parent || !widget->visible || !widget->name || strncmp(widget->name, "tab_", 4) ||
		!pc_menu_tag(widget->definition_tag_index))
	{
		return FALSE;
	}
	for (handler_index = 0; handler_index < definition->event_handlers.count; handler_index++)
	{
		struct ui_widget_event_handler_reference *handler =
			(struct ui_widget_event_handler_reference *)xbox_pointer(definition->event_handlers.address) + handler_index;

		if (handler->event_type == _gamepad_analog_button_a)
			return TRUE;
	}

	return FALSE;
}

static boolean ui_mouse_widget_handles_a(
	struct widget_instance *widget);

/* whether a widget is the mouse's player's box of the split screen setup's
SELECT PROFILE (4way_profile_select's qtr_screen_..., the first
controller's, with an A of its own) */
static boolean ui_mouse_widget_is_player_box(
	struct widget_instance *widget)
{
	return widget->local_player_index == 0 && widget->parent &&
		widget_instance_can_receive_events(widget) && ui_mouse_widget_handles_a(widget) &&
		strstr(tag_get_name(widget->definition_tag_index), "\\4way_profile_select\\qtr_screen_") != NULL;
}

/* notes a target that steps a list by one, unless it is empty or the
targets are full */
static void ui_mouse_note_list_step(
	struct widget_instance *widget,
	rectangle2d const *bounds,
	short kind)
{
	struct ui_mouse_target *target;

	if (ui_mouse_target_count >= UI_MOUSE_MAXIMUM_TARGETS ||
		bounds->x0 >= bounds->x1 ||
		bounds->y0 >= bounds->y1)
	{
		return;
	}
	target = &ui_mouse_targets[ui_mouse_target_count++];
	target->widget = widget;
	target->bounds = *bounds;
	target->kind = kind;
	target->button_index = NONE;
	/* as ui_mouse_note_target sets them for any target that is not a
	button: only a value's split and a button's parts are read, and no stale
	field of an earlier frame's target stays in the slot */
	target->split_x = (bounds->x0 + bounds->x1) / 2;
	target->split_y = (bounds->y0 + bounds->y1) / 2;
	target->icon_bounds = *bounds;
	target->label = NULL;
	target->label_bounds = *bounds;

	return;
}

/* notes the band that steps a list showing several items side by side:
left of the first slot (steps back), right of the last (steps forward). A
stock several-items list covers the whole 640x480 screen, so a tap beside
its slots cannot mean "step"; the band is limited to the slots' rows, and a
tap on the title, between slots or under them does nothing. The caller notes
nothing for the list itself, and widget_instance_render_recursive notes the
slots after this; ui_mouse_target_at takes the last target noted under a
point, so a slot would win over the band. A list the d-pad steps up and down
has no side to tap and gets no band */
static void ui_mouse_note_slot_band(
	struct widget_instance *widget,
	struct ui_widget_definition const *definition,
	point2d offset)
{
	struct widget_instance *child;
	rectangle2d bounds;
	rectangle2d slots;
	short back, forward;
	boolean found = FALSE;

	ui_mouse_list_directions(widget, &back, &forward);
	if (back != _widget_event_dpad_left)
		return;
	for (child = widget->child; child; child = child->next)
	{
		rectangle2d slot;

		if (!child->visible)
			continue;
		/* where widget_instance_render_recursive draws the child: the
		list's offset plus the child's own */
		slot = ui_widget_definition_get(child->definition_tag_index)->bounds;
		slot.x0 += offset.x + child->horizontal_offset;
		slot.x1 += offset.x + child->horizontal_offset;
		slot.y0 += offset.y + child->vertical_offset;
		slot.y1 += offset.y + child->vertical_offset;
		if (!found)
		{
			slots = slot;
			found = TRUE;
		}
		else
		{
			slots.x0 = MIN(slots.x0, slot.x0);
			slots.x1 = MAX(slots.x1, slot.x1);
			slots.y0 = MIN(slots.y0, slot.y0);
			slots.y1 = MAX(slots.y1, slot.y1);
		}
	}
	if (!found)
		return;
	bounds.y0 = slots.y0;
	bounds.y1 = slots.y1;
	bounds.x0 = definition->bounds.x0 + offset.x;
	bounds.x1 = slots.x0;
	ui_mouse_note_list_step(widget, &bounds, _ui_mouse_target_list_back);
	bounds.x0 = slots.x1;
	bounds.x1 = definition->bounds.x1 + offset.x;
	ui_mouse_note_list_step(widget, &bounds, _ui_mouse_target_list_forward);

	return;
}

/* notes a widget as a tap target of this frame, if it is one: an item,
a value, a list slot, or a legend button (kept in parts that
ui_mouse_fit_button_targets settles into the tap area); a list showing
several items notes the band beside its slots */
static void ui_mouse_note_target(
	struct widget_instance *widget,
	struct ui_widget_definition const *definition,
	point2d offset)
{
	struct widget_instance *parent = widget->parent;
	struct ui_mouse_target *target;
	rectangle2d bounds = definition->bounds;
	rectangle2d icon_bounds = bounds;
	rectangle2d target_label_bounds = bounds;
	struct widget_instance *target_label = NULL;
	short button_index;
	short kind;

	if (!ui_mouse_noting_targets ||
		ui_mouse_target_count >= UI_MOUSE_MAXIMUM_TARGETS ||
		widget->disabled)
	{
		return;
	}
	/* (another player's part of a screen every player shares, the split
	screen setup's SELECT PROFILE: the mouse is the first player's, and its
	presses are theirs. Only that screen: other shared screens keep their
	clicks) */
	if (widget->local_player_index > 0)
	{
		struct widget_instance *top = widget_instance_get_topmost_parent(widget);

		if (top->local_player_index == NONE &&
			strstr(tag_get_name(top->definition_tag_index), "\\4way_profile_select\\") != NULL)
		{
			return;
		}
	}
#if !defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE)
	/* port: SPV3's menus give their rows and buttons no left or top edge
	(bounds from -1000 or -10000), and each is drawn from its own corner out
	to its right and bottom edges. Its whole box reached over the rest of the
	screen, and the last noted, a BACK button, took every click on the skull
	screen. Its target is where it's drawn. SPV3's own menus only */
	if ((definition->bounds.x0 <= UI_MOUSE_NO_EDGE || definition->bounds.y0 <= UI_MOUSE_NO_EDGE) &&
		spv3_mode_own_ui_open(cache_file_loaded_map_name()))
	{
		if (definition->bounds.x0 <= UI_MOUSE_NO_EDGE)
			bounds.x0 = MIN(0, bounds.x1);
		if (definition->bounds.y0 <= UI_MOUSE_NO_EDGE)
			bounds.y0 = MIN(0, bounds.y1);
	}
#endif
	bounds.x0 += offset.x;
	bounds.x1 += offset.x;
	bounds.y0 += offset.y;
	bounds.y1 += offset.y;
	button_index = ui_mouse_key_button(widget);
	if (button_index != NONE)
	{
		/* the icon and its label: the text beginning just right of it */
		struct widget_instance *sibling;
		rectangle2d label_bounds = bounds;
		struct widget_instance *label = NULL;
		short best_distance = 17;

		kind = _ui_mouse_target_button;
		for (sibling = parent ? parent->child : NULL; sibling; sibling = sibling->next)
		{
			struct ui_widget_definition *sibling_definition;
			rectangle2d sibling_bounds;
			short distance;

			if (sibling->type != _ui_widget_type_text_box || !sibling->visible)
				continue;
			sibling_definition = ui_widget_definition_get(sibling->definition_tag_index);
			sibling_bounds = sibling_definition->bounds;
			sibling_bounds.x0 += offset.x - widget->horizontal_offset + sibling->horizontal_offset;
			sibling_bounds.x1 += offset.x - widget->horizontal_offset + sibling->horizontal_offset;
			sibling_bounds.y0 += offset.y - widget->vertical_offset + sibling->vertical_offset;
			sibling_bounds.y1 += offset.y - widget->vertical_offset + sibling->vertical_offset;
			distance = (short)ABS(sibling_bounds.x0 - bounds.x1);
			if (distance < best_distance &&
				sibling_bounds.y0 < bounds.y1 && sibling_bounds.y1 > bounds.y0)
			{
				best_distance = distance;
				label_bounds = sibling_bounds;
				label = sibling;
			}
		}
		icon_bounds = bounds;
		/* a key cap drawn for the button ends where the picture ends and can
		be wider: ENTER's reaches left of it */
		icon_bounds.x0 = MIN(bounds.x0, pc_menu_button_key_cap_left(
			definition->background_bitmap.index, bounds.x0, bounds.y0, bounds.x1, bounds.y1));
		target_label = best_distance < 17 ? label : NULL;
		target_label_bounds = label_bounds;
	}
	else if (parent && ui_mouse_list_shows_several(parent))
	{
		if (parent->disabled ||
			ui_mouse_child_index(widget) == NONE ||
			!widget_instance_can_receive_events(parent))
		{
			return;
		}
		kind = _ui_mouse_target_list_slot;
	}
	else if (widget->type == _ui_widget_type_spinner_list)
	{
		if (!widget_instance_can_receive_events(widget))
			return;
		/* a list showing several items is picked through them, and stepped
		by the band beside them */
		if (ui_mouse_list_shows_several(widget))
		{
			ui_mouse_note_slot_band(widget, definition, offset);
			return;
		}
		if (!parent)
			return;
		kind = _ui_mouse_target_value;
	}
	else if (ui_mouse_widget_is_item(widget))
	{
		kind = _ui_mouse_target_item;
	}
	else if (ui_mouse_widget_is_tab(widget))
	{
		kind = _ui_mouse_target_tab;
	}
	else if (ui_mouse_widget_is_player_box(widget))
	{
		kind = _ui_mouse_target_player_box;
	}
	else
	{
		return;
	}
	target = &ui_mouse_targets[ui_mouse_target_count++];
	target->widget = widget;
	target->bounds = bounds;
	target->kind = kind;
	target->button_index = button_index;
	target->split_x = (bounds.x0 + bounds.x1) / 2;
	target->split_y = (bounds.y0 + bounds.y1) / 2;
	target->icon_bounds = icon_bounds;
	target->label = target_label;
	target->label_bounds = target_label_bounds;

	return;
}

/* whether a widget has an A of its own (not only its children's) */
static boolean ui_mouse_widget_handles_a(
	struct widget_instance *widget)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(widget->definition_tag_index);
	long handler_index;

	for (handler_index = 0; handler_index < definition->event_handlers.count; handler_index++)
	{
		struct ui_widget_event_handler_reference *handler =
			(struct ui_widget_event_handler_reference *)xbox_pointer(definition->event_handlers.address) + handler_index;

		if (handler->event_type == _gamepad_analog_button_a)
			return TRUE;
	}

	return FALSE;
}

/* drops an item that holds other items and has no A of its own (the PC
menus' button bars, a list of servers): A on it is its focused item's, so a
click on it between its items pressed whichever of them had the focus
(REFRESH, DEFAULTS); there is nothing between them to press. A column's
head that sorts (its own A) and holds its arrows stays. Before
ui_mouse_fit_button_targets, which would hold legends to it */
static void ui_mouse_drop_containers(
	void)
{
	long index;
	long other;
	long kept = 0;

	for (index = 0; index < ui_mouse_target_count; index++)
	{
		struct ui_mouse_target *container = &ui_mouse_targets[index];

		if (container->kind != _ui_mouse_target_item || ui_mouse_widget_handles_a(container->widget))
			continue;
		for (other = 0; other < ui_mouse_target_count; other++)
		{
			struct ui_mouse_target const *inner = &ui_mouse_targets[other];
			struct widget_instance *ancestor;

			if (other == index || (inner->kind != _ui_mouse_target_item && inner->kind != _ui_mouse_target_list_slot))
				continue;
			for (ancestor = inner->widget->parent; ancestor && ancestor != container->widget; ancestor = ancestor->parent)
				;
			if (ancestor)
				break;
		}
		if (other < ui_mouse_target_count)
			container->kind = NONE;
	}
	/* in place, in order: the last target noted wins an overlap */
	for (index = 0; index < ui_mouse_target_count; index++)
	{
		if (ui_mouse_targets[index].kind != NONE)
			ui_mouse_targets[kept++] = ui_mouse_targets[index];
	}
	ui_mouse_target_count = kept;

	return;
}

/* makes a setting row its value: an item whose only value child is a value
stops being a target, and the value takes the row's height. A tap anywhere
else on the row would press A, which on a setting screen is ACCEPT. The
value keeps its width and left/right half rule. Only the value's parent is
the row; an item holding several values (a panel, a list of spinners) is not
a row and keeps its own area. Only exactly one value merges because growing
several values to the item's height would pile up boxes of which only the
last noted could be tapped. Runs after ui_mouse_fit_button_targets so the
legends are fitted against the whole row: a legend growing up into a row's
label area would press ACCEPT there */
static void ui_mouse_merge_setting_rows(
	void)
{
	long index;
	long other;
	long kept = 0;

	for (index = 0; index < ui_mouse_target_count; index++)
	{
		struct ui_mouse_target *row = &ui_mouse_targets[index];
		struct ui_mouse_target *only_value = NULL;
		long value_count = 0;

		if (row->kind != _ui_mouse_target_item)
			continue;
		for (other = 0; other < ui_mouse_target_count; other++)
		{
			struct ui_mouse_target *value = &ui_mouse_targets[other];

			if (value->kind == _ui_mouse_target_value && value->widget->parent == row->widget)
			{
				only_value = value;
				value_count++;
			}
		}
		if (value_count == 1)
		{
			only_value->bounds.y0 = row->bounds.y0;
			only_value->bounds.y1 = row->bounds.y1;
			/* the rest of the row (its label) gives the value the focus */
			row->kind = _ui_mouse_target_row;
			row->widget = only_value->widget;
		}
	}
	/* in place, in order: the last target noted wins an overlap */
	for (index = 0; index < ui_mouse_target_count; index++)
	{
		if (ui_mouse_targets[index].kind != NONE)
			ui_mouse_targets[kept++] = ui_mouse_targets[index];
	}
	ui_mouse_target_count = kept;

	return;
}

/* doubles the width of each value (a setting) around its centre: its arrows
are small for a finger. Each half grows outward by half the box's width.
The noted[] snapshot holds the boxes as noted; every measure is against them,
not as already widened, so two neighbours never take each other's room
whatever the order they were noted in. A box is not held to its row (the
last arrow of a row sits near the row's end) but stops at the edge of a
non-button target beside it that it overlaps vertically, at the midpoint of
the gap to another value facing it, and at the menu's drawable area. A box
never shrinks. Where a limit holds one side back, the split between previous
and next stays at the original centre where the arrows are. Runs after
ui_mouse_merge_setting_rows, once the rows have gone, and once a frame */
static void ui_mouse_widen_values(
	void)
{
	rectangle2d noted[UI_MOUSE_MAXIMUM_TARGETS];
	long index;
	long other;
	short screen_width = (short)halo_screen_width();

	for (index = 0; index < ui_mouse_target_count; index++)
		noted[index] = ui_mouse_targets[index].bounds;
	for (index = 0; index < ui_mouse_target_count; index++)
	{
		struct ui_mouse_target *value = &ui_mouse_targets[index];
		rectangle2d const *box = &noted[index];
		short half = (short)((box->x1 - box->x0) / 2);
		short left = (short)(box->x0 - half);
		short right = (short)(box->x1 + half);

		if (value->kind != _ui_mouse_target_value)
			continue;
		value->split_x = (box->x0 + box->x1) / 2;
		value->split_y = (box->y0 + box->y1) / 2;
		left = MAX(left, (short)(-(screen_width - 640) / 2));
		right = MIN(right, (short)(640 + (screen_width - 640) / 2));
		for (other = 0; other < ui_mouse_target_count; other++)
		{
			struct ui_mouse_target const *beside = &ui_mouse_targets[other];
			rectangle2d const *beside_box = &noted[other];
			boolean is_value = beside->kind == _ui_mouse_target_value;

			if (other == index || beside->kind == _ui_mouse_target_button ||
				beside_box->y0 >= box->y1 || beside_box->y1 <= box->y0)
			{
				continue;
			}
			if (beside_box->x1 <= box->x0)
				left = MAX(left, is_value ? (short)((beside_box->x1 + box->x0) / 2) : beside_box->x1);
			else if (beside_box->x0 >= box->x1)
				right = MIN(right, is_value ? (short)((box->x1 + beside_box->x0) / 2) : beside_box->x0);
		}
		/* (and within a player's box of the split screen setup that holds
		it: the next box is another player's) */
		for (other = 0; other < ui_mouse_target_count; other++)
		{
			rectangle2d const *holder = &noted[other];

			if (ui_mouse_targets[other].kind == _ui_mouse_target_player_box &&
				holder->x0 <= box->x0 && holder->x1 >= box->x1 && holder->y0 <= box->y0 && holder->y1 >= box->y1)
			{
				left = MAX(left, holder->x0);
				right = MIN(right, holder->x1);
			}
		}
		value->bounds.x0 = MIN(left, box->x0);
		value->bounds.x1 = MAX(right, box->x1);
	}

	return;
}

/* the right edge of a legend label's text as the game draws it, or NONE
when it cannot be measured (no text, no font, or icons in the string, which
the measuring does not account for) */
static short ui_mouse_label_text_right(
	struct widget_instance *label,
	rectangle2d const *label_bounds)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(label->definition_tag_index);
	wchar_t const *text = label->parameters.text_box.text;
	real_argb_color color = { 1.0f, 1.0f, 1.0f, 1.0f };
	rectangle2d bounds = *label_bounds;
	rectangle2d text_bounds;
	rectangle2d cursor_bounds;

	if (!text || !*text || definition->text_font.index == NONE ||
		definition->justification < 0 || definition->justification >= NUMBER_OF_TEXT_JUSTIFICATIONS ||
		string_has_icons_to_draw(text))
	{
		return NONE;
	}
	/* as widget_instance_render_text_box places the text */
	bounds.x0 += definition->horizontal_offset;
	bounds.y0 += definition->vertical_offset;
	/* this leaves the label's font, justification and a white colour as the
	global draw mode. That is harmless: it runs at the end of the widget
	render, where the menu's own text has already left a menu font there, and
	the menu, HUD, cinematic and terminal draws set their font before they
	draw; the debug texts that set only a colour or format find a menu font
	either way */
	draw_string_set_draw_mode(definition->text_font.index, NONE, definition->justification, 0, &color);
	draw_unicode_string_compute_bounds(&bounds, text, &text_bounds, &cursor_bounds);

	return text_bounds.x1 == SHORT_MIN ? NONE : text_bounds.x1;
}

/* settles the areas of the frame's legend buttons: each reaches its label's
drawn text (the text box can be far wider), stops before the next legend's
icon on its row, and for a touchscreen only grows up to 8 units upward (not
past an item, value or list slot above it) and in the screen's bottom strip
runs down to the screen's edge (not past an item, value or list slot below
it); recomputed from the parts kept at noting, so running again changes nothing */
static void ui_mouse_fit_button_targets(
	void)
{
	long index;
	long other;

	for (index = 0; index < ui_mouse_target_count; index++)
	{
		struct ui_mouse_target *target = &ui_mouse_targets[index];
		short text_right;

		if (target->kind != _ui_mouse_target_button)
			continue;
		target->bounds = target->icon_bounds;
		if (target->label)
		{
			target->bounds.x1 = MAX(target->bounds.x1, target->label_bounds.x1);
			target->bounds.y0 = MIN(target->bounds.y0, target->label_bounds.y0);
			target->bounds.y1 = MAX(target->bounds.y1, target->label_bounds.y1);
			text_right = ui_mouse_label_text_right(target->label, &target->label_bounds);
			if (text_right != NONE)
			{
				target->bounds.x1 = MAX(target->icon_bounds.x1, MIN(target->label_bounds.x1, text_right + 2));
			}
		}
		target->bounds.x0 = target->icon_bounds.x0;
	}
	for (index = 0; index < ui_mouse_target_count; index++)
	{
		struct ui_mouse_target *target = &ui_mouse_targets[index];

		if (target->kind != _ui_mouse_target_button)
			continue;
		for (other = 0; other < ui_mouse_target_count; other++)
		{
			struct ui_mouse_target const *next = &ui_mouse_targets[other];

			if (other != index && next->kind == _ui_mouse_target_button &&
				next->icon_bounds.x0 > target->icon_bounds.x0 &&
				next->bounds.y0 < target->bounds.y1 && next->bounds.y1 > target->bounds.y0 &&
				next->icon_bounds.x0 - 1 < target->bounds.x1)
			{
				target->bounds.x1 = MAX(next->icon_bounds.x0 - 1, target->icon_bounds.x1);
			}
		}
	}
	for (index = 0; index < ui_mouse_target_count; index++)
	{
		struct ui_mouse_target *target = &ui_mouse_targets[index];
		short top;

		if (target->kind != _ui_mouse_target_button || !ui_mouse_pointer_is_touch)
			continue;
		if (target->bounds.y1 >= 400)
		{
			short bottom = 480;

			/* running down to the screen's edge must not take the tap from an
			item, value or list slot that a mod puts under the legend, as
			growing upward must not above it: the legend is noted later, so it
			would win the overlap */
			for (other = 0; other < ui_mouse_target_count; other++)
			{
				struct ui_mouse_target const *below = &ui_mouse_targets[other];

				if (below->kind != _ui_mouse_target_button &&
					below->bounds.y0 >= target->bounds.y1 &&
					below->bounds.x0 < target->bounds.x1 && below->bounds.x1 > target->bounds.x0)
				{
					bottom = MIN(bottom, below->bounds.y0);
				}
			}
			target->bounds.y1 = bottom;
		}
		/* growing upward must not take the tap from an item, value or list
		slot above the legend: those keep their areas, and the legend is noted
		later, so it would win the overlap */
		top = target->bounds.y0 - 8;
		for (other = 0; other < ui_mouse_target_count; other++)
		{
			struct ui_mouse_target const *above = &ui_mouse_targets[other];

			if (above->kind != _ui_mouse_target_button &&
				above->bounds.y1 <= target->bounds.y0 &&
				above->bounds.x0 < target->bounds.x1 && above->bounds.x1 > target->bounds.x0)
			{
				top = MAX(top, above->bounds.y1);
			}
		}
		target->bounds.y0 = top;
	}

	return;
}

/* the target drawn last (so on top, and the innermost) under a point */
static struct ui_mouse_target *ui_mouse_target_at(
	short x,
	short y)
{
	long index;

	for (index = ui_mouse_target_count - 1; index >= 0; index--)
	{
		rectangle2d const *bounds = &ui_mouse_targets[index].bounds;

		if (ui_mouse_targets[index].kind == NONE)
			continue;
		if (x >= bounds->x0 && x < bounds->x1 && y >= bounds->y0 && y < bounds->y1)
			return &ui_mouse_targets[index];
	}

	return NULL;
}

/* forgets a widget as ui_widget_delete deletes it. The targets are noted
while the menus draw and read on the next frame, and between the two a
screen can go: its own handlers, or the network sending the game back to
the main menu when the host goes down (#1498), whose next frame gave the
focus to a deleted widget. Its targets stay, with no kind and no area, so
that nothing hits them, and a click on a screen that has gone is not taken
for the A of a screen with nothing to pick; a button whose label goes keeps
its area. A screen's deletion also drops the pointer's waiting hover and
click, which were meant for it. */
static void ui_mouse_forget_widget(
	struct widget_instance *widget)
{
	long index;

	for (index = 0; index < ui_mouse_target_count; index++)
	{
		struct ui_mouse_target *target = &ui_mouse_targets[index];

		if (target->widget == widget)
		{
			target->widget = NULL;
			target->label = NULL;
			target->kind = NONE;
			csmemset(&target->bounds, 0, sizeof(target->bounds));
		}
		else if (target->label == widget)
		{
			target->label = NULL;
		}
	}
	if (!widget->parent)
	{
		ui_mouse_hover_pending = FALSE;
		ui_mouse_click_pending = FALSE;
	}

	return;
}

/* forgets every target and the waiting hover and click: the widgets'
memory goes (ui_widgets_dispose) */
static void ui_mouse_forget_all(
	void)
{
	ui_mouse_target_count = 0;
	ui_mouse_targets_settled = FALSE;
	ui_mouse_hover_pending = FALSE;
	ui_mouse_click_pending = FALSE;

	return;
}

static boolean ui_mouse_widget_has_focus(
	struct widget_instance *widget)
{
	for (; widget->parent; widget = widget->parent)
	{
		if (widget->parent->focused_child != widget)
			return FALSE;
	}

	return TRUE;
}

/* moves the focus to the widget as the d-pad would, with the selection of
the column lists on the way (widget_event_function_list_widget_goto_next_item) */
static void ui_mouse_give_focus(
	struct widget_instance *widget)
{
	struct widget_instance *ancestor;
	struct widget_instance *root = widget_instance_get_topmost_parent(widget);
	struct widget_instance *settings[16];
	long setting_count = 0;
	long index;

	ui_mouse_focused_last = TRUE;
	if (ui_mouse_widget_has_focus(widget))
		return;
	/* (a setting the focus leaves keeps its row's focus, as the d-pad
	leaves it: that draws its value white. Giving the focus directly
	cleared every widget's on the old focus's way, so a value the pointer
	had been on stayed blue, #478) */
	for (ancestor = root->focused_child; ancestor && setting_count < (long)NUMBEROF(settings);
		ancestor = ancestor->focused_child)
	{
		if (ancestor->type == _ui_widget_type_spinner_list)
			settings[setting_count++] = ancestor;
	}
	widget_instance_give_focus_directly(root, widget);
	for (index = 0; index < setting_count; index++)
	{
		if (settings[index]->parent && !settings[index]->parent->focused_child)
			settings[index]->parent->focused_child = settings[index];
	}
	for (ancestor = widget; ancestor->parent; ancestor = ancestor->parent)
	{
		if (ancestor->parent->type == _ui_widget_type_column_list)
			ancestor->parent->parameters.list.selected_index = (short)ui_mouse_child_index(ancestor);
	}
	ui_play_audio_feedback_sound(_ui_audio_feedback_cursor);

	return;
}

/* port: whether the pointer moved the menus' focus last, rather than the
d-pad (menu_functions.c's lists) */
boolean ui_widget_port_pointer_focused(
	void)
{
	return ui_mouse_focused_last;
}

/* the d-pad buttons that step a widget back and forward */
static void ui_mouse_list_directions(
	struct widget_instance *widget,
	short *back,
	short *forward)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(widget->definition_tag_index);

	if (TEST_FLAG(definition->flags, _widget_dpad_leftright_tabs_thru_list_items_bit) ||
		TEST_FLAG(definition->flags, _widget_dpad_leftright_tabs_thru_children_bit))
	{
		*back = _widget_event_dpad_left;
		*forward = _widget_event_dpad_right;
	}
	else
	{
		*back = _widget_event_dpad_up;
		*forward = _widget_event_dpad_down;
	}

	return;
}

/* steps a list that shows several items to the one shown in a slot, as
pressing the d-pad that many times would */
static void ui_mouse_step_list_to_slot(
	struct widget_instance *slot)
{
	struct widget_instance *list = slot->parent;
	long steps;
	short back, forward;

	ui_mouse_give_focus(list);
	if (!list->focused_child)
		return;
	steps = ui_mouse_child_index(slot) - ui_mouse_child_index(list->focused_child);
	ui_mouse_list_directions(list, &back, &forward);
	for (; steps > 0; steps--)
		ui_mouse_press(forward);
	for (; steps < 0; steps++)
		ui_mouse_press(back);

	return;
}

/* the widget the wheel steps: the innermost on the focus's way that the
d-pad steps through; a touch drag skips a list showing one value at a time
(a setting), moving between the rows, so a drag never changes a value; that
takes a tap on one of its halves; the desktop wheel keeps the game's own
d-pad reach and steps a setting's value */
static struct widget_instance *ui_mouse_wheel_widget(
	struct widget_instance *root,
	boolean skip_settings)
{
	struct widget_instance *result = NULL;
	struct widget_instance *widget;

	for (widget = root; widget; widget = widget->focused_child)
	{
		struct ui_widget_definition *definition = ui_widget_definition_get(widget->definition_tag_index);

		if (skip_settings && widget->type == _ui_widget_type_spinner_list && !ui_mouse_list_shows_several(widget))
			continue;
		if (definition->flags & (FLAG(_widget_dpad_updown_tabs_thru_children_bit) |
			FLAG(_widget_dpad_leftright_tabs_thru_children_bit) |
			FLAG(_widget_dpad_updown_tabs_thru_list_items_bit) |
			FLAG(_widget_dpad_leftright_tabs_thru_list_items_bit)))
		{
			result = widget;
		}
	}

	return result;
}

/* whether the focus passes over a child of a list, which gives a press no
place to land; the PC version's lists skip their labels and hidden rows
(widget_instance_port_is_label) at both ends and wrap past them, so
counting one would let a drag step past the last usable row */
static boolean ui_mouse_wheel_skips_child(
	struct widget_instance *list,
	struct widget_instance *child)
{
	return list->type == _ui_widget_type_column_list && pc_menu_tag(list->definition_tag_index) &&
		widget_instance_port_is_label(child);
}

/* how many presses of a d-pad button can step the focus before it would
wrap around to the other end; the game's lists wrap, so a long touch drag
would lap a short list: the drag stops at the ends; the press goes down from
the screen to the first widget on the focus's way that tabs in its direction
(widget_instance_process_one_event_recursive), and the ends are that
widget's; 0 at the end or for a setting (changed by clicks only), NONE when
no widget tabs that way */
static long ui_mouse_wheel_room(
	struct widget_instance *root,
	short button,
	boolean forward)
{
	boolean horizontal = button == _widget_event_dpad_left || button == _widget_event_dpad_right;
	struct widget_instance *widget;

	for (widget = root; widget; widget = widget->focused_child)
	{
		struct ui_widget_definition *definition = ui_widget_definition_get(widget->definition_tag_index);
		boolean list = widget->type == _ui_widget_type_spinner_list || widget->type == _ui_widget_type_column_list;
		struct widget_instance *child;
		long room = 0;

		if (TEST_FLAG(definition->flags, horizontal ?
				_widget_dpad_leftright_tabs_thru_children_bit :
				_widget_dpad_updown_tabs_thru_children_bit) &&
			widget->focused_child)
		{
			/* a child the tab functions would skip gives no press a place to
			land, so only the ones that take events, pass them on, or sit in
			a list count */
			for (child = forward ? widget->focused_child->next : widget->focused_child->previous;
				child;
				child = forward ? child->next : child->previous)
			{
				struct ui_widget_definition *child_definition = ui_widget_definition_get(child->definition_tag_index);

				if ((child_definition->event_handlers.count > 0 ||
					TEST_FLAG(child_definition->flags, _widget_pass_unhandled_events_to_children_bit) ||
					list) &&
					!ui_mouse_wheel_skips_child(widget, child))
				{
					room++;
				}
			}

			return room;
		}
		if (list && TEST_FLAG(definition->flags, horizontal ?
			_widget_dpad_leftright_tabs_thru_list_items_bit :
			_widget_dpad_updown_tabs_thru_list_items_bit))
		{
			/* a setting is changed by clicks only */
			if (widget->type == _ui_widget_type_spinner_list && !ui_mouse_list_shows_several(widget))
				return 0;
			if (widget->parameters.list.list_items && widget->parameters.list.number_of_items > 0)
			{
				room = forward ?
					widget->parameters.list.number_of_items - 1 - widget->parameters.list.selected_index :
					widget->parameters.list.selected_index;
			}
			else if (widget->focused_child)
			{
				/* a list of the tag's children, which the focus walks; the
				focus skips a disabled child to the next that takes events, or
				wraps (widget_instance_give_focus_directly): the main menu ends
				with its hidden "game demos" */
				for (child = forward ? widget->focused_child->next : widget->focused_child->previous;
					child;
					child = forward ? child->next : child->previous)
				{
					if (!child->disabled && !ui_mouse_wheel_skips_child(widget, child))
						room++;
				}
				if (forward && widget->parameters.list.number_of_items > 0)
				{
					room = MIN(room, widget->parameters.list.number_of_items - 1 -
						widget->parameters.list.selected_index);
				}
			}

			return MAX(room, 0);
		}
	}

	return NONE;
}

/* the menu the mouse drives: the first player's, or everyone's */
static struct widget_instance *ui_mouse_menu(
	void)
{
	long widget_index;

	for (widget_index = 0; widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; widget_index++)
	{
		struct widget_instance *widget = widget_globals.active_widgets[widget_index];

		if (widget && (widget->local_player_index == NONE || widget->local_player_index == 0))
			return widget;
	}

	return NULL;
}

static boolean ui_mouse_menus_active(
	void)
{
	if (widget_globals.initialization_thread || progress_bar_is_active())
		return FALSE;

	/* (and the scores after a game, which take A and B like the menus:
	game_engine_update_non_deterministic) */
#ifdef HALO_GUIDE
	/* (the Guide, over a game too, frees the mouse for itself) */
	if (guide_active())
		return TRUE;
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
	/* (and the Forge menu, over a game too) */
	if (forge_menu_active())
		return TRUE;
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_CONTROLS) && defined(HALO_HALO2)
	/* (CONTROLS SETUP opened over another game's own menus, Halo 2's and Halo
	3's, with no screen of widgets under it: the pointer and the keyboard
	are its own while it is up) */
	if (menu_controls_up())
		return TRUE;
#endif
	HALO2({ /* port: Halo 2's own menus (h2_menu.c): the main menu, the lobby, the pause */ boolean h2_menu_pointer_wanted(void); if (h2_menu_pointer_wanted()) return TRUE; })
	HALO2({ /* port: Halo 3's own front end has the keyboard as menus (halo2_mode.c) */ boolean halo3_mode_active(void); int halo2_mode_menu_takes_keyboard(void); if (halo3_mode_active() && halo2_mode_menu_takes_keyboard()) return TRUE; })
	return virtual_keyboard_active() || ui_mouse_menu() != NULL || game_engine_showing_postgame();
}

/* port: a row of a list to choose from (the PC version's menus' lists of
gametypes, maps, profiles, levels and games: port/assets/menus) */
static boolean ui_mouse_selection_row(
	struct widget_instance *widget)
{
	return widget && widget->parent && pc_menu_tag(widget->parent->definition_tag_index) &&
		(!strncmp(widget->name, "list_item_", 10) || !strncmp(widget->name, "server_item_", 12));
}

/* logs a tap the menus resolved: where it was and the target the click acts
on; a click waits for the presses the mouse queued, so it is resolved
against the targets of a later frame than the one the tap arrived in; the
frames between are logged so the target can be read against the screen that
showed then; a value's line also gives the point where it splits into
previous and next */
static void ui_debug_log_click(
	short x,
	short y,
	struct ui_mouse_target const *target,
	long frames)
{
	/* in the order of enum ui_mouse_target_kind */
	static char const *const kinds[] = { "item", "value", "list slot", "button", "list back", "list forward", "row",
		"tab", "player box" };

	if (target)
	{
		char const *kind = kinds[PIN(target->kind, 0, 8)];
		char const *name = tag_get_name(target->widget->definition_tag_index);

		/* a value steps by the side of its split the tap is on, and once
		widened the split is not the middle of the logged box
		(ui_mouse_widen_values) */
		if (target->kind == _ui_mouse_target_value)
		{
			platform_log("touch targets: tap at %d,%d hit %s %s [%d,%d,%d,%d] split %d,%d after %ld frames", x, y,
				kind, name, target->bounds.x0, target->bounds.y0, target->bounds.x1, target->bounds.y1,
				target->split_x, target->split_y, frames);
		}
		else
		{
			platform_log("touch targets: tap at %d,%d hit %s %s [%d,%d,%d,%d] after %ld frames", x, y,
				kind, name, target->bounds.x0, target->bounds.y0, target->bounds.x1, target->bounds.y1, frames);
		}
	}
	else
	{
		platform_log("touch targets: tap at %d,%d hit none after %ld frames", x, y, frames);
	}

	return;
}

/* logs the frame's targets once the screen the mouse drives or its targets'
count change, to read a screen's targets against a screenshot */
static void ui_debug_log_targets(
	void)
{
	static char const *const kinds[] = { "item", "value", "list slot", "button", "list back", "list forward", "row",
		"tab", "player box" };
	static long last_screen = NONE;
	static long last_count = NONE;
	struct widget_instance *screen;
	struct widget_instance *focus;
	long index;

	if (!ui_debug_targets_enabled())
		return;
	screen = ui_mouse_menu();
	for (focus = screen; focus && focus->focused_child; focus = focus->focused_child)
		;
	if ((screen ? screen->definition_tag_index : NONE) == last_screen && ui_mouse_target_count == last_count)
		return;
	last_screen = screen ? screen->definition_tag_index : NONE;
	last_count = ui_mouse_target_count;
	platform_log("touch targets: screen %s, %ld targets, focus %s",
		screen ? tag_get_name(screen->definition_tag_index) : "none", ui_mouse_target_count,
		focus ? tag_get_name(focus->definition_tag_index) : "none");
	for (index = 0; index < ui_mouse_target_count; index++)
	{
		struct ui_mouse_target const *target = &ui_mouse_targets[index];

		platform_log("touch targets:   %s %s [%d,%d,%d,%d]",
			target->kind == NONE ? "deleted" : kinds[PIN(target->kind, 0, 8)],
			target->widget ? tag_get_name(target->widget->definition_tag_index) : "-",
			target->bounds.x0, target->bounds.y0, target->bounds.x1, target->bounds.y1);
	}

	return;
}

/* port: where in the menus' 640 columns the last click that pressed a
row's A was, and in which frame (ui_widget_port_item_click_x) */
static short ui_mouse_item_click_x;
static long ui_mouse_item_click_frame = -16;

/* port: the column of the click whose A a row's handler runs now (the
Controls Setup key rows' two bindings: menu_functions.c), else NONE; the
press is posted the frame the click is taken and handled at most a frame or
two after, and a press of A from anything else is not a click's */
short ui_widget_port_item_click_x(
	void)
{
	short x = ui_debug_frame - ui_mouse_item_click_frame <= 2 ? ui_mouse_item_click_x : NONE;

	ui_mouse_item_click_frame = -16;
	return x;
}

/* port: a press the menus post from their updates (menu_functions.c: the
server browser's join, once its game is reached), posted where the mouse's
are: one posted while the widgets update or draw would be overwritten by the
next frame's events (queue_event keeps the latest) */
static short ui_widget_port_press_controller = NONE;
static short ui_widget_port_press_button;

#ifdef HALO_CONSOLE_SYSTEM_KEYBOARD
/* port: a press posted for the next frame's events (menu_functions.c: what
the system's keyboard entered is the row's A) */
void ui_widget_port_post_button(
	short controller_index,
	short button_index)
{
	ui_widget_port_press_controller = controller_index;
	ui_widget_port_press_button = button_index;

	return;
}
#endif

/* logs a tap while the virtual keyboard is up: the key or legend that took it */
static void ui_debug_log_keyboard_tap(
	short x,
	short y,
	long hit)
{
	rectangle2d rectangles[UI_DEBUG_KEYBOARD_RECTANGLES];
	long count = virtual_keyboard_target_rectangles(rectangles, UI_DEBUG_KEYBOARD_RECTANGLES);

	if (hit == NONE || hit >= count)
	{
		platform_log("touch targets: tap at %d,%d hit no keyboard key", x, y);
	}
	else
	{
		platform_log("touch targets: tap at %d,%d hit keyboard %s %ld [%d,%d,%d,%d]", x, y,
			hit == count - 2 ? "BACK legend" : hit == count - 1 ? "ENTER legend" : "key",
			hit, rectangles[hit].x0, rectangles[hit].y0, rectangles[hit].x1, rectangles[hit].y1);
	}

	return;
}

/* turns the pointer's motion, clicks and wheel since the last frame into the
first player's controller events; while the virtual keyboard is up it gets
the clicks and the menu behind gets nothing; a touch drag stops at the list's
ends and skips settings; the desktop wheel wraps as the d-pad does; it
records whether the pointer read is the touchscreen because the legends'
taller tap areas are for a finger only; with debug.touch_targets on it also
notes the finger-down and tap points for the debug view, and logs each tap: a
menu click where it is resolved, a keyboard click where it is taken; a click
on the band beside a list's slots steps the list by one; a PC list's row is
selected by its first click and used by a click on the selected row; it
forgets the frame's targets at the end, so that the next frame's render notes
and settles them anew */
static void ui_widgets_process_mouse(
	void)
{
	struct halo_ui_pointer pointer;
	struct ui_mouse_target *target;
	short controller_index = 0;
	boolean pointer_active;
	boolean keyboard_active;
	boolean overlay_active = FALSE;

	ui_debug_frame++;
	pointer_active = halo_ui_pointer_update(ui_mouse_menus_active(), &pointer) != 0;
	if (pointer_active)
		ui_mouse_pointer_is_touch = pointer.touch != 0;
	if (pointer_active && ui_debug_targets_enabled())
	{
		if (pointer.downs)
			ui_debug_set_mark(&ui_debug_down_mark, pointer.down_x, pointer.down_y);
		if (pointer.left_clicks)
		{
			ui_debug_set_mark(&ui_debug_tap_mark, pointer.click_x, pointer.click_y);
			ui_debug_click_frame = ui_debug_frame;
		}
	}
	/* the virtual keyboard takes the pointer's clicks itself; a click that
	closes it (Done) is not also a click on the menu behind */
	keyboard_active = virtual_keyboard_active();
	if (pointer_active && keyboard_active && pointer.left_clicks)
	{
		long hit;

		virtual_keyboard_click(pointer.click_x, pointer.click_y, &hit);
		if (ui_debug_targets_enabled())
			ui_debug_log_keyboard_tap(pointer.click_x, pointer.click_y, hit);
	}
	HALO2({ /* port: Halo 2's own menus take the pointer themselves (h2_menu.c) */ boolean h2_menu_pointer_take(struct halo_ui_pointer *pointer); if (pointer_active && !keyboard_active) h2_menu_pointer_take(&pointer); })
	HALO2({ /* port: Halo 3's own menus take the pointer themselves (halo2_mode.c) */ int halo2_mode_menu_pointer_take(struct halo_ui_pointer *pointer); if (pointer_active && !keyboard_active) halo2_mode_menu_pointer_take(&pointer); })
#ifdef HALO_GAME_BROWSER
	/* Online Games takes the pointer itself, as the virtual keyboard does
	(and the clipboard invite's question, over it, and moderation's screen);
	whether one was up is read before it takes the click: a click that
	closes it (BACK) is not also a click on the menu behind, which drew no
	targets under it and would have taken the click as its A (ONLINE GAMES,
	opening it again) */
	overlay_active = ui_widget_screens_of_code_active();
#ifdef HALO_GUIDE
	/* (the Xbox's menus' Select Map: a click on its set's LB or RB or on
	Y=SEARCH, drawn over the cards, is that button's) */
	if (pointer_active && !keyboard_active && !guide_active() && menu_map_select_xbox_pointer(&pointer))
		pointer.left_clicks = 0;
	if (pointer_active && guide_active())
		guide_pointer(&pointer);
	else
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
	if (pointer_active && forge_menu_active())
		forge_menu_pointer(&pointer);
	else
#endif
	if (pointer_active && !keyboard_active && invite_prompt_active())
		invite_prompt_pointer(&pointer);
#ifdef HALO_GUIDE
	else if (pointer_active && !keyboard_active && menu_screens_active())
		menu_screens_pointer(&pointer);
#endif
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
	else if (pointer_active && !keyboard_active && profile_screen_active())
		profile_screen_pointer(&pointer);
#endif
	else if (pointer_active && !keyboard_active && browser_screen_active())
		browser_screen_pointer(&pointer);
	else if (pointer_active && !keyboard_active && moderation_screen_active())
		moderation_screen_pointer(&pointer);
	else if (pointer_active && !keyboard_active && lobby_screen_active())
		lobby_screen_pointer(&pointer);
#ifndef HALO_CONSOLE_NO_CONTROLS
	else if (pointer_active && !keyboard_active && controls_screen_active())
		controls_screen_pointer(&pointer);
#endif
#endif
	/* the carnage report's prompt is text, not targets: a click or tap on
	one of its parts presses that part's button (game_engine_postgame_prompt,
	#467); no menu is up to take the click instead. A finger reaches a little
	around the text. */
	if (pointer_active && !keyboard_active && !overlay_active && pointer.left_clicks && !ui_mouse_menu())
	{
		struct ui_point_prompt prompt;

		if (game_engine_postgame_prompt(&prompt.top, &prompt.bottom, &prompt.left, &prompt.right, &prompt.split))
		{
			short part = (short)ui_point_prompt_part(&prompt, ui_mouse_pointer_is_touch ? 32 : 2,
				pointer.click_x, pointer.click_y);

			if (part != NONE)
				game_engine_postgame_prompt_press(part);
			pointer.left_clicks = 0;
		}
	}
	if (!pointer_active || keyboard_active || overlay_active)
	{
		ui_mouse_press_count = 0;
		ui_mouse_hover_pending = FALSE;
		ui_mouse_click_pending = FALSE;
	}
	else
	{
		if (pointer.moved)
		{
			ui_mouse_hover_pending = TRUE;
			ui_mouse_hover_x = pointer.x;
			ui_mouse_hover_y = pointer.y;
		}
		if (pointer.left_clicks)
		{
			ui_mouse_click_pending = TRUE;
			ui_mouse_click_x = pointer.click_x;
			ui_mouse_click_y = pointer.click_y;
		}
		if (pointer.right_clicks)
			ui_mouse_press(_widget_event_b_button);
		if (pointer.wheel_steps && ui_mouse_menu())
		{
			boolean touch = pointer.touch != 0;
			struct widget_instance *widget = ui_mouse_wheel_widget(ui_mouse_menu(), touch);
			boolean going_forward = pointer.wheel_steps < 0;
			short back = _widget_event_dpad_up, forward = _widget_event_dpad_down, button;
			long room = NONE;
			long index;
			long step;

			if (widget)
				ui_mouse_list_directions(widget, &back, &forward);
			/* a sideways PC widget (typically a screen's button bar) steps
			sideways only, and the d-pad's up and down pass over it to a widget
			above it on the focus's way, so a touch drag or the wheel leaves it
			the same way (the wheel, past a list's last row onto the bar, went
			back and forth between its buttons) */
			if (widget && back == _widget_event_dpad_left && pc_menu_tag(widget->definition_tag_index) &&
				ui_mouse_wheel_room(ui_mouse_menu(), _widget_event_dpad_up, FALSE) != NONE)
			{
				back = _widget_event_dpad_up;
				forward = _widget_event_dpad_down;
			}
			button = going_forward ? forward : back;
			/* only a touch drag stops at the ends, and does nothing with no list
			to step; the desktop wheel wraps as the d-pad does, and falls back
			to up and down */
			if (touch)
			{
				room = widget ? ui_mouse_wheel_room(ui_mouse_menu(), button, going_forward) : 0;
				/* the presses still waiting step the list first */
				for (index = 0; widget && room != NONE && index < ui_mouse_press_count; index++)
				{
					if (ui_mouse_presses[index] == button)
						room = MAX(room - 1, 0);
					else if (ui_mouse_presses[index] == (going_forward ? back : forward))
						room++;
				}
			}
			for (step = 0; step < ABS(pointer.wheel_steps) && step < 4 && (room == NONE || step < room); step++)
				ui_mouse_press(button);
		}
		if (!ui_mouse_press_count && ui_mouse_hover_pending)
		{
			ui_mouse_hover_pending = FALSE;
			target = ui_mouse_target_at(ui_mouse_hover_x, ui_mouse_hover_y);
			if (target)
			{
				switch (target->kind)
				{
				case _ui_mouse_target_item:
				case _ui_mouse_target_value:
				case _ui_mouse_target_row:
					/* (a selection list's row is chosen by a click, not
					by passing over it on the way to its buttons) */
					if (!ui_mouse_selection_row(target->widget))
						ui_mouse_give_focus(target->widget);
					break;
				case _ui_mouse_target_list_slot:
					ui_mouse_step_list_to_slot(target->widget);
					break;
				/* stepping is a click's action: hovering a band does nothing, so
				that passing a finger over a list's side never moves its focus or
				its items */
				case _ui_mouse_target_list_back:
				case _ui_mouse_target_list_forward:
					break;
				}
			}
		}
		if (!ui_mouse_press_count && ui_mouse_click_pending)
		{
			ui_mouse_click_pending = FALSE;
			target = ui_mouse_target_at(ui_mouse_click_x, ui_mouse_click_y);
			if (ui_debug_targets_enabled())
				ui_debug_log_click(ui_mouse_click_x, ui_mouse_click_y, target, ui_debug_frame - ui_debug_click_frame);
			if (target)
			{
				switch (target->kind)
				{
				case _ui_mouse_target_item:
					/* (a selection list's row: chosen by a click, used by
					a click on it chosen) */
					if (ui_mouse_selection_row(target->widget) && target->widget->parent &&
						target->widget->parent->focused_child != target->widget)
					{
						ui_mouse_give_focus(target->widget);
						break;
					}
					ui_mouse_give_focus(target->widget);
					ui_mouse_press(_gamepad_analog_button_a);
					ui_mouse_item_click_x = ui_mouse_click_x;
					ui_mouse_item_click_frame = ui_debug_frame;
					break;
				case _ui_mouse_target_value:
				{
					short back, forward;
					boolean first_half;

					ui_mouse_give_focus(target->widget);
					ui_mouse_list_directions(target->widget, &back, &forward);
					first_half = back == _widget_event_dpad_left ?
						ui_mouse_click_x < target->split_x :
						ui_mouse_click_y < target->split_y;
					ui_mouse_press(first_half ? back : forward);
					break;
				}
				case _ui_mouse_target_list_slot:
					ui_mouse_step_list_to_slot(target->widget);
					ui_mouse_press(_gamepad_analog_button_a);
					break;
				case _ui_mouse_target_row:
					ui_mouse_give_focus(target->widget);
					break;
				case _ui_mouse_target_button:
					ui_mouse_press(target->button_index);
					break;
				case _ui_mouse_target_player_box:
					/* (its A, as the key's =SELECT gives it) */
					ui_mouse_press(_gamepad_analog_button_a);
					break;
				case _ui_mouse_target_tab:
				{
					/* (straight to the tab: a press goes to the focus, which
					is the screen's list) */
					boolean deleted;

					ui_widget_port_dispatch_event(target->widget, _gamepad_analog_button_a,
						target->widget->local_player_index != NONE ? target->widget->local_player_index : controller_index,
						&deleted);
					break;
				}
				case _ui_mouse_target_list_back:
				case _ui_mouse_target_list_forward:
				{
					short back, forward;

					ui_mouse_give_focus(target->widget);
					/* as ui_mouse_step_list_to_slot: a list with no focused item
					(empty, or one the focus left, which cleared its focused_child)
					has no item to step from, so the first tap on its band only
					gives it the focus, and a d-pad press would move the focus off
					the list instead */
					if (!target->widget->focused_child)
						break;
					ui_mouse_list_directions(target->widget, &back, &forward);
					ui_mouse_press(target->kind == _ui_mouse_target_list_back ? back : forward);
					break;
				}
				}
			}
			else
			{
				long index;

				/* a screen with nothing to pick (a message to dismiss): the
				click is its A */
				for (index = 0; index < ui_mouse_target_count; index++)
				{
					if (ui_mouse_targets[index].kind != _ui_mouse_target_button)
						break;
				}
				if (index == ui_mouse_target_count)
					ui_mouse_press(_gamepad_analog_button_a);
			}
		}
		if (ui_mouse_press_count)
		{
			event_manager_post_button(controller_index, ui_mouse_presses[0]);
			csmemmove(ui_mouse_presses, ui_mouse_presses + 1, --ui_mouse_press_count * sizeof(ui_mouse_presses[0]));
		}
	}
	ui_mouse_target_count = 0;
	ui_mouse_targets_settled = FALSE;

	return;
}

#endif

#ifndef HALO_XBOX_CONSOLE
/* port: how far a key cap wider than the button's picture it stands for
reaches left of it (ENTER's, for A), summed over widget's key cap and its
children's (offset by x and y, its parents' offsets) that are on the line
from y0 to y1 and start right of x0 */
static short ui_widget_port_key_cap_overflow(
	struct widget_instance *widget,
	short x,
	short y,
	short x0,
	short y0,
	short y1)
{
	struct ui_widget_definition *definition;
	struct widget_instance *child;
	rectangle2d bounds;
	short overflow = 0;

	if (!widget->visible)
		return 0;
	definition = ui_widget_definition_get(widget->definition_tag_index);
	bounds = definition->bounds;
	bounds.x0 = (short)(bounds.x0 + x + widget->horizontal_offset);
	bounds.x1 = (short)(bounds.x1 + x + widget->horizontal_offset);
	bounds.y0 = (short)(bounds.y0 + y + widget->vertical_offset);
	bounds.y1 = (short)(bounds.y1 + y + widget->vertical_offset);
	/* (a picture on the line, the piece sitting on it, after x0) */
	if (definition->background_bitmap.index != NONE && bounds.x0 > x0 + 1 &&
		y0 >= bounds.y0 - 8 && y1 <= bounds.y1 + 8)
	{
		short left = pc_menu_button_key_cap_left(definition->background_bitmap.index, bounds.x0, bounds.y0,
			bounds.x1, bounds.y1);

		if (left < bounds.x0)
			overflow = (short)(bounds.x0 - left);
	}
	for (child = widget->child; child; child = child->next)
	{
		overflow = (short)(overflow + ui_widget_port_key_cap_overflow(child, (short)(x + widget->horizontal_offset),
			(short)(y + widget->vertical_offset), x0, y0, y1));
	}
	return overflow;
}

/* port: how far right the pieces of a line of small key caps (a panel's
prompts: the pause menu's "BKSP =CANCEL  ENTER =SELECT") move back when its
first key cap starts left of the group the line is in: the caps moved it
left past the panel's border (#2276). Half as far as the cap reaches past
the group, so that the line's extra width is shared by both of its ends
(all of it to the right ran into the panel's other border). The line is the
one from y0 to y1 among parent's children; 0 when its first piece is not a
small key cap, or parent has no width of its own */
static short ui_widget_port_key_cap_inset(
	struct widget_instance *parent,
	short y0,
	short y1)
{
	struct ui_widget_definition *parent_definition = ui_widget_definition_get(parent->definition_tag_index);
	struct ui_widget_definition *first_definition = NULL;
	struct widget_instance *sibling;
	short line_x0 = SHORT_MAX;
	short overflow = 0;
	short reach;

	if (parent_definition->bounds.x1 <= parent_definition->bounds.x0)
		return 0;
	for (sibling = parent->child; sibling; sibling = sibling->next)
	{
		struct ui_widget_definition *definition = ui_widget_definition_get(sibling->definition_tag_index);
		short x0 = (short)(definition->bounds.x0 + sibling->horizontal_offset);

		if (!sibling->visible ||
			y0 < definition->bounds.y0 + sibling->vertical_offset - 8 ||
			y1 > definition->bounds.y1 + sibling->vertical_offset + 8)
		{
			continue;
		}
		if (x0 < line_x0)
		{
			line_x0 = x0;
			first_definition = definition;
		}
	}
	if (!first_definition || first_definition->background_bitmap.index == NONE ||
		!pc_menu_button_key_cap_small(first_definition->background_bitmap.index))
	{
		return 0;
	}
	for (sibling = parent->child; sibling; sibling = sibling->next)
		overflow = (short)(overflow + ui_widget_port_key_cap_overflow(sibling, 0, 0, (short)(line_x0 - 2), y0, y1));
	reach = (short)(line_x0 - overflow);
	return reach < parent_definition->bounds.x0 ? (short)((parent_definition->bounds.x0 - reach + 1) / 2) : 0;
}

/* port: how far left a prompt's pieces move for the key caps to their
right: a key cap wider than the button's picture it stands for reaches
left of it (ENTER's, for A), and touched the words before it ("=BACK"):
every piece of a footer's line before it moves left by as much, the room
between them as the Xbox's pictures had it. A piece moves by the sum of the
key caps after it on its line, its siblings' and their children's (the
Xbox's footers keep BACK and SELECT in a group of their own, button_key,
after a screen's "=DELETE"). within: only the key caps that start inside
the piece's own box, a picture set in a gap of its text (the help screens'
"PRESS       TO CONTINUE") */
static short ui_widget_port_key_cap_shift(
	struct widget_instance *parent,
	struct widget_instance *child,
	boolean within)
{
	struct ui_widget_definition *child_definition = ui_widget_definition_get(child->definition_tag_index);
	struct widget_instance *sibling;
	short child_x0 = (short)(child_definition->bounds.x0 + child->horizontal_offset);
	short child_x1 = (short)(child_definition->bounds.x1 + child->horizontal_offset);
	short child_y0 = (short)(child_definition->bounds.y0 + child->vertical_offset);
	short child_y1 = (short)(child_definition->bounds.y1 + child->vertical_offset);
	short shift = 0;

	for (sibling = parent->child; sibling; sibling = sibling->next)
	{
		if (sibling == child)
			continue;
		shift = (short)(shift + ui_widget_port_key_cap_overflow(sibling, 0, 0, child_x0, child_y0, child_y1));
		if (within)
			shift = (short)(shift - ui_widget_port_key_cap_overflow(sibling, 0, 0, child_x1, child_y0, child_y1));
	}
	/* (a panel's line kept inside it) */
	if (!within)
		shift = (short)(shift - ui_widget_port_key_cap_inset(parent, child_y0, child_y1));
	return shift;
}
#endif

#ifdef HALO_GAME_BROWSER
/* port: a screen's game data functions (ui_widget_game_data_input_
functions.c), its own and its children's, as its drawing runs them, for a
screen of code drawn in its place (the game lobby over the Xbox's pregame
screen, whose functions join this machine's players to the game) */
static void widget_instance_game_data_recursive(
	struct widget_instance *widget)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(widget->definition_tag_index);
	struct widget_instance *child;
	long input_index;

	for (input_index = 0; input_index < definition->game_data_inputs.count; input_index++)
	{
		struct ui_widget_game_data_input_reference *input =
			(struct ui_widget_game_data_input_reference *)xbox_pointer(definition->game_data_inputs.address) +
			input_index;

		ui_widget_game_data_function_invoke(widget, input->function);
	}
	if (!widget->visible)
		return;
	for (child = widget->child; child; child = child->next)
		widget_instance_game_data_recursive(child);
}

#endif
/* port: the plain gamepad: the profile settings' list's picture of its
controller row (ui.map's profile_options, frame 1, 512x256), drawn by a
picture whose frame is UI_WIDGET_PLAIN_GAMEPAD_FRAME, moved by this much in
it to sit where Controller Setup's pictures (512x512) have their gamepad;
NULL without that bitmap, and nothing is drawn */
#define PLAIN_GAMEPAD_TAG "ui\\shell\\main_menu\\settings_select\\player_setup\\player_profile_edit\\profile_options"
#define PLAIN_GAMEPAD_FRAME 1
#define PLAIN_GAMEPAD_X 110
#define PLAIN_GAMEPAD_Y 24

static struct bitmap_data *ui_widget_plain_gamepad(
	void)
{
	long bitmap_group_index = tag_loaded('bitm', PLAIN_GAMEPAD_TAG);

	if (bitmap_group_index == NONE)
		return NULL;
	return bitmap_group_get_bitmap_from_sequence(bitmap_group_index, 0, PLAIN_GAMEPAD_FRAME);
}

/* port: how much of a white picture under a flat fill (a dim: the pause
menu's semi_transparent_grey, DXT3 at two thirds) still shows through it,
drawn at alpha: by its first texel, all of them alike. 1 for a format not
read here, or a bitmap not loaded yet */
static real ui_widget_flat_fill_see_through(
	struct bitmap_data const *bitmap,
	real alpha)
{
	unsigned char const *texel;
	real opacity;
	real luminance = 0.0f;

	if (!bitmap->base_address)
		return 1.0f;
	texel = (unsigned char const *)xbox_pointer(bitmap->base_address);
	switch (bitmap->format)
	{
	case 0: /* a8: black */
		opacity = texel[0] / 255.0f;
		break;
	case 2: /* ay8 */
		opacity = texel[0] / 255.0f;
		luminance = opacity;
		break;
	case 11: /* a8r8g8b8 */
		opacity = texel[3] / 255.0f;
		luminance = (0.299f * texel[2] + 0.587f * texel[1] + 0.114f * texel[0]) / 255.0f;
		break;
	case 15: /* dxt3: four bits of alpha a texel, then a dxt1 color block */
	case 16: /* dxt5: two alphas and three bits a texel between them */
	{
		unsigned short color0 = (unsigned short)(texel[8] | (texel[9] << 8));

		if (bitmap->format == 15)
		{
			opacity = (texel[0] & 0x0F) / 15.0f;
		}
		else
		{
			long alpha0 = texel[0];
			long alpha1 = texel[1];
			long index = texel[2] & 7;

			opacity = (index == 0 ? alpha0 : index == 1 ? alpha1 :
				alpha0 > alpha1 ? ((8 - index) * alpha0 + (index - 1) * alpha1) / 7 :
				index == 6 ? 0 : index == 7 ? 255 : ((6 - index) * alpha0 + (index - 1) * alpha1) / 5) / 255.0f;
		}
		luminance = 0.299f * ((color0 >> 11) & 31) / 31.0f + 0.587f * ((color0 >> 5) & 63) / 63.0f +
			0.114f * (color0 & 31) / 31.0f;
		break;
	}
	default:
		return 1.0f;
	}
	return 1.0f - PIN(alpha, 0.0f, 1.0f) * opacity * (1.0f - luminance);
}

static void widget_instance_render_recursive(
	struct widget_instance *widget,
	rectangle2d *clip_rect,
	point2d offset,
	boolean focus,
	boolean use_nifty_plasma_fx)
{
	struct ui_widget_definition *definition =
		ui_widget_definition_get(widget->definition_tag_index);
	real alpha_modifier = widget_instance_get_cumulative_alpha_modifier(widget);
	boolean render_children = TRUE;
	long input_index;
	struct widget_instance *child;
	struct bitmap_data *bitmap;
	/* port: an MCC map's picture (ui_map_list_mcc_picture), and the frame drawn */
	short mcc_picture = NONE;
	short site_picture = NONE;
	short picture_frame = widget->animation.current_frame_index;
	/* port: the plain gamepad drawn instead (UI_WIDGET_PLAIN_GAMEPAD_FRAME) */
	boolean plain_gamepad = picture_frame == UI_WIDGET_PLAIN_GAMEPAD_FRAME;

	if (!use_nifty_plasma_fx &&
		TEST_FLAG(definition->flags, _widget_always_render_with_nifty_fx_bit))
	{
		use_nifty_plasma_fx = TRUE;
	}
	offset.x += widget->horizontal_offset;
	offset.y += widget->vertical_offset;
	for (input_index = 0;
		input_index < definition->game_data_inputs.count;
		input_index++)
	{
		struct ui_widget_game_data_input_reference *input =
			(struct ui_widget_game_data_input_reference *)
				xbox_pointer(definition->game_data_inputs.address) +
			input_index;

		ui_widget_game_data_function_invoke(widget, input->function);
	}
	if (!widget->visible)
		return;
#ifndef HALO_XBOX_CONSOLE
	ui_mouse_note_target(widget, definition, offset);
#endif
	if (plain_gamepad)
	{
		bitmap = ui_widget_plain_gamepad();
	}
	else
	{
#ifdef HALO_MAP_LIST
	/* port: an MCC map's own picture (mcc_menu_preview_draw, below), with
	the unknown level's in its place when it has none; a picture of the
	menus' map list's own, past ui.map's */
	mcc_picture = ui_map_list_mcc_picture(widget->animation.current_frame_index);
	picture_frame = mcc_picture != NONE ? ui_map_list_unknown_picture() : widget->animation.current_frame_index;
	/* (the site's picture of a map that has none of its own, drawn below
	when had; the unknown level's picture under it until then) */
	site_picture = ui_map_list_site_picture(picture_frame) != NONE ? picture_frame : NONE;
	if (site_picture != NONE)
		picture_frame = ui_map_list_unknown_picture();
	bitmap = ui_map_list_picture(picture_frame);
	if (!bitmap)
#endif
	bitmap = bitmap_group_get_bitmap_from_sequence(
		definition->background_bitmap.index,
		0,
		picture_frame);
	}
	if (bitmap)
	{
		real alpha = alpha_modifier;
		rectangle2d bounds = definition->bounds;
		rectangle2d *clip = clip_rect;
		rectangle2d local_clip;
		pixel32 color;
		struct rasterizer_dynamic_screen_geometry_parameters multitexture_params;
		struct bitmap_group *bitmap_group =
			bitmap_group_get(definition->background_bitmap.index);
		struct bitmap_group_sequence *sequence = TAG_BLOCK_GET_ELEMENT(
			&bitmap_group->sequences,
			0,
			struct bitmap_group_sequence);
		/* port: a widget whose bounds cover the whole 640x480 design space (the
		 * pause menu's dim, for example) should cover the whole screen too,
		 * not just the centered 640 columns -- same as the fade_to_black
		 * quad in render_ui_widgets(). Both the bounds and the clip are
		 * widened symmetrically below, before the centering offset is
		 * added. Only flat fills (the dims, and the menus' vertical
		 * gradient, at most 16 texels wide): a picture is drawn texel for
		 * texel, so wider bounds would shift it (the loading screen). A
		 * two player split screen's view is 240 high, and its pause
		 * menu's dim covers that (#1419). */
		long screen_width = halo_screen_width();
		/* (a quarter's: its share of the 640 columns, centered in it by its
		own margin, as render.c shifts it: halo_screen_ui_offset_view; the whole
		screen's otherwise) */
		boolean narrow_view = ui_widget_view_width > 0 && ui_widget_view_width < screen_width;
		long view_extra = narrow_view ? (screen_width - 640) * ui_widget_view_width / screen_width / 2 :
			(screen_width - 640) / 2;
		long design_width = narrow_view ? ui_widget_view_width - 2 * view_extra : 640;
		/* (a flat fill over the whole view, on any screen: the HD HUD
		buttons are dimmed by it too, below) */
		boolean covers_view =
			bounds.x0 <= 0 && bounds.y0 <= 0 &&
			bounds.x1 >= design_width && (bounds.y1 >= 480 || (local_player_count() > 1 && bounds.y1 >= 240)) &&
			bitmap->width <= 16;
		boolean widen_to_screen = covers_view && screen_width > 640;

		if (use_nifty_plasma_fx)
		{
			ui_plasma_effect_color.alpha = 0.0f;
			ui_plasma_effect_color.red = 0.05f;
			ui_plasma_effect_color.green = 0.05f;
			ui_plasma_effect_color.blue = 0.05f;
		}
		if (widen_to_screen)
		{
			bounds.x0 -= (short)view_extra;
			bounds.x1 = (short)(narrow_view ? ui_widget_view_width - view_extra : 640 + view_extra);
		}
		bounds.x0 += offset.x;
		bounds.x1 += offset.x;
		bounds.y0 += offset.y;
		bounds.y1 += offset.y;
		if (clip)
		{
			local_clip = *clip;
			clip = &local_clip;
			clip->x0 += offset.x;
			clip->x1 += offset.x;
			clip->y0 += offset.y;
			clip->y1 += offset.y;
		}
		if (widen_to_screen && clip)
		{
			/* widen the clip by the same amount (it is offset-shifted but
			 * still 640-wide at the edges) so the dim is not clipped back
			 * to the centered columns */
			if (clip->x0 <= 0)
				clip->x0 -= (short)view_extra;
			if (clip->x1 >= design_width)
				clip->x1 = (short)(clip->x1 + view_extra);
		}
		if (plain_gamepad)
		{
			/* port: moved so its gamepad sits where Controller Setup's
			pictures have theirs, one texel to a unit as they are drawn, and
			cut off at the picture's own box: by its bounds, which are its
			texels too (a clip moves the corners, not the texels, and would
			squeeze it) */
			bounds.x0 = (short)(bounds.x0 + PLAIN_GAMEPAD_X);
			bounds.y0 = (short)(bounds.y0 + PLAIN_GAMEPAD_Y);
			bounds.x1 = (short)MIN(bounds.x1, bounds.x0 + bitmap->width);
			bounds.y1 = (short)MIN(bounds.y1, bounds.y0 + bitmap->height);
		}
		if (TEST_FLAG(definition->flags, _widget_flash_background_bitmap_bit))
		{
			alpha = (((real)cos(
				widget_globals.current_system_milliseconds *
					SECONDS_PER_MILLISECOND * 3.0f) + 1.0f) * 0.5f) *
				alpha_modifier;
		}
		color = modulate_pixel32_by_real_alpha(0xFFFFFFFF, alpha);
		/* port: the HD HUD buttons, drawn over the game's frame
		(hud_buttons.c), dimmed by the view's dim as the HUD under it is */
		if (covers_view)
		{
			hud_buttons_view_dimmed(
				local_player_index_for_draw_string_and_hack_in_icons,
				ui_widget_flat_fill_see_through(bitmap, alpha));
		}
		{
			/* port: a frame of ui.map's that the menus scale (the Xbox's
			picture of the button settings, in the profile settings' smaller
			box): drawn at their size, from where they place it, in units of
			that size rather than one to a texel */
			rectangle2d texels = bounds;
			short frame_x, frame_y, frame_width, frame_height, texel_y = 0;
			boolean shown = TRUE;

			/* port: an MCC map's own picture, fitted to the box, instead */
			if (mcc_picture != NONE && mcc_menu_preview_draw(mcc_picture, &bounds, clip, color, &multitexture_params))
				shown = FALSE;
#ifdef HALO_MAP_LIST
			/* port: the site's picture of a map without one of its own, fitted to the box */
			else if (site_picture != NONE &&
				ui_map_list_site_picture_draw(site_picture, &bounds, clip, color, &multitexture_params))
			{
				shown = FALSE;
			}
#endif
			else if (pc_menu_button_key_cap(
				definition->background_bitmap.index,
				bounds.x0,
				bounds.y0,
				bounds.x1,
				bounds.y1,
				(float)alpha))
			{
				shown = FALSE;
			}
			else if (pc_menu_frame_placement(bitmap, &frame_x, &frame_y, &frame_width, &frame_height, &texel_y))
			{
				bounds.x0 += frame_x;
				bounds.y0 += frame_y;
				texels.x0 = 0;
				texels.y0 = 0;
				texels.x1 = (short)((long)(bounds.x1 - bounds.x0) * bitmap->width / frame_width);
				texels.y1 = (short)((long)(bounds.y1 - bounds.y0) * bitmap->height / frame_height);
				shown = bounds.x1 > bounds.x0 && bounds.y1 > bounds.y0;
			}
			if (shown)
			{
				draw_bitmap_texel_y = texel_y;
				draw_bitmap_in_rect(
					bitmap,
					&bounds,
					&texels,
					clip,
					color,
					&multitexture_params,
					FALSE);
				draw_bitmap_texel_y = 0;
			}
		}
		if (use_nifty_plasma_fx)
		{
			ui_plasma_effect_color.alpha = 0.0f;
			ui_plasma_effect_color.red = 0.0f;
			ui_plasma_effect_color.green = 0.0f;
			ui_plasma_effect_color.blue = 0.0f;
		}
	}
	switch (widget->type)
	{
	case _ui_widget_type_text_box:
		widget_instance_render_text_box(
			widget,
			definition,
			clip_rect,
			offset,
			widget_instance_text_box_is_focused(widget));
		break;

	case _ui_widget_type_spinner_list:
		widget_instance_render_spinner_list(
			widget,
			definition,
			clip_rect,
			offset,
			focus);
		if (TEST_FLAG(
				definition->list_flags,
				_list_items_generated_from_string_list_tag) &&
			definition->child_widgets.count == 0)
		{
			render_children = FALSE;
		}
		break;

	case _ui_widget_type_column_list:
		widget_instance_render_column_list(
			widget,
			definition,
			clip_rect,
			offset,
			focus);
		render_children = !TEST_FLAG(
			definition->list_flags,
			_list_items_generated_in_code);
		break;
	}
	if (render_children)
	{
		/* port: a list's focused row is drawn after its other rows, so its
		highlight is on top: rows are often placed closer than their height
		(28 high, 24 apart), and the next row covered the highlight's bottom
		edge. The rows are drawn as before otherwise */
		boolean list = widget->type == _ui_widget_type_spinner_list ||
			widget->type == _ui_widget_type_column_list;
		struct widget_instance *focused_last = list ? widget->focused_child : NULL;
		short pass;

		for (pass = 0; pass < 2; pass++)
		for (child = widget->child; child; child = child->next)
		{
			point2d child_offset = offset;

			if ((child == focused_last) != (pass == 1))
				continue;
			focus = child == widget->focused_child;
			use_nifty_plasma_fx = focus && list;
#ifndef HALO_XBOX_CONSOLE
			child_offset.x = (short)(child_offset.x - ui_widget_port_key_cap_shift(widget, child, FALSE));
			/* (a text with a key cap in a gap of its own: the gap widened
			by as much, widget_instance_render_text_box) */
			ui_widget_port_key_cap_gap_widget = child;
			ui_widget_port_key_cap_gap = child->type == _ui_widget_type_text_box ?
				ui_widget_port_key_cap_shift(widget, child, TRUE) : 0;
#endif
			widget_instance_render_recursive(
				child,
				clip_rect,
				child_offset,
				focus,
				use_nifty_plasma_fx);
#ifndef HALO_XBOX_CONSOLE
			ui_widget_port_key_cap_gap_widget = NULL;
			ui_widget_port_key_cap_gap = 0;
#endif
		}
	}

	return;
}

void render_ui_widgets_postgame(
	short local_player_index,
	rectangle2d *window_bounds)
{
	point2d const offsets[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS][MAXIMUM_NUMBER_OF_LOCAL_PLAYERS] =
	{
		{ { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } },
		{ { 0, 0 }, { 0, 240 }, { 0, 0 }, { 0, 0 } },
		{ { 0, 0 }, { 0, 240 }, { 320, 240 }, { 0, 0 } },
		{ { 0, 0 }, { 320, 0 }, { 0, 240 }, { 320, 240 } }
	};
	rectangle2d bounds;
	long widget_index;

	if (virtual_keyboard_active())
		return;
	local_player_index = PIN(
		local_player_index,
		0,
		MAXIMUM_NUMBER_OF_LOCAL_PLAYERS - 1);
	for (widget_index = 0;
		widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		widget_index++)
	{
		struct widget_instance *widget = widget_globals.active_widgets[widget_index];
		boolean should_render = FALSE;

		if (widget)
		{
			if (widget->render_regardless_of_controller_index == TRUE)
			{
				should_render = TRUE;
			}
			else if (widget->widget_is_error_dialog == TRUE)
			{
				if (widget->local_player_index == local_player_index ||
					widget->local_player_index == NONE ||
					local_player_index == NONE ||
					we_are_at_the_main_menu)
				{
					should_render = TRUE;
				}
			}
			else if (widget->local_player_index == NONE && widget_index == 0)
			{
				should_render = TRUE;
			}
			else if (widget->local_player_index == local_player_index)
			{
				should_render = TRUE;
			}
		}
		if (should_render)
		{
			bounds.x0 = 0;
			bounds.y0 = 0;
			bounds.x1 = window_bounds->x1 - window_bounds->x0;
			bounds.y1 = window_bounds->y1 - window_bounds->y0;
			widget_instance_render_recursive(
				widget_globals.active_widgets[widget_index],
				&bounds,
				offsets[local_player_count() - 1][local_player_index],
				TRUE,
				FALSE);
		}
	}

	return;
}

/* renders the active widgets for one local player's viewport (or the whole
screen), noting and settling the first player's tap targets in the frame's
first render that can, and draws the debug view of the targets and the
virtual keyboard when they are up */
void render_ui_widgets(
	short local_player_index,
	rectangle2d const *window_bounds)
{
	rectangle2d bounds;
	long widget_index;
	boolean first_players_render = local_player_index == NONE || local_player_index == 0;

	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		911,
		window_bounds != NULL);
	local_player_index_for_draw_string_and_hack_in_icons =
		local_player_index == NONE ? 0 : local_player_index;
	if (bink_playback_ui_rendering_inhibited())
		return;
	if (!virtual_keyboard_active())
	{
		local_player_index = PIN(
			local_player_index,
			0,
			MAXIMUM_NUMBER_OF_LOCAL_PLAYERS - 1);
		for (widget_index = 0;
			widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
			widget_index++)
		{
			struct widget_instance *widget = widget_globals.active_widgets[widget_index];
			boolean should_render = FALSE;

			if (widget)
			{
				if (widget->render_regardless_of_controller_index == TRUE)
				{
					should_render = TRUE;
				}
				else if (widget->widget_is_error_dialog == TRUE)
				{
					if (widget->local_player_index == local_player_index ||
						widget->local_player_index == NONE ||
						local_player_index == NONE ||
						we_are_at_the_main_menu)
					{
						should_render = TRUE;
					}
				}
				else if (widget->local_player_index == NONE && widget_index == 0)
				{
					should_render = TRUE;
				}
				else if (widget->local_player_index == local_player_index)
				{
					should_render = TRUE;
				}
			}
#ifdef HALO_GAME_BROWSER
			/* (Online Games is drawn over the menus' background alone, as a
			screen of their own: the screen it opened over is not drawn under
			it, an error dialog still is) */
			if (should_render && browser_screen_active() && !widget->widget_is_error_dialog)
				should_render = FALSE;
			/* (the game lobby covers the Xbox's pregame screen the same way;
			the screen's game data still runs, undrawn: its players joined
			to the game, its teams and countdown) */
			if (should_render && lobby_screen_active() && !widget->widget_is_error_dialog)
			{
				should_render = FALSE;
				widget_instance_game_data_recursive(widget);
			}
#ifdef HALO_GUIDE
			/* (the Chupathingy menus' settings pages on the overlay too: the
			screen they were opened from is not drawn under them; a question's
			is) */
			if (should_render && menu_screens_active() && !menu_screens_over_menus() && !widget->widget_is_error_dialog)
			{
				should_render = FALSE;
				/* (GAME SETUP's widgets still fill their rows, which the
				overlay draws: menu_game_setup.c) */
				if (menu_screens_widgets_shown())
					widget_instance_game_data_recursive(widget);
			}
#endif
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
			/* (Delta Profile's screen of code too; its dialogs alone are
			drawn over the menus) */
			if (should_render && profile_screen_active() && !profile_screen_dialog_only() &&
				!widget->widget_is_error_dialog)
			{
				should_render = FALSE;
			}
#endif
#endif
			if (should_render)
			{
				point2d offset;

				bounds.x0 = 0;
				bounds.y0 = 0;
				bounds.x1 = window_bounds->x1 - window_bounds->x0;
				bounds.y1 = window_bounds->y1 - window_bounds->y0;
				offset.x = 0;
				offset.y = 0;
				ui_widget_view_width = bounds.x1;
#ifndef HALO_XBOX_CONSOLE
				/* the mouse drives the first player's menus; a widget shown in
				every viewport (a dialog for everyone) is noted in the first
				player's render only, and once a frame */
				ui_mouse_noting_targets = first_players_render && !ui_mouse_targets_settled &&
					(widget->local_player_index == NONE || widget->local_player_index == 0);
#endif
				widget_instance_render_recursive(
					widget_globals.active_widgets[widget_index],
					&bounds,
					offset,
					TRUE,
					FALSE);
				ui_widget_view_width = 0;
#ifndef HALO_XBOX_CONSOLE
				ui_mouse_noting_targets = FALSE;
#endif
				if (widget_globals.debug_show_path)
				{
					real_argb_color color = { 1.0f, 1.0f, 1.0f, 1.0f };

					bounds.x0 += 32;
					bounds.x1 += 32;
					bounds.y0 += 32;
					bounds.y1 += 32;
					draw_string_set_draw_mode(
						tag_loaded(FONT_GROUP_TAG, "ui\\small_ui"),
						NONE,
						0,
						0,
						&color);
					rasterizer_draw_string(
						&bounds,
						NULL,
						NULL,
						0,
						tag_get_name(
							widget_globals.active_widgets[widget_index]->definition_tag_index));
				}
			}
		}
#ifndef HALO_XBOX_CONSOLE
		if (first_players_render && !ui_mouse_targets_settled)
		{
			/* fit the legends while the rows are still targets (merging
			removes them); widen after merging (the merged values are
			row-tall) */
			ui_mouse_drop_containers();
			ui_mouse_fit_button_targets();
			ui_mouse_merge_setting_rows();
			ui_mouse_widen_values();
			ui_mouse_targets_settled = TRUE;
			ui_debug_log_targets();
		} HALO2(if (local_player_index == 0) { extern int h2_menu_lobby_draw(rectangle2d const *bounds); extern int h2_menu_lobby_shown(void); rectangle2d whole; whole.x0 = (short)(-(halo_screen_width() - 640) / 2); whole.x1 = (short)(640 + (halo_screen_width() - 640) / 2); whole.y0 = 0; whole.y1 = 480; if (h2_menu_lobby_shown()) { draw_quad(&whole, 0xFF070C18); h2_menu_lobby_draw(&whole); } })
#endif
		if (widget_globals.fade_to_black >= 0.0f &&
			widget_globals.fade_to_black <= 1.0f)
		{
			real alpha;

#ifdef HALO_PORT_WIDE_INTERFACE
			/* the whole screen, around the centered 640 columns */
			bounds.x0 = (short)(-(halo_screen_width() - 640) / 2);
			bounds.x1 = (short)(640 + (halo_screen_width() - 640) / 2);
#else
			bounds.x0 = 0;
			bounds.x1 = 640;
#endif
			bounds.y0 = 0;
			bounds.y1 = 480;
			if (widget_globals.fade_to_black >= 0.95f)
				widget_globals.fade_to_black = 1.0f;
			alpha = widget_globals.fade_to_black * 255.0f;
			draw_quad(&bounds, fast_ftol(alpha) << 24);
		}
	}
	else
	{
		virtual_keyboard_render();
	}
#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_ONLINE_GAMES)
	if (browser_screen_active())
		browser_screen_render();
#ifdef HALO_GAME_BROWSER
	else if (lobby_screen_active() && !HALO2_LOBBY_SHOWN())
		lobby_screen_render();
#endif
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
	profile_screen_render();
#endif
	HALO2_HOOK_UI_LOBBY(first_players_render); if (first_players_render)
	{
#ifdef HALO_GUIDE
		menu_screens_render();
		/* (the Shadowrun prototype's pause menu's Y=PROTOTYPE SETTINGS) */
		if (shadowrun_mode_active() && !menu_screens_active())
		{
			extern void shadowrun_settings_pause_prompt(long screen_tag);
			long ui_widget_port_active_screen_tag(void);

			shadowrun_settings_pause_prompt(ui_widget_port_active_screen_tag());
		}
		/* (the Xbox's menus' Select Map: its set and Y=SEARCH over the
		cards, menu_map_select.c) */
		menu_map_select_xbox_render();
#endif
#ifndef HALO_CONSOLE_NO_CONTROLS
		controls_screen_render();
#endif
		moderation_screen_render();
		invite_prompt_render();
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
		/* (the Forge menu, under the Guide) */
		forge_menu_render();
#endif
#ifdef HALO_GUIDE
		/* (over all of them) */
		guide_render();
#endif
	}
#endif
#ifndef HALO_XBOX_CONSOLE
	ui_debug_draw_targets(first_players_render);
#endif

	return;
}

/* ---------- private code */


/* the spinner_extras entry of a string list, or NONE */
static short spinner_string_list_extra(
	long string_list_index)
{
	short index;

	if (string_list_index == NONE)
		return NONE;
	for (index = 0; index < (short)NUMBEROF(spinner_extras); index++)
	{
		if (!csstrcmp(tag_get_name(string_list_index), spinner_extras[index].tag_name))
			return index;
	}
	return NONE;
}

static long spinner_string_list_extra_count(
	long string_list_index)
{
	short extra = spinner_string_list_extra(string_list_index);

	return extra == NONE ? 0 : spinner_extras[extra].count;
}

static short spinner_string_list_extra_wider(
	long string_list_index)
{
	short extra = spinner_string_list_extra(string_list_index);

	return extra == NONE ? 0 : spinner_extras[extra].wider;
}

/* a spinner's items of its string list's own (the descriptions of a list of
spinners count those: ui_widget_game_data_input_functions.c) */
short ui_widget_spinner_own_item_count(
	struct widget_instance *spinner)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(spinner->definition_tag_index);

	return (short)(spinner->parameters.list.number_of_items -
		spinner_string_list_extra_count(definition->text_label_string_list.index));
}

/* the string list index of the description of a spinner's extra item, or
NONE for an item of its own */
short ui_widget_spinner_extra_description(
	struct widget_instance *spinner,
	short item_index)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(spinner->definition_tag_index);
	short extra = spinner_string_list_extra(definition->text_label_string_list.index);
	short own = ui_widget_spinner_own_item_count(spinner);

	if (item_index < own || extra == NONE)
		return NONE;
	return (short)(SPINNER_EXTRA_DESCRIPTION_BASE + extra * SPINNER_EXTRA_DESCRIPTIONS_EACH + item_index - own);
}

/* whether a spinner's item has a picture of its list's own (an extra item
may have none: the picture is hidden while it is chosen) */
boolean ui_widget_spinner_item_pictured(
	struct widget_instance *spinner,
	short item_index)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(spinner->definition_tag_index);
	short extra = spinner_string_list_extra(definition->text_label_string_list.index);

	return item_index < ui_widget_spinner_own_item_count(spinner) || extra == NONE ||
		spinner_extras[extra].picture == _spinner_extra_pictured;
}

/* whether a spinner's item is shown by the plain gamepad (an extra item
whose list's picture has no frame for it) */
boolean ui_widget_spinner_item_plain_gamepad(
	struct widget_instance *spinner,
	short item_index)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(spinner->definition_tag_index);
	short extra = spinner_string_list_extra(definition->text_label_string_list.index);

	return item_index >= ui_widget_spinner_own_item_count(spinner) && extra != NONE &&
		spinner_extras[extra].picture == _spinner_extra_plain_gamepad;
}

/* a string of a string list, or of its extra strings past the tag's own */
static wchar_t *spinner_string_list_get_string(
	long string_list_index,
	short string_index)
{
	struct string_list *string_list = unicode_string_list_definition_get(string_list_index);

	if (string_list && string_index >= string_list->strings.count &&
		string_index - string_list->strings.count < spinner_string_list_extra_count(string_list_index))
	{
		return (wchar_t *)spinner_extras[spinner_string_list_extra(string_list_index)].strings[
			string_index - string_list->strings.count];
	}
	return unicode_string_list_get_string(string_list_index, string_index);
}

static void widget_instance_render_column_list(
	struct widget_instance *widget,
	struct ui_widget_definition *definition,
	rectangle2d *clip_rect,
	point2d offset,
	boolean focus)
{
	if (widget->parameters.list.extended_description)
	{
		widget->parameters.list.extended_description->alpha_modifier =
			widget_instance_get_cumulative_alpha_modifier(widget);
		widget_instance_render_recursive(
			widget->parameters.list.extended_description,
			clip_rect,
			offset,
			FALSE,
			TRUE);
	}
	if (TEST_FLAG(definition->list_flags, _list_items_generated_in_code))
	{
		struct widget_instance *child;
		struct widget_instance *selected = NULL;
		long item_index = 0;

		/* port: the selected item after the others, its highlight on top
		(widget_instance_render_recursive's rows) */
		for (child = widget->child; child; child = child->next)
		{
			if (item_index >= widget->parameters.list.number_of_items)
				break;
			if (item_index == widget->parameters.list.selected_index)
				selected = child;
			else
			{
				widget_instance_render_recursive(
					child,
					clip_rect,
					offset,
					focus,
					FALSE);
			}
			item_index++;
		}
		if (selected)
			widget_instance_render_recursive(selected, clip_rect, offset, focus, TRUE);
	}
	widget->parameters.list.last_list_tab_direction = 0;

	return;
}

static __inline void widget_instance_update_animation_parameters(
	struct widget_instance *widget)
{
	widget->animation.first_frame_index =
		FLOOR(widget->animation.first_frame_index, 0);
	widget->animation.last_frame_index =
		FLOOR(widget->animation.last_frame_index, 0);

	return;
}

static __inline void spinner_list_update(
	struct widget_instance *widget)
{
	struct widget_instance *child;

	for (child = widget->child; child; child = child->next)
	{
		child->animation.current_frame_index = 0;
		if (child == widget->focused_child &&
			child->animation.number_of_sprite_frames == 2)
		{
			child->animation.current_frame_index = 1;
		}
	}

	return;
}

/* the definition is passed by January's only call site but is not read; the
spinner list and the column list keep separate updaters rather than sharing one
parameterised helper */

static void column_list_update(
	struct widget_instance *widget,
	struct ui_widget_definition *definition)
{
	struct widget_instance *child;

	for (child = widget->child; child; child = child->next)
	{
		if (child == widget->focused_child)
		{
			if (child->animation.number_of_sprite_frames == 2)
				child->animation.current_frame_index = 1;
		}
		else if (child->animation.number_of_sprite_frames == 2)
		{
			child->animation.current_frame_index = 0;
		}
	}

	return;
}

static void widget_instance_tab_to_next_valid_widget(
	struct widget_instance *widget)
{
	struct widget_instance *child;

	if (widget->focused_child && widget->focused_child->next)
		child = widget->focused_child->next;
	else
		child = widget->child;
	while (child && child != widget->focused_child)
	{
		struct ui_widget_definition *definition =
			ui_widget_definition_get(child->definition_tag_index);

		if ((definition->event_handlers.count > 0 ||
			TEST_FLAG(definition->flags, _widget_pass_unhandled_events_to_children_bit) ||
			widget->type == _ui_widget_type_spinner_list ||
			widget->type == _ui_widget_type_column_list) &&
			/* port: over the PC version's labels and hidden rows */
			!(widget_instance_port_skips_labels(widget) && widget_instance_port_is_label(child)))
		{
			widget->focused_child = child;
			widget_instance_port_focus_passed_on(child);
			break;
		}
		child = child->next;
		if (!child)
			child = widget->child;
	}

	return;
}

static void widget_instance_tab_to_previous_valid_widget(
	struct widget_instance *widget)
{
	struct widget_instance *child;

	if (widget->focused_child)
	{
		if (widget->focused_child->previous)
			child = widget->focused_child->previous;
		else
			child = widget_instance_get_tail_child_widget(widget);
	}
	else
	{
		child = widget->child->previous;
		if (!child)
			child = widget->child;
	}
	while (child && child != widget->focused_child)
	{
		struct ui_widget_definition *definition =
			ui_widget_definition_get(child->definition_tag_index);

		if ((definition->event_handlers.count > 0 ||
			TEST_FLAG(definition->flags, _widget_pass_unhandled_events_to_children_bit) ||
			widget->type == _ui_widget_type_spinner_list ||
			widget->type == _ui_widget_type_column_list) &&
			/* port: over the PC version's labels and hidden rows */
			!(widget_instance_port_skips_labels(widget) && widget_instance_port_is_label(child)))
		{
			widget->focused_child = child;
			widget_instance_port_focus_passed_on(child);
			break;
		}
		if (child->previous)
			child = child->previous;
		else
			child = widget_instance_get_tail_child_widget(widget);
	}

	return;
}

/* port: whether a widget of the local player (NONE: any) takes the
controller's events. In co-op's menus (Multiplayer's CO-OP CAMPAIGN,
port/linux/game/menu_functions.c) the screens it shares with one player's
campaign, New Game's levels and the difficulty, are player 1's (their rows
the first controller's), and either player's controller uses them: player 1's
is the one that chose co-op, player 2's the one that chose their profile */
/* port: whether this machine has, or is adding, a second player
(port/linux/game/menu_functions.c): co-op, split screen, the lobby's */
extern unsigned char pc_menu_split_players(void);

/* port: whether the widget or one inside it is the local player's */
static boolean widget_tree_has_local_player(
	struct widget_instance const *widget,
	short local_player_index)
{
	struct widget_instance const *child;

	if (widget->local_player_index == local_player_index)
		return TRUE;
	for (child = widget->child; child; child = child->next)
	{
		if (widget_tree_has_local_player(child, local_player_index))
			return TRUE;
	}
	return FALSE;
}

/* port: whether a screen shown has a widget of the controller's own: its
own screen, or its part of a shared one (the Xbox menus' four quarters of
SELECT PROFILE, where each controller presses A to join) */
static boolean controller_has_own_widget(
	short controller_index)
{
	short widget_index;

	if (controller_index < 0 || controller_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
		return FALSE;
	if (widget_globals.active_widgets[controller_index])
		return TRUE;
	for (widget_index = 0; widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; widget_index++)
	{
		struct widget_instance const *widget = widget_globals.active_widgets[widget_index];

		if (widget && widget_tree_has_local_player(widget, controller_index))
			return TRUE;
	}
	return FALSE;
}

/* port: with one person playing, any controller drives the first player's
menus, not only the first port's: a phone can list a device of its own (its
touch controls) before the gamepad, which then reads port 2, and a player
picks up whichever pad is at hand. Its screens read every controller's
events (ui_widgets_update), and take them (below). With two or more
players, each controller keeps to its own player's menus, and a controller
with a widget of its own on the screen (a quarter of the Xbox menus' SELECT
PROFILE, still empty while one person plays) keeps to it: else its A joined
the first player's quarter, as the first player */
static boolean widget_takes_any_controller(
	struct widget_instance const *widget)
{
	return widget->local_player_index == 0 && !pc_menu_split_players() &&
		(we_are_at_the_main_menu || local_player_count() <= 1);
}

/* port: the controller whose events a screen reads (NONE: every one's;
only its own while another controller has a widget of its own) */
static short widget_event_controller(
	struct widget_instance const *widget)
{
	short controller_index;

	if (!widget_takes_any_controller(widget))
		return widget->local_player_index;
	for (controller_index = 1; controller_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; controller_index++)
	{
		if (controller_has_own_widget(controller_index))
			return widget->local_player_index;
	}
	return NONE;
}

static boolean widget_takes_events_of_controller(
	struct widget_instance const *widget,
	short controller_index)
{
	short player;

	if (widget->local_player_index == NONE || widget->local_player_index == controller_index)
		return TRUE;
	if (widget->local_player_index == 0 && controller_index > 0 &&
		controller_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS && widget_takes_any_controller(widget) &&
		!controller_has_own_widget(controller_index))
	{
		return TRUE;
	}
	if (widget->local_player_index != 0 || !we_are_at_the_main_menu || player_spawn_count < 2 ||
		controller_index < 0 || controller_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
	{
		return FALSE;
	}
	for (player = 0; player < 2; player++)
	{
		if (player_ui_get_single_player_local_player_controller(player) == controller_index)
			return TRUE;
	}
	return FALSE;
}

static void widget_instance_process_one_event_recursive(
	struct widget_instance *widget,
	struct ui_widget_definition *definition,
	struct event_record *event,
	boolean *return_widget_deleted)
{
	boolean event_handled = FALSE;
	boolean widget_deleted = FALSE;
	boolean event_for_this_widget = widget_takes_events_of_controller(widget, event->controller_index);
	long audio_feedback = _ui_audio_feedback_none;

	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		3067,
		widget && definition && event && return_widget_deleted);
#if defined(HALO_MAP_LIST) && !defined(HALO_XBOX_CONSOLE)
	/* port: the Xbox menus' Select Map's search (Y; B clears it) */
	if (event_for_this_widget && xbox_map_search_event(widget, event))
		return;
#endif
#ifdef HALO_GUIDE
	/* port: the Shadowrun prototype's pause menu: Y opens PROTOTYPE
	SETTINGS (shadowrun_abilities.c), its extras among them; X in a
	multiplayer game's, where Y opens the host's moderation */
	if (event_for_this_widget && shadowrun_mode_active() && event->type == _event_type_button &&
		event->data.button.value == 1 && !widget->parent &&
		strstr(tag_get_name(widget->definition_tag_index), "\\pause_game\\") &&
		event->data.button.index == (strstr(tag_get_name(widget->definition_tag_index), "\\solo_game\\") ?
			_gamepad_analog_button_y : _gamepad_analog_button_x))
	{
		extern boolean shadowrun_settings_open(void);

		ui_play_audio_feedback_sound(shadowrun_settings_open() ? _ui_audio_feedback_forward :
			_ui_audio_feedback_flag_failure);
		return;
	}
#endif
#ifndef HALO_XBOX_CONSOLE
	/* port: the d-pad (keys, a controller, the wheel) moves the focus now,
	not the pointer */
	if (event->type == _event_type_button &&
		event->data.button.index >= _widget_event_dpad_up &&
		event->data.button.index <= _widget_event_dpad_right)
	{
		ui_mouse_focused_last = FALSE;
	}
#endif
	if (event->type == _event_type_button &&
		event->data.button.value > 1 &&
		event->controller_index >= 0 &&
		event->controller_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS &&
		event->data.button.index >= _widget_event_dpad_up &&
		event->data.button.index <= _widget_event_dpad_right &&
		widget_globals.current_system_milliseconds -
			dpad_event_times[event->controller_index]
				[event->data.button.index - _widget_event_dpad_up] >=
			DPAD_EVENT_REPEAT_MILLISECONDS)
	{
		event->data.button.value = 1;
	}
	if (widget->close_if_local_player_controller_present == TRUE)
	{
		if (widget->local_player_index >= 0 &&
			widget->local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
		{
			if (input_has_gamepad(widget->local_player_index))
			{
				ui_widget_delete(widget_instance_get_topmost_parent(widget));
				widget_deleted = TRUE;
			}
		}
		else
		{
			short controller_index;

			match_assert(
				"c:\\halo\\SOURCE\\interface\\ui_widget.c",
				3107,
				widget->local_player_index==NONE);
			for (controller_index = 0;
				controller_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
				controller_index++)
			{
				if (input_has_gamepad(controller_index))
				{
					ui_widget_delete(widget_instance_get_topmost_parent(widget));
					widget_deleted = TRUE;
					break;
				}
			}
		}
	}
	if (event_for_this_widget && !widget_deleted)
	{
		if (event->type == _event_type_button &&
			event->data.button.value == 1)
		{
			boolean handled_by_event_handler = FALSE;
			long handler_index;

			if (event->data.button.index == _widget_event_back_button)
			{
				for (handler_index = 0;
					handler_index < definition->event_handlers.count;
					handler_index++)
				{
					struct ui_widget_event_handler_reference *handler =
						(struct ui_widget_event_handler_reference *)
							xbox_pointer(definition->event_handlers.address) + handler_index;

					if (handler->event_type == _widget_event_back_button)
					{
						handled_by_event_handler = TRUE;
						break;
					}
				}
			}
			else if (event->data.button.index == _widget_event_b_button)
			{
				for (handler_index = 0;
					handler_index < definition->event_handlers.count;
					handler_index++)
				{
					struct ui_widget_event_handler_reference *handler =
						(struct ui_widget_event_handler_reference *)
							xbox_pointer(definition->event_handlers.address) + handler_index;

					if (handler->event_type == _widget_event_b_button)
					{
						handled_by_event_handler = TRUE;
						break;
					}
				}
			}
			else
			{
				handled_by_event_handler = TRUE;
			}
#ifdef HALO_GAME_BROWSER
			/* port: SELECT PROFILE over a game's preview (lobby_screen.c's
			ADD PLAYERS): B with a joined quarter empties that quarter alone
			(the screen stays); with an empty one it goes back, as the
			Xbox's did; when the B came to the quarter itself or a widget
			inside it, that widget went with it and is not used again */
			if (!handled_by_event_handler && event->data.button.index == _widget_event_b_button)
			{
				boolean widget_gone = FALSE;

				if (lobby_screen_add_players_back(widget_instance_get_topmost_parent(widget),
					event->controller_index, widget, &widget_gone))
				{
					audio_feedback = _ui_audio_feedback_back;
					event_handled = TRUE;
					handled_by_event_handler = TRUE;
					if (widget_gone)
						widget_deleted = TRUE;
				}
			}
#endif
			if (!handled_by_event_handler)
			{
				widget_instance_go_back_to_previous(widget);
				audio_feedback = _ui_audio_feedback_back;
				widget_deleted = TRUE;
				event_handled = TRUE;
			}
		}
	}
	if (!widget_deleted)
	{
		if (widget->milliseconds_to_auto_close > 0)
		{
			if (widget_globals.current_system_milliseconds - widget->creation_time >=
				widget->auto_close_fade_time + widget->milliseconds_to_auto_close)
			{
				ui_widget_delete(widget_instance_get_topmost_parent(widget));
				widget_deleted = TRUE;
			}
			else if (widget->auto_close_fade_time > 0)
			{
				long faded_milliseconds =
					widget_globals.current_system_milliseconds -
						widget->creation_time -
						widget->milliseconds_to_auto_close;

				if (faded_milliseconds > 0)
				{
					widget->alpha_modifier = 1.0f - (real)faded_milliseconds /
						(real)widget->auto_close_fade_time;
				}
			}
		}
	}
	if (!widget_deleted)
	{
		widget_instance_update_animation_parameters(widget);
		if (widget->type == _ui_widget_type_spinner_list)
			spinner_list_update(widget);
		else if (widget->type == _ui_widget_type_column_list)
			column_list_update(widget, definition);
		if (event_for_this_widget)
		{
			if (!event_handled &&
				TEST_FLAG(definition->flags, _widget_dpad_updown_tabs_thru_children_bit) &&
				widget->focused_child &&
				!widget_deleted)
			{
				if (event->type == _event_type_button &&
					event->data.button.value == 1)
				{
					switch (event->data.button.index)
					{
					case _widget_event_dpad_up:
						widget_instance_tab_to_previous_valid_widget(widget);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					case _widget_event_dpad_down:
						widget_instance_tab_to_next_valid_widget(widget);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					}
				}
				else if (event->type == _event_type_left_stick)
				{
					switch (event->data.stick.y)
					{
					case SHORT_MIN:
						widget_instance_tab_to_next_valid_widget(widget);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					case SHORT_MAX:
						widget_instance_tab_to_previous_valid_widget(widget);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					}
				}
			}
			if (!event_handled &&
				TEST_FLAG(definition->flags, _widget_dpad_leftright_tabs_thru_children_bit) &&
				widget->focused_child &&
				!widget_deleted)
			{
				if (event->type == _event_type_button &&
					event->data.button.value == 1)
				{
					switch (event->data.button.index)
					{
					case _widget_event_dpad_left:
						widget_instance_tab_to_previous_valid_widget(widget);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					case _widget_event_dpad_right:
						widget_instance_tab_to_next_valid_widget(widget);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					}
				}
				else if (event->type == _event_type_left_stick)
				{
					switch (event->data.stick.x)
					{
					case SHORT_MIN:
						widget_instance_tab_to_previous_valid_widget(widget);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					case SHORT_MAX:
						widget_instance_tab_to_next_valid_widget(widget);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					}
				}
			}
			if (TEST_FLAG(definition->flags, _widget_dpad_updown_tabs_thru_list_items_bit) &&
				(widget->type == _ui_widget_type_spinner_list ||
					widget->type == _ui_widget_type_column_list) &&
				!event_handled &&
				!widget_deleted)
			{
				if (event->type == _event_type_button &&
					event->data.button.value == 1)
				{
					switch (event->data.button.index)
					{
					case _widget_event_dpad_up:
						widget_event_function_list_widget_goto_previous_item(
							widget,
							event,
							&widget_deleted);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					case _widget_event_dpad_down:
						widget_event_function_list_widget_goto_next_item(
							widget,
							event,
							&widget_deleted);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					}
				}
				else if (event->type == _event_type_left_stick)
				{
					switch (event->data.stick.y)
					{
					case SHORT_MIN:
						widget_event_function_list_widget_goto_next_item(
							widget,
							event,
							&widget_deleted);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					case SHORT_MAX:
						widget_event_function_list_widget_goto_previous_item(
							widget,
							event,
							&widget_deleted);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					}
				}
			}
			if (TEST_FLAG(definition->flags, _widget_dpad_leftright_tabs_thru_list_items_bit) &&
				(widget->type == _ui_widget_type_spinner_list ||
					widget->type == _ui_widget_type_column_list) &&
				!event_handled &&
				!widget_deleted)
			{
				if (event->type == _event_type_button &&
					event->data.button.value == 1)
				{
					switch (event->data.button.index)
					{
					case _widget_event_dpad_left:
						widget_event_function_list_widget_goto_previous_item(
							widget,
							event,
							&widget_deleted);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					case _widget_event_dpad_right:
						widget_event_function_list_widget_goto_next_item(
							widget,
							event,
							&widget_deleted);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					}
				}
				else if (event->type == _event_type_left_stick)
				{
					switch (event->data.stick.x)
					{
					case SHORT_MIN:
						widget_event_function_list_widget_goto_previous_item(
							widget,
							event,
							&widget_deleted);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					case SHORT_MAX:
						widget_event_function_list_widget_goto_next_item(
							widget,
							event,
							&widget_deleted);
						if (audio_feedback == _ui_audio_feedback_none)
							audio_feedback = _ui_audio_feedback_cursor;
						event_handled = TRUE;
						break;
					}
				}
			}
		}
	}
	if (event_for_this_widget)
	{
		long handler_index;

		for (handler_index = 0;
			handler_index < definition->event_handlers.count;
			handler_index++)
		{
			struct ui_widget_event_handler_reference *handler;
			boolean handler_matches = FALSE;

			if (widget_deleted)
				break;
			handler = (struct ui_widget_event_handler_reference *)
				xbox_pointer(definition->event_handlers.address) + handler_index;
			switch (event->type)
			{
			case _event_type_left_stick:
				switch (handler->event_type)
				{
				case _widget_event_left_stick_up:
					handler_matches = event->data.stick.y == SHORT_MAX;
					break;
				case _widget_event_left_stick_down:
					handler_matches = event->data.stick.y == SHORT_MIN;
					break;
				case _widget_event_left_stick_left:
					handler_matches = event->data.stick.x == SHORT_MIN;
					break;
				case _widget_event_left_stick_right:
					handler_matches = event->data.stick.x == SHORT_MAX;
					break;
				}
				break;
			case _event_type_right_stick:
				switch (handler->event_type)
				{
				case _widget_event_right_stick_up:
					handler_matches = event->data.stick.y == SHORT_MAX;
					break;
				case _widget_event_right_stick_down:
					handler_matches = event->data.stick.y == SHORT_MIN;
					break;
				case _widget_event_right_stick_left:
					handler_matches = event->data.stick.x == SHORT_MIN;
					break;
				case _widget_event_right_stick_right:
					handler_matches = event->data.stick.x == SHORT_MAX;
					break;
				}
				break;
			case _event_type_button:
				handler_matches = handler->event_type == event->data.button.index &&
					event->data.button.value == 1;
				break;
			}
			if (handler_matches)
			{
				event_handled = TRUE;
				event_handler_dispatch(
					widget,
					definition,
					event,
					handler,
					&widget_deleted);
			}
		}
	}
	match_vwarn(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		3477,
		!TEST_FLAG(definition->flags, _widget_pass_handled_events_to_all_children_bit) ||
			TEST_FLAG(definition->flags, _widget_pass_unhandled_events_to_children_bit),
		"if the _widget_pass_handled_events_to_all_children_bit flag is checked, _widget_pass_unhandled_events_to_children_bit must also be checked for it to work");
	if ((TEST_FLAG(definition->flags, _widget_pass_handled_events_to_all_children_bit) ||
			!event_handled) &&
		(TEST_FLAG(definition->flags, _widget_pass_unhandled_events_to_children_bit) ||
			TEST_FLAG(definition->flags, _widget_pass_unhandled_events_to_all_children_bit)) &&
		!widget_deleted)
	{
		if (TEST_FLAG(definition->flags, _widget_pass_unhandled_events_to_all_children_bit))
		{
			struct widget_instance *child;

			for (child = widget->child; child; child = child->next)
			{
				if (widget_takes_events_of_controller(child, event->controller_index))
				{
					widget_instance_process_one_event_recursive(
						child,
						ui_widget_definition_get(child->definition_tag_index),
						event,
						&widget_deleted);
					if (widget_deleted == TRUE)
						break;
				}
			}
		}
		else if (widget->focused_child)
		{
			if (widget_takes_events_of_controller(widget->focused_child, event->controller_index))
			{
				widget_instance_process_one_event_recursive(
					widget->focused_child,
					ui_widget_definition_get(
						widget->focused_child->definition_tag_index),
					event,
					&widget_deleted);
			}
		}
	}
	if (widget_deleted == TRUE &&
		TEST_FLAG(definition->flags, _widget_return_to_main_menu_if_no_history_bit))
	{
		long widget_index;

		for (widget_index = 0;
			widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
			widget_index++)
		{
			if (widget_globals.active_widgets[widget_index])
				break;
		}
		if (widget_index == MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
			main_goto_main_menu();
	}
	if (event->type == _event_type_button &&
		event->data.button.value == 1 &&
		event->controller_index >= 0 &&
		event->controller_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS &&
		event->data.button.index >= _widget_event_dpad_up &&
		event->data.button.index <= _widget_event_dpad_right)
	{
		dpad_event_times[event->controller_index]
			[event->data.button.index - _widget_event_dpad_up] =
			widget_globals.current_system_milliseconds;
	}
	ui_play_audio_feedback_sound(audio_feedback);
	*return_widget_deleted = widget_deleted;

	return;
}

static boolean ui_check_for_pause_game(
	void)
{
	boolean pause_pressed = FALSE;
	boolean network_game = network_game_is_active();
	short controller_index = NONE;

	if (game_in_progress() &&
		!cinematic_in_progress() &&
		game_connection() != _game_connection_film_playback &&
		!we_are_at_the_main_menu &&
		widget_globals.pause_disabled_ticks == 0)
	{
		long gamepad_index;

		for (gamepad_index = 0;
			gamepad_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
			gamepad_index++)
		{
			/* port: (the Shadowrun prototype's 2005 controls: START is its buy
			menu's while its game type runs, shadowrun_buy_menu.c) */
			if (input_has_gamepad(gamepad_index) &&
				local_player_exists(gamepad_index) &&
				input_get_gamepad_state(gamepad_index)->
					buttons[_gamepad_binary_button_start] == 1 &&
				!shadowrun_buy_menu_takes_start((short)gamepad_index))
			{
				pause_pressed = TRUE;
				controller_index = gamepad_index;
				break;
			}
		}
	}
	if (pause_pressed)
	{
		boolean pressed_by_first_local_player = TRUE;
		short local_player_count = 0;
		short pressing_local_player_index = NONE;
		short local_player_index;

		for (local_player_index = local_player_get_next(NONE);
			local_player_index != NONE;
			local_player_index = local_player_get_next(local_player_index))
		{
			if (local_player_index == controller_index)
			{
				pressing_local_player_index = controller_index;
				if (local_player_count >= 1)
					pressed_by_first_local_player = FALSE;
			}
			local_player_count++;
		}
		/* MCC selects its owned stock-style pause tree; embedded map menus
		 * remain available to custom scripts but are never the pause entry. */
		{
			HALO2_HOOK_PAUSE(controller_index, pause_pressed); if (mcc_pause_runtime_active())
			{
				if ((!network_game || game_engine_allow_pause()) &&
					pressing_local_player_index == controller_index)
				{
					if (widget_globals.active_widgets[controller_index])
						ui_widgets_close_all_for_local_player(controller_index);
					else if (network_game || local_player_count <= 1 || !game_time_get_paused())
					{
						long screen = mcc_pause_runtime_screen(local_player_count, pressed_by_first_local_player);
						if (screen == NONE || !ui_widget_load_by_name_or_tag(NULL, screen, NULL,
							controller_index, NONE, NONE, NONE))
							error(_error_silent, "mcc: failed to open native pause menu");
					}
				}
				return pause_pressed;
			}
		}
		if (network_game)
		{
			if (game_engine_allow_pause() &&
				pressing_local_player_index == controller_index)
			{
				if (!widget_globals.active_widgets[controller_index])
				{
					struct network_game_client *client = global_network_game_client_get();
					struct network_game *network_game_data =
						network_game_client_get_game(client);
					short machine_index =
						network_game_client_get_machine_index(client);
					char const *widget_name;

					/* port: a campaign map has only the campaign's pause screens:
					one player's, or two players' with a split screen of this
					machine's (the one player's would be cut to the first
					player's half) */
					if (network_coop_active())
						widget_name = local_player_count >= 2 ?
							"ui\\shell\\solo_game\\pause_game\\pause_game_split_screen" :
							"ui\\shell\\solo_game\\pause_game\\pause_game";
					else switch (local_player_count)
					{
					case 1:
						widget_name =
							"ui\\shell\\multiplayer_game\\pause_game\\1p_pause_game";
						break;
					case 2:
						widget_name =
							"ui\\shell\\multiplayer_game\\pause_game\\2p_pause_game";
						break;
					case 3:
						widget_name = pressed_by_first_local_player == TRUE
							? "ui\\shell\\multiplayer_game\\pause_game\\2p_pause_game"
							: "ui\\shell\\multiplayer_game\\pause_game\\4p_pause_game";
						break;
					case 4:
						widget_name =
							"ui\\shell\\multiplayer_game\\pause_game\\4p_pause_game";
						break;
					default:
						error(
							_error_silent,
							"invalid local player count for multiplayer game");
						widget_name = NULL;
						break;
					}
					if (widget_name &&
						!ui_widget_load_by_name_or_tag(
							widget_name,
							NONE,
							NULL,
							controller_index,
							NONE,
							NONE,
							NONE))
					{
						error(
							_error_silent,
							"failed to load multiplayer pause game window");
					}
				}
				else
				{
					ui_widget_delete(widget_globals.active_widgets[controller_index]);
				}
			}
		}
		else
		{
			switch (local_player_count)
			{
			case 0:
			case 1:
				if (widget_globals.active_widgets[controller_index])
				{
					if (game_time_get_paused() == TRUE)
						ui_widgets_close_all();
					/* port: (and a multiplayer map's own, below, which pauses
					nothing, closes as in a multiplayer game) */
					else if (tag_loaded(UI_WIDGET_DEFINITION_TAG, "ui\\shell\\solo_game\\pause_game\\pause_game") == NONE)
						ui_widget_delete(widget_globals.active_widgets[controller_index]);
				}
				/* port: a multiplayer map played alone (New Game's MULTIPLAYER
				maps) has no campaign pause screen, but its own (LEAVE GAME
				goes to the main menu: network_game_remove_local_player) */
				else if (tag_loaded(UI_WIDGET_DEFINITION_TAG, "ui\\shell\\solo_game\\pause_game\\pause_game") == NONE &&
					tag_loaded(UI_WIDGET_DEFINITION_TAG, "ui\\shell\\multiplayer_game\\pause_game\\1p_pause_game") != NONE)
				{
					if (!ui_widget_load_by_name_or_tag(
						"ui\\shell\\multiplayer_game\\pause_game\\1p_pause_game",
						NONE,
						NULL,
						controller_index,
						NONE,
						NONE,
						NONE))
					{
						error(
							_error_silent,
							"failed to load multiplayer pause game window");
					}
				}
				else if (!ui_widget_load_by_name_or_tag(
					"ui\\shell\\solo_game\\pause_game\\pause_game",
					NONE,
					NULL,
					controller_index,
					NONE,
					NONE,
					NONE))
				{
					error(
						_error_silent,
						"failed to load full screen pause game window");
				}
				break;
			case 2:
				if (widget_globals.active_widgets[controller_index])
				{
					if (game_time_get_paused() == TRUE)
						ui_widgets_close_all();
				}
				else if (!game_time_get_paused())
				{
					if (!ui_widget_load_by_name_or_tag(
						"ui\\shell\\solo_game\\pause_game\\pause_game_split_screen",
						NONE,
						NULL,
						controller_index,
						NONE,
						NONE,
						NONE))
					{
						error(
							_error_silent,
							"failed to load split screen pause game window");
					}
				}
				break;
			default:
				error(
					_error_silent,
					"the ui seems to be confused... assuming you are playing full-screen single player?");
				if (!ui_widgets_active())
				{
					if (!ui_widget_load_by_name_or_tag(
						"ui\\shell\\solo_game\\pause_game\\pause_game",
						NONE,
						NULL,
						controller_index,
						NONE,
						NONE,
						NONE))
					{
						error(
							_error_silent,
							"failed to load full screen pause game window");
					}
				}
				else
				{
					ui_widgets_close_all();
				}
				break;
			}
		}
	}
#ifdef HALO_PORT_FRAMES_BETWEEN_TICKS
	/* This runs once a frame, several frames per tick on the native builds
	(port/linux/game/render_interpolation.c): count the lock down in 30 Hz
	ticks of real time, not in frames. (A console at one frame a tick counts
	frames, as the Xbox did.) */
	if (halo_port_frames_between_ticks())
	{
		static real leftover_ticks = 0.f;
		long ticks;

		leftover_ticks += main_get_seconds_elapsed() * TICKS_PER_SECOND;
		ticks = (long)leftover_ticks;
		leftover_ticks -= (real)ticks;
		widget_globals.pause_disabled_ticks =
			FLOOR(widget_globals.pause_disabled_ticks - ticks, 0);
	}
	else
#endif
	{
		widget_globals.pause_disabled_ticks =
			FLOOR(widget_globals.pause_disabled_ticks - 1, 0);
	}

	return pause_pressed;
}

/* port: console.widget_pool_log, a line in debug.txt each time the menus'
widget memory reaches a new high, by a KB or more: what a console's pool
size (HALO_CONSOLE_WIDGET_POOL_SIZE) has to hold */
static void widget_pool_log_update(
	void)
{
	static int enabled = -1;
	static long logged_bytes;
	long maximum_bytes;
	unsigned long maximum_blocks;

	if (enabled < 0)
	{
		enabled = config_boolean("console.widget_pool_log") ? 1 : 0;
		if (enabled)
			error(_error_log, "ui: the widget pool holds %ld KB", (long)WIDGET_MEMORY_POOL_SIZE / 1024);
	}
	if (!enabled)
		return;
	stack_memory_pool_usage(widget_memory_pool, &maximum_bytes, &maximum_blocks);
	if (maximum_bytes >= logged_bytes + 1024)
	{
		logged_bytes = maximum_bytes;
		error(_error_log, "ui: widget pool high-water %ld bytes of %ld (%ld%%), %lu of %d blocks", maximum_bytes,
			(long)WIDGET_MEMORY_POOL_SIZE, maximum_bytes * 100 / (long)WIDGET_MEMORY_POOL_SIZE, maximum_blocks,
			(int)MAXIMUM_WIDGET_MEMORY_POOL_BLOCKS);
	}
}

void process_ui_widgets(
	void)
{
	boolean widgets_processed = FALSE;
	boolean widget_deleted;
	boolean any_modal_widget_active;
	boolean pause_pressed;
	boolean modal_widget_active[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	long widget_index;
#if !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE)
	boolean konami_on_main_menu;
#endif

	match_assert(
		"c:\\halo\\SOURCE\\interface\\ui_widget.c",
		644,
		widget_globals.initialized);
	widget_globals.current_system_milliseconds = system_milliseconds();
	widget_pool_log_update();
#ifndef HALO_XBOX_CONSOLE
	ui_widgets_process_mouse();
	if (ui_widget_port_press_controller != NONE)
	{
		event_manager_post_button(ui_widget_port_press_controller, ui_widget_port_press_button);
		ui_widget_port_press_controller = NONE;
	}
#endif
	if (widget_globals.initialization_thread)
	{
		if (!thread_has_exited(widget_globals.initialization_thread))
			return;
		dispose_thread(widget_globals.initialization_thread);
		widget_globals.initialization_thread = NULL;
		ui_widgets_inhibit_processing(FALSE);
		switch (widget_globals.filesystem_check_result)
		{
		case _file_system_check_result_not_enough_free_space:
			if (bink_playback_in_progress())
				bink_playback_stop();
			display_error_abort_to_dashboard(
				_error_hard_drive_not_enough_free_space,
				TRUE);
			return;
		case _file_system_check_result_too_many_saved_games:
			if (bink_playback_in_progress())
				bink_playback_stop();
			display_error_abort_to_dashboard(
				_error_hard_drive_maximum_saved_game_files,
				TRUE);
			return;
		}

		return;
	}
	if (progress_bar_is_active())
		return;
#ifdef HALO_GUIDE
	/* port: the Guide, over whatever is up, takes the input while open */
	guide_update(widget_globals.active_widgets[0] != NULL);
	if (guide_active())
	{
		guide_process();
		event_manager_flush();

		return;
	}
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
	/* port: the Forge menu, over the menus or a Forge game, the same */
	forge_menu_update();
	if (forge_menu_active())
	{
		forge_menu_process();
		event_manager_flush();

		return;
	}
#endif
	if (virtual_keyboard_active())
	{
		virtual_keyboard_process();
		event_manager_flush();

		return;
	}
#ifndef HALO_CONSOLE_NO_CONTROLS
	/* port: a button asked for (Controller Buttons: menu_functions.c), which
	the menus take nothing during */
	if (pc_menu_controller_capture())
		return;
#endif
#ifdef HALO_XBOX_CONSOLE
	/* port: a join console.join started from System Link's list
	(network_client_manager.c): its lobby opened, as A on a listed game
	opens it, so that the console adds its player (warthog-xbox #210) */
	{
		boolean network_game_client_direct_join_lobby_take(void);

		if (network_game_client_direct_join_lobby_take())
		{
			ui_widgets_close_all();
			if (!ui_widget_load_by_name_or_tag(
				"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\connected_pregame_screen",
				NONE, NULL, NONE, NONE, NONE, NONE))
			{
				error(_error_silent, "failed to load networked pregame status screen");
			}

			return;
		}
	}
#endif
#if defined(HALO_GAME_BROWSER) || defined(HALO_CONSOLE_ONLINE_GAMES)
#ifdef HALO_GAME_BROWSER
	/* port: a join by address (Direct IP, connect: port/linux/game/
	direct_join.c) looked for, its game joined once heard */
	direct_join_update();
	/* port: an invite on the clipboard, asked about over the menus */
	invite_prompt_update(widget_globals.active_widgets[0] != NULL);
	if (invite_prompt_active())
	{
		invite_prompt_process();

		return;
	}
#endif
#ifdef ONLINE_GAMES_CREATE_BACK
	/* (before the overlay's screens, which take the frame: Select Map's
	is one) */
	online_games_create_back_update();
#endif
#ifdef HALO_GUIDE
	/* port: the Chupathingy menus' settings pages on the overlay, over the
	settings or Delta Profile's screen they were opened from */
	menu_screens_update(widget_globals.active_widgets[0] != NULL);
	/* port: attract mode's countdown held under the overlay's screens,
	which take the frame before attract_mode_should_start runs */
	attract_mode_hold_update();
	if (menu_screens_active())
	{
#ifdef HALO_GAME_BROWSER
		/* (GAME SETUP's screen of widgets is the screen up under the
		overlay's: the game lobby sees it as it would, and no longer covers
		the pregame screen GAME SETUP was opened from) */
		if (menu_screens_widgets_shown())
			lobby_screen_update(widget_globals.active_widgets[0] != NULL);
#endif
		menu_screens_process();

		return;
	}
#endif
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
	if (profile_screen_active())
	{
		profile_screen_process();

		return;
	}
#endif
	if (browser_screen_active())
	{
		browser_screen_process();

		return;
	}
#ifndef HALO_CONSOLE_NO_CONTROLS
	/* port: the Controls screen, over the pause menu or Settings */
	controls_screen_update(widget_globals.active_widgets[0] != NULL);
	if (controls_screen_active())
	{
		controls_screen_process();

		return;
	}
#endif
	/* port: moderation's screen, over a menu of a dedicated server's game or
	one this machine hosts */
	moderation_screen_update(widget_globals.active_widgets[0] != NULL);
	if (moderation_screen_active())
	{
		moderation_screen_process();

		return;
	}
#ifdef HALO_GAME_BROWSER
	/* port: the Chupathingy menus' game lobby, over the Xbox's pregame
	screen (the game list's builds: lobby_screen.c) */
	lobby_screen_update(widget_globals.active_widgets[0] != NULL);
	if (lobby_screen_active())
	{
		lobby_screen_process();

		return;
	}
#endif
#endif
	if (attract_mode_should_start())
	{
		attract_mode_start();

		return;
	}
	if (widget_globals.deferred_dashboard_error_code != NONE)
	{
		display_error_abort_to_dashboard(
			widget_globals.deferred_dashboard_error_code,
			widget_globals.deferred_dashboard_optional);
		widget_globals.deferred_dashboard_error_code = NONE;

		return;
	}
	if (widget_globals.deferred_errors[0].error_code != NONE ||
		widget_globals.deferred_errors[1].error_code != NONE ||
		widget_globals.deferred_errors[2].error_code != NONE ||
		widget_globals.deferred_errors[3].error_code != NONE)
	{
		for (widget_index = 0;
			widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
			widget_index++)
		{
			struct ui_widget_deferred_error *deferred_error =
				&widget_globals.deferred_errors[widget_index];

			if (deferred_error->error_code != NONE)
			{
				if (!we_are_at_the_main_menu &&
					!network_game_is_active() &&
					game_time_get() < DEFERRED_ERROR_DELAY_TICKS)
				{
					error(
						_error_silent,
						"waiting for %d ticks before displaying deferred errors",
						DEFERRED_ERROR_DELAY_TICKS);
				}
				else
				{
					display_error(
						deferred_error->error_code,
						deferred_error->local_player_index,
						deferred_error->modal,
						deferred_error->pause_game_time);
					deferred_error->error_code = NONE;
				}
			}
		}

		return;
	}
#if !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE)
	/* port: the Konami code on the Chupathingy main menu, the keyboard's B
	and A letters (menu_functions.c: the logo's duct tape) */
	konami_on_main_menu = main_menu_screen_is_active() && pc_menus_chupathingy();
	if (konami_on_main_menu)
		pc_menu_konami_keys();
#endif
	pause_pressed = ui_check_for_pause_game();
	any_modal_widget_active = FALSE;
	for (widget_index = 0;
		widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		widget_index++)
	{
		modal_widget_active[widget_index] =
			widget_globals.active_widgets[widget_index] &&
			widget_globals.active_widgets[widget_index]->widget_is_error_dialog == TRUE;
		any_modal_widget_active |= modal_widget_active[widget_index];
	}
	for (widget_index = 0;
		widget_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		widget_index++)
	{
		struct widget_instance *widget = widget_globals.active_widgets[widget_index];
		boolean process_widget;

		if (modal_widget_active[widget_index] == TRUE)
			process_widget = widget && widget->widget_is_error_dialog == TRUE;
		else if (we_are_at_the_main_menu)
			process_widget = widget && !any_modal_widget_active;
		else
			process_widget = widget != NULL;
		if (process_widget == TRUE)
		{
			struct ui_widget_definition *definition =
				ui_widget_definition_get(widget->definition_tag_index);
			struct event_record event = {0};

			HALO2_HOOK_UI_HOLD(widget_index, event, widget_event_controller(widget)); if (widget_globals.processing_inhibited ||
				!get_next_event(&event, widget_event_controller(widget)))
			{
				/* the widget still gets one empty event so that its animation,
				auto-close timer and fade keep running */
				if (!pause_pressed)
				{
					event.controller_index = widget->local_player_index;
					widget_instance_process_one_event_recursive(
						widget,
						definition,
						&event,
						&widget_deleted);
				}
			}
			else
			{
				do
				{
#if !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE)
					/* port: the code's presses, seen first; its B and A
					kept from the menu (B would ask to quit, A open a row) */
					if (konami_on_main_menu &&
						pc_menu_konami_event(
							event.type == _event_type_button,
							event.data.button.index,
							event.data.button.value))
					{
						continue;
					}
#endif
					if (!pause_pressed)
					{
						widget_instance_process_one_event_recursive(
							widget,
							definition,
							&event,
							&widget_deleted);
						if (widget_deleted == TRUE)
							break;
					}
					if (widget != widget_globals.active_widgets[widget_index])
						break;
				}
				while (get_next_event(&event, widget_event_controller(widget)));
			}
			widgets_processed = TRUE;
			if (!widget_globals.active_widgets[widget_index] &&
				widget_globals.widget_stack[widget_index])
			{
				struct widget_stack_data data;

				pop_widget(&widget_globals.widget_stack[widget_index], &data);
				if (data.previous_widget_tag != NONE)
				{
					struct widget_instance *new_widget = ui_widget_load_by_name_or_tag(
						NULL,
						data.previous_widget_tag,
						NULL,
						data.local_player_index,
						NONE,
						NONE,
						NONE);

					if (new_widget)
					{
						widget_instance_set_focused_child_by_index(
							data.focused_child_parent_widget_tag,
							new_widget,
							data.focused_child_index);
					}
				}
			}
		}
	}
	if (widgets_processed)
		event_manager_flush();

	return;
}

/* (a console's Guide without MCC maps has the overlay's menus, which ask too) */
#if defined(HALO_GUIDE) && (!defined(HALO_MCC) || HALO_MCC || defined(HALO_CONSOLE_GUIDE))
/* port: the screen the Delta Guide's Workshop PLAY opened
(port/linux/game/menu_functions.c): the first player's screen now, and
whether a screen is still up or behind the one up (its history, which back
returns to) */
long ui_widget_port_active_screen_tag(
	void)
{
	return widget_globals.active_widgets[0] ? widget_globals.active_widgets[0]->definition_tag_index : NONE;
}

boolean ui_widget_port_screen_shown_or_behind(
	long tag)
{
	long local_player_index;

	if (tag == NONE)
		return FALSE;
	for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
	{
		struct widget_stack_node *node;

		if (widget_globals.active_widgets[local_player_index] &&
			widget_globals.active_widgets[local_player_index]->definition_tag_index == tag)
		{
			return TRUE;
		}
		for (node = widget_globals.widget_stack[local_player_index]; node; node = node->next)
		{
			if (node->data.previous_widget_tag == tag)
				return TRUE;
		}
	}
	return FALSE;
}

/* the last part of a widget's name (multiplayer_type_select_screen): the
same screen in another menu set has it too */
static char const *widget_name_last_part(
	long tag)
{
	char const *name = tag_get_name(tag);
	char const *part = name ? strrchr(name, '\\') : NULL;

	return part ? part + 1 : name ? name : "";
}

/* whether a widget's A (any of its handlers) opens screen, or a screen of
its name in another menu set */
static boolean widget_definition_opens(
	long tag,
	long screen)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(tag);
	long handler_index;

	for (handler_index = 0; handler_index < definition->event_handlers.count; handler_index++)
	{
		struct ui_widget_event_handler_reference *handler =
			(struct ui_widget_event_handler_reference *)xbox_pointer(definition->event_handlers.address) + handler_index;
		long opened = handler->widget_tag.index;

		if (opened != NONE && (opened == screen ||
			!csstrcmp(widget_name_last_part(opened), widget_name_last_part(screen))))
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* the item of a screen (in its lists, a few levels down) that opens
another: its list's tag and its place in it, as the history keeps them */
static boolean widget_definition_find_opener(
	long tag,
	long screen,
	short depth,
	long *list_tag,
	short *item_index)
{
	struct ui_widget_definition *definition = ui_widget_definition_get(tag);
	struct ui_widget_child_reference *children =
		(struct ui_widget_child_reference *)xbox_pointer(definition->child_widgets.address);
	long index;

	for (index = 0; index < definition->child_widgets.count; index++)
	{
		long child = children[index].widget_tag.index;

		if (child != NONE && widget_definition_opens(child, screen))
		{
			*list_tag = tag;
			*item_index = (short)index;
			return TRUE;
		}
	}
	for (index = 0; depth > 0 && index < definition->child_widgets.count; index++)
	{
		long child = children[index].widget_tag.index;

		if (child != NONE && widget_definition_find_opener(child, screen, (short)(depth - 1), list_tag, item_index))
			return TRUE;
	}
	return FALSE;
}

/* the first player's screen history (what back returns to) made the
menus' own under a screen the Guide's PLAY opened: screens[0], the
bottom (the main menu), to screens[count - 1], the one right under the
screen up (opened, NONE: the one up), each on its item that opens the next,
as the menus leave them. FALSE (the history left as it was) if a screen
isn't loaded */
boolean ui_widget_port_history_set(
	long const *screens,
	short count,
	long opened)
{
	struct widget_stack_node **top = &widget_globals.widget_stack[0];
	short local_player_index = widget_globals.active_widgets[0] ?
		widget_globals.active_widgets[0]->local_player_index : NONE;
	/* (the screen under the one up, as the screen's opening left it: its
	item kept, which a copy of another's, like ONLINE GAMES, needs) */
	struct widget_stack_data kept = { NONE, NONE, NONE, NONE };
	short index;

	if (opened == NONE)
		opened = ui_widget_port_active_screen_tag();
	for (index = 0; index < count; index++)
	{
		if (screens[index] == NONE)
			return FALSE;
	}
	if (*top)
		kept = (*top)->data;
	dispose_widget_stack(top);
	for (index = 0; index < count; index++)
	{
		struct widget_stack_data data;
		long next = index + 1 < count ? screens[index + 1] : opened;

		data.previous_widget_tag = screens[index];
		data.focused_child_parent_widget_tag = NONE;
		data.focused_child_index = NONE;
		data.local_player_index = local_player_index;
		if (index + 1 == count && kept.previous_widget_tag == screens[index] && kept.focused_child_parent_widget_tag != NONE)
		{
			data.focused_child_parent_widget_tag = kept.focused_child_parent_widget_tag;
			data.focused_child_index = kept.focused_child_index;
		}
		else if (next != NONE)
		{
			widget_definition_find_opener(screens[index], next, 3, &data.focused_child_parent_widget_tag,
				&data.focused_child_index);
		}
		push_widget(top, &data);
	}
	return TRUE;
}

/* the screen at the bottom of the first player's history (NONE: none) */
long ui_widget_port_history_bottom(
	void)
{
	struct widget_stack_node *node = widget_globals.widget_stack[0];

	while (node && node->next)
		node = node->next;
	return node ? node->data.previous_widget_tag : NONE;
}

/* the screen right under the one up (NONE: none) */
long ui_widget_port_history_top(
	void)
{
	return widget_globals.widget_stack[0] ? widget_globals.widget_stack[0]->data.previous_widget_tag : NONE;
}

/* the screen right under the one up taken out of the first player's
history when it is screen and another is under it: back then skips it.
FALSE (the history left as it was) otherwise */
boolean ui_widget_port_history_drop_top(
	long screen)
{
	struct widget_stack_node **top = &widget_globals.widget_stack[0];
	struct widget_stack_data data;

	if (screen == NONE || !*top || !(*top)->next || (*top)->data.previous_widget_tag != screen)
		return FALSE;
	pop_widget(top, &data);
	return TRUE;
}
#endif

#ifdef HALO_GAME_BROWSER
/* port: a screen by name over the first player's (Online Games' Start, the
Chupathingy menus' Delta Profile), as an item of it would open it: back
returns to it */
boolean ui_widget_port_open(struct widget_instance *widget, char const *name, boolean *widget_deleted);

/* port: the screen up (the first player's), NULL for none (lobby_screen.c
asks whether it is the Xbox's pregame screen) */
struct widget_instance *ui_widget_port_top_screen(
	void)
{
	return widget_globals.active_widgets[0];
}

/* port: where the game lobby's B goes (lobby_screen.c): the screen the
game came from, as Halo 2's lobby leaves to it, not back through the new
game's setup screens. The screen (NONE: none known) and its focused item */
static struct
{
	long screen;
	long list;
	short item;
} lobby_origin = { NONE, NONE, NONE };

char const *pc_menus_main_menu_name(void);

/* as a lobby opens: a game joined from the game list (the Multiplayer
menu on ONLINE GAMES); else, a game made here, the screen under its map
select in the first player's history (ONLINE GAMES' or System Link's), or
for split screen the screen under its SELECT PROFILE (the Multiplayer
menu). None there: a lobby back from a game (its history gone) keeps the
last one; any other (System Link's join) has its own history */
void ui_widget_port_lobby_origin_set(
	boolean joined_from_online_games)
{
	long map_select = tag_loaded(UI_WIDGET_DEFINITION_TAG, network_game_is_splitscreen_local() ?
		SPLIT_SCREEN_PROFILE_SELECT : ONLINE_GAMES_MAP_SELECT);
	struct widget_stack_node *node;
	boolean found = FALSE;

	if (joined_from_online_games)
	{
		lobby_origin.screen = tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_SCREEN);
		lobby_origin.list = online_games.list_tag;
		lobby_origin.item = ONLINE_GAMES_POSITION;
		return;
	}
	/* (the deepest: CHANGE MAP's map select is another screen) */
	for (node = widget_globals.widget_stack[0]; map_select != NONE && node; node = node->next)
	{
		if (node->data.previous_widget_tag == map_select && node->next)
		{
			lobby_origin.screen = node->next->data.previous_widget_tag;
			lobby_origin.list = node->next->data.focused_child_parent_widget_tag;
			lobby_origin.item = node->next->data.focused_child_index;
			found = TRUE;
		}
	}
	/* (split screen's game is the Multiplayer menu's, whatever screens
	came between: CHANGE MAP's map list has no SELECT PROFILE under it) */
	if (!found && network_game_is_splitscreen_local())
	{
		long multiplayer = tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_SCREEN);

		if (lobby_origin.screen != multiplayer)
		{
			lobby_origin.screen = multiplayer;
			lobby_origin.list = NONE;
			lobby_origin.item = NONE;
		}
		return;
	}
	/* (CHANGE MAP: its map select is the postgame one, which clears the
	history under it; the host's game goes on, its origin kept, #2593) */
	if (!found && lobby_origin.screen != NONE)
	{
		long change_map = tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_CHANGE_MAP);

		for (node = widget_globals.widget_stack[0]; change_map != NONE && node; node = node->next)
		{
			if (node->data.previous_widget_tag == change_map)
				return;
		}
		if (widget_globals.active_widgets[0] &&
			widget_globals.active_widgets[0]->definition_tag_index == change_map)
		{
			return;
		}
	}
	if (!found && widget_globals.widget_stack[0])
		lobby_origin.screen = NONE;
}

/* whether the lobby's B lands on the Multiplayer menu's ONLINE GAMES (the
game list opens over it then) */
boolean ui_widget_port_lobby_origin_online_games(
	void)
{
	return lobby_origin.screen != NONE &&
		lobby_origin.screen == tag_loaded(UI_WIDGET_DEFINITION_TAG, ONLINE_GAMES_SCREEN) &&
		lobby_origin.item == ONLINE_GAMES_POSITION;
}

/* before the lobby's B (the Xbox pregame screen's own, which goes back):
the first player's history made to end on the origin, the screens above
it (the map select, Select Gametype, GAME SETUP) dropped; not in the
history, the main menu then the origin. The origin ends the game left
behind as it opens (the Multiplayer menu, System Link's list) */
void ui_widget_port_lobby_leave_history(
	void)
{
	struct widget_stack_node **top = &widget_globals.widget_stack[0];
	struct widget_stack_node *node;
	struct widget_stack_node *deepest = NULL;
	struct widget_stack_data data;
	long main_menu = tag_loaded(UI_WIDGET_DEFINITION_TAG, pc_menus_main_menu_name());
	short local_player_index = widget_globals.active_widgets[0] ?
		widget_globals.active_widgets[0]->local_player_index : NONE;

	if (lobby_origin.screen == NONE)
		return;
	for (node = *top; node; node = node->next)
	{
		if (node->data.previous_widget_tag == lobby_origin.screen)
			deepest = node;
	}
	if (deepest)
	{
		while (*top != deepest)
			pop_widget(top, &data);
		return;
	}
	dispose_widget_stack(top);
	if (main_menu != NONE && main_menu != lobby_origin.screen)
	{
		data.previous_widget_tag = main_menu;
		data.focused_child_parent_widget_tag = NONE;
		data.focused_child_index = NONE;
		data.local_player_index = local_player_index;
		push_widget(top, &data);
	}
	data.previous_widget_tag = lobby_origin.screen;
	data.focused_child_parent_widget_tag = lobby_origin.list;
	data.focused_child_index = lobby_origin.item;
	data.local_player_index = local_player_index;
	push_widget(top, &data);
}

boolean ui_widget_port_open_screen(
	char const *name)
{
	struct widget_instance *widget = widget_globals.active_widgets[0];
	boolean deleted = FALSE;

	if (!widget)
		return FALSE;
	while (widget->focused_child)
		widget = widget->focused_child;
	return ui_widget_port_open(widget, name, &deleted);
}
#endif

#ifdef HALO_GUIDE
/* port: the Chupathingy main menu drawn on the overlay (port/linux/game/
menu_main.c) keeps its screen of widgets up under it, and works it: the
screen's list (its first, depth first), its rows' tags, the row focused
(NONE: none), a row focused, and a button pressed on the screen as the
first player's controller presses it (the row focused gets an A, the
screen a B); FALSE with no screen */
static struct widget_instance *port_screen_list(
	struct widget_instance *widget)
{
	struct widget_instance *child;

	if (!widget)
		return NULL;
	if (widget->type == _ui_widget_type_column_list && widget->child)
		return widget;
	for (child = widget->child; child; child = child->next)
	{
		struct widget_instance *list = port_screen_list(child);

		if (list)
			return list;
	}
	return NULL;
}

short ui_widget_port_screen_rows(
	long *tags,
	short maximum)
{
	struct widget_instance *list = port_screen_list(widget_globals.active_widgets[0]);
	struct widget_instance *row;
	short count = 0;

	for (row = list ? list->child : NULL; row && count < maximum; row = row->next)
		tags[count++] = row->definition_tag_index;
	return count;
}

short ui_widget_port_screen_row_focused(
	void)
{
	struct widget_instance *list = port_screen_list(widget_globals.active_widgets[0]);
	struct widget_instance *row;
	short index = 0;

	for (row = list ? list->child : NULL; row; row = row->next, index++)
	{
		if (row == list->focused_child)
			return index;
	}
	return NONE;
}

void ui_widget_port_screen_row_focus(
	short index)
{
	struct widget_instance *list = port_screen_list(widget_globals.active_widgets[0]);
	struct widget_instance *row = list ? list->child : NULL;

	for (; row && index > 0; index--)
		row = row->next;
	if (row && row != list->focused_child)
		widget_instance_give_focus_directly(row, row);
}

/* port: whether the menus' own work for the main menu is due this frame
(attract mode starting, an error to show), which the overlay's main menu
leaves to the screen of widgets for a frame (menu_main.c) */
boolean ui_widget_port_main_menu_work(
	void)
{
	short index;

	if (attract_mode_should_start() || widget_globals.deferred_dashboard_error_code != NONE)
		return TRUE;
	for (index = 0; index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; index++)
	{
		if (widget_globals.deferred_errors[index].error_code != NONE)
			return TRUE;
	}
	return FALSE;
}

/* port: whether an error waits for its dialog (display_error_deferred),
which a screen on the overlay steps aside a frame for (Select Map's) */
boolean ui_widget_port_error_due(
	void)
{
	short index;

	for (index = 0; index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; index++)
	{
		if (widget_globals.deferred_errors[index].error_code != NONE)
			return TRUE;
	}
	return FALSE;
}

boolean ui_widget_port_screen_press(
	short button)
{
	struct widget_instance *widget = widget_globals.active_widgets[0];
	struct event_record event;
	boolean deleted = FALSE;

	if (!widget)
		return FALSE;
	csmemset(&event, 0, sizeof(event));
	event.type = _event_type_button;
	event.controller_index = widget->local_player_index >= 0 ? widget->local_player_index : 0;
	event.data.button.index = (byte)button;
	event.data.button.value = 1;
	widget_instance_process_one_event_recursive(widget, ui_widget_definition_get(widget->definition_tag_index),
		&event, &deleted);
	return TRUE;
}
#endif

#ifdef HALO_HALO2
/* port: the screen open on the first stack, by its tag's name ("" for
none): Halo 2 mode's front end (port/linux/game/halo2/h2_menu.c) draws its
lobby over this engine's. Last in the file, so that a build without the
mode compiles it line for line as before */
char const *ui_widget_port_active_screen_name(
	void)
{
	struct widget_instance *screen = widget_globals.initialized ? widget_globals.active_widgets[0] : NULL;
	char const *name = screen ? tag_get_name(screen->definition_tag_index) : NULL;

	return name ? name : "";
}
#endif
