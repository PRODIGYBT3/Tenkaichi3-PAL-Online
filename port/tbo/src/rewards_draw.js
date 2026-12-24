/* Drawing pieces shared with mockups/src/v29/recompensas.html (copied from it): rank emblems, chests, the generic fighter, the emote pictograms. */
const W = 1920, H = 1080;
let seed = 7;
function rnd() { seed = (seed * 16807) % 2147483647; return (seed - 1) / 2147483646; }
const esc = s => String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;");

/* ------------------------------------------------------------------ shared pieces */
const GOLD = "#ffd77a", GOLD2 = "#ffb347", CREAM = "#f4ecd8", SOFT = "#b8a9e8", OK = "#7dffb0", RED = "#ff7a85", VIOLET = "#8d6bff";
const TIERS = [
  { l: "?", name: "Sin rango", r: "5 partidas de posicionamiento", a: "#6d6787", b: "#2c2840", ink: "#e9e4ff" },
  { l: "E", name: "Rango E", r: "0 – 499", a: "#a3adbd", b: "#4a5262", ink: "#1b1f27" },
  { l: "D", name: "Rango D", r: "500 – 999", a: "#e39a58", b: "#7a3f14", ink: "#2a1204" },
  { l: "C", name: "Rango C", r: "1 000 – 1 499", a: "#eef4fb", b: "#8392a8", ink: "#232c3a" },
  { l: "B", name: "Rango B", r: "1 500 – 1 999", a: "#ffe28a", b: "#c07a12", ink: "#3a2300" },
  { l: "A", name: "Rango A", r: "2 000 – 2 499", a: "#6ff5bd", b: "#167a52", ink: "#03281a" },
  { l: "S", name: "Rango S", r: "2 500 – 2 999 (y 3 000+ fuera del top 100)", a: "#ff8a96", b: "#9b1830", ink: "#2e0410" },
  { l: "Z", name: "Rango Z", r: "3 000 o más y top 100", a: "#f6edff", b: "#6b2cff", ink: "#1e0750" },
];

function defs() {
  let d = `<defs>
  <radialGradient id="space" cx="62%" cy="38%" r="85%"><stop offset="0" stop-color="#3a1a6e"/><stop offset=".45" stop-color="#1a0b3c"/><stop offset="1" stop-color="#07031a"/></radialGradient>
  <linearGradient id="goldText" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff3c4"/><stop offset=".55" stop-color="#ffd77a"/><stop offset="1" stop-color="#e08a2a"/></linearGradient>
  <linearGradient id="roseText" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffe6ea"/><stop offset="1" stop-color="#d98a96"/></linearGradient>
  <linearGradient id="greyText" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#f1edff"/><stop offset="1" stop-color="#a59cc8"/></linearGradient>
  <linearGradient id="panel" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#1d0f45" stop-opacity=".96"/><stop offset="1" stop-color="#0c0526" stop-opacity=".97"/></linearGradient>
  <linearGradient id="panelDim" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#191530" stop-opacity=".96"/><stop offset="1" stop-color="#0b0918" stop-opacity=".97"/></linearGradient>
  <linearGradient id="pill" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffd27a"/><stop offset="1" stop-color="#ff9638"/></linearGradient>
  <linearGradient id="barGold" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#8d6bff"/><stop offset="1" stop-color="#ffd77a"/></linearGradient>
  <linearGradient id="sky" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#2b5f8f"/><stop offset=".55" stop-color="#e7a35a"/><stop offset=".62" stop-color="#c46b3d"/><stop offset="1" stop-color="#3b2416"/></linearGradient>
  <linearGradient id="ribbon" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#140834" stop-opacity=".88"/><stop offset=".25" stop-color="#140834" stop-opacity=".97"/><stop offset="1" stop-color="#0a0420" stop-opacity=".98"/></linearGradient>
  <filter id="glow" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="10"/></filter>
  <filter id="glowS" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="4"/></filter>
  <filter id="blur30" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="30"/></filter>`;
  TIERS.forEach((t, i) => {
    d += `<linearGradient id="tier${i}" x1="0" y1="0" x2="0.3" y2="1"><stop offset="0" stop-color="${t.a}"/><stop offset="1" stop-color="${t.b}"/></linearGradient>`;
  });
  d += `<linearGradient id="prism" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#ffe9a8"/><stop offset=".35" stop-color="#ff9ad6"/><stop offset=".7" stop-color="#9ad7ff"/><stop offset="1" stop-color="#b48bff"/></linearGradient>`;
  return d + "</defs>";
}

function space(dim) {
  seed = 11;
  let s = `<rect width="${W}" height="${H}" fill="url(#space)"/>`;
  s += `<ellipse cx="1500" cy="300" rx="520" ry="260" fill="#6a2cc2" opacity=".18" filter="url(#blur30)"/>`;
  s += `<ellipse cx="380" cy="820" rx="460" ry="220" fill="#2c49c2" opacity=".14" filter="url(#blur30)"/>`;
  for (let i = 0; i < 230; i++) {
    const x = rnd() * W, y = rnd() * H, r = rnd() < .9 ? .6 + rnd() * 1.1 : 1.6 + rnd() * 1.4;
    s += `<circle cx="${x.toFixed(1)}" cy="${y.toFixed(1)}" r="${r.toFixed(2)}" fill="#fff" opacity="${(.25 + rnd() * .6).toFixed(2)}"/>`;
  }
  if (dim) s += `<rect width="${W}" height="${H}" fill="#000" opacity="${dim}"/>`;
  return s;
}

function T(x, y, str, size, fill, o = {}) {
  const font = o.font || "Fira", anchor = o.anchor || "start", ls = o.ls ? ` letter-spacing="${o.ls}"` : "";
  let s = "";
  if (o.stroke) s += `<text x="${x}" y="${y}" font-family="${font}" font-size="${size}" text-anchor="${anchor}" fill="none" stroke="${o.stroke}" stroke-width="${o.sw || size / 9}" stroke-linejoin="round"${ls} opacity="${o.op ?? 1}">${esc(str)}</text>`;
  if (o.shadow) s += `<text x="${x}" y="${y + size * .06}" font-family="${font}" font-size="${size}" text-anchor="${anchor}" fill="#10082a" opacity=".8"${ls}>${esc(str)}</text>`;
  s += `<text x="${x}" y="${y}" font-family="${font}" font-size="${size}" text-anchor="${anchor}" fill="${fill}"${ls} opacity="${o.op ?? 1}">${esc(str)}</text>`;
  return s;
}
function wrap(x, y, str, size, fill, width, lh, o = {}) {
  const words = str.split(" "), lines = [];
  let cur = "", per = size * (o.font === "Fira" ? .45 : .5);
  for (const w of words) {
    if ((cur + " " + w).trim().length * per > width) { lines.push(cur.trim()); cur = w; } else cur += " " + w;
  }
  if (cur.trim()) lines.push(cur.trim());
  return lines.map((l, i) => T(x, y + i * lh, l, size, fill, Object.assign({ font: "Deja" }, o))).join("");
}
function title(text, sub) {
  return T(88, 100, text, 72, "url(#goldText)", { stroke: "#3a1500", sw: 3, shadow: 1 }) + T(92, 138, sub, 17, SOFT, { font: "Deja", ls: 10 });
}
function panel(x, y, w, h, o = {}) {
  const r = o.r ?? 28, border = o.border ?? GOLD;
  let s = "";
  if (o.halo) s += `<rect x="${x - 6}" y="${y - 6}" width="${w + 12}" height="${h + 12}" rx="${r + 6}" fill="none" stroke="${o.halo}" stroke-width="10" opacity=".35" filter="url(#glowS)"/>`;
  s += `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" fill="url(#${o.fill || "panel"})"/>`;
  if (border !== "none") s += `<rect x="${x + 1.5}" y="${y + 1.5}" width="${w - 3}" height="${h - 3}" rx="${r - 1}" fill="none" stroke="${border}" stroke-width="2.5" opacity="${o.bop ?? .85}"/>`;
  return s;
}
function chip(x, y, w, label, value, icon, o = {}) {
  let s = `<rect x="${x}" y="${y}" width="${w}" height="74" rx="37" fill="#ffffff" opacity=".07"/><rect x="${x + 1}" y="${y + 1}" width="${w - 2}" height="72" rx="36" fill="none" stroke="${o.border || SOFT}" stroke-opacity=".45" stroke-width="1.5"/>`;
  s += icon ? icon(x + 42, y + 37) : "";
  s += T(x + 78, y + 30, label, 17, SOFT, { font: "Deja" });
  s += T(x + 78, y + 58, value, 25, o.color || CREAM, { font: "DejaB" });
  return s;
}
const BTN = { x: "✕", o: "○", t: "△", s: "□", d: "✥" };
function prompts(list, x = 88, y = 1040) {
  let s = "";
  for (const [k, label] of list) {
    s += `<circle cx="${x + 19}" cy="${y - 7}" r="19" fill="#f5efff"/>` + T(x + 19, y + 1, BTN[k] || k, k.length > 1 ? 15 : 22, "#3b1d8f", { font: "DejaB", anchor: "middle" });
    s += T(x + 48, y + 2, label, 23, CREAM, { font: "Deja" });
    x += 48 + label.length * 12.5 + 46;
  }
  return s;
}
function note(x, y, w, lines) {
  const h = 22 + lines.length * 24;
  let s = `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="10" fill="#03141c" opacity=".88"/><rect x="${x}" y="${y}" width="${w}" height="${h}" rx="10" fill="none" stroke="#3fe0ff" stroke-dasharray="7 5" stroke-width="1.6"/>`;
  lines.forEach((l, i) => s += T(x + 14, y + 30 + i * 24, (i ? "" : "BOCETO · ") + l, 16.5, "#a8f0ff", { font: "Deja" }));
  return s;
}

