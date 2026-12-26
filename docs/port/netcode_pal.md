# Netcode of the PAL build: audit, measurements, changes

All numbers on this page come from runs on one Windows 11 PC (20 logical CPUs): two copies of the game over UDP on
127.0.0.1 with a simulated line. They are not a test over the internet or between two machines.

## 1. How it works (audit, `port/src/gs/net.c`)

| part | how |
|---|---|
| transport | UDP, peer to peer (`sendto`/`recvfrom` on one socket); a lobby code, a quick match or a ranked one may go through a relay (Cloudflare TURN, `net_relay.c`; ranked and quick: section 10), the address mode never does. Matchmaking only exchanges addresses (`net_match.c`). |
| packet | `T_INPUT`, one per vertical blank (60/s; 120% speed: 72/s), plus a resend every 4 ms while the game waits. Head 44 bytes: base blank, count, "blanks ahead", send time / echo / hold time (ping), the newest sure check value. Then the sender's last **16 inputs** (18 bytes each): 332 bytes. |
| loss | covered by the 16-input redundancy (a lost packet's inputs come again in the next 15); a gap (an input missing in the middle) is not taken until a packet covers it. |
| reordering | an older packet only repeats inputs already taken; nothing depends on order. |
| ping | per packet: now − echo − hold time; the **smallest of the last 64** is what is shown and used (a single value includes up to two blanks of waiting in the socket). In a ranked match (v57.4) a thread takes the packets in and times them on arrival: the ping is the line's alone (section 9). |
| input delay | chosen once when the match starts, from the smallest setup ping: `ceil(one way / 16.7 ms) + 1 − 4`, between 1 and 6 ("Automatic", the default), or fixed by the host 0–6. The joiner takes the host's. A ranked match (v56.1): 0 when that ping is up to 80 ms, and it stays 0 unless the line is over 150 ms for 4 s. In ranked (v57.4) it is raised to one more than the ping asks for, at most. |
| rollback | each blank's state is saved (`state.c`: page tracking, a ring of 64 saves); the other player's missing input is predicted as their last one; when the real input differs the game goes back to that blank and runs to the present again without picture or sound. Limit: `rollmax` blanks beyond the other's last input (lobby: 8; quick match 8), at the limit it waits. |
| time sync | each packet says how far the sender is beyond the other's input; the copy whose clock is ahead lets its blanks come 1 ms later per blank while the smoothed difference is ≥ 1.5 blanks (`sBalance`). The copy that is behind makes up 1-4 ms per blank (v57.4, `gPortPacePullNs`). |
| desync check | every 32 blanks each copy notes a digest of what must be equal (where the game is; in a fight both fighters' health, position, the clock: `Port_NetDigest`); the newest *sure* one travels in every packet and is compared. A difference is logged and shown; the match goes on unless `net_desync_end=1`. |
| without rollback | `rollmax 0`: lockstep, every blank waits for the other's input of that blank. |

## 2. Test method

- `port/tools/pal/net_test.ps1`: host + joiner (`BT3_NET_HOST` / `BT3_NET_JOIN`), real-time pacing (`BT3_PACED=1`),
  no window (`BT3_GS=none`), the attract fight with **both fighters played from the pads** (`BT3_DEMO_HUMANS=1`),
  each copy playing its column of an input table (`make_net_script.py`: a new direction and button chord every 3–24
  blanks, as a busy player); the match ends at blank 4200 (70 s, `BT3_NET_END_AT`); stats from `BT3_NET_STATS=1`.
- Line: each copy delays what it sends by RTT/2 (`BT3_NET_LATENCY`), adds 0..jitter ms per packet (out of order:
  `BT3_NET_JITTER`, added) and drops a share (`BT3_NET_LOSS`), from its own generator: both directions impaired.
  clumsy / netem were not used: none is installed here; the simulator is inside the program's send path.
- Measured per copy: rollbacks per second, blanks run again per second, mean and longest rollback, waits (stalls)
  and their time, late blanks (a live blank begun more than 25 ms after the one before: a dropped picture), the
  longest such gap, the longest re-run, the ping, and the desync check (comparisons, differences).
- The fight really follows the input: with the test hook the battle rule is the ordinary one (mode 0; the demo's
  mode 7 has the computer play whatever the sides say — the first harness runs had that, they are not used here).
  Checked: health changes with the input (40000 → 38160 / 32730), and the fight trace (clock, health, positions)
  of the two copies is identical at every compared blank at 120 ms / 30 ms jitter / 5 % loss.
- Cost of a rollback (`BT3_SYNCTEST`, 3600 blanks each run twice rewinding 8: **0 different**): running a blank
  again 2.4–2.7 ms, saving the state 0.6 ms, restoring 2.0 ms; 8 blanks back ≈ 22 ms.

## 3. Results before (the netcode as it was: `BT3_NET_ADAPT=0`, identical behaviour)

Each row: 70 s of fight, both copies. rollbacks/s host / joiner; depth in blanks; stalls = waits at the rollback
limit (both copies added); late = blanks begun > 25 ms after the previous one.

| RTT ms | jitter | loss | delay (auto) | ping avg | rollbacks/s h/j | blanks re-run/s | mean / max depth | stalls (n, ms) | late % | longest blank ms | desync |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 20 | 0 | 0% | 1 | 34 | 0.0 / 5.2 | 2.6 | 1.33 / 2 | 0 | 0.02 | 27 | no |
| 20 | 10 | 1% | 1 | 36 | 1.8 / 5.2 | 4.4 | 1.35 / 4 | 0 | 0.02 | 27 | no |
| 20 | 30 | 5% | 1 | 43 | 4.4 / 5.2 | 7.9 | 1.97 / 4 | 0 | 0.02 | 31 | no |
| 60 | 0 | 0% | 1 | 69 | 5.5 / 5.2 | 8.0 | 1.99 / 2 | 0 | 0.02 | 34 | no |
| 60 | 10 | 1% | 1 | 73 | 5.5 / 5.2 | 11.5 | 2.67 / 4 | 0 | 0.02 | 29 | no |
| 60 | 30 | 5% | 1 | 85 | 5.5 / 5.2 | 14.4 | 3.12 / 5 | 0 | 0.02 | 29 | no |
| 120 | 0 | 0% | 1 | 128 | 5.5 / 5.2 | 18.1 | 3.61 / 5 | 0 | 0.05 | 29 | no |
| 120 | 10 | 1% | 1 | 137 | 5.5 / 5.2 | 20.3 | 4.28 / 6 | 0 | 0.07 | 27 | no |
| 120 | 30 | 5% | 2 | 145 | 5.5 / 5.2 | 18.5 | 3.88 / 6 | 0 | 0.00 | 21 | no |
| 200 | 0 | 0% | 4 | 204 | 5.5 / 5.2 | 14.4 | 3.14 / 5 | 0 | 0.00 | 23 | no |
| 200 | 10 | 1% | 4 | 226 | 5.5 / 5.2 | 18.6 | 3.93 / 4 | 0 | 0.02 | 25 | no |
| 200 | 30 | 5% | 4 | 234 | 5.5 / 5.2 | 21.2 | 4.45 / 6 | 0 | 0.02 | 26 | no |
| 60, lockstep (rollback 0) | 0 | 0% | 1 | 59 | – | – | – | 5138, 127 502 | 41.46 | 71 | no |
| 120, lockstep | 0 | 0% | 1 | 119 | – | – | – | 6347, 248 657 | 49.99 | 85 | no |

What is good: with rollback (the default, limit 8) there was **no wait and no desync in any steady condition** up to
200 ms RTT with 30 ms jitter and 5 % loss; frame drops ≤ 0.07 %; the 16-input redundancy covers 5 % loss;
reordering does no harm. Lockstep is unplayable over a line (41–50 % late blanks): rollback must stay the default.

What can be improved (measured):
1. **The input delay is chosen once, at the start.** When the line gets worse during a match it stays: 60 → 280 ms
   at blank 1500 (jitter 20): **2168 waits, 26.7 s waiting in 70 s, 4.19 % late blanks**; 60 → 280 → 60: 1198 waits,
   15.3 s, 2.41 %; 60 → 200: rollbacks of 7 (one short of the limit).
2. At very low ping the rollbacks fall on one side (20 ms: host 0.0/s, joiner 5.2/s): a sub-blank phase difference
   of the two clocks, which the clock balance (whole blanks) does not see. A finer balance threshold was tried
   (24 → 12 → 8 sixteenths): it never acted ("slowed 0 ms") and the blanks re-run stayed 2.5–2.6/s: **no gain**,
   left as it was.

## 4. Changes

| change | default | switch | evidence |
|---|---|---|---|
| Adaptive input delay (rollback, automatic delay only): raised by 1 when the other copy's guess reaches limit − 1 (max once a second, up to 6), given back by 1 after 4 s at ≤ limit − 4, never below the delay the match began with; a lowering waits for a blank whose input is unchanged (no press lost), a raise fills the skipped blank with the input before it. | on | setting `net_adaptive_delay=0` in bt3_settings.txt, `BT3_NET_ADAPT=0` | tables 5 |
| Each input packet carries the sender's delay and "adapts" flag in spare bits of the count field (bits 7..15; an older copy reads the count bounded by the packet's length and is unaffected); the clock balance subtracts the difference of the two delays. Against an older copy nothing is adapted. | always | – | compatibility test below |
| Desync log: the frame, both values, and the line's state (role, ping, both delays, rollback limit, how far each copy is beyond the other's input, last packet age, rollbacks so far). | always | – | forced desync (`BT3_TEST_APART`) |
| `net_balance_at` (clock balance threshold) | 24 (unchanged) | setting, `BT3_NET_BALANCE_AT` | no gain measured |
| Test harness (all off unless their variable is set): `BT3_NET_JITTER`, `BT3_NET_LATENCY_AT`, `BT3_NET_STATS`, `BT3_NET_END_AT`, `BT3_DEMO_HUMANS`, `BT3_DEMO_TEAM`, `BT3_NET_SIMSEED`; scripts `port/tools/pal/net_*.ps1`, `make_net_script.py`, `net_table.py`. | off | – | – |

