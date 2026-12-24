-- Modern HUD: drawn over the picture in place of the game's gauges, faces, timer and combo counter.
-- Each side has, from its corner toward the middle of the screen:
--   - the fighter: its character-select portrait, cut softly round the head and shoulders, facing the middle;
--   - one pip per reserve health bar, each in its bar's colour;
--   - the health bar along a gentle curve, thinning toward its end like a brush stroke: the bar being spent over the
--     next bar's colour, the damage just taken in red, running down after a moment;
--   - one ki cell per bar, the ki just spent in red the same way; then the max power gauge: blue spreading over the full cells while it charges, and
--     the powered-up mode's time running down in them;
--   - the blast stock count, in a blade that lights up as the next stock fills;
--   - under them, a chip per status the fighter has raised or lowered;
--   - a plate with the combo it is landing: the hit count, the damage counting up, and the event messages.
-- The timer is drawn too. Announcements, technique names and the rest stay the game's.
-- (The BT4decomp port's "HUD Style: Modern", written as a script mod: docs/port/mods.md.)

local sin, cos, sqrt, floor, ceil, min, max, pi, abs = math.sin, math.cos, math.sqrt, math.floor, math.ceil, math.min, math.max, math.pi, math.abs
local function clamp01(v) return v < 0 and 0 or v > 1 and 1 or v end

-- ------------------------------------------------------------------------------------------------- the layout
-- In units of the picture's height / 940 (the mock-up the layout was agreed on); x from the side's own edge of the
-- picture toward the middle, y down.
local kBarX0, kBarX1 = 206, 606
local kPipX, kPipStep, kPipW = 214, 22, 17
local kKiX, kKiStep, kKiW = 196, 70, 67
local kFaceX, kFaceY, kArtW = 100, 92, 236

-- each health bar's colour by how many are left counting the one being spent (1 = the last), as the game's own HUD
-- has them (src/battle/hud_a_d.c HudGauge_UpdateHp: the last bar orange, the one before it yellow, 3 to 7 green, 8 and
-- more blue; the values measured on its pictures): dark (the middle), light (the top)
local kBarOrange = { { 191, 114, 26 }, { 253, 219, 153 } }
local kBarYellow = { { 187, 191, 25 }, { 236, 253, 153 } }
local kBarGreen = { { 26, 191, 31 }, { 153, 253, 169 } }
local kBarBlue = { { 25, 104, 191 }, { 153, 185, 253 } }
local function barColour(left)
    if left <= 1 then return kBarOrange elseif left == 2 then return kBarYellow elseif left <= 7 then return kBarGreen end
    return kBarBlue
end
local kBar = setmetatable({}, { __index = function(_, n) return barColour(n) end })
local OUTLINE = { 0, 0, 0, 0.9 }    -- every part's outline
local LOST = { 228, 28, 28, 0.95 }  -- health and ki just lost, before it runs down
local kMp = { { 130, 210, 255 }, { 40, 110, 255 } } -- the max power gauge: blue, told apart from the ki at a glance
local kKi = { [false] = { { 255, 222, 84 }, { 240, 168, 10 } }, [true] = { { 255, 170, 60 }, { 255, 96, 30 } } }
local kStatColour = { { 232, 70, 52 }, { 70, 200, 255 }, { 120, 150, 255 }, { 255, 210, 60 } }
local kStatName = { "attack", "speed", "defence", "ki" }
local kStatShort = { "ATK", "SPD", "DEF", "KI" }
local kMsgLabel = { [0] = "combo-counter/0/0", "combo-max-power/0/0", "combo-lock-on/0/0", "combo-first-attack/0/0", "combo-boost/0/0" }
local kMsgEnglish = { [0] = "Counter!", "MAX POWER!", "Lock on", "First Attack!", "BOOST!" }
local kMsgColour = { [0] = { 255, 120, 30 }, { 40, 160, 255 }, { 255, 170, 30 }, { 235, 70, 40 }, { 255, 140, 20 } }

-- the stroke every row follows: a gentle curve falling toward the middle of the screen
local function curve(x) return 20 + 0.000105 * (x - 150) * (x - 150) end

-- ------------------------------------------------------------------------------------------------- colours
local alphaAll = 1 -- the whole HUD's (fading in and out), times the setting

local function rgba(r, g, b, a)
    local A = floor(255 * a * alphaAll + 0.5)
    A = A < 0 and 0 or A > 255 and 255 or A
    return (floor(r) << 24) | (floor(g) << 16) | (floor(b) << 8) | A
end
local function col(c, k, a)
    return rgba(min(255, c[1] * k), min(255, c[2] * k), min(255, c[3] * k), a)
end
local function mix(a, b, t)
    local r = 0
    for s = 0, 24, 8 do
        local x, y = (a >> s) & 255, (b >> s) & 255
        r = r | ((floor(x + (y - x) * t + 0.5) & 255) << s)
    end
    return r
end

-- ------------------------------------------------------------------------------------------------- a side's view
-- X / Y: units -> HUD coordinates, mirrored on the right side
local U, W = 1, 640
local OFFX, OFFY = 0, 0 -- (the part being drawn moved by the player: HUD units, set per part from its pos_ settings)
local function view(right, dx, dy)
    dx, dy = (dx or 0) + OFFX, (dy or 0) + OFFY
    return {
        right = right,
        X = right and function(x) return W - x * U + dx end or function(x) return x * U + dx end,
        Y = function(y) return y * U + dy end,
    }
end

-- A strip along the curve from x0 to x1: its top `off` under the curve, th0 thick at x0 and th1 at x1, the top edge
-- running cutL / cutR further than the bottom at the ends (their slant). Colours: c0 -> c1 across (along x from gx0
-- to gx1) when `across`, else top c0, bottom c1. Returns the top and bottom points (for an outline).
local function strip(hud, v, x0, x1, off, th0, th1, cutL, cutR, c0, c1, across, gx0, gx1)
    local n = ceil((x1 - x0) / 10)
    n = n < 1 and 1 or n > 95 and 95 or n
    local top, bot, ct, cb = {}, {}, {}, {}
    for i = 0, n do
        local t = i / n
        local xb = x0 + (x1 - x0) * t
        local xt = x0 + cutL + (x1 + cutR - x0 - cutL) * t
        local th = th0 + (th1 - th0) * t
        top[#top + 1] = { v.X(xt), v.Y(curve(xt) + off) }
        bot[#bot + 1] = { v.X(xb), v.Y(curve(xb) + off + th) }
        if across then
            local g = gx1 > gx0 and clamp01((xb - gx0) / (gx1 - gx0)) or 0
            ct[#ct + 1] = mix(c0, c1, g)
            cb[#cb + 1] = ct[#ct]
        else
            ct[#ct + 1], cb[#cb + 1] = c0, c1
        end
    end
    hud.band(top, bot, ct, cb)
    return top, bot
end

local function outline(hud, top, bot, c, th)
    local pts = {}
    for i = 1, #top do pts[#pts + 1] = top[i] end
    for i = #bot, 1, -1 do pts[#pts + 1] = bot[i] end
    hud.path(pts, c, th, true)
end

-- a four-cornered plate (clockwise from top left) with a colour at each corner
local function plate(hud, a, b, c, d, ca, cb, cc, cd)
    hud.band({ a, b }, { d, c }, { ca, cb }, { cd, cc })
end

-- text leaning forward, outlined, its fill shaded top to bottom; x is where it starts on the side (it runs toward the
-- middle of the screen: right-aligned on the right side)
local function text_fx(hud, v, t, x, baseY, size, top, bot, line, lineK, follow)
    hud.text(follow and x * U or v.X(x), v.Y(baseY), t, top, size, v.right and "right" or "left", {
        bottom = bot, outline = line, outline_size = size * (lineK or 0.08), lean = 0.16, baseline = true,
        after = follow and not v.right, before = follow and v.right,
    })
end

local function number(hud, v, t, x, y, size)
    hud.text(v.X(x), v.Y(y), t, rgba(255, 255, 255, 1), size, "center", {
        bottom = rgba(169, 226, 255, 1), outline = rgba(4, 10, 28, 0.95), outline_size = size * 0.06, lean = 0.16, baseline = true,
    })
end

-- ------------------------------------------------------------------------------------------------- animation
local anim = { {}, {} }
local enterAt, leaveAt, wasOn, last = 0, -10, false, nil
local lastTime, lastLife

local function blade(hud, v, t, colours)
    local cx, cy, r, a0, a1 = 60, 236, 64, -pi / 2 - 0.25, 0.15
    local n = 36
    local top, bot = {}, {}
    for i = 0, n do
        local k = i / n * t
        local a = a0 + (a1 - a0) * k
        local w = 1.2 + 8 * sin(pi * min(1, k * 1.1))
        top[#top + 1] = { v.X(cx + cos(a) * r), v.Y(cy + sin(a) * r) }
        bot[#bot + 1] = { v.X(cx + cos(a) * (r - w)), v.Y(cy + sin(a) * (r - w)) }
    end
    local cs = {}
    for i = 0, n do cs[#cs + 1] = colours(i / n * t) end
    hud.band(top, bot, cs, cs)
    return top, bot
end

local function draw_stats(hud, v, f, an, dt)
    an.stat = an.stat or { 0, 0, 0, 0 }
    local n = 0
    for k = 1, 4 do
        local st = f.status and f.status[kStatName[k]] or 0
        local on = st ~= 0
        an.stat[k] = an.stat[k] + ((on and 1 or 0) - an.stat[k]) * clamp01(dt * 10)
        if an.stat[k] >= 0.02 then
            an.up = an.up or {}
            if on then an.up[k] = st > 0 end -- (while it fades out: the way it was)
            local up = an.up[k]
            local a = an.stat[k]
            local x, sz = 204 + n * 40, 30
            local y = curve(x + 15) + 64
            n = n + 1
            local keep = alphaAll
            alphaAll = alphaAll * a
            local c = kStatColour[k]
            local p0, p1, p2, p3 = { v.X(x + 6), v.Y(y) }, { v.X(x + sz + 6), v.Y(y) }, { v.X(x + sz), v.Y(y + sz) }, { v.X(x), v.Y(y + sz) }
            local back = rgba(6, 14, 34, 0.8)
            plate(hud, p0, p1, p2, p3, back, back, back, back)
            hud.path({ p0, p1, p2, p3 }, col(c, 1, up and 0.9 or 0.45), 1.4 * U, true)
            local ts = 20 * U -- (the game's icons are its own pictures: a short word stands in for them)
            hud.text(v.X(x + 3 + sz / 2), v.Y(y + sz / 2) - ts * 0.5, kStatShort[k],
                     up and rgba(255, 255, 255, 1) or rgba(150, 150, 160, 0.9), ts, "center",
                     { outline = rgba(4, 10, 28, 0.9), outline_size = 1.2 * U, fit = (sz - 6) * U })
            -- the arrow at the chip's corner: up green, down red
            local ax, ay, ar = v.X(x + sz + 2), v.Y(y + (up and 5 or sz - 5)), 6 * U
            local t0 = up and { ax, ay - ar } or { ax, ay + ar }
            local t1 = up and { ax + ar, ay + ar * 0.7 } or { ax + ar, ay - ar * 0.7 }
            local t2 = up and { ax - ar, ay + ar * 0.7 } or { ax - ar, ay - ar * 0.7 }
            hud.poly({ t0, t1, t2 }, up and rgba(92, 255, 122, 1) or rgba(255, 75, 58, 1))
            hud.path({ t0, t1, t2 }, rgba(4, 10, 28, 0.9), 1.5 * U, true)
            alphaAll = keep
        end
    end
end

local function shown_damage(an, now)
    local t = an.dmgFor and an.dmgFor > 0 and clamp01((now - an.dmgAt) / an.dmgFor) or 1
    return (an.dmgFrom or 0) + ((an.dmgTo or 0) - (an.dmgFrom or 0)) * t
end

local function draw_combo(hud, v, f, an, now)
    if f.hit_seq ~= an.hitSeq then
        an.hitSeq = f.hit_seq
        if f.hud_hits >= 2 then
            if not an.comboOn then an.comboAt = now end
            an.comboOn, an.hits, an.popAt = true, f.hud_hits, now
        elseif an.comboOn then
            an.comboOn, an.comboOutAt = false, now
        end
    end
    if f.hud_damage >= 0 and f.hud_damage ~= an.dmgTo then
        local shown = shown_damage(an, now)
        an.dmgFrom = (an.comboOn and f.hud_damage > (an.dmgTo or 0)) and shown or 0 -- (as the game: a new combo counts from 0)
        an.dmgTo, an.dmgAt = f.hud_damage, now
        local diff = an.dmgTo - an.dmgFrom
        an.dmgFor = diff > 6000 and min(1.5, diff / 9500) or 0.6
    end
    if f.message_seq ~= an.msgSeq then
        if an.msgSeq ~= nil then
            an.msg = (f.message >= 0 and f.message < 5) and f.message or 0
            an.msgAt = now
        end
        an.msgSeq = f.message_seq
    end
    local inK = an.comboOn and clamp01((now - (an.comboAt or now)) / 0.15) or 1 - clamp01((now - (an.comboOutAt or -10)) / 0.25)
    local msgT = now - (an.msgAt or -10)
    local msgOn = an.msgAt ~= nil and msgT < 1.4
    if inK <= 0 and not msgOn then return end
    local x0, y0 = 214, 188
    local keep = alphaAll
    if inK > 0 and bt3.setting("combo_side") then
        -- at the side of the screen of the one landing it, half way down: the count, big and leaning, "Hits" beside it,
        -- a streak of light coming in from the screen's edge under them, and the damage below; it slides in from that edge
        alphaAll = keep * inK
        local wBlock = 190 * U
        local ay = hud.h * 0.47
        local slide = (1 - inK) * 40 * U * (v.right and 1 or -1)
        local x = (v.right and W - 56 * U - wBlock or 56 * U) + slide
        local pop = 1 + 0.25 * (1 - clamp01((now - (an.popAt or 0)) / 0.16))
        local n = tostring(min(999, an.hits or 0))
        local size = 84 * U * pop
        -- the streak first (under the text): bright toward the text, fading to the screen's edge and past the words
        local sy = ay + 9 * U
        local e0, e1 = v.right and W or 0, v.right and x - 30 * U or x + wBlock + 40 * U
        local mid = v.right and x + wBlock * 0.5 or x + wBlock * 0.45
        local function sp(px, dy) return { px - (v.right and -3 or 3) * U * dy, sy + dy * U } end
        hud.band({ sp(e0, 0), sp(mid, 0), sp(e1, 0) }, { sp(e0, 3.5), sp(mid, 3.5), sp(e1, 3.5) },
                 { rgba(170, 120, 255, 0.35), rgba(240, 248, 255, 0.95), rgba(150, 200, 255, 0) })
        hud.glow(mid, sy + 1.5 * U, 80 * U, rgba(150, 140, 255, 0.35), rgba(120, 150, 255, 0.1))
        hud.text(x, ay, n, rgba(255, 250, 220, 1), size, "left", {
            bottom = rgba(255, 176, 40, 1), outline = rgba(40, 16, 2, 0.95), outline_size = size * 0.07, lean = 0.2,
            baseline = true, shadow = rgba(0, 0, 0, 0.45), shadow_x = 2 * U, shadow_y = 3 * U,
        })
        local word = bt3.locale() == "es" and "Golpes" or (bt3.label("combo-hits/0/0") or "Hits")
        hud.text(8 * U, ay - 6 * U, word, rgba(255, 255, 255, 1), 26 * U, "left", {
            bottom = rgba(255, 214, 150, 1), outline = rgba(30, 10, 2, 0.9), outline_size = 1.4 * U, lean = 0.2,
            baseline = true, after = true,
        })
        if (an.dmgTo or 0) > 0 then
            local dmg = min(99999, floor(shown_damage(an, now) + 0.5))
            hud.text(x + 40 * U, ay + 62 * U, tostring(dmg), rgba(255, 255, 255, 1), 56 * U, "left", {
                bottom = rgba(196, 226, 255, 1), outline = rgba(4, 10, 28, 0.95), outline_size = 3 * U, lean = 0.2,
                baseline = true, shadow = rgba(0, 0, 0, 0.4), shadow_x = 2 * U, shadow_y = 3 * U,
            })
        end
        x0, y0 = 40, ay / U + 18 -- (the event banner below it, on the same side)
        inK = 0 -- (the plate below is not drawn)
    end
    if inK > 0 then
        alphaAll = keep * inK
        local slide = (1 - inK) * -40 -- (slides in from its edge, and out back to it)
        local d0, d1 = rgba(5, 12, 32, 0.7), rgba(5, 12, 32, 0)
        plate(hud, { v.X(x0 + 14 + slide), v.Y(y0) }, { v.X(x0 + 236 + slide), v.Y(y0) }, { v.X(x0 + 222 + slide), v.Y(y0 + 86) },
              { v.X(x0 + slide), v.Y(y0 + 86) }, d0, d1, d1, d0)
        local cy = rgba(150, 235, 255, 0.95)
        plate(hud, { v.X(x0 + 14 + slide), v.Y(y0) }, { v.X(x0 + 20 + slide), v.Y(y0) }, { v.X(x0 + 6 + slide), v.Y(y0 + 86) },
              { v.X(x0 + slide), v.Y(y0 + 86) }, cy, cy, cy, cy)
        local pop = 1 + 0.22 * (1 - clamp01((now - (an.popAt or 0)) / 0.18))
        text_fx(hud, v, tostring(min(999, an.hits or 0)), x0 + 26 + slide, y0 + 54, 62 * U * pop, rgba(255, 246, 200, 1),
                rgba(255, 178, 30, 1), rgba(40, 14, 4, 0.95), 0.07)
        local word = (bt3.label("combo-hits/0/0") or "HITS"):upper()
        text_fx(hud, v, word, 8, y0 + 52, 22 * U, rgba(255, 255, 255, 1), rgba(255, 210, 122, 1), rgba(40, 14, 4, 0.95), nil, true)
        if (an.dmgTo or 0) > 0 then
            local dmg = min(99999, floor(shown_damage(an, now) + 0.5))
            local loc = bt3.locale()
            local dot = loc == "es" or loc == "pt"
            local t = dmg >= 1000 and string.format("%d%s%03d", dmg // 1000, dot and "." or ",", dmg % 1000) or tostring(dmg)
            text_fx(hud, v, t, x0 + 30 + slide, y0 + 80, 24 * U, rgba(255, 255, 255, 1), rgba(169, 226, 255, 1), rgba(4, 10, 28, 0.95))
            text_fx(hud, v, dot and "DAÑO" or "DAMAGE", 8, y0 + 79, 15 * U, rgba(207, 232, 255, 1), rgba(143, 184, 232, 1),
                    rgba(4, 10, 28, 0.95), nil, true)
        end
    end
    if msgOn then -- the event banner: in 0.1 s, held 1.2 s, out 0.1 s (as the game's)
        local a = msgT < 0.1 and msgT / 0.1 or msgT > 1.3 and (1.4 - msgT) / 0.1 or 1
        alphaAll = keep * clamp01(a)
        local slide = (1 - clamp01(msgT / 0.1)) * -30
        local by, bw = y0 + 98, 250
        local c = kMsgColour[an.msg or 0]
        plate(hud, { v.X(x0 + 10 + slide), v.Y(by) }, { v.X(x0 + bw + slide), v.Y(by) }, { v.X(x0 + bw - 10 + slide), v.Y(by + 34) },
              { v.X(x0 + slide), v.Y(by + 34) }, col(c, 1, 0.95), col(c, 1, 0), col(c, 1, 0), col(c, 1, 0.95))
        local msg = bt3.label(kMsgLabel[an.msg or 0]) or kMsgEnglish[an.msg or 0]
        text_fx(hud, v, msg, x0 + 18 + slide, by + 26, 25 * U, rgba(255, 255, 255, 1), rgba(255, 241, 200, 1), rgba(30, 8, 4, 0.9))
    end
    alphaAll = keep
end

local function draw_timer(hud, timer, now)
    if not timer then return end
    local cx, w, h, sl, top = W / 2, 132 * U, 62 * U, 14 * U, 6 * U
    local a, b, c, d = { cx - w / 2, top }, { cx + w / 2, top }, { cx + w / 2 - sl, top + h }, { cx - w / 2 + sl, top + h }
    local function dn(p) return { p[1], p[2] + 4 * U } end
    local sh = rgba(0, 0, 0, 0.35)
    plate(hud, dn(a), dn(b), dn(c), dn(d), sh, sh, sh, sh)
    plate(hud, a, b, c, d, rgba(30, 60, 118, 0.95), rgba(30, 60, 118, 0.95), rgba(7, 16, 38, 0.95), rgba(7, 16, 38, 0.95))
    hud.path({ a, b, c, d }, rgba(140, 190, 255, 0.7), 1.4 * U, true)
    hud.line(cx - w / 2 + sl + 6 * U, top + h + 5 * U, cx + w / 2 - sl - 6 * U, top + h + 5 * U, rgba(150, 235, 255, 0.9), 2.5 * U)
    if timer.clock and timer.value < 0 then -- no limit: a lemniscate, leaning as the numbers do
        local pts, r = {}, 34 * U
        for i = 0, 63 do
            local t = 2 * pi * i / 64
            local dd = 1 + sin(t) * sin(t)
            local x, y = r * cos(t) / dd, r * sin(t) * cos(t) / dd * 1.25
            pts[#pts + 1] = { cx + x - 0.16 * y, top + h * 0.5 + y }
        end
        hud.path(pts, rgba(4, 10, 28, 0.95), 12 * U, true)
        hud.path(pts, rgba(225, 245, 255, 1), 5 * U, true)
        return
    end
    local t = timer.value > 999 and 999 or timer.value < 0 and 0 or timer.value
    local low = timer.clock and t < 10
    local pulse = low and 0.75 + 0.25 * sin(now * 9) or 1
    hud.text(cx, 56 * U, tostring(t), low and rgba(255, 210, 200, pulse) or rgba(255, 255, 255, 1), 52 * U, "center", {
        bottom = low and rgba(255, 90, 60, pulse) or rgba(169, 226, 255, 1), outline = rgba(4, 10, 28, 0.95),
        outline_size = 52 * U * 0.08, lean = 0.16, baseline = true,
    })
end

-- ------------------------------------------------------------------------------------------------- lightning
-- a repeatable random number from a seed: 0..1 and the next seed
local function rnd(seed)
    seed = (seed * 1103515245 + 12345) & 0x7fffffff
    return seed / 0x7fffffff, seed
end

-- a jagged bolt from (x0, y0) to (x1, y1) in HUD coordinates: `segs` pieces, each bend up to `amp` across; a soft wide
-- line under a thin bright one
local function bolt(hud, x0, y0, x1, y1, segs, amp, core, halo, th, seed)
    local dx, dy = x1 - x0, y1 - y0
    local len = sqrt(dx * dx + dy * dy)
    if len < 0.5 then return end
    local nx, ny = -dy / len, dx / len
    local pts, r, u = { { x0, y0 } }, seed
    for i = 1, segs - 1 do
        u, r = rnd(r)
        local t, o = i / segs, (u * 2 - 1) * amp
        pts[#pts + 1] = { x0 + dx * t + nx * o, y0 + dy * t + ny * o }
    end
    pts[#pts + 1] = { x1, y1 }
    hud.path(pts, halo, th * 3.2)
    hud.path(pts, core, th)
end

-- a point of the ki row: x along it (units), o down from the cell's top (0..12)
local function kipt(w, x, o)
    return w.X(x + 6 * (1 - o / 12)), w.Y(curve(x) + 44 + o)
end

-- (v38) the video's lightning: thin bolts, a white core in a soft light, that take a new shape 30 times a second and
-- flow from one shape into the next (each point eased between the two), and are not always there. A bolt from
-- (x0, y0) to (x1, y1) in HUD units: `n` bends, each up to `amp` across, seeded by `key`; `p` how often it shows (0..1).
local function flow_bolt(hud, x0, y0, x1, y1, n, amp, key, now, p, core, halo, thick)
    local s = now * 30
    local s0 = floor(s)
    local fr = s - s0
    fr = fr * fr * (3 - 2 * fr)
    local on0 = rnd(key * 977 + s0 * 7919) < p
    local on1 = rnd(key * 977 + (s0 + 1) * 7919) < p
    local a = (on0 and 1 or 0) * (1 - fr) + (on1 and 1 or 0) * fr -- (it fades in and out with the shapes)
    if a <= 0.02 then return end
    local dx, dy = x1 - x0, y1 - y0
    local len = sqrt(dx * dx + dy * dy)
    if len < 0.5 then return end
    local nx, ny = -dy / len, dx / len
    local pts = { { x0, y0 } }
    for i = 1, n - 1 do
        local u0 = rnd(key * 131 + s0 * 104729 + i * 15485863)
        local u1 = rnd(key * 131 + (s0 + 1) * 104729 + i * 15485863)
        local v0 = rnd(key * 37 + s0 * 7907 + i * 611953)
        local v1 = rnd(key * 37 + (s0 + 1) * 7907 + i * 611953)
        local o = ((u0 * 2 - 1) * (1 - fr) + (u1 * 2 - 1) * fr) * amp
        local tt = (i + ((v0 - 0.5) * (1 - fr) + (v1 - 0.5) * fr) * 0.6) / n -- (the bends not evenly spaced)
        pts[#pts + 1] = { x0 + dx * tt + nx * o, y0 + dy * tt + ny * o }
    end
    pts[#pts + 1] = { x1, y1 }
    hud.path(pts, mix(halo & 0xFFFFFF00, halo, a), (thick or 1) * 4.5 * U)
    hud.path(pts, mix(core & 0xFFFFFF00, core, a), (thick or 1) * 1.2 * U)
end

-- max power charging (v38, as the video): the row's cells go dark and a beam crosses it: a thin white line in a cyan
-- light from just before the row's start to a bright ball at the front, which moves on as the gauge fills; a bolt
-- zigzags along it, a little burst crackles at its start and now and then one leaps back over the portrait; dark
-- blue plasma along the row behind the front, and small cyan sparks round the beam
local function charge_fx(hud, w, now, mpCells, kiBars)
    local total = kiBars * kKiStep - (kKiStep - kKiW)
    local front = kKiX + 2.5 + clamp01(mpCells / kiBars) * (total - 5)
    local sx, sy = kipt(w, kKiX - 30, 6)
    local fx, fy = kipt(w, front, 6)
    for k = 1, 9 do -- (the plasma)
        local h = rnd(k * 613)
        local x = kKiX + (front - kKiX) * ((h + now * 0.12 * (0.5 + h)) % 1)
        local px, py = kipt(w, x, 6 + (rnd(k * 97) - 0.5) * 10)
        hud.glow(px, py, (14 + 12 * h) * U, rgba(40, 110, 230, 0.55), rgba(20, 60, 160, 0.22))
    end
    hud.glow((sx + fx) / 2, (sy + fy) / 2, abs(fx - sx) * 0.55, rgba(90, 190, 255, 0.3), rgba(60, 150, 255, 0.12))
    local core, halo = rgba(255, 255, 255, 1), rgba(80, 200, 255, 0.6)
    flow_bolt(hud, sx, sy, fx, fy, 7, 1.6 * U, 1, now, 1, core, halo, 1.5)       -- (the beam: nearly straight, always)
    flow_bolt(hud, sx, sy, fx, fy, 3 + floor(rnd(floor(now * 30)) * 2), 18 * U, 2, now, 0.8, core, halo, 1.2) -- (the zigzag)
    for k = 1, 3 do -- (the burst at its start)
        local a0 = rnd(k * 53 + floor(now * 30) * 17) * 6.28
        flow_bolt(hud, sx, sy, sx + cos(a0) * 16 * U, sy + sin(a0) * 12 * U, 3, 4 * U, 10 + k, now, 0.7, core, halo)
    end
    flow_bolt(hud, sx, sy, sx + w.X(0) - w.X(40), sy - 6 * U, 4, 6 * U, 20, now, 0.3, rgba(255, 235, 255, 0.9), rgba(190, 120, 255, 0.45))
    hud.glow(fx, fy, 26 * U, rgba(255, 255, 255, 1), rgba(70, 200, 255, 0.55))
    hud.disc(fx, fy, 4 * U, rgba(255, 255, 255, 1))
    for k = 1, 8 do -- (small sparks)
        local a = rnd(k * 977 + floor(now * 4) * 31)
        local c = (now * 2.5 + a) % 1
        local px, py = kipt(w, kKiX + (front - kKiX) * a, 6 + (rnd(k * 71) - 0.5) * 24 * c)
        hud.disc(px, py, (1.5 - c) * U, rgba(190, 240, 255, 0.85 * (1 - c)))
    end
end
-- the guard broken through: for a moment the ki row is shaken and lit red, the cells holding ki smoulder (red embers,
-- dark cracks, sparks rising) and the empty ones go grey; `t` is the time since the break, `ki` the cells' fill (0..n)
local GB_TIME = 2.5
local function guard_break_fx(hud, w, now, t, ki, kiBars)
    local k = 1 - clamp01((t - GB_TIME + 0.7) / 0.7)
    if k <= 0 then return end
    local keep = alphaAll
    alphaAll = keep * k
    local flick = 0.75 + 0.25 * sin(now * 23)
    local slot = floor(now * 18)
    for i = 0, kiBars - 1 do
        local x = kKiX + i * kKiStep
        local fill = clamp01(ki - i)
        -- the cell's colour drained: grey over all of it
        strip(hud, w, x + 2.5, x + kKiW - 2.5, 46.5, 7, 7, 5, 5, rgba(120, 118, 128, 0.85), rgba(70, 68, 78, 0.85))
        if fill > 0.01 then
            local xe = x + 2.5 + (kKiW - 5) * fill
            strip(hud, w, x + 2.5, xe, 46.5, 7, 7, 5, 5, rgba(255, 120, 40, flick), rgba(190, 20, 10, flick))
            local cx, cy = kipt(w, (x + xe) / 2, 6)
            hud.glow(cx, cy, 30 * U, rgba(255, 70, 30, 0.55 * flick), rgba(200, 20, 10, 0.2 * flick))
            -- cracks: dark jagged lines across the burning part
            local r = i * 97 + 13
            for c = 1, 2 do
                local a, b
                a, r = rnd(r)
                b, r = rnd(r)
                local x0, y0 = kipt(w, x + 4 + (xe - x - 8) * a, 1)
                local x1, y1 = kipt(w, x + 4 + (xe - x - 8) * b, 11)
                bolt(hud, x0, y0, x1, y1, 4, 2 * U, rgba(40, 6, 2, 0.9), rgba(255, 90, 30, 0.25), 1 * U, r)
            end
            -- sparks rising off it
            for s = 1, 3 do
                local a, b
                a = rnd(slot * 17 + i * 131 + s * 7)
                b = rnd(i * 53 + s * 911)
                local c = (now * 1.6 + b) % 1
                local px, py = kipt(w, x + 4 + (xe - x - 8) * a, 0)
                hud.disc(px + (b - 0.5) * 8 * U * c, py - 22 * U * c, (1.8 - c * 1.2) * U, rgba(255, 170, 60, 0.9 * (1 - c)))
            end
        end
    end
    if t < 0.18 then -- the moment it breaks: a red flash over the row
        local a = 1 - t / 0.18
        for i = 0, kiBars - 1 do
            local cx, cy = kipt(w, kKiX + i * kKiStep + kKiW / 2, 6)
            hud.glow(cx, cy, 50 * U, rgba(255, 220, 200, 0.8 * a), rgba(255, 40, 20, 0.4 * a))
        end
    end
    alphaAll = keep
end

-- max power on (v38, as the video). Behind the bars: a large soft purple light behind the health bar and the ki
-- together, a purple light round each ki cell, and dark purple smoke flowing out from under the ki row.
local function power_back(hud, w, now, kiBars)
    local xa, xb = kKiX - 4, kKiX + (kiBars - 1) * kKiStep + kKiW + 4
    local pulse = 0.85 + 0.15 * sin(now * 5)
    local mx, my = w.X((kBarX0 + kBarX1) / 2), w.Y(curve((kBarX0 + kBarX1) / 2) + 36)
    hud.glow(mx, my, 300 * U, rgba(190, 60, 255, 0.34 * pulse), rgba(140, 30, 230, 0.14 * pulse))
    for i = 0, kiBars - 1 do
        local cx, cy = kipt(w, kKiX + i * kKiStep + kKiW / 2, 6)
        hud.glow(cx, cy, 60 * U, rgba(255, 70, 255, 0.85 * pulse), rgba(190, 40, 245, 0.38 * pulse))
    end
    for k = 1, 16 do -- (the smoke: puffs leaving the row's foot, drifting down and out, fading)
        local h0 = rnd(k * 7919)
        local q = (now * (0.35 + 0.2 * h0) + h0) % 1
        local sx = xa + (xb - xa) * ((k * 0.137 + h0 * 0.5) % 1)
        local px, py = kipt(w, sx - q * 30, 14 + q * 26)
        hud.glow(px, py, (12 + 22 * q) * U, rgba(220, 70, 255, 0.75 * (1 - q)), rgba(140, 30, 200, 0.3 * (1 - q)))
    end
end

-- In front: a purple neon edge round the health bar and the ki row; a few long bolts with sharp bends, white in a
-- wide pink light, running along the bars, some leaping from the ki up to the health bar (new shapes 15 times a
-- second); a white four-pointed flare at the front of the gold still left; white points twinkling in the spent cells.
local function power_fx(hud, w, now, kiBars, mpCells)
    local slot = floor(now * 15)
    local xa, xb = kKiX - 4, kKiX + (kiBars - 1) * kKiStep + kKiW + 4
    local pulse = 0.85 + 0.15 * sin(now * 5)
    do
        local top, bot = {}, {}
        for i = 0, 30 do
            local x = kBarX0 - 3 + (kBarX1 - kBarX0 + 6) * i / 30
            top[#top + 1] = { w.X(x + 10), w.Y(curve(x + 10) + 14) }
            bot[#bot + 1] = { w.X(x), w.Y(curve(x) + 15 + 22 - 6 * i / 30) }
        end
        hud.path(top, rgba(240, 130, 255, 0.9 * pulse), 2.4 * U)
        hud.path(bot, rgba(240, 130, 255, 0.75 * pulse), 2.2 * U)
        top, bot = {}, {}
        for i = 0, 24 do
            local x = xa + (xb - xa) * i / 24
            local tx, ty = kipt(w, x, -2)
            local bx, by = kipt(w, x, 14)
            top[#top + 1], bot[#bot + 1] = { tx, ty }, { bx, by }
        end
        hud.path(top, rgba(255, 80, 255, 0.4 * pulse), 9 * U) -- (the neon's wide light, then its line)
        hud.path(bot, rgba(255, 80, 255, 0.4 * pulse), 9 * U)
        hud.path(top, rgba(250, 150, 255, 0.95 * pulse), 3 * U)
        hud.path(bot, rgba(250, 150, 255, 0.85 * pulse), 3 * U)
    end
    -- the bolts (v38, as the video): up to three, thin, flowing, each along part of the ki row and now and then gone;
    -- they stay on the ki row (never up to the health bar, at the player's word)
    local core, halo = rgba(255, 240, 255, 0.75), rgba(255, 110, 255, 0.35)
    for k = 1, 3 do
        local seg = floor(now * 1.6 + k * 0.37) -- (where each one runs moves on every 0.6 s or so)
        local a, b, c, d = rnd(k * 1013 + seg * 37), rnd(k * 389 + seg * 53), rnd(k * 71 + seg * 97), rnd(k * 211 + seg * 13)
        local s = xa + (xb - xa) * a * 0.8
        local e = min(xb, s + 60 + 140 * b)
        local x0, y0 = kipt(w, s, 1 + 10 * c)
        local x1, y1 = kipt(w, e, 1 + 10 * d)
        flow_bolt(hud, x0, y0, x1, y1, 4 + floor(b * 3), 5 * U, 100 + k, now, 0.35, core, halo, 0.85) -- (now and then, faint: as both videos)
    end    -- the flare at the gold's front
    if mpCells and mpCells > 0.02 then
        local i = min(floor(mpCells), kiBars - 1)
        local fx0 = kKiX + i * kKiStep + 2.5 + (kKiW - 5) * clamp01(mpCells - i)
        local px, py = kipt(w, fx0, 6)
        local s = (1 + 0.12 * sin(now * 6)) * U
        hud.glow(px, py, 24 * s, rgba(255, 255, 255, 0.8), rgba(255, 140, 255, 0.35))
        hud.poly({ { px - 22 * s, py }, { px, py - 2.6 * s }, { px + 22 * s, py }, { px, py + 2.6 * s } }, rgba(255, 255, 255, 1))
        hud.poly({ { px, py - 16 * s }, { px + 2.6 * s, py }, { px, py + 16 * s }, { px - 2.6 * s, py } }, rgba(255, 255, 255, 1))
        -- the spent cells: white points twinkling slowly
        for k = 1, 10 do
            local h = rnd(k * 389)
            local x = fx0 + (xb - fx0) * h
            local tw = 0.5 + 0.5 * sin(now * (2 + h * 2) + k)
            local qx, qy = kipt(w, x, 2 + 8 * rnd(k * 59))
            hud.disc(qx, qy, 1.4 * U, rgba(255, 230, 255, 0.8 * tw))
        end
    end
end
-- (v39) the knockout of each side (when its health reached 0): the other side's portrait lights up as the winner's
local koAt = {}
-- (v39) the health bar's frame breaking into pieces at the knockout: k of n pieces, kt seconds after
local function ko_shards(hud, w, kt, x0, x1, c)
    local n = 9
    local q = clamp01(kt / 1.3)
    local a = q < 0.6 and 1 or 1 - (q - 0.6) / 0.4
    for k = 0, n - 1 do
        local xa = x0 - 3 + (x1 - x0 + 6) * k / n
        local xb = x0 - 3 + (x1 - x0 + 6) * (k + 1) / n
        local h = rnd(k * 131 + 7)
        local vx = (h - 0.35) * 160 * (w.right and -1 or 1)
        local vy = -70 - 90 * rnd(k * 17 + 3)
        local dx, dy = vx * kt, vy * kt + 0.5 * 620 * kt * kt -- (thrown up a little, then falling)
        local ang = (h - 0.5) * 5 * kt
        local th = 22 - 6 * ((xa + xb) / 2 - x0) / (x1 - x0)
        local cx, cy = w.X((xa + xb) / 2 + dx), w.Y(curve((xa + xb) / 2) + 15 + th / 2 + dy)
        local ca, sa = cos(ang), sin(ang)
        local function p(x, y) -- (x, y in units round the piece's centre, before it turns)
            local px, py = x * U * (w.right and -1 or 1), y * U
            return { cx + px * ca - py * sa, cy + px * sa + py * ca }
        end
        local hw = (xb - xa) / 2 - 1.5
        local jag = (rnd(k * 53) - 0.5) * 8 -- (the break runs on a slant)
        local pts = { p(-hw + 4 + jag, -th / 2), p(hw + 4 - jag, -th / 2), p(hw - 4 + jag, th / 2), p(-hw - 4 - jag, th / 2) }
        hud.poly(pts, rgba(c[1], c[2], c[3], 0.9 * a))
        hud.path(pts, rgba(200, 225, 255, 0.9 * a), 1.6 * U, true)
        if kt < 0.35 then hud.glow(cx, cy, 22 * U, rgba(255, 255, 255, 0.5 * (1 - kt / 0.35)), rgba(255, 255, 255, 0)) end -- (each piece still hot as it flies)
    end
    if kt < 0.14 then -- (the crack: a white flash along the bar as it breaks)
        local b = 1 - kt / 0.14
        hud.glow(w.X((x0 + x1) / 2), w.Y(curve((x0 + x1) / 2) + 26), 260 * U, rgba(255, 255, 255, 0.45 * b), rgba(255, 255, 255, 0))
    end
end
local function draw_side(hud, side, right, f, an, now)
    local v = view(right)
    local hpMax = (f.hp_max or 0) > 0 and f.hp_max or 10000
    local hp = min(max(f.hp or 0, 0), hpMax)
    local bars = min(max((hpMax + 9999) // 10000, 1), 7)
    local left = hp > 0 and min((hp + 9999) // 10000, 7) or 0
    local dt = an.frameAt and (now - an.frameAt) or 0
    an.frameAt = now
    local key = (f.active << 16) | ((f.chara or 0) + 1)
    if key ~= an.key then
        -- (v39) the same member as another character: a transformation (a switch changes the member)
        local formed = an.key ~= nil and (an.key >> 16) == f.active and (an.key & 0xffff) ~= ((f.chara or 0) + 1)
        an.formAt = formed and now or nil
        an.cells, an.cellAt, an.koAt = nil, {}, nil
        koAt[side] = nil
        an.key, an.trail, an.lastHp, an.ki, an.blast = key, hp, hp, f.ki, f.blast
        an.kiTrail, an.lastKi = f.ki, f.ki
        an.mp = (f.max_power or 0) / 30000
    end
    if hp <= 0 and an.lastHp > 0 then an.koAt = now; koAt[side] = now end -- (v39: knocked out)
    if hp > 0 and an.koAt then an.koAt = nil; koAt[side] = nil end
    if hp < an.lastHp then an.hitAt, an.drainAt = now, nil end -- (each hit of a combo keeps the red standing while it goes on)
    an.lastHp = hp
    if hp < an.trail - 0.5 then
        if now - (an.hitAt or 0) > 0.45 then -- (v38, as the video: then it runs down to the health in half a second, easing)
            if not an.drainAt then an.drainAt, an.drainFrom = now, an.trail end
            local q = clamp01((now - an.drainAt) / 0.5)
            an.trail = an.drainFrom + (hp - an.drainFrom) * q * q * (3 - 2 * q)
        end
    else
        an.trail, an.drainAt = hp, nil
    end
    an.ki = an.ki + (f.ki - an.ki) * clamp01(dt * 14)
    do -- (v39) each ki cell that becomes full: a light and a ring for half a second (not in max power or its charge)
        local full = (f.powered_up or (f.max_power or 0) > 0) and -1 or floor(an.ki / 20000 + 0.002)
        an.cellAt = an.cellAt or {}
        if an.cells and an.cells >= 0 and full > an.cells then
            for i = an.cells, full - 1 do an.cellAt[i] = now end
        end
        an.cells = full
    end
    -- ki spent: as health, the part just lost stands in red, then runs down to the ki. It stands as long as ki keeps
    -- going: a charged attack spends it in steps, and a shorter hold ran it down between them, during the charge
    an.lastKi, an.kiTrail = an.lastKi or f.ki, an.kiTrail or f.ki -- (a state another style began)
    if f.ki < an.lastKi then an.kiAt = now end
    an.lastKi = f.ki
    if f.ki < an.kiTrail - 0.5 then
        if now - (an.kiAt or 0) > 0.9 then
            an.kiTrail = max(an.kiTrail - max(15000, (an.kiTrail - f.ki) * 3) * dt, f.ki)
        end
    else
        an.kiTrail = f.ki
    end
    an.blast = an.blast + (f.blast - an.blast) * clamp01(dt * 10)
    an.mp = an.mp + (clamp01((f.max_power or 0) / 30000) - an.mp) * clamp01(dt * 14)

    -- the corner's shade, so that the parts read over a bright sky
    hud.glow(v.X(80), v.Y(40), 620 * U, rgba(5, 12, 32, 0.55), rgba(5, 12, 32, 0.22))

    -- the fighter (unless the player turned the portraits off)
    if bt3.setting("portraits") then
        local wx0, wx1 = v.X(0), v.X(230)
        local opt = function(band, a)
            return { face = true, flip = right, tint = rgba(255, 255, 255, a), band = band,
                window = { x0 = min(wx0, wx1), y0 = v.Y(0), x1 = max(wx0, wx1), y1 = v.Y(210) },
                fade = { x = v.X(kFaceX + 8), y = v.Y(kFaceY - 10), r0 = 52 * U, r1 = 116 * U } }
        end
        -- (v38, as the video) each hit: the fighter turns pale grey and see-through for a moment (0.24 s), then back
        local fx, fy = v.X(kFaceX + 8), v.Y(kFaceY - 10)
        -- (v39) a transformation: a burst of gold light behind the new face, a ring going out, sparks rising; the face
        -- comes out of white light (0.6 s)
        local ft = now - (an.formAt or -10)
        if ft < 1.1 then
            local q = clamp01(ft / 1.1)
            hud.glow(fx, fy, (150 + 70 * q) * U, rgba(255, 214, 90, 0.75 * (1 - q)), rgba(255, 170, 40, 0))
            hud.circle(fx, fy, (40 + 190 * q) * U, rgba(255, 236, 160, 0.9 * (1 - q)), (3 - 2 * q) * U)
            for k = 0, 13 do
                local h = rnd(k * 97 + 11)
                local life = clamp01((ft - h * 0.3) / 0.8)
                if life > 0 and life < 1 then
                    local sx = fx + (h - 0.5) * 220 * U
                    local sy = fy + (90 - 200 * life) * U
                    hud.disc(sx, sy, (2.6 - 1.6 * life) * U, rgba(255, 240, 180, 1 - life))
                end
            end
        end
        -- (v39) the winner: when the other side is knocked out, a warm light grows behind this portrait and stays
        local other = koAt[side == 1 and 2 or 1]
        local wt = other and now - other or -1
        if wt >= 0 then
            local g = clamp01(wt / 0.35)
            hud.glow(fx, fy, 170 * U, rgba(255, 220, 120, 0.55 * g), rgba(255, 190, 60, 0))
        end
        local ht = now - (an.hitAt or -10)
        local ghost = ht < 0.24 and 1 or ht < 0.34 and 1 - (ht - 0.24) / 0.1 or 0
        if ghost < 1 then hud.portrait(side, v.X(kFaceX), v.Y(kFaceY), kArtW * U, 0, opt("colour", 1 - ghost)) end
        if ghost > 0 then
            hud.portrait(side, v.X(kFaceX), v.Y(kFaceY), kArtW * U, 0, opt("grey", 0.5 * ghost))
            hud.portrait(side, v.X(kFaceX), v.Y(kFaceY), kArtW * U, 0, opt("white", 0.22 * ghost))
        end
        if ft < 0.6 then -- (the new form out of the light)
            local q = ft / 0.6
            hud.portrait(side, v.X(kFaceX), v.Y(kFaceY), kArtW * U, 0, opt("white", (1 - q) * (1 - q)))
        end
        if wt >= 0 and wt < 0.7 then -- (the winner's face lit once, easing off)
            local q = wt / 0.7
            hud.portrait(side, v.X(kFaceX), v.Y(kFaceY), kArtW * U, 0, opt("white", 0.45 * (1 - q)))
        end
    end

    -- blast stock: the number under the fighter, the blade round it lit as the next stock fills
    local stock = an.blast / 100000
    local count, most = floor(stock + 0.001), (f.blast_max or 0) // 100000
    local part = (count >= most and most > 0) and 1 or stock - count
    local top, bot = blade(hud, v, 1, function() return rgba(6, 16, 40, 0.85) end)
    outline(hud, top, bot, rgba(OUTLINE[1], OUTLINE[2], OUTLINE[3], OUTLINE[4]), 1 * U)
    if part > 0.01 then
        blade(hud, v, part, function(t) return mix(rgba(70, 170, 255, 1), rgba(215, 250, 255, 1), t) end)
    end
    number(hud, v, tostring(min(max(count, 0), 99)), 58, 258, 66 * U)

    -- health shakes for a moment after a hit
    local shake = 0 -- (v38: the bar stands still when hit, as in the video; the spark and the burst tell the hit)
    local w = v
    if shake > 0 then
        w = view(right, cos(now * 70) * shake * U * 0.4 * (right and -1 or 1), sin(now * 90) * shake * U * 0.6)
    end

    -- the reserve bars: one pip per bar after the one being spent, each in its bar's colour
    for i = 0, bars - 2 do
        local x, n = kPipX + i * kPipStep, i + 1
        if n < left then
            local c = barColour(n) -- (that bar's own colour, the game's)
            local t, b = strip(hud, w, x, x + kPipW, 4, 8, 8, 4, 4, col(c[2], 1, 1), col(c[1], 1, 1))
            outline(hud, t, b, rgba(OUTLINE[1], OUTLINE[2], OUTLINE[3], OUTLINE[4]), 1 * U)
        else
            local t, b = strip(hud, w, x, x + kPipW, 4, 8, 8, 4, 4, rgba(8, 18, 40, 0.85), rgba(8, 18, 40, 0.85))
            outline(hud, t, b, rgba(OUTLINE[1], OUTLINE[2], OUTLINE[3], OUTLINE[4]), 1 * U)
        end
    end

    -- (v38, as the video) max power's purple comes in over 0.3 s and fades out over 0.4 s when the mode ends; its
    -- lights and smoke go behind the bars
    local mpNow = f.powered_up and true or false
    if an.mpWas == nil then an.mpWas = mpNow end -- (the fight's first frame: no change to show)
    if mpNow ~= an.mpWas then
        if mpNow then an.mpInAt = now else an.mpOutAt = now end
        an.mpWas = mpNow
    end
    local outT = now - (an.mpOutAt or -10)
    local mpA = mpNow and (an.mpInAt and clamp01((now - an.mpInAt) / 0.3) or 1) or (outT < 0.4 and 1 - outT / 0.4 or 0)
    local fxOn = bt3.setting("effects")
    if fxOn and mpA > 0 then
        local keep = alphaAll
        alphaAll = keep * mpA
        power_back(hud, w, now, (f.ki_max or 0) > 0 and min(max((f.ki_max + 19999) // 20000, 1), 8) or 5)
        alphaAll = keep
    end

    -- the health bar: the bar being spent over the next one's colour, the damage just taken in red
    local x0, x1 = kBarX0, kBarX1
    local len = x1 - x0
    local function thick(x) return 16 - 6 * (x - x0) / len end
    local kt = an.koAt and now - an.koAt - 0.1 or -1 -- (v39: the frame breaks 0.1 s after the last hit, its star seen)
    if kt < 0 then
        local t, b = strip(hud, w, x0 - 3, x1 + 3, 15, 22, 16, 10, 14, rgba(4, 10, 26, 0.9), rgba(4, 10, 26, 0.9))
        outline(hud, t, b, rgba(OUTLINE[1], OUTLINE[2], OUTLINE[3], OUTLINE[4]), 1.2 * U)
    elseif kt < 1.3 and bt3.setting("effects") then
        ko_shards(hud, w, kt, x0, x1, { 52, 70, 120 })
    end
    local barPart = left > 0 and clamp01((hp - (left - 1) * 10000) / 10000) or 0
    local cur, nxt = barColour(left), barColour(left - 1)
    if left > 1 then -- (the next bar under it: its colour darker, as the game shows it)
        strip(hud, w, x0, x1, 18, thick(x0), thick(x1), 8, 12, col(nxt[1], 0.55, 1), col(nxt[2], 0.62, 1), true, x0, x1)
    end
    local trailPart = left > 0 and clamp01((an.trail - (left - 1) * 10000) / 10000) or 0
    if trailPart > barPart + 0.002 then
        local xe = x0 + len * trailPart
        strip(hud, w, x0, xe, 18, thick(x0), thick(xe), 8, 8, rgba(LOST[1], LOST[2], LOST[3], LOST[4]),
              rgba(LOST[1], LOST[2], LOST[3], LOST[4]))
    end
    if barPart > 0.002 and left > 0 then
        local xe = x0 + len * barPart
        strip(hud, w, x0, xe, 18, thick(x0), thick(xe), 8, 8, col(cur[1], 1, 1), col(cur[2], 1, 1), true, x0, x1) -- (the bar's own colour)
        -- the shine along its top: its ends on the bar's own slanted ends (the bar's top runs 8 further than its
        -- bottom over its thickness, so a band s deep runs 8 * s / thickness further)
        local s0, s1 = 5, 4
        local c0, c1 = 8 * s0 / thick(x0), 8 * s1 / thick(xe)
        strip(hud, w, x0 + 8 - c0, xe + 8 - c1, 18, s0, s1, c0, c1, rgba(255, 255, 255, 0.35), rgba(255, 255, 255, 0.35))
    end

    -- (v38, as the video) each hit, at the health's end: a white four-pointed star (0.12 s), then a red burst, a thin
    -- ring and short strokes flying out (to 0.32 s)
    do
        local ht = now - (an.hitAt or -10)
        if ht < 0.32 and left > 0 then
            local xh = x0 + len * barPart
            local px, py = w.X(xh), w.Y(curve(xh) + 18 + thick(xh) * 0.5)
            if ht < 0.12 then
                local s = (ht < 0.04 and 0.6 + 0.55 * ht / 0.04 or 1.15 - 0.4 * (ht - 0.04) / 0.08) * U
                local a = ht < 0.08 and 1 or 1 - (ht - 0.08) / 0.04
                local r, c = 0.26, rgba(255, 255, 255, a) -- (the star leans a little)
                local function spike(len2, th)
                    local ca, sa = cos(r), sin(r)
                    local function p(x, y) return { px + (x * ca - y * sa) * s, py + (x * sa + y * ca) * s } end
                    hud.poly({ p(-len2, 0), p(0, -th), p(len2, 0), p(0, th) }, c)
                end
                hud.glow(px, py, 26 * s, rgba(255, 255, 255, 0.55 * a), rgba(255, 255, 255, 0))
                spike(34, 3.2)
                r = r + pi / 2
                spike(26, 3.2)
            end
            if ht > 0.08 then
                local q = clamp01((ht - 0.08) / 0.24)
                local a, rr = 1 - q, (8 + 20 * q) * U
                hud.circle(px, py, rr, rgba(255, 64, 44, 0.9 * a), 1.6 * U)
                for k = 0, 9 do
                    local ang = k * 0.628 + (an.hitAt % 1) * 6.28
                    local r0, r1 = rr * 0.8, rr * (1.25 + 0.25 * ((k * 7) % 3))
                    hud.line(px + cos(ang) * r0, py + sin(ang) * r0, px + cos(ang) * r1, py + sin(ang) * r1, rgba(255, 70, 50, a), 1.4 * U)
                end
                hud.glow(px, py, rr * 0.9, rgba(255, 60, 40, 0.35 * a), rgba(255, 60, 40, 0))
            end
        end
    end

    -- ki: one cell per bar, close together, along the same stroke. Then the max power gauge (max_power, 0..30000):
    -- charging on with full ki fills it, shown as blue spreading over the full cells; when it is full the
    -- powered-up mode begins and the same gauge is its time, running down in blue (the game's own HUD shows it in
    -- the ki bars too, 6000 a bar).
    local kiBars = (f.ki_max or 0) > 0 and (f.ki_max + 19999) // 20000 or 5
    kiBars = min(max(kiBars, 1), 8)
    local ki, mpCells = an.ki / 20000, an.mp * kiBars
    local mp = f.powered_up and true or false
    local pulse = mp and 0.94 + 0.06 * sin(now * 4) or 1
    local charge = (not mp and an.mp > 0.004) and 0.8 + 0.2 * sin(now * 14) or 1 -- (a quicker flicker while it fills)
    local m0, m1 = kMp[1], kMp[2]
    local k0, k1 = kKi[false][1], kKi[false][2]
    if mp then k0, k1 = { 255, 244, 140 }, { 255, 196, 24 } end -- (max power on: solid gold inside its purple aura, as the video)
    for i = 0, kiBars - 1 do
        local x = kKiX + i * kKiStep
        local fill = mp and clamp01(mpCells - i) or clamp01(ki - i)
        local g = mp and 0 or clamp01(mpCells - i) -- (the max power filling, over the ki)
        if not mp and an.mp > 0.004 and fxOn then fill, g = 0, 0 end -- (v38, as the video: while it charges the row is the beam's, its cells dark)
        local on = fill >= 0.999
        local tt, bb = strip(hud, w, x, x + kKiW, 44, 12, 12, 6, 6, rgba(6, 14, 34, 0.85), rgba(6, 14, 34, 0.85))
        outline(hud, tt, bb, rgba(OUTLINE[1], OUTLINE[2], OUTLINE[3], OUTLINE[4]), ((on or g > 0) and 2 or 1.2) * U)
        local lost = (mp or (an.mp > 0.004 and fxOn)) and 0 or clamp01(an.kiTrail / 20000 - i) -- (the ki just spent, under what is left; not while max power charges)
        if lost > fill + 0.01 then
            strip(hud, w, x + 2.5, x + 2.5 + (kKiW - 5) * lost, 46.5, 7, 7, 5, 5, rgba(LOST[1], LOST[2], LOST[3], LOST[4]),
                  rgba(LOST[1], LOST[2], LOST[3], LOST[4]))
        end
        if fill > 0.01 and mp then
            strip(hud, w, x + 2.5, x + 2.5 + (kKiW - 5) * fill, 46.5, 7, 7, 5, 5, col(k0, pulse, 1), col(k1, pulse, 1))
        elseif fill > 0.01 then -- (the video: a cell of ki is a yellow neon outline, dark inside, glowing)
            local t2, b2 = strip(hud, w, x + 2.5, x + 2.5 + (kKiW - 5) * fill, 46.5, 7, 7, 5, 5, rgba(46, 34, 4, 0.7), rgba(30, 22, 2, 0.7))
            outline(hud, t2, b2, rgba(255, 214, 40, 0.3), 5.5 * U)
            outline(hud, t2, b2, rgba(255, 238, 90, 1), 1.9 * U)
        end
        if g > 0.01 then
            strip(hud, w, x + 2.5, x + 2.5 + (kKiW - 5) * g, 46.5, 7, 7, 5, 5, col(m0, charge, 1), col(m1, charge, 1))
        end
        local ct = fxOn and an.cellAt and an.cellAt[i] and now - an.cellAt[i] or 1
        if ct < 0.5 and not mp then -- (v39: this cell just full)
            local q = ct / 0.5
            local e = (1 - q) * (1 - q)
            strip(hud, w, x + 2.5, x + kKiW - 2.5, 46.5, 7, 7, 5, 5, rgba(255, 255, 230, 0.85 * e), rgba(255, 245, 190, 0.85 * e))
            local cx, cy = kipt(w, x + kKiW / 2, 6)
            hud.glow(cx, cy, 34 * U, rgba(255, 236, 120, 0.7 * (1 - q)), rgba(255, 200, 40, 0))
            hud.circle(cx, cy, (6 + 30 * q) * U, rgba(255, 244, 190, 0.9 * (1 - q)), (2.2 - 1.4 * q) * U)
        end
    end
    if bt3.setting("effects") then
        if f.guard_break_seq ~= an.gbSeq then
            if an.gbSeq ~= nil then an.gbAt = now end
            an.gbSeq = f.guard_break_seq
        end
        local gbT = now - (an.gbAt or -100)
        if gbT < GB_TIME then
            local sh = gbT < 0.3 and (1 - gbT / 0.3) * 4 * U or 0 -- (shaken as it breaks)
            local wg = sh > 0 and view(right, cos(now * 80) * sh, sin(now * 97) * sh * 0.6) or w
            guard_break_fx(hud, wg, now, gbT, ki, kiBars)
        end
        if mpA > 0 then
            local keep = alphaAll
            alphaAll = keep * mpA
            power_fx(hud, w, now, kiBars, mp and mpCells or 0)
            alphaAll = keep
        elseif an.mp > 0.004 then
            charge_fx(hud, w, now, mpCells, kiBars)
        end
    end

    draw_stats(hud, v, f, an, dt)
end

-- (v38: the ACT and Élite health bars are gone, at the player's word; their switch bar too) the switch bar's side colours
local kTeam = { [false] = { 80, 170, 255 }, [true] = { 255, 96, 120 } }
-- the switch bar: the rest of the team (not the one fighting) under the health bar, in slanted frames, the one a
-- switch would bring in lit in the side's colour; a small health bar under each, and the team's together under them
local swAnim = { {}, {} } -- per side: the gauge as shown, when it became full
-- a gold frame's edge: its colour pulses, and a bright spot runs along its top and bottom (k: 0..1 along them)
local function gold_edge(hud, v, pts, now, phase, lit)
    local p = 0.5 + 0.5 * sin(now * 3.2 + phase)
    local g = lit and 1.0 or 0.78
    hud.path(pts, rgba(150 + 70 * p * g, 112 + 60 * p * g, 30, 0.95), 2.2 * U, true)
    local k = (now * 0.55 + phase * 0.13) % 1
    local function lerp(a, b, t) return { a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t } end
    for _, e in ipairs({ { pts[2], pts[3] }, { pts[4], pts[1] } }) do
        local t0, t1 = max(k - 0.18, 0), min(k + 0.18, 1)
        if t1 > t0 then
            hud.path({ lerp(e[1], e[2], t0), lerp(e[1], e[2], k), lerp(e[1], e[2], t1) }, rgba(255, 244, 190, 0.85 * g), 2.6 * U)
        end
    end
end
local function draw_switch_bar(hud, side, right, f, now)
    local others = {}
    for i = 1, f.count or 0 do
        local m = f.members and f.members[i]
        if m and m.present and i ~= f.active then others[#others + 1] = i end
    end
    if #others == 0 then return end
    local keepU = U
    local v = view(right)
    -- (v27: frames a little larger, the picture less zoomed (head = 2.1, was 1.2): the whole head with its hair, not cut)
    local x0, y0, fw, fh, gap, sl = 230, 300, 52, 42, 10, 8
    local team = kTeam[right]
    local sum, sumMax = 0, 0
    for k, i in ipairs(others) do
        local m = f.members[i]
        local x = x0 + (k - 1) * (fw + gap)
        local lit = i == f.next
        local alive = (m.hp or 0) > 0
        -- the frame: a parallelogram leaning as the panel does, the picture inside it
        local fr = lit and col(team, 1.15, 1) or rgba(150, 160, 180, 0.9)
        local o = {}
        for _, p in ipairs({ { x - 3, y0 + fh + 3 }, { x + sl - 3, y0 - 3 }, { x + fw + sl + 3, y0 - 3 }, { x + fw + 3, y0 + fh + 3 } }) do
            o[#o + 1] = { v.X(p[1]), v.Y(p[2]) }
        end
        hud.poly(o, fr)
        local a, b = v.X(x + 2), v.X(x + fw + sl - 2)
        hud.portrait(side, min(a, b), v.Y(y0), (fw + sl - 4) * U, fh * U, { member = i, head = 2.1, flip = right,
            tint = alive and rgba(255, 255, 255, 1) or rgba(90, 70, 70, 1) })
        -- (the frame's slanted sides drawn over the picture's corners)
        local function tri(p1, p2, p3)
            hud.poly({ { v.X(p1[1]), v.Y(p1[2]) }, { v.X(p2[1]), v.Y(p2[2]) }, { v.X(p3[1]), v.Y(p3[2]) } }, fr)
        end
        tri({ x - 3, y0 + fh + 3 }, { x + sl - 3, y0 - 3 }, { x + 2 + sl * 0.15, y0 - 3 })
        tri({ x - 3, y0 + fh + 3 }, { x + 2 + sl * 0.15, y0 - 3 }, { x + 2, y0 + fh + 3 })
        tri({ x + fw + sl + 3, y0 - 3 }, { x + fw + 3, y0 + fh + 3 }, { x + fw + sl - 2, y0 - 3 })
        tri({ x + fw + 3, y0 + fh + 3 }, { x + fw + sl - 2, y0 - 3 }, { x + fw + sl - 2 - sl * 0.15, y0 + fh + 3 })
        -- (v27) the gold edge round the frame, its shine running along it: only the member a switch would bring in
        if lit then gold_edge(hud, v, o, now, right and 0.9 or 0, true) end
        -- its health
        local part = (m.hp_max or 0) > 0 and clamp01((m.hp or 0) / m.hp_max) or 0
        local hy = y0 + fh + 8
        local ha, hb = v.X(x + 4), v.X(x + fw - 4)
        hud.fill(min(ha, hb), v.Y(hy), (fw - 8) * U, 3.5 * U, rgba(10, 20, 40, 0.9), 2 * U)
        local w = (fw - 8) * part
        hud.fill(right and v.X(x + 4 + w) or min(ha, hb), v.Y(hy), w * U, 3.5 * U, rgba(110, 220, 120, 1), 2 * U)
        sum, sumMax = sum + (m.hp or 0), sumMax + (m.hp_max or 0)
    end
    -- (v27) the switch gauge, as the game's team panel shows it: it fills with the member fighting (0..100000; a
    -- switch needs it full) and, full, its marker blinks (1 -> 0 -> 1 every second). It used to show the team's health.
    local total = #others * fw + (#others - 1) * gap + sl
    local a, b = v.X(x0), v.X(x0 + total)
    local by = y0 + fh + 17
    local st = swAnim[side]
    local want = clamp01((f.switch_gauge or 0) / 100000)
    if not st.shown or want < st.shown - 0.02 or not st.at or now - st.at > 0.5 then
        st.shown = want -- (a switch empties it at once; after a pause in the drawing, no slide either)
    else
        st.shown = st.shown + (want - st.shown) * min(1, (now - st.at) * 10)
    end
    st.at = now
    local full = want >= 1
    if full and not st.full then st.fullAt = now end
    st.full = full
    hud.fill(min(a, b), v.Y(by), total * U, 5 * U, rgba(30, 14, 50, 0.9), 2.5 * U)
    local w = total * st.shown
    local shine = 0
    if full then
        local t = now - (st.fullAt or now)
        shine = t < 0.35 and 1 - t / 0.35 or 0                   -- (the flash as it fills)
        local blink = 0.5 + 0.5 * cos((t % 1) * 2 * pi)           -- (the marker: 1 -> 0 -> 1 each second)
        hud.fill(min(a, b) - 2 * U, v.Y(by) - 2 * U, total * U + 4 * U, 9 * U, rgba(255, 190, 255, 0.45 * blink), 4 * U)
    end
    hud.fill(right and v.X(x0 + w) or min(a, b), v.Y(by), w * U, 5 * U,
        full and rgba(240, 130, 255, 1) or rgba(200, 90, 240, 1), 2.5 * U)
    hud.fill(right and v.X(x0 + w) or min(a, b), v.Y(by), w * U, 2 * U, rgba(255, 220, 255, 0.6 + 0.4 * shine), 1 * U)
    if not full and w > 3 then -- (the moving tip while it fills)
        local tx = right and v.X(x0 + w) or v.X(x0 + w) - 3 * U
        hud.fill(tx, v.Y(by) - 1 * U, 3 * U, 7 * U, rgba(255, 235, 255, 0.5 + 0.4 * sin(now * 9)), 1.5 * U)
    end
    hud.region(right and "sw2" or "sw1", min(a, b) - 6 * U, v.Y(y0 - 6), total * U + 12 * U, (fh + 30) * U)
    U = keepU
end
local function setting_pos(name)
    return bt3.setting("pos_" .. name .. "_x") or 0, bt3.setting("pos_" .. name .. "_y") or 0, (bt3.setting("pos_" .. name .. "_s") or 100) / 100
end
return {
    name = "Modern HUD",
    version = "2.0",
    author = "BT4decomp",
    description = "The fight's HUD drawn anew at the screen's resolution, part by part (F1 > HUDS): the health bar as "
        .. "Sparking Zero (curved bars, ki cells and their effects: the hit's spark and burst, the fighter flashing, max power), a switch "
        .. "bar with the team's faces, and Sparking Zero hit counters. The parts can be moved on the picture.",
    settings = {
        { id = "life", label = "Health bar", type = "choice", choices = { "Original", "Sparking Zero" }, default = 2 }, -- (v38: ACT and Elite gone)
        { id = "switches", label = "Switch bar", type = "choice", choices = { "Original", "New (portraits)" }, default = 1 },
        { id = "combo_side", label = "Sparking Zero counters", type = "toggle", default = true,
          tip = "The count, Hits and the damage on a slant at the side of the screen of the one landing it. Off: the game's own." },
        { id = "opacity", label = "Opacity", type = "slider", min = 30, max = 100, step = 5, default = 100 },
        { id = "timer", label = "Draw the timer", type = "toggle", default = true,
          tip = "Off: the game's own timer stays." },
        { id = "effects", label = "Ki gauge effects", type = "toggle", default = true,
          tip = "Lightning on the ki gauge while max power charges, its aura while it is on, the guard broken, the ki full." },
        { id = "portraits", label = "Show portraits", type = "toggle", default = true,
          tip = "The fighters' portraits in the top corners." },
        { id = "pos_hp1_x", label = "pos", type = "slider", min = -600, max = 600, step = 1, default = 0 },
        { id = "pos_hp1_y", label = "pos", type = "slider", min = -400, max = 400, step = 1, default = 0 },
        { id = "pos_hp1_s", label = "pos", type = "slider", min = 50, max = 200, step = 5, default = 100 },
        { id = "pos_hp2_x", label = "pos", type = "slider", min = -600, max = 600, step = 1, default = 0 },
        { id = "pos_hp2_y", label = "pos", type = "slider", min = -400, max = 400, step = 1, default = 0 },
        { id = "pos_hp2_s", label = "pos", type = "slider", min = 50, max = 200, step = 5, default = 100 },
        { id = "pos_sw1_x", label = "pos", type = "slider", min = -600, max = 600, step = 1, default = 0 },
        { id = "pos_sw1_y", label = "pos", type = "slider", min = -400, max = 400, step = 1, default = 0 },
        { id = "pos_sw1_s", label = "pos", type = "slider", min = 50, max = 200, step = 5, default = 100 },
        { id = "pos_sw2_x", label = "pos", type = "slider", min = -600, max = 600, step = 1, default = 0 },
        { id = "pos_sw2_y", label = "pos", type = "slider", min = -400, max = 400, step = 1, default = 0 },
        { id = "pos_sw2_s", label = "pos", type = "slider", min = 50, max = 200, step = 5, default = 100 },
    },

    on_hud = function(hud, game)
        local now = game.time
        local on = game.battle and game.hud_shown
        if on and not wasOn then
            enterAt = now
            anim = { {}, {} }
        end
        if not on and wasOn then leaveAt = now end
        wasOn = on
        local fade
        if on then
            last = game
            fade = clamp01((now - enterAt) / 0.25)
        elseif now - leaveAt < 0.2 and last then
            game = last -- (fading out with the last fight read)
            fade = 1 - (now - leaveAt) / 0.2
        else
            return
        end
        alphaAll = fade * bt3.setting("opacity") / 100
        U, W = hud.h / 940, hud.w
        local life = bt3.setting("life") or 2          -- 1 the game's, 2 Sparking Zero (3, 4: ACT, Elite before v38)
        if life > 2 then life = 2 end
        if life ~= lastLife then anim = { {}, {} } end -- (another style: its animations begin afresh, none of the other's state)
        lastLife = life
        local swStyle = bt3.setting("switches") or 1  -- 1 the game's, 2 portraits (3: Elite before v38)
        local switches = swStyle ~= 1
        local counters = bt3.setting("combo_side")
        local drawTimer = life ~= 1 and bt3.setting("timer")
        if on then
            if life ~= 1 then hud.hide_game("gauges") end
            if drawTimer then hud.hide_game("timer") end
            if counters then hud.hide_game("combo") end
            if switches then hud.hide_game("team") end
        end
        local swap = game.swapped and 1 or 0
        for place = 0, 1 do
            local side = (place ~ swap) + 1
            local f = game.fighters[side]
            local right = place == 1
            if f then
                local an = anim[side]
                local keepU, sc = U, 1
                OFFX, OFFY, sc = setting_pos(right and "hp2" or "hp1")
                U = keepU * sc -- (the part's size, from the screen's corner)
                if life == 2 then
                    draw_side(hud, side, right, f, an, now)
                    local a, b = view(right).X(0), view(right).X(640)
                    hud.region(right and "hp2" or "hp1", min(a, b), view(right).Y(0), abs(b - a), 280 * U)
                end
                if switches then
                    OFFX, OFFY, sc = setting_pos(right and "sw2" or "sw1")
                    U = keepU * sc
                    draw_switch_bar(hud, side, right, f, now)
                end
                U = keepU
                OFFX, OFFY = 0, 0
                if counters then
                    draw_combo(hud, view(right), f, an, now)
                end
            end
        end
        if drawTimer then
            draw_timer(hud, game.timer, now)
        end
        lastTime = now
    end,
}