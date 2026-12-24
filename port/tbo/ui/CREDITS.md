# Tenkaichi Budokai Online: credits for the pictures

The pictures of the Tenkaichi Budokai Online screens (this folder; `tbo/ui/` in a release).

- **The announcer** (`hosts_*.png`): by **MarshallPunk**.
- **The Dragon Radar** (`radar.png`): fan art by **chestergreen**. Changed for the port: every second frame of the
  animation, scaled and laid out as one sheet of frames.
- **The buttons** (`btn_*.png`, v36): drawn by code for the port (`port/tbo/src/db_super_assets.html`), after the
  PlayStation prompts of the project owner's DB Super picture: a dark round face, a light rim, the mark in its colour;
  the directions as a dark cross with two arrows, START as a dark pill. (Before v36: pictures by **pluantoine**, CC BY 4.0.)
- **Style 2's online menu** (`s2_hub_*.png`, `s2_glass.png`, `s2_bar_selc.png`, `s2_title_plain.png`, v35): pictures
  supplied by the project's owner for this menu (the sky, the two fighters, the heading, the pillar, the player's
  plate, the bars, the box at the foot and the prompts). Changed for the port: each cut to its shape; the sky
  enlarged to 1920 x 1080, cleaned, sharpened and made less saturated; the plate without its name and lights
  (`s2_glass.png`), the chosen bar without its halo (`s2_bar_selc.png`) and the heading without its words
  (`s2_title_plain.png`).

- **DBZ's online menu** (`su_*.png`, v50; the style was called DB Super before): the background (`su_bg.png`) is a picture supplied by the project's
  owner (the World Tournament with everyone before it), turned upright, cleaned of its compression and enlarged to 1920 x 1080; the
  player's plate (`su_plate.png`, v36) is made from another picture of theirs, its name and bar's fill taken out. The buttons, the
  pointer, the box, the twigs and the point under the heading are drawn by code for the port after the owner's mock-up of this menu
  (`port/tbo/src/dbz_assets.html`).

- **DB GT's character** (`s2_vegeta.png`, v37): Vegeta Super Saiyan 4 before the Earth, a picture supplied by the
  project's owner, its space background already taken out; used as it is.

- **The fight's button prompts** (`bt_prompts.png`, v56): drawn by code for the port (`port/tbo/src/prompt_assets.html`): the
  arrows, the pad's buttons, the hand, the rays and the stick, in the dark glass of the menus' buttons.

- **The battle's menus** (`pz_frame.png`, `pz_row.png`, `pz_row_sel.png`, `pz_icons.png`, v40): made from pictures supplied by the
  project's owner (the window, the chosen row, the other rows): straightened, their words, title and another console's
  buttons taken out, the rows' icons cut out (`port/tbo/src/pause_assets.html`).

- **The main menu of the DBZ / DB GT styles** (`mm_*.png`, v42): made from pictures supplied by the project's
  owner (the coast, Trunks and Goten on the Nimbus, Goku and Piccolo in the car, the title, ring, dragon balls and rows): their
  words and another console's buttons taken out, the rows' left ends made again, the icons cut out; the icons of Evolution Z,
  Ultimate Training, Data Center, Character Reference, Options and Dragon Net Battle drawn by code in the same look
  (`port/tbo/src/mainmenu_assets.html`).

- **The new character select** (`rs_*.png`, v46): made from pictures supplied by the project's owner (the timer and VS, both players'
  plates, the team's places, the forms, the FINALIZAR button, the foot's bar, the metal frame, the roster's panel with its cells, search box, tabs
  and bar): each piece cut out, what changes (the time, the numbers, the states) taken out and written by the game, the plates'
  numbers also in the other side's colours (`port/tbo/src/roster_assets.html`). The fighters and the landscape are read from the
  player's own disc and are not here.

- **The program's icon and the logo of a tournament's champion** (`port/windows/app.ico`, `sp_full.png`, v47): made from a picture supplied by
  the project's owner, the name on its ring on a plate of its own (`port/tbo/src/splash_assets.html`).

- **The setup window's side** (`st_side.png`, v54.2): drawn by code (`port/tbo/src/setup_assets.html`), after a mock-up of the window by the
  project's owner. The logo over it is `sp_full.png`, above.

A picture replaced by one of another size: run `python3 port/tools/tbo_sizes.py` (the screens lay the pictures out
by their sizes, `include/menu/tbo_sizes.h`).

- **The cosmic look** (`cz_*.png`, PAL port): drawn by code for this project (port/tbo/src/cosmic_assets.html, rendered by port/tbo/src/render_assets.ps1): space, panels, buttons, the mascot, the medal, the simplified flags. No picture of any game or other work is in them.


- **The menus' sounds** (`port/tbo/sfx/*.wav`, PAL port): synthesized for this project by `port/tbo/src/make_sfx.py` (sine and noise tones with soft envelopes); those of the page before an online fight and of a tournament's champion (v49) by `port/tbo/src/vs_sfx.html`, with a browser's audio engine. No sound of the game or of any other work is in them. Apart from these, the alert of a rival found in ranked (`rival.wav`, v57) is a sound supplied by the project's owner: trimmed and shortened, its end softened and its loudness evened.
- **The space's parallax layers** (`cz_bg_far`, `cz_bg_galaxy`, `cz_bg_planet`): drawn by code like the rest of the cosmic look.
- **Style 2** (`s2_*.png`, PAL port): slabs of cracked stone drawn by code in port/tbo/src/cosmic_assets.html (function `slab`). No picture of any game or other work is in them; the reference mockups were only looked at.