Not changed, with the reason: the rollback limit (8; raising it to cover a bad line costs ≈ 2.7 ms per blank re-run
and would drop pictures — the adaptive delay keeps the depth under it instead); the redundancy (16 inputs: no loss
problem measured at 5 %); the prediction (repeat the last input: the usual one; the rollbacks per second follow the
input's changes, 5.2–5.5/s here, not the line); the time sync (see 3.2).

## 5. Results after (`BT3_NET_ADAPT=1`, the default)

Steady lines (same matrix):

| RTT ms | jitter | loss | delay | rollbacks/s h/j | blanks re-run/s | mean / max depth | stalls | late % | longest ms | desync |
|---|---|---|---|---|---|---|---|---|---|---|
| 20 | 0 | 0% | 1 | 5.0 / 0.2 | 2.6 | 1.00 / 2 | 0 | 0.02 | 32 | no |
| 20 | 10 | 1% | 1 | 1.6 / 5.2 | 4.3 | 1.34 / 4 | 0 | 0.00 | 25 | no |
| 20 | 30 | 5% | 1 | 4.4 / 5.2 | 7.9 | 1.96 / 3 | 0 | 0.02 | 32 | no |
| 60 | 0 | 0% | 1 | 5.5 / 5.2 | 8.0 | 2.00 / 2 | 0 | 0.02 | 31 | no |
| 60 | 10 | 1% | 1 | 5.5 / 5.2 | 11.5 | 2.66 / 4 | 0 | 0.02 | 26 | no |
| 60 | 30 | 5% | 1 | 5.5 / 5.2 | 14.4 | 3.01 / 5 | 0 | 0.05 | 32 | no |
| 120 | 0 | 0% | 1 | 5.5 / 5.2 | 18.7 | 4.00 / 5 | 0 | 0.02 | 25 | no |
| 120 | 10 | 1% | 1 | 5.5 / 5.2 | 20.1 | 4.19 / 5 | 0 | 0.02 | 26 | no |
| 120 | 30 | 5% | 2 | 5.5 / 5.2 | 18.0 | 3.68 / 6 | 0 | 0.00 | 23 | no |
| 200 | 0 | 0% | 4 | 5.5 / 5.2 | 14.3 | 3.13 / 4 | 0 | 0.02 | 26 | no |
| 200 | 10 | 1% | 4 | 5.5 / 5.2 | 18.6 | 3.92 / 5 | 0 | 0.00 | 19 | no |
| 200 | 30 | 5% | 4 | 5.5 / 5.2 | 21.2 | 4.45 / 6 | 0 | 0.00 | 22 | no |

On steady lines it behaves as before (differences within run-to-run noise; it raised and gave back once at
120 ms / 10 ms jitter and at 120 ms / 30 ms). The one win is where the line changes:

| line during the match (from blank 1500) | adaptive | delay at the end | blanks re-run/s | max depth | stalls (n, ms) | late % | longest ms | desync |
|---|---|---|---|---|---|---|---|---|
| 60 → 200 ms | off | 1 | 24.8 | 7 | 0, 0 | 0.02 | 28 | no |
| 60 → 200 ms | **on** | 2 | **21.6** | 7 | 0, 0 | 0.02 | 32 | no |
| 60 → 280 ms (jitter 20) | off | 1 | 28.6 | 8 | **2168, 26 679** | **4.19** | 49 | no |
| 60 → 280 ms (jitter 20) | **on** | 5 / 4 | **21.2** | 8 | **28, 36** | **0.02** | 29 | no |
| 60 → 280 → 60 ms (blank 3000) | off | 1 | 19.5 | 8 | **1198, 15 337** | **2.41** | 76 | no |
| 60 → 280 → 60 ms | **on** | 2 / 3 (going back down) | **12.8** | 8 | **13, 72** | **0.05** | 33 | no |

Other modes, 120 ms / 10 ms jitter / 1 % loss:

| match | adaptive | blanks re-run/s | mean / max depth | stalls | late % | desync |
|---|---|---|---|---|---|---|
| 3 against 3 (team) | off / on | 20.3 / 20.1 | 4.16 / 5 — 4.18 / 5 | 0 / 0 | 0.05 / 0.05 | no / no |
| 120 % speed (turbo) | off / on | 22.9 / 22.4 | 4.02 / 5 — 3.95 / 5 | 0 / 0 | 0.00 / 0.00 | no / no |
| team + turbo | off / on | 22.9 / 22.7 | 4.03 / 5 — 4.04 / 5 | 0 / 0 | 0.02 / 0.02 | no / no |

(The team fights had three fighters a side set up — checked — but no knock-out in 70 s: a second fighter never came
in; the switch of fighters is not covered.)

## 6. Other checks

- Compatibility with the previous PAL build (the one already given out): new host / old joiner and old host / new
  joiner both connect, play the whole fight, 0 differences; against an older copy the new one does not adapt.
- Forced desync (`BT3_TEST_APART=2000`): both copies log the frame (1984), both values and the line's state.
- Determinism of the re-run (`BT3_SYNCTEST`, depth 8): 3600 blanks, 0 different.
- PAL: self-test (demo fight) passes; menus walked 240 s with a pad script without a crash; the release zip set
  up from the ISO in an empty folder, its self-test passing.

## 7. Not tested

Spectators (a raw-address match refuses them: "not started from the online menus"; the lobby needs the
matchmaking service; the change does not touch the spectator stream), lobbies / names / score / chat over the
real service, split screen with a window (there is no window in these runs; the online match shows each player's
own view, and none of the changed code is in the renderer), a real network between two machines, Linux.


## 8. Correction (2026-11-28)

The matrix above ran the demo battle in screen mode 0; a real online match runs screen mode 1 (the two-player
game, two cameras), whose rollback re-runs cost more (resim time max 57-89 ms against 17-29 ms). Waits, late
blanks and desync results were re-checked in mode 1 with the split-screen work (`docs/port/netsplit_pal.md`):
0 differences.

## 9. Ranked: pictures, ping and delay (v57.4, 2026-12-26)

Every blank run again after a late input also hands its drawing list over. With the drawing on its own thread that hand-over waited
until the tick's in-between pictures had been shown, each at its moment, so a correction of a few ms took up to a whole tick. What a
re-run sends is now put aside in its order (`sLater`, `port/src/gs/gs_core.c`) and run by the drawing thread right before the next list
that is shown.

`BT3_NET_NORX=1` turns the receiving thread off and `BT3_NET_NOPULL=1` the catching up. In a testing build `BT3_TEST_STOP=<ms>` stops a
copy for that long every 600 blanks. `held:` in the log names what kept the drawing for 60 ms or more.

Two copies on one PC (i9-13900H, RTX 4050, plugged in), ranked, 60 ms + 10 of jitter, 1 % lost, the last 40 s of 54; before is 0.57.3:

| | before | now |
|---|---|---|
| pictures/s at 60 (worst second) | 59.4 (49) | 59.8 (57) |
| at 120 | 113.5 (97) | 119.8 (116) |
| at 240 | 112.0, low-end mode on by mistake | 237.7 (226) |
| ping shown, line of 60 ms | 72-75 | 62 |
| ping shown, line of 110 ms | 135 | 113 |
| a rival on four efficiency cores: its own pictures/s at 60 | 49.7 | 59.6 |
| the same: what the fluid copy waits for it | 718 ms | 375 ms |

The check values of both copies were the same in every fight. The limit of 8 blanks (133 ms) has not changed: a rival whose game stands still
for longer than that stops this one too, for what is left.

## 10. The relay of ranked and quick matches (2026-12-26)

The host asks this port's service (`/v1/relay`) four seconds after the other one came, takes an address on the match's socket and adds it to the
room; the one who joined learns it by its poll, every two seconds. The service (`Relay` in `port/ranked/server.py`) gives a login of Cloudflare's
TURN service, measured and with ceilings; without its four variables it says "not set up", as before.

The host's room is kept for spectators, so its search went on after the two had met: with a relay to be had it would have asked for one in the
middle of the match and read the answers from the match's socket, taking its packets for up to seven seconds. The service only gives a login
once the one who joined has asked for addresses again, which its game does only while they have not met; the game itself stops asking from
0.57.4 on (`Match_Met`).

| made-up routers (each side) | without | with |
|---|---|---|
| open / open | direct | direct, no login |
| one that changes the port / a normal one | direct through many ports, mostly | the same; the relay when the ports take longer |
| both change the port | never | through the relay |
