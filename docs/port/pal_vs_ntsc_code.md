# PAL (SLES-54945) vs USA (SLUS-21678) program, function by function (2026-12-02)

Tools: `pal_work/ntsc_cmp/cmpfn.py` (the USA program from the USA ISO against the unpacked European one; each USA
function compared after masking what depends on placement: jal/j targets, `lui` of addresses, `$gp`-relative and
lui-paired immediates; float constants loaded with `lui` + `mtc1` are kept), `bymod.py` (by module, and the
instructions of one function), `kinds.py` (what kind of change).

## Result
- 6 858 USA functions: 6 005 identical after masking, 853 different.
- The gameplay differences are the **50 Hz conversion**: the European program counts 25 game steps a second (a PAL
  PS2 at 50 Hz, two blanks a step) where the USA one counts 30. Per-second rates are divided by 25 instead of 30
  (`BtlMoveParam_GetKiCost`, `BtlParam_GetBlastGainRate`, `BtlStat_Get*Bonus`: 30 -> 25, 30.0f -> 25.0f), times in
  seconds by 50 instead of 60, and durations counted in steps are about 5/6 as long (`BtlHit_CheckClash` 6 -> 5,
  `BtlInput_AddDoubleTaps` 7 -> 6, `BtlMember_Damage` 91 -> 76, the replay's 9000 -> 7500 = 5 minutes).
- By area (functions | rate changes | step counts | other code words):
  combat 195 | 130 | 177 | 2 662; effects 146 | 31 | 247 | 4 729; stages 28 | 16 | 127 | 936; HUD/menus 39 | 4 | 98 |
  538; system/disc/sound/video 445 | 67 | 1 010 | 4 476. ("Other code" includes code that only moved inside a
  function; it has to be read function by function.)

## What it means for this port
The port runs the USA program: 30 steps a second at 100 % (36 at the fixed 120 %). In real time a USA step count at
30/s and the PAL one at 25/s are the same length (6 steps / 30 = 5 / 25 = 0.2 s): the European version was converted to
play the same in seconds. What differs is the grain (25 vs 30 steps a second), the rounding of each converted number,
and anything the conversion missed or changed on purpose. A 100 % PAL fight needs both: the PAL numbers AND 25 steps
a second at 100 % (30 at 120 %).

## The PAL rules switch (`PALV(usa, pal)`, `gPortPal`)
Every converted number is written `PALV(usa, pal)` (include/types.h): the USA value when `gPortPal` is 0, the European
one when it is 1. `gPortPal` is set by `Port_SpeedMilli` from `Port_PalRules()` (net.c): online, in replays and for
spectators the host's rule bit `RULE_PAL` (0x8000; a replay of NET_VERSION 6 has none: USA rules), offline the setting
`pal_rules` (default 1). Under PAL rules the pace is x5/6 (120 % = 30 steps a second). The non-PORT build keeps the USA
numbers (`PALV` gives the first argument), so the matching build is untouched.

## Tools (pal_work/ntsc_cmp)
- `consts.py`: every immediate / float constant / literal-pool value of each matched function pair (`--all` also the
  unchanged ones). A function with several returns is split at each; the pieces carry the function's name.
- `apply.py` / `apply2.py` / `apply3.py`: write `PALV` where the C has as many sites as the program changes (apply2 pairs
  them in order, comparisons `> n` included; apply3 only the 50 Hz ratios and refuses overlapping edits).
- `fnrep.py <function> <regex> <pal> [count]`: one function by hand. `dis.py`: the two programs side by side.
- `verify.py --list --extra`: what is still USA, and changes the European program does not make (neighbouring
  functions are looked at: the program's function boundaries are not always the C's).
- `audit.py`: `PALV` whose ratio is not a 50 Hz one (to be read against the disassembly).
- `tables.py`: data the code reads that differs. `inserted.py`: multiplies by 5/6, 1.2 ... the European program added.

## Lessons (2026-12-02)
- The automatic passes made mistakes where the European code is restructured: an ability id (0x68 -> 105), an action id,
  a voice id, file ids (`BtlObj_RequestCharaModel`, battle_load.c, the script files), the screen layout
  (`View_InitLayout`) and the `% n` chain of `BtlAct_ClashBlowsHandler` (really 28/8/5/4/15/5/11/17 -> 23/7/4/3/12/4/9/14).
  All were put back or rewritten from the disassembly. Two overlapping edits had also corrupted three lines.
- Not every change is a number: the European program spreads drains over 2/5 of the window instead of 1/2
  (`BtlSuper_SetupRushDamage`, `BtlActThrow_SetupDamage`), multiplies push speeds by 1.2 (`BtlAct_PushAngle` callers),
  the mash rate by 1.2, and scales some lives by 5/6 (`ScrWarp_Spawn`).
- Data tables change too: the AI step tables, `BtlAiPick_LevelDelay`, `BtlParam_GetTypeValueA/B`.

## Review of 2026-12-03 (v19)
`shapes.py` lists every combat / effect / stage function whose European code has another shape (not only other
numbers): 150, of which 80 had no PALV. Read against the disassembly, the gameplay ones were three: `BtlClock_Tick`
(the battle clock: 34 / 32 / 34 ms a tick in turn -> 40 ms), `EftKiBlast_Update` (a ki blast's end timer +1 -> +1.2),
`EftRingShot_UpdateRing` and `EftRushShot_UpdateModels` (their clocks). The rest is drawing (particles, auras, smoke,
water, dust, the screen's 512 lines: `View_*`, `*_IsOnScreen`, frustum), the demo camera, file ids, the replay and the
memory card. Online test: 70 s, 0 differences.

## v20 (2026-12-03): misses hidden by the verifier
Reported by the user: a repeated technique (Cell's Barrage Death Beam) let the second shot be guarded after dodging the
first. `BtlAct_SuperRepeatHandler` still waited 16 steps before the next shot could be fired (the European 13): under
the PAL pace (25 steps a second) an unconverted count lasts 6/5 as long, so the shots came slower than on a PAL
console and the one dodging had time to recover and guard. It had passed `verify.py` because the neighbour tolerance
found a 16 -> 13 in a nearby function. Now: `consts.py` gives each number the function its instruction is in (a
function that ends in a jump ran on into the next piece), `verify.py` has no neighbour tolerance (NEAR = 0). That found
more: `BtlAiMove_Run` (stuck 60 -> 50), `BtlAct_KiBlastHandler` (30 -> 25 and its brake), `BtlAct_RushHandler`,
`BtlAct_Action01`, `BtlAct_SuperBeamHandler` (brakes), `BtlChar_UpdateVibration`. What `verify.py` still lists for combat
is the verifier's limits (a negated macro, restructured code converted by hand, file ids, the screen).

## v27 (2026-12-04): the effect code's added steps
Reported by the user: blasts and their waves still felt like the USA game at times. The ~150 places where the
European program loads 1.2 in effect code (`inserted.txt`, whose function names were often the one before: the
splitter ran a function ending in a jump into the next) were read one by one with an aligned listing (scratch tools
`fdiff.py` / `ones.py` / `freg.py`: every USA `1.0` load marked kept or 1.2, and every use of a hoisted 1.2 register).
The rule they show: counters and timers that move by one each step move by 1.2 (`timer += 1.0f`, `x -= 1.0f`,
`frame + 1.0f`), and the per-step rates made at a spawn are multiplied by 1.2 (size / width / rise / spin steps,
particle speed and spin, ray delay and fade, dust life); clamps to 0..1, `w = 1.0f`, texture wraps and index bounds
keep 1.0, and so does `life -= 1.0f` in `EftBill_Update`, `EftPtcl_Update` and `EftRibbon_Update` (the European code
keeps them). Done: impacts, blast objects, discs, rush bursts, flashes, clash sparks, ki charge, billboards,
particles (spawn, step, update), quads, Part10, links, chains, streaks, ribbons, zaps, aura sparks and flames, glow,
bolts, rays, ground dust, orb tails, emitters, bubbles. Left: `FontIcon_*` (the HUD's button icons, not gameplay).
Some of these effects hit (discs, ki blasts' parts), so NET_VERSION went to 9. Online tests: 0 differences.

## v28 (2026-12-05): a full sweep
Every container of the combat and effect tables, aligned (scratch `scan12.py`, `hoist.py`, `palonly.py`): each
European rate load with no USA twin, and each 1.2 held in a saved register, counted against the C's PALV. Found and
done: the hit rays (`EftRay_StartHit`, delay and fade x1.2), the aura's state fades (`EftAura_UpdateState`, seven),
spark fade-in, body effect timer, glow fades / part rates / second-stage rates, landing and impact dust (life and
fade x1.2), chain crawl, zap line timers, sprite animation step. False alarms: functions the European program moved
(literal 1.2s the USA code has too: `GetDeflectDir`, `BtlHit_CheckTouch`, `BtlObjBody_*`). Left by choice: the
hair / cloth chains (`BObjChain*`, restructured, visual) and `FontIcon_*` (HUD). NET_VERSION 10.

## State
- Combat (btl/battle/bobj): every number the European program changes is in (`verify.py`: what is left is the
  verifier's own limits, checked by hand), the data tables, and the added multiplies of the combat code.
- Effects / stages / collisions: the 50 Hz numbers (apply3 + by hand: homing, lead times, ki bombs, rays, sweep, water,
  rigid bodies). Still to do: ~150 multiplies by 1.2 the European program added in effect code (`inserted.txt`; mostly
  particle and animation speeds, some projectile updates).
- HUD, menus, system: not converted (display and I/O; not gameplay).
- v15 (2026-12-02): the effect code's float changes (`floatseq.py`: float constants of each function in order, USA
  `lui` and European literal-pool forms paired by value) written with apply2 (261) and by hand: per-step clocks
  `timer += 1.0f` -> 1.2, `life -= 1.0f` -> 1.2, rush animation steps 3 -> 3.6, bounce / mash rates 2 -> 2.4. Left (visual,
  restructured): EftBlastObj_InitModel, EftDisc_Init, EftClashSpark_Term, EftPtcl_Spawn, EftPart10_Update,
  DemoCam_SetAnim, the hair / cloth chains (BObjChain*). A float pass must not take integer literals (`|= 1`): three such
  edits were reverted. Online test: 70 s, 0 differences.