/* rank emblem: a hexagonal crest with two side notches (never a round medal: the local rank's medal is round) */
function hexPts(cx, cy, r, rot = 0) {
  const p = [];
  for (let i = 0; i < 6; i++) { const a = (Math.PI / 3) * i + rot; p.push([cx + r * Math.sin(a), cy - r * Math.cos(a)]); }
  return p.map(q => q[0].toFixed(1) + "," + q[1].toFixed(1)).join(" ");
}
function emblem(cx, cy, size, t, o = {}) {
  const tr = TIERS[t], r = size / 2, op = o.op ?? 1;
  let s = `<g opacity="${op}"${o.grey ? ' filter="url(#greyF)"' : ""}>`;
  if (t === 7) { // Z: an eight-point star behind, a prismatic rim
    let star = "";
    for (let i = 0; i < 16; i++) { const a = Math.PI / 8 * i, rr = i % 2 ? r * .9 : r * 1.32; star += (cx + rr * Math.sin(a)).toFixed(1) + "," + (cy - rr * Math.cos(a)).toFixed(1) + " "; }
    s += `<polygon points="${star}" fill="url(#prism)" opacity=".85"/>`;
  }
  if (o.glow) s += `<polygon points="${hexPts(cx, cy, r * 1.08)}" fill="${tr.a}" opacity=".55" filter="url(#glow)"/>`;
  // side notches ("wings")
  s += `<path d="M${cx - r * 1.02},${cy - r * .28} l${-r * .22},${r * .28} l${r * .22},${r * .28} z M${cx + r * 1.02},${cy - r * .28} l${r * .22},${r * .28} l${-r * .22},${r * .28} z" fill="${tr.b}" opacity=".95"/>`;
  s += `<polygon points="${hexPts(cx, cy, r)}" fill="${t === 7 ? "url(#prism)" : tr.b}"/>`;
  s += `<polygon points="${hexPts(cx, cy, r * .9)}" fill="url(#tier${t})"/>`;
  s += `<polygon points="${hexPts(cx, cy, r * .72)}" fill="none" stroke="#fff" stroke-opacity=".38" stroke-width="${Math.max(1, size / 60)}"/>`;
  s += `<path d="M${cx - r * .75},${cy - r * .12} Q${cx},${cy - r * .55} ${cx + r * .75},${cy - r * .12} L${cx + r * .62},${cy - r * .58} L${cx},${cy - r * .9} L${cx - r * .62},${cy - r * .58} z" fill="#fff" opacity=".16"/>`;
  if (t === 0) s += `<polygon points="${hexPts(cx, cy, r * .9)}" fill="none" stroke="#c9c2ea" stroke-width="${size / 40}" stroke-dasharray="${size / 14} ${size / 18}"/>`;
  s += T(cx, cy + size * .2, tr.l, size * .58, tr.ink, { font: "Fira", anchor: "middle", stroke: "#ffffff", sw: size / 30, op: .97 });
  s += T(cx, cy + size * .2, tr.l, size * .58, tr.ink, { font: "Fira", anchor: "middle" });
  return s + "</g>";
}

