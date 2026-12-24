/* Tenkaichi Budokai Online: its pictures, drawn by the renderer at their own resolution. Each is tbo/ui/<name>.png
   next to the program; the game asks for one by its number (src/menu/port_tbo.c), the renderer reads and keeps it
   (port/src/gs/gs_draw.c, tbo_texture). Plain C, no other headers: both sides include it. The pictures are made by
   port/build/ml/tbo_assets.py from the Flow art in online_design/elements. */
#ifndef TBO_ART_H
#define TBO_ART_H

#define TBO_ART_LIST(X) \
    X(TBO_BG, "bg")                         /* the tournament grounds, 16:9 */ \
    X(TBO_CREST, "crest")                   /* the tournament's crest */ \
    X(TBO_HOSTS_MIC_WAVE, "hosts_mic_wave") /* Goten and Trunks, one picture per pose */ \
    X(TBO_HOSTS_BINOCULARS, "hosts_binoculars") \
    X(TBO_HOSTS_ARMS_CROSSED, "hosts_arms_crossed") \
    X(TBO_HOSTS_PUZZLED, "hosts_puzzled") \
    X(TBO_HOSTS_CHEER, "hosts_cheer") \
    X(TBO_HOSTS_THUMBS_UP, "hosts_thumbs_up") \
    X(TBO_KIT_SEL, "kit_sel")               /* the interface pieces: the chosen bar, */ \
    X(TBO_KIT_BAR, "kit_bar")               /* a bar, */ \
    X(TBO_KIT_DIALOG, "kit_dialog")         /* the hosts' box, */ \
    X(TBO_KIT_WINDOW, "kit_window")         /* a window, */ \
    X(TBO_KIT_GOLD, "kit_gold")             /* the gold capsule, */ \
    X(TBO_KIT_STEEL, "kit_steel")           /* the steel capsule */ \
    X(TBO_BTN_CROSS, "btn_cross")           /* the pad's buttons, in the order of the prompts' kinds */ \
    X(TBO_BTN_SQUARE, "btn_square") \
    X(TBO_BTN_TRIANGLE, "btn_triangle") \
    X(TBO_BTN_LEFTRIGHT, "btn_leftright") \
    X(TBO_BTN_CIRCLE, "btn_circle") \
    X(TBO_BTN_START, "btn_start") \
    X(TBO_RADAR, "radar")                   /* the Dragon Radar of the search: its frames, 11 a row (src/menu/port_tbo.c Tb_Radar) */ \
    X(TBO_CZ_BG, "cz_bg")                   /* the cosmic look of the hub and the profile (PAL port; port/tbo/src/cosmic_assets.html, */ \
    X(TBO_CZ_PANEL, "cz_panel")             /* all drawn by code): space, the glass panel, */ \
    X(TBO_CZ_TILE, "cz_tile")               /* a mode's tile normal / chosen / closed, */ \
    X(TBO_CZ_TILE_SEL, "cz_tile_sel") \
    X(TBO_CZ_TILE_LOCK, "cz_tile_lock") \
    X(TBO_CZ_HERO, "cz_hero")               /* the big button, its four-star orb, */ \
    X(TBO_CZ_BALL, "cz_ball") \
    X(TBO_CZ_GLYPHS, "cz_glyphs")           /* the modes' round glyphs (8 in a row), */ \
    X(TBO_CZ_MEDAL, "cz_medal")             /* the rank medal, the portrait's ring and halo, */ \
    X(TBO_CZ_AURA, "cz_aura") \
    X(TBO_CZ_CARDS, "cz_cards")             /* the card's 24 colours (6 x 4), */ \
    X(TBO_CZ_PILL, "cz_pill")               /* the profile's rows normal / chosen / red, */ \
    X(TBO_CZ_PILL_SEL, "cz_pill_sel") \
    X(TBO_CZ_PILL_RED, "cz_pill_red") \
    X(TBO_CZ_DOT, "cz_dot")                 /* a white disc and a white rounded box (tinted), */ \
    X(TBO_CZ_BOX, "cz_box") \
    X(TBO_CZ_FLAGS, "cz_flags")             /* the flags of include/menu/tbo_profile_tab.h, 16 a row, */ \
    X(TBO_CZ_RING, "cz_ring")               /* the press effect's ring of ki and spark */ \
    X(TBO_CZ_SPARK, "cz_spark") \
    X(TBO_CZ_FLAME, "cz_flame")             /* a flame of the menu fighter's aura, the energy beam over a button */ \
    X(TBO_CZ_SWEEP, "cz_sweep") \
    X(TBO_CZ_BG_FAR, "cz_bg_far")           /* the space in layers for the parallax: far sky, galaxy, planet */ \
    X(TBO_CZ_BG_GALAXY, "cz_bg_galaxy") \
    X(TBO_CZ_BG_PLANET, "cz_bg_planet") \
    X(TBO_S2_PANEL, "s2_panel")         /* (PAL port) Style 2: the slabs of cracked stone */ \
    X(TBO_S2_SLAB, "s2_slab") \
    X(TBO_S2_SLAB_LOCK, "s2_slab_lock") \
    X(TBO_S2_GOLD, "s2_gold") \
    X(TBO_S2_RED, "s2_red") \
    X(TBO_S2_STONE, "s2_stone") \
    X(TBO_S2_BAR, "s2_bar") \
    X(TBO_RK_EMBLEMS, "rk_emblems")     /* (PAL port v54; port/tbo/src/ranks_assets.html) the rank emblems, a cell each, Bronze to Legend */ \
    X(TBO_RK_CHESTS, "rk_chests")       /* the chests: locked, pending, opened, then the fifth's three, */ \
    X(TBO_RK_EMOTES, "rk_emotes")       /* the four emotes' pictograms, */ \
    X(TBO_RK_STAR, "rk_star")           /* the local rank's star, full and empty */ \
    X(TBO_S2_HUB_BG, "s2_hub_bg")       /* (PAL port v35) Style 2's hub: the sky over the wasteland (the player's own picture) */ \
    X(TBO_S2_HUB_FIG, "s2_hub_fig")     /* ... its two fighters, Super Baby 2 before his Great Ape, */ \
    X(TBO_S2_HUB_TITLE, "s2_hub_title") /* its heading, */ \
    X(TBO_S2_HUB_PILLAR, "s2_hub_pillar") /* the pillar with the dragon and the current, */ \
    X(TBO_S2_HUB_PLATE, "s2_hub_plate") /* the player's plate, */ \
    X(TBO_S2_HUB_BOX, "s2_hub_box")     /* the glass box at the foot, */ \
    X(TBO_S2_HUB_BAR, "s2_hub_bar")     /* an option's bar, */ \
    X(TBO_S2_HUB_BAR_SEL, "s2_hub_bar_sel") /* the chosen one's, */ \
    X(TBO_S2_HUB_PROMPTS, "s2_hub_prompts") /* and the buttons' prompts (the player's own pictures, each cut to its shape); */ \
    X(TBO_S2_GLASS, "s2_glass")         /* Style 2's panels and windows: the player's plate without its name and lights, */ \
    X(TBO_S2_BAR_SELC, "s2_bar_selc")   /* its chosen bars: the chosen bar's picture without its halo, */ \
    X(TBO_S2_TITLE_PLAIN, "s2_title_plain") /* and its pages' heading plate: the heading's picture without its words */ \
    X(TBO_SU_BG, "su_bg")               /* (v50) DBZ (net_menu_style 0; DB Super before): the World Tournament with everyone before it (the player's picture), */ \
    X(TBO_SU_TWIG, "su_twig")           /* a twig at the end of its heading, */ \
    X(TBO_SU_CHEVRON, "su_chevron")     /* the golden point under it, */ \
    X(TBO_SU_PLATE, "su_plate")         /* the player's plate (its name and bar left out), */ \
    X(TBO_SU_POINT, "su_point")         /* a pointer beside the chosen button, */ \
    X(TBO_SU_BTN, "su_btn")             /* a button, */ \
    X(TBO_SU_BTN_SEL, "su_btn_sel")     /* the chosen one, */ \
    X(TBO_SU_BAR, "su_bar")             /* the pages' bars: the same, darker and plain, */ \
    X(TBO_SU_BAR_SEL, "su_bar_sel")     /* the chosen one, */ \
    X(TBO_SU_BOX, "su_box")             /* and the box of what it does (drawn after the player's mock-up: port/tbo/src/dbz_assets.html) */ \
    X(TBO_S2_VEGETA, "s2_vegeta")       /* (v37) DB GT's pages: Vegeta Super Saiyan 4 before the Earth (the player's picture) */ \
    X(TBO_PZ_FRAME, "pz_frame")         /* (v40) the battle's pause menu (src/battle/hud_0_pz.h): its window, */ \
    X(TBO_PZ_ROW, "pz_row")             /* a row, */ \
    X(TBO_PZ_ROW_SEL, "pz_row_sel")     /* the chosen row, */ \
    X(TBO_PZ_ICONS, "pz_icons")         /* and the rows' icons, 7 in a row (the player's pictures, port/tbo/src/pause_assets.html) */ \
    X(TBO_MM_BG, "mm_bg")               /* (v42) the main menu of the DBZ / DB GT styles (src/menu/port_mm.h): the coast, */ \
    X(TBO_MM_NIMBUS, "mm_nimbus")       /* Trunks and Goten on the Nimbus, */ \
    X(TBO_MM_CAR, "mm_car")             /* Goku and Piccolo in the car, */ \
    X(TBO_MM_TITLE, "mm_title")         /* the title plate, */ \
    X(TBO_MM_RING, "mm_ring")           /* the ring on the left, */ \
    X(TBO_MM_BALLS, "mm_balls")         /* the dragon balls' bar, */ \
    X(TBO_MM_FOOT, "mm_foot")           /* the buttons' plate, */ \
    X(TBO_MM_ROW, "mm_row")             /* a row, */ \
    X(TBO_MM_ROW_SEL, "mm_row_sel")     /* the chosen row, */ \
    X(TBO_MM_ICONS, "mm_icons")         /* and the modes' icons, 12 in a row (the player's pictures, port/tbo/src/mainmenu_assets.html) */ \
    X(TBO_RS_TIME, "rs_time") /* (v46) the new character select (src/menu/port_tbo_rs.h): the player's pictures, port/tbo/src/roster_assets.html */ \
    X(TBO_RS_VS, "rs_vs") \
    X(TBO_RS_PILL, "rs_pill") \
    X(TBO_RS_ME1, "rs_me1") \
    X(TBO_RS_ME2, "rs_me2") \
    X(TBO_RS_COUNT, "rs_count") \
    X(TBO_RS_RIV2, "rs_riv2") \
    X(TBO_RS_RIV1, "rs_riv1") \
    X(TBO_RS_RSLOT, "rs_rslot") \
    X(TBO_RS_RSLOT_TOP, "rs_rslot_top") \
    X(TBO_RS_RSLOT_NO, "rs_rslot_no") \
    X(TBO_RS_LOCK, "rs_lock") \
    X(TBO_RS_RTEAM, "rs_rteam") \
    X(TBO_RS_MARK, "rs_mark") \
    X(TBO_RS_NAME, "rs_name") \
    X(TBO_RS_STRIP, "rs_strip") \
    X(TBO_RS_SLOT, "rs_slot") \
    X(TBO_RS_SLOT_TOP, "rs_slot_top") \
    X(TBO_RS_SLOT_ON, "rs_slot_on") \
    X(TBO_RS_SLOT_ON_TOP, "rs_slot_on_top") \
    X(TBO_RS_SLOT_NO, "rs_slot_no") \
    X(TBO_RS_CELL, "rs_cell") \
    X(TBO_RS_CELL_TOP, "rs_cell_top") \
    X(TBO_RS_CELL_ON, "rs_cell_on") \
    X(TBO_RS_CELL_ON_TOP, "rs_cell_on_top") \
    X(TBO_RS_CELL_NO, "rs_cell_no") \
    X(TBO_RS_END, "rs_end") \
    X(TBO_RS_END_X, "rs_end_x") \
    X(TBO_RS_FOOT, "rs_foot") \
    X(TBO_RS_PANEL, "rs_panel") \
    X(TBO_RS_G, "rs_g") \
    X(TBO_RS_G_TOP, "rs_g_top") \
    X(TBO_RS_G_IN, "rs_g_in") \
    X(TBO_RS_G_IN_TOP, "rs_g_in_top") \
    X(TBO_RS_G_ON, "rs_g_on") \
    X(TBO_RS_G_ON_TOP, "rs_g_on_top") \
    X(TBO_RS_G_NUM, "rs_g_num") \
    X(TBO_RS_G_TAG, "rs_g_tag") \
    X(TBO_RS_SEARCH, "rs_search") \
    X(TBO_RS_BADGE, "rs_badge") \
    X(TBO_RS_TAB, "rs_tab") \
    X(TBO_RS_TAB_ON, "rs_tab_on") \
    X(TBO_RS_BAR, "rs_bar") \
    X(TBO_RS_THUMB, "rs_thumb") \
    X(TBO_RS_FRAME, "rs_frame") \
    X(TBO_BT_PROMPTS, "bt_prompts")   /* (PAL port v56) the fight's button prompts, a sheet (src/battle/port_prompts.h) */ \


