# Online split screen (PAL port, 2026-11-28)

Each player of an online match can switch, at any moment, between their own full-screen view (as before) and the
split screen of the two-player game (player 1's camera left, player 2's right), with **Space** (default; the key
and an optional controller button are set in F1 > Controls > "Online split screen"; settings `key_net_split`,
`pad_net_split`). Backup before starting: tag `backup-before-netsplit`.

## 1. What changed

| file | change |
|---|---|
| `port/src/gs/net.c` | `sSplitWant` (set by the key, any time) and `sSplitOn` (latched once per live blank in `split_latch`, never in a re-run); `Port_NetView()` returns -1 (both views) when on; `Port_HudSwap()` does not swap the HUD when on (P1's HUD left, P2's right, as the split views); both reset at `net_start` and whenever no battle runs. `Port_NetSplitAllowed/Toggle/On`. Test hooks `BT3_NET_SPLIT=1`, `BT3_NET_SPLIT_AT=<blank,...>`. |
| `port/src/gs/gs_input.c` | the split key (Space) and pad button (none), loaded / saved; `PortInput_SplitKeyFree/PadFree` give "none" while a player-1 game button uses the same key / button. |
| `port/src/gs/ui.cpp` | `split_event`: the key toggles only in an online battle, not spectating, not with the F1 window, the quit question, the chat being typed or this player's own pause menu open; the Controls row; `BT3_UI_KEYLOG` (test log of keys). |
| `src/battle/view_b_c.c` | test only (`BT3_DEMO_HUMANS`): the demo battle in screen mode 1, the two-camera game an online match runs. |
| `port/tools/pal/` | `net_split_view.ps1` (windowed online test with real keys and pictures), `capture_windows.ps1`, `frame_times.py`, `trace_compare.py`; `net_test.ps1` `-HostExtra/-JoinExtra`. |

The names over the health bars (ImGui, y = 56) follow `Port_HudSwap()` like the HUD, so they stay over their own
bars in both views and while switching.

## 2. Why it cannot desync

- The online battle already runs both cameras every blank (screen mode 1); only which of them is **shown** changes.
  The view is read by the renderer only. No game state, no input, no packet, no digest changes.
- The switch is latched once per live blank, after the blank is simulated; a rollback's re-run never reads or
  changes it, and nothing is drawn during re-runs (as before).
- Nothing is sent: the other player never knows. Each copy decides its own view.

## 3. Tests (one PC, two copies over 127.0.0.1)

Determinism under a bad line (RTT 120 ms, jitter 30 ms, loss 5 %, fight traces `BT3_TRACE=60`, compared on the
last run of each blank):

| run | toggles host / join | traces | desync checks differ |
|---|---|---|---|
| none (a) | 0 / 0 | 52/52 identical | 0 |
| host every 20 blanks | 143 / 0 | 52/52 | 0 |
| joiner every 17 blanks | 0 / 168 | 52/52 | 0 |
| both | 143 / 86 | 52/52 | 0 |
| both split all match | on / on | 52/52 | 0 |
| none (b) | 0 / 0 | 52/52 | 0 |

Late blanks 0.81–1.02 % in every run, the controls included (the line, not the switch).

Frame times (windowed GPU, 30 fps fight, budget 33.4 ms, `BT3_GS_VERBOSE`):

| case | mean work per frame host / join | frames over budget |
|---|---|---|
| A normal view (before) | 10.0 / 9.8 ms | 1.50 / 1.35 % |
| B both split | 11.9 / 12.0 ms | 1.50 / 1.44 % |
| C host toggling all match | 10.7 ms | 1.03 % |

The split screen draws both views: about +1.9 ms per frame, far within the budget; no input delay change (delay
is chosen from the ping, the same in all runs).

Real keys (Space sent to the window): 20 presses, 19 toggles on the host (the first press went to the window
getting the focus), 0 differ. Conflicts, with a key log:

- chat being typed (Tab): two Spaces typed, no toggle; Escape closes the chat; Space toggles (blank 2261);
- F1 window open: Space ignored; closed: toggles;
- own pause menu (Return = START): two Spaces ignored; after unpausing Space toggles (blank 2629); 0 differ;
- quit question (Escape): Space answers it as before, no toggle.

Pictures (names HostP1 / JoinP2): host split = Goku left with P1's HUD and name, Vegeta right with P2's; the
joiner's normal view keeps its own HUD left (unchanged); joiner split = P1 left, P2 right; back to normal correct.

Space is unbound by default in the game's key map; a player who binds a game button to Space loses the split key
(the Controls row says "key taken by a game button") and can choose another key or a controller button.

## 4. Not tested

Spectators (raw-address matches refuse them; the spectator stream and view keys are untouched, and the split key
is ignored when spectating), lobbies and names over the real matchmaking service, two real machines, Linux (not
buildable here), the reset at the end of a real match / return to menu (by code: `gBattleWork.running == 0`
clears it each blank, and `net_start` clears it on every connection; the demo test fight starts in battle).