/* the chest: an original "ki casket" (a hexagonal box with a four-point star seal) */
function chest(cx, cy, size, state, special, noCheck) {
  const k = size / 100;
  const body = special ? ["#6b2cff", "#2a0d7a"] : ["#ffcf6e", "#b46a12"];
  const lock = state === "locked", open = state === "opened";
  const c0 = lock ? "#4b4466" : body[0], c1 = lock ? "#221d36" : body[1];
  let s = "";
  if (state === "pending") s += `<ellipse cx="${cx}" cy="${cy}" rx="${70 * k}" ry="${62 * k}" fill="${special ? "#a37bff" : "#ffcc66"}" opacity=".55" filter="url(#glow)"/>`;
  s += `<ellipse cx="${cx}" cy="${cy + 44 * k}" rx="${46 * k}" ry="${8 * k}" fill="#000" opacity=".35"/>`;
  // box
  s += `<path d="M${cx - 44 * k},${cy - 4 * k} L${cx + 44 * k},${cy - 4 * k} L${cx + 38 * k},${cy + 40 * k} L${cx - 38 * k},${cy + 40 * k} z" fill="${c1}"/>`;
  s += `<path d="M${cx - 40 * k},${cy} L${cx + 40 * k},${cy} L${cx + 35 * k},${cy + 35 * k} L${cx - 35 * k},${cy + 35 * k} z" fill="${c0}" opacity=".9"/>`;
  s += `<rect x="${cx - 44 * k}" y="${cy + 10 * k}" width="${88 * k}" height="${5 * k}" fill="${c1}" opacity=".7"/>`;
  // lid
  if (open) {
    s += `<path d="M${cx - 44 * k},${cy - 6 * k} L${cx - 36 * k},${cy - 46 * k} L${cx + 36 * k},${cy - 46 * k} L${cx + 44 * k},${cy - 6 * k} z" fill="${c1}" opacity=".65"/>`;
    s += `<path d="M${cx - 34 * k},${cy - 8 * k} L${cx + 34 * k},${cy - 8 * k} L${cx + 30 * k},${cy - 2 * k} L${cx - 30 * k},${cy - 2 * k} z" fill="#120a26"/>`;
  } else {
    s += `<path d="M${cx - 46 * k},${cy - 4 * k} Q${cx},${cy - 40 * k} ${cx + 46 * k},${cy - 4 * k} z" fill="${c0}"/>`;
    s += `<path d="M${cx - 46 * k},${cy - 4 * k} Q${cx},${cy - 40 * k} ${cx + 46 * k},${cy - 4 * k}" fill="none" stroke="${c1}" stroke-width="${3 * k}"/>`;
  }
  // seal: four-point star
  const sy = cy + (open ? 18 : 4) * k, sr = 13 * k;
  s += `<path d="M${cx},${sy - sr} L${cx + sr * .3},${sy - sr * .3} L${cx + sr},${sy} L${cx + sr * .3},${sy + sr * .3} L${cx},${sy + sr} L${cx - sr * .3},${sy + sr * .3} L${cx - sr},${sy} L${cx - sr * .3},${sy - sr * .3} z" fill="${lock ? "#8a83a8" : "#fff6d6"}"/>`;
  if (lock) { // padlock
    s += `<rect x="${cx - 9 * k}" y="${cy + 14 * k}" width="${18 * k}" height="${15 * k}" rx="${3 * k}" fill="#bdb6da"/><path d="M${cx - 6 * k},${cy + 14 * k} v${-6 * k} a${6 * k},${6 * k} 0 0 1 ${12 * k},0 v${6 * k}" fill="none" stroke="#bdb6da" stroke-width="${3 * k}"/>`;
  }
  if (open && !noCheck) s += `<path d="M${cx + 22 * k},${cy - 30 * k} l${8 * k},${8 * k} l${14 * k},${-16 * k}" fill="none" stroke="${OK}" stroke-width="${5 * k}" stroke-linecap="round"/>`;
  return s;
}