#define TBO_ART_ENUM(id, name) id,
enum { TBO_ART_LIST(TBO_ART_ENUM) TBO_ART_COUNT };
#undef TBO_ART_ENUM

/* The texture format that marks a draw as one of these pictures (a reserved PSM value the GS has no format for and
   the game never uses); the picture's number is in the palette address (CBP), the size given is 1024 x 1024 so
   that UVs 0..1024 cover the whole picture whatever its own size. */
#define TBO_PSM 0x05

/* The lines of letters (port/src/gs/tbo_text.c) are drawn the same way: numbers TBO_TEXT_BASE and on, one per line
   the screens write, the picture made from a TrueType font of the font list. */
#define TBO_TEXT_BASE 0x100
#define TBO_TEXT_SLOTS 192 /* (PAL port: 128 before; the profile's lists draw more lines at once) */

/* Native artwork for the first-run language selector, decoded from the player's EU disc. */
#define TBO_LANG_BG 0x200
#define TBO_LANG_ARROW_LEFT 0x201
#define TBO_LANG_ARROW_RIGHT 0x202

/* The online profile's icons (PAL port): the ORIGINAL portrait of character c, its head cut out, made round
   (TBO_FACE_ROUND + c) or with round corners (TBO_FACE_SQUARE + c); port/src/gs/net_profile.c. A character whose
   original portrait is not on this computer is drawn as the default icon. */
#define TBO_FACE_ROUND 0x300
#define TBO_FACE_SQUARE 0x3C0
#define TBO_FACE_COUNT 161
#define TBO_BODY 0x480 /* the whole original portrait of character c (TBO_BODY + c): the menu's fighter */
/* (PAL port, menus v11) the stage select's picture of stage s (TBO_STAGE + s), as the game shows it behind its stage grid:
   partition 1, file 924 + s (an added stage: the one it borrows); port/src/gs/net_profile.c Port_StagePixels */
#define TBO_STAGE 0x540
#define TBO_STAGE_COUNT 64

#endif