/* a generic fighter, made of round strokes (any character: it stands for the player's own) */
function dir(a) { const r = a * Math.PI / 180; return [Math.sin(r), Math.cos(r)]; }
function fighter(x, y, s, p = {}, col = "#1a1030", rim = "#ffcf7a") {
  const P = Object.assign({ tilt: 180, head: 0, lu: -18, ll: -10, ru: 18, rl: 10, lt: -8, ls: -4, rt: 8, rs: 4, hip: 0 }, p);
  const hip = [x + P.hip * s, y];
  const td = dir(P.tilt), neck = [hip[0] + td[0] * 1.1 * s, hip[1] + td[1] * 1.1 * s];
  const perp = [-td[1], td[0]];
  const shL = [neck[0] - perp[0] * .32 * s * -1, neck[1] - perp[1] * .32 * s * -1], shR = [neck[0] + perp[0] * .32 * s * -1, neck[1] + perp[1] * .32 * s * -1];
  const hd = dir(P.tilt + P.head), head = [neck[0] + hd[0] * .36 * s, neck[1] + hd[1] * .36 * s];
  const hipL = [hip[0] - .18 * s, hip[1]], hipR = [hip[0] + .18 * s, hip[1]];
  const limb = (o, a1, a2, l1, l2) => { const d1 = dir(a1), m = [o[0] + d1[0] * l1 * s, o[1] + d1[1] * l1 * s], d2 = dir(a2), e = [m[0] + d2[0] * l2 * s, m[1] + d2[1] * l2 * s]; return [m, e]; };
  const [le, lh] = limb(shL, P.lu, P.ll, .55, .5), [re, rh] = limb(shR, P.ru, P.rl, .55, .5);
  const [lk, lf] = limb(hipL, P.lt, P.ls, .66, .66), [rk, rf] = limb(hipR, P.rt, P.rs, .66, .66);
  const seg = (a, b, w, c) => `<line x1="${a[0].toFixed(1)}" y1="${a[1].toFixed(1)}" x2="${b[0].toFixed(1)}" y2="${b[1].toFixed(1)}" stroke="${c}" stroke-width="${(w * s).toFixed(1)}" stroke-linecap="round"/>`;
  const body = c => seg(hipL, lk, .24, c) + seg(lk, lf, .2, c) + seg(hipR, rk, .24, c) + seg(rk, rf, .2, c) +
    seg(hip, neck, .5, c) + seg(shL, shR, .28, c) + seg(shL, le, .19, c) + seg(le, lh, .16, c) + seg(shR, re, .19, c) + seg(re, rh, .16, c) +
    `<circle cx="${head[0].toFixed(1)}" cy="${head[1].toFixed(1)}" r="${(.27 * s).toFixed(1)}" fill="${c}"/>` +
    `<circle cx="${lh[0].toFixed(1)}" cy="${lh[1].toFixed(1)}" r="${(.11 * s).toFixed(1)}" fill="${c}"/><circle cx="${rh[0].toFixed(1)}" cy="${rh[1].toFixed(1)}" r="${(.11 * s).toFixed(1)}" fill="${c}"/>`;
  let out = `<g opacity=".95"><g transform="translate(${(.03 * s).toFixed(1)},${(-.03 * s).toFixed(1)})">${body(rim)}</g>${body(col)}`;
  // spiky hair, stylised (no character in particular)
  let hair = "";
  for (let i = -2; i <= 2; i++) { const a = P.tilt + P.head + i * 26, d = dir(a); hair += `${(head[0] + d[0] * .5 * s).toFixed(1)},${(head[1] + d[1] * .5 * s).toFixed(1)} ${(head[0] + dir(a + 13)[0] * .2 * s).toFixed(1)},${(head[1] + dir(a + 13)[1] * .2 * s).toFixed(1)} `; }
  out += `<polygon points="${hair}" fill="${col}"/>`;
  return out + "</g>";
}
const POSE = {
  stand: {},
  win: { ru: 165, rl: 178, lu: -30, ll: -5 },
  kneel: { tilt: 160, head: 20, lu: -10, ll: 10, ru: 25, rl: 15, lt: -70, ls: 0, rt: 20, rs: 30 },
  sixseven: { lu: 40, ll: 150, ru: -40, rl: -30 },
  tsk: { head: -14, lu: 40, ll: -40, ru: 160, rl: 182 },
  dance: { tilt: 190, hip: .12, head: 12, lu: -115, ll: -60, ru: 95, rl: 150, lt: -14, rt: 4 },
  champ: { head: -22, lu: -25, ll: -88, ru: 25, rl: 88 },
  ascend: { lu: -120, ll: -150, ru: 120, rl: 150, lt: -10, rt: 12 },
};

/* ------------------------------------------------------------------ emote pictograms (original) */
function emotePic(cx, cy, s, id) {
  const p = { sixseven: POSE.sixseven, tsk: POSE.tsk, dance: POSE.dance, champ: POSE.champ }[id];
  let out = fighter(cx, cy + s * .55, s, p, "#efe6ff", "#8d6bff");
  const k = s / 100;
  if (id === "sixseven") out += `<path d="M${cx - 95 * k},${cy - 60 * k} v-30 m-9,9 l9,-9 l9,9 M${cx + 92 * k},${cy + 10 * k} v30 m-9,-9 l9,9 l9,-9" stroke="${GOLD}" stroke-width="${4 * k}" fill="none" stroke-linecap="round"/>`;
  if (id === "tsk") out += `<path d="M${cx + 10 * k},${cy - 150 * k} h-26 m8,-7 l-8,7 l8,7 M${cx + 46 * k},${cy - 150 * k} h26 m-8,-7 l8,7 l-8,7" stroke="${GOLD}" stroke-width="${4 * k}" fill="none" stroke-linecap="round"/>`;
  if (id === "dance") out += `<path d="M${cx - 70 * k},${cy + 40 * k} q-12,-10 0,-20 q12,-10 0,-20 M${cx + 70 * k},${cy + 40 * k} q12,-10 0,-20 q-12,-10 0,-20" stroke="${GOLD}" stroke-width="${4 * k}" fill="none" stroke-linecap="round"/><text x="${cx + 60 * k}" y="${cy - 60 * k}" font-family="DejaB" font-size="${28 * k}" fill="${GOLD}">♪</text>`;
  if (id === "champ") out += `<path d="M${cx + 52 * k},${cy - 122 * k} l6,-14 l6,14 l14,6 l-14,6 l-6,14 l-6,-14 l-14,-6 z" fill="${GOLD}"/>`;
  return out;
}
