// Собирает сёрфера из тела Source_Assets/Human.glb: node Scripts/human.mjs [tex]   (tex — ещё и текстуры кожи, +15 с)
// Выход: Source_Assets/SurferRig.glb, T_Skin*.png, T_Eye.png и Source/CrestUnreal/Sim/HumanRest.h (суставы в исходной стойке)
import { writeFileSync } from 'node:fs';
import { deflateSync, crc32 } from 'node:zlib';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { readGlb, readPng } from './lib/glb.mjs';
import { render } from './lib/view.mjs';
import { writeGlb } from './lib/out.mjs';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '..'), SRC = join(ROOT, 'Source_Assets');
const { prims: [H], bones } = readGlb(join(SRC, 'Human.glb'));
const V = H.POSITION.length / 3, at = (n) => { const b = bones.find((q) => q.name === n); if (!b) throw new Error('нет кости ' + n); return b.at; };
const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], add = (a, b, k = 1) => [a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k], dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const len = (a) => Math.hypot(...a), unit = (a) => { const l = len(a) || 1; return [a[0] / l, a[1] / l, a[2] / l]; }, cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const clamp = (x, a = 0, b = 1) => Math.min(b, Math.max(a, x)), smooth = (a, b, x) => { const t = clamp((x - a) / (b - a)); return t * t * (3 - 2 * t); }, mix = (a, b, t) => a + (b - a) * t, mix3 = (a, b, t) => [mix(a[0], b[0], t), mix(a[1], b[1], t), mix(a[2], b[2], t)];
let seed = 7; const rnd = () => { seed = (seed * 1664525 + 1013904223) >>> 0; return seed / 4294967296; };
const hash = (x, y, z) => { let h = (x * 374761393 + y * 668265263 + z * 2147483647) | 0; h = Math.imul(h ^ (h >>> 13), 1274126177); return ((h ^ (h >>> 16)) >>> 0) / 4294967296; };
const noise = (x, y, z) => { const X = Math.floor(x), Y = Math.floor(y), Z = Math.floor(z), f = (t) => t * t * (3 - 2 * t), a = f(x - X), b = f(y - Y), c = f(z - Z); let s = 0; for (let i = 0; i < 8; i++) { const p = i & 1, q = (i >> 1) & 1, r = i >> 2; s += hash(X + p, Y + q, Z + r) * (p ? a : 1 - a) * (q ? b : 1 - b) * (r ? c : 1 - c); } return s; };

// --- Скелет игры ---
// Каждый отрезок руки и ноги — три кости с одним началом: они делят скручивание, чтобы плечо и предплечье не «перекручивались фантиком»
const SEG = [];
for (const s of ['l', 'r']) for (const [n, a, b] of [['Upper', 'upperarm_', 'lowerarm_'], ['Fore', 'lowerarm_', 'hand_'], ['Thigh', 'thigh_', 'calf_'], ['Shin', 'calf_', 'foot_']]) SEG.push({ name: n + s.toUpperCase(), key: a + s, from: at(a + s), to: at(b + s) });
const BONES = [['Pelvis', 'pelvis'], ['Belly', 'spine_02'], ['Ribs', 'spine_04'], ['Chest', 'spine_05'], ['Neck', 'neck_01'], ['Head', 'head'], ['ClavL', 'clavicle_l'], ['ClavR', 'clavicle_r'], ['HandL', 'hand_l'], ['HandR', 'hand_r'], ['FootL', 'foot_l'], ['FootR', 'foot_r'], ['ToesL', 'ball_l'], ['ToesR', 'ball_r'], ['FingL', 'middle_01_l'], ['FingR', 'middle_01_r']].map(([name, k]) => ({ name, at: at(k) }));
SEG.forEach((s) => { s.first = BONES.length; for (const e of 'ABC') BONES.push({ name: s.name + e, at: s.from }); });
const B = Object.fromEntries(BONES.map((b, i) => [b.name, i]));
const own = { pelvis: 'Pelvis', spine_01: 'Belly', spine_02: 'Belly', spine_03: 'Ribs', spine_04: 'Ribs', spine_05: 'Chest', neck_01: 'Neck', neck_02: 'Neck', head: 'Head' };
for (const s of ['l', 'r']) { const S = s.toUpperCase(); own['clavicle_' + s] = 'Clav' + S; own['hand_' + s] = 'Hand' + S; own['foot_' + s] = 'Foot' + S; own['ball_' + s] = 'Toes' + S; for (const f of ['index', 'middle', 'ring', 'pinky']) own[`${f}_01_${s}`] = 'Fing' + S; }
const seg = Object.fromEntries(SEG.map((s) => [s.key, s]));
const target = bones.map((b, i) => { for (let k = i; k >= 0; k = bones[k].parent) { const n = bones[k].name; if (seg[n]) return seg[n]; if (own[n] !== undefined) return B[own[n]]; } return B.Pelvis; });
/** Веса точки: словарь «кость → вес» */
function weightsOf(i) {
  const w = {}, p = [0, 1, 2].map((e) => H.POSITION[i * 3 + e]);
  for (const [J, W] of [[H.JOINTS_0, H.WEIGHTS_0], [H.JOINTS_1, H.WEIGHTS_1]]) for (let e = 0; e < 4; e++) {
    const v = W[i * 4 + e]; if (!v) continue;
    const t = target[J[i * 4 + e]];
    if (typeof t === 'number') { w[t] = (w[t] || 0) + v; continue; }
    const d = sub(t.to, t.from), s = clamp(dot(sub(p, t.from), d) / dot(d, d)) * 2, k = Math.min(1, Math.floor(s)), f = s - k;
    w[t.first + k] = (w[t.first + k] || 0) + v * (1 - f); w[t.first + k + 1] = (w[t.first + k + 1] || 0) + v * f;
  }
  return w;
}
const seam = new Map();
/** Общие веса для всех вершин, стоящих в одной точке: на стыке головы и тела нет щели */
function weldedWeights(i) {
  if (!seam.size) for (let k = 0; k < V; k++) { if (!seam.has(weld[k])) seam.set(weld[k], []); seam.get(weld[k]).push(k); }
  const w = {}, o = seam.get(weld[i]); for (const k of o) for (const [b, v] of Object.entries(weightsOf(k))) w[b] = (w[b] || 0) + v / o.length;
  return w;
}
function packWeights(list) {
  const n = list.length, j = [new Uint16Array(n * 4), new Uint16Array(n * 4)], w = [new Float32Array(n * 4), new Float32Array(n * 4)];
  list.forEach((d, i) => { const e = Object.entries(d).sort((a, b) => b[1] - a[1]).slice(0, 8), s = e.reduce((a, q) => a + q[1], 0); e.forEach(([k, v], c) => { j[c >> 2][i * 4 + (c & 3)] = +k + 1; w[c >> 2][i * 4 + (c & 3)] = v / s; }); });
  return { joint: j, weight: w };
}

// --- Куски исходной сетки ---
const weld = new Int32Array(V), reps = []; { const m = new Map(); for (let i = 0; i < V; i++) { const k = [0, 1, 2].map((e) => Math.round(H.POSITION[i * 3 + e] * 1e5)).join(); if (!m.has(k)) { m.set(k, reps.length); reps.push(i); } weld[i] = m.get(k); } }
const root = reps.map((_, i) => i), find = (a) => { while (root[a] !== a) a = root[a] = root[root[a]]; return a; };
for (let t = 0; t < H.idx.length; t += 3) for (const e of [1, 2]) root[find(weld[H.idx[t + e]])] = find(weld[H.idx[t]]);
const parts = new Map();
for (let t = 0; t < H.idx.length; t += 3) { const r = find(weld[H.idx[t]]); if (!parts.has(r)) parts.set(r, []); parts.get(r).push(H.idx[t], H.idx[t + 1], H.idx[t + 2]); }
const pt = (i) => [H.POSITION[i * 3], H.POSITION[i * 3 + 1], H.POSITION[i * 3 + 2]], nr = (i) => [H.NORMAL[i * 3], H.NORMAL[i * 3 + 1], H.NORMAL[i * 3 + 2]];
const all = [...parts.values()].sort((a, b) => b.length - a.length), eyes = [], lashes = [];
/** Прозрачные плёнки перед глазами приклеены к векам: это острова развёртки ровно по 280 треугольников */
const skin = (() => {
  const tris = all[0], up = Array.from({ length: V }, (_, i) => i), f = (a) => { while (up[a] !== a) a = up[a] = up[up[a]]; return a; }, m = new Map(), n = new Map(), out = [];
  for (const i of tris) { const k = weld[i] + '_' + Math.round(H.TEXCOORD_0[i * 2] * 1e4) + '_' + Math.round(H.TEXCOORD_0[i * 2 + 1] * 1e4); if (m.has(k)) up[f(i)] = f(m.get(k)); else m.set(k, i); }
  for (let t = 0; t < tris.length; t += 3) { up[f(tris[t + 1])] = f(tris[t]); up[f(tris[t + 2])] = f(tris[t]); }
  for (let t = 0; t < tris.length; t += 3) n.set(f(tris[t]), (n.get(f(tris[t])) || 0) + 1);
  const film = [...n].filter(([k, c]) => c === 280 && pt(k)[1] > 1.64).map(([k]) => k); if (film.length !== 2) throw new Error('плёнки глаз: ' + film.length);
  for (let t = 0; t < tris.length; t += 3) if (!film.includes(f(tris[t]))) out.push(tris[t], tris[t + 1], tris[t + 2]);
  return out;
})();
for (const p of all.slice(1)) { const tri = p.length / 3, y = pt(p[0])[1]; if (y < 1.63) continue; if (tri === 720) eyes.push(p); else if (tri < 40 && rnd() < 0.42) { for (let t = 0; t < p.length; t += 3) { const q = [p[t], p[t + 1], p[t + 2]].map(pt); if (Math.max(len(sub(q[0], q[1])), len(sub(q[0], q[2])), len(sub(q[1], q[2]))) < 0.008) lashes.push(p[t], p[t + 1], p[t + 2]); } } }
if (eyes.length !== 2) throw new Error('глаза не найдены: ' + eyes.length);

// --- Соседи и кривизна: впадины темнее, выпуклости светлее ---
const near = reps.map(() => new Set());
for (let t = 0; t < skin.length; t += 3) for (let e = 0; e < 3; e++) { const a = weld[skin[t + e]], b = weld[skin[t + (e + 1) % 3]]; near[a].add(b); near[b].add(a); }
const blur = (f, k) => { for (let q = 0; q < k; q++) f = f.map((v, i) => { let s = v, c = 1; for (const o of near[i]) { s += f[o]; c++; } return s / c; }); return f; };
const N0 = reps.map((i) => nr(i)), P0 = reps.map((i) => pt(i));
const bulge = (k) => { let q = P0; for (let r = 0; r < k; r++) q = q.map((p, i) => { let s = [...p], c = 1; for (const o of near[i]) { s = add(s, q[o]); c++; } return [s[0] / c, s[1] / c, s[2] / c]; }); return P0.map((p, i) => dot(sub(p, q[i]), N0[i])); };
const broad = blur(bulge(24), 2), fine = bulge(3);

// --- Кожа ---
const LEG = { waist: 0.985, hem: 0.575 }; // где начинаются и кончаются шорты
const [hx, , hz] = at('hip' in B ? 'hip' : 'thigh_l');
const underCloth = (p) => Math.abs(p[0]) < 0.32 && p[1] < LEG.waist + p[2] * 0.12 - 0.028 && p[1] > LEG.hem + 0.05;
function piece(tris, name, keep = () => true, uvShift = 0, extra) {
  const map = new Map(), idx = [];
  for (let t = 0; t < tris.length; t += 3) { const q = [tris[t], tris[t + 1], tris[t + 2]]; if (!keep(q)) continue; for (const i of q) { if (!map.has(i)) map.set(i, map.size); idx.push(map.get(i)); } }
  const k = [...map.keys()], g = (a, n) => { const o = new Float32Array(k.length * n); k.forEach((i, r) => { for (let e = 0; e < n; e++) o[r * n + e] = a[i * n + e]; }); return o; };
  const uv = g(H.TEXCOORD_0, 2); for (let i = 0; i < uv.length; i += 2) uv[i] -= uvShift;
  const col = new Float32Array(k.length * 3); k.forEach((i, r) => col.set(extra ? extra(i) : [1, 1, 1], r * 3));
  return { name, pos: g(H.POSITION, 3), nor: g(H.NORMAL, 3), uv: [uv], col, idx: new Uint32Array(idx), ...packWeights(k.map(weldedWeights)) };
}
const isBody = (q) => H.TEXCOORD_0[q[0] * 2] + H.TEXCOORD_0[q[1] * 2] + H.TEXCOORD_0[q[2] * 2] > 3;
// цвет вершины: R — затенение впадин, G — широкая выпуклость, B не занят
const shade = (i) => { const w = weld[i]; return [clamp(0.5 + broad[w] * 55 + fine[w] * 260), clamp(0.5 + broad[w] * 40), 1]; };
const head = piece(skin, 'Skin', (q) => !isBody(q), 0, shade), body = piece(skin, 'SkinBody', (q) => isBody(q) && !q.every((i) => underCloth(pt(i))), 1, shade);

// --- Глаза: UV — место на шаре спереди, дальше рисует текстура T_Eye ---
const eyeInfo = [], eyePiece = (tris) => {
  const p = piece(tris, 'Eye'), lo = [9, 9, 9], hi = [-9, -9, -9];
  for (let i = 0; i < p.pos.length; i++) { lo[i % 3] = Math.min(lo[i % 3], p.pos[i]); hi[i % 3] = Math.max(hi[i % 3], p.pos[i]); }
  const c = [(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2], r = (hi[0] - lo[0]) / 2; eyeInfo.push({ c, r });
  for (let i = 0; i < p.pos.length / 3; i++) { const d = sub([p.pos[i * 3], p.pos[i * 3 + 1], p.pos[i * 3 + 2]], c); p.uv[0][i * 2] = d[2] > 0 ? 0.5 + d[0] / r * 0.48 : 0.02; p.uv[0][i * 2 + 1] = d[2] > 0 ? 0.5 - d[1] / r * 0.48 : 0.02; }
  return p;
};
const join2 = (a, b) => { const n = a.pos.length / 3, cat = (x, y) => { const o = new x.constructor(x.length + y.length); o.set(x); o.set(y, x.length); return o; }; return { name: a.name, pos: cat(a.pos, b.pos), nor: cat(a.nor, b.nor), col: cat(a.col, b.col), uv: a.uv.map((u, i) => cat(u, b.uv[i])), idx: cat(a.idx, b.idx.map((q) => q + n)), joint: a.joint.map((u, i) => cat(u, b.joint[i])), weight: a.weight.map((u, i) => cat(u, b.weight[i])) }; };
const eye = join2(eyePiece(eyes[0]), eyePiece(eyes[1]));
const lash = piece(lashes, 'Lash', undefined, 0, () => [0.016, 0.011, 0.008]);

// --- Шорты: оболочка вокруг бёдер, разглаженная и свободная книзу ---
function shorts() {
  let verts = [], tris = []; const id = new Map();
  const put = (w) => { if (!id.has(w)) { id.set(w, verts.length); verts.push({ p: P0[w], w: weldedWeights(reps[w]) }); } return id.get(w); };
  for (let t = 0; t < skin.length; t += 3) { const w = [0, 1, 2].map((e) => weld[skin[t + e]]); if (w[0] === w[1] || w[1] === w[2] || w[0] === w[2]) continue; if (w.every((q) => Math.abs(P0[q][0]) < 0.32 && P0[q][1] > 0.4 && P0[q][1] < 1.1)) tris.push(w.map(put)); }
  const top = (p) => LEG.waist - p[1] + p[2] * 0.12, low = (p) => p[1] - LEG.hem; // пояс спереди чуть ниже
  for (const side of [top, low]) { // ровный срез плоскостью
    const made = new Map(), out = [], cut = (a, b) => { const k = a < b ? a + '_' + b : b + '_' + a; if (!made.has(k)) { const da = side(verts[a].p), db = side(verts[b].p), t = da / (da - db), w = {}; for (const [q, v] of Object.entries(verts[a].w)) w[q] = v * (1 - t); for (const [q, v] of Object.entries(verts[b].w)) w[q] = (w[q] || 0) + v * t; made.set(k, verts.length); verts.push({ p: mix3(verts[a].p, verts[b].p, t), w }); } return made.get(k); };
    for (const t of tris) { const poly = []; for (let e = 0; e < 3; e++) { const a = t[e], b = t[(e + 1) % 3], ia = side(verts[a].p) >= 0, ib = side(verts[b].p) >= 0; if (ia) poly.push(a); if (ia !== ib) poly.push(cut(a, b)); } for (let e = 1; e + 1 < poly.length; e++) out.push([poly[0], poly[e], poly[e + 1]]); }
    tris = out;
  }
  const n = verts.length, nb = verts.map(() => new Set()), edge = new Map();
  for (const t of tris) for (let e = 0; e < 3; e++) { const a = t[e], b = t[(e + 1) % 3], k = Math.min(a, b) + '_' + Math.max(a, b); nb[a].add(b); nb[b].add(a); edge.set(k, (edge.get(k) || 0) + 1); }
  const rim = verts.map(() => null); for (const [k, c] of edge) if (c === 1) { const [a, b] = k.split('_').map(Number); (rim[a] ??= []).push(b); (rim[b] ??= []).push(a); }
  const relax = (k, amount) => { for (let q = 0; q < k; q++) { const next = verts.map((v, i) => { const o = rim[i] ?? [...nb[i]]; if (!o.length) return v.p; let s = [0, 0, 0]; for (const j of o) s = add(s, verts[j].p); return mix3(v.p, s.map((x) => x / o.length), amount); }); next.forEach((p, i) => { verts[i].p = p; }); } };
  const level = () => verts.forEach((v, i) => { if (rim[i]) v.p[1] = v.p[1] > 0.8 ? LEG.waist + v.p[2] * 0.12 : LEG.hem; });
  const normals = () => { const m = verts.map(() => [0, 0, 0]); for (const t of tris) { const f = cross(sub(verts[t[1]].p, verts[t[0]].p), sub(verts[t[2]].p, verts[t[0]].p)); for (const i of t) m[i] = add(m[i], f); } return m.map(unit); };
  relax(45, 0.6);
  for (let q = 0; q < 6; q++) { // надуваем понемногу, иначе ткань складывается сама в себя
    const m = normals();
    verts.forEach((v, i) => { const d = smooth(LEG.waist - 0.02, LEG.hem, v.p[1]), inner = smooth(0.05, 0.0, Math.abs(v.p[0])) * smooth(0.86, 0.80, v.p[1]); v.p = add(v.p, m[i], (0.009 + 0.032 * d) / 6 * (1 - 0.8 * inner)); if (v.p[1] < 0.80) v.p[0] = Math.sign(v.p[0]) * Math.max(0.004, Math.abs(v.p[0])); });
    relax(3, 0.5); level();
  }
  { // складки: продольные волны ткани и заломы от паха
    const m = normals();
    verts.forEach((v, i) => { const [x, y, z] = v.p, s = Math.sign(x), a = Math.atan2(z - hz, Math.abs(x) - hx), d = smooth(LEG.waist - 0.05, LEG.hem, y), f = Math.sin(a * 6 + noise(a * 1.4 + s * 9, y * 7, 3) * 7 + y * 9 * s), g = Math.sin((y - Math.abs(x) * 0.9) * 95 + noise(x * 14, y * 9, z * 14) * 7);
      v.p = add(v.p, m[i], f * 0.0058 * d * d + g * 0.0022 * smooth(0.66, 0.78, y) * smooth(0.95, 0.88, y) + (noise(x * 34, y * 26, z * 34) - 0.5) * 0.005 * d); });
    relax(1, 0.3); level();
  }
  // у пояса ткань не заходит в тело: точки выталкиваем от ближайшей кожи (ниже кожи под шортами нет)
  const flesh = P0.map((_, i) => i).filter((i) => Math.abs(P0[i][0]) < 0.3 && P0[i][1] > 0.5 && P0[i][1] < 1.08);
  const clear = (gap) => { let worst = 9; for (const v of verts) { const near2 = smooth(0.86, 0.90, v.p[1]); if (!near2) continue; let b = -1, d = 9; for (const i of flesh) { const q = (P0[i][0] - v.p[0]) ** 2 + (P0[i][1] - v.p[1]) ** 2 + (P0[i][2] - v.p[2]) ** 2; if (q < d) { d = q; b = i; } } const h = dot(sub(v.p, P0[b]), N0[b]); if (v.p[1] > 0.91) worst = Math.min(worst, h); if (h < gap) v.p = add(v.p, N0[b], (gap - h) * near2); } return worst; };
  const before = clear(0.008); relax(2, 0.4); clear(0.007); level(); relax(1, 0.25); clear(0.0065); console.log('ткань к коже: было', before.toFixed(4), 'стало', clear(0).toFixed(4));
  // пояс держится за тело, ниже ткань свободнее
  for (let q = 0; q < 12; q++) { const next = verts.map((v, i) => { const w = {}, o = [...nb[i]], add2 = (d, k) => { for (const [b, x] of Object.entries(d)) w[b] = (w[b] || 0) + x * k; }; const loose = 0.6 * smooth(LEG.waist - 0.05, LEG.waist - 0.14, v.p[1]); add2(v.w, 1 - loose); o.forEach((j) => add2(verts[j].w, loose / o.length)); return w; }); next.forEach((w, i) => { verts[i].w = w; }); }
  // подгиб внутрь по краям, чтобы ткань имела толщину
  const m = normals(), extra = new Map();
  for (const [k, c] of edge) if (c === 1) for (const i of k.split('_').map(Number)) if (!extra.has(i)) { const v = verts[i], up = v.p[1] > 0.8 ? -1 : 1; extra.set(i, verts.length); verts.push({ p: add(add(v.p, unit([m[i][0], 0, m[i][2]]), -0.011), [0, up, 0], 0.016), w: v.w }); }
  for (const t of [...tris]) for (let e = 0; e < 3; e++) { const a = t[e], b = t[(e + 1) % 3]; if (edge.get(Math.min(a, b) + '_' + Math.max(a, b)) === 1) tris.push([b, a, extra.get(a)], [b, extra.get(a), extra.get(b)]); }
  const nn = normals(), N = verts.length, pos = new Float32Array(N * 3), nor = new Float32Array(N * 3), col = new Float32Array(N * 3), uv0 = new Float32Array(N * 2), uv1 = new Float32Array(N * 2);
  verts.forEach((v, i) => { pos.set(v.p, i * 3); nor.set(nn[i], i * 3); let c = 0; for (const j of nb[i] ?? []) c += dot(sub(verts[j].p, v.p), nn[i]) / nb[i].size; const k = i >= n ? 0.35 : clamp(1 - c * 260, 0.55, 1.15); col.set([k, k, k], i * 3); uv0.set([v.p[0], v.p[1]], i * 2); uv1.set([v.p[2], i >= n ? 1 : 0], i * 2); });
  return { name: 'Cloth', pos, nor, col, uv: [uv0, uv1], idx: new Uint32Array(tris.flat()), ...packWeights(verts.map((v) => v.w)) };
}
const cloth = shorts();

// --- Волосы: пряди растут по маске кожи головы, мокрые и зачёсанные ветром назад ---
const M = Object.fromEntries(['face_A_1', 'face_D_1', 'face_E_1', 'face_G_1', 'face_H_1', 'body_C_2', 'body_A_2', 'HandAdjustment_Region', 'SkinAccentRegions_001', 'SkinAccentRegions_002', 'noises_1', 'Iris001_01_D', 'EyeSclera_D'].map((n) => [n, readPng(join(SRC, 'Masks', n + '.png'))]));
const tap = (m, u, v, e) => { const x = clamp(u) * (m.w - 1), y = clamp(v) * (m.h - 1), X = Math.min(m.w - 2, x | 0), Y = Math.min(m.h - 2, y | 0), a = x - X, b = y - Y, g = (i, j) => m.d[((Y + j) * m.w + X + i) * m.n + e]; return ((g(0, 0) * (1 - a) + g(1, 0) * a) * (1 - b) + (g(0, 1) * (1 - a) + g(1, 1) * a) * b) / 255; };
function hair() {
  const C = [0, 1.685, -0.005], tris = []; let area = 0;
  const G = 48, R = new Float32Array(G * G * 2), cell = (d) => { const u = Math.min(G * 2 - 1, ((Math.atan2(d[0], d[2]) / Math.PI + 1) * G) | 0), v = Math.min(G - 1, (Math.acos(clamp(d[1], -1, 1)) / Math.PI * G) | 0); return v * G * 2 + u; };
  for (let t = 0; t < skin.length; t += 3) {
    const q = [skin[t], skin[t + 1], skin[t + 2]]; if (isBody(q)) continue;
    const p = q.map(pt); for (const x of p) { const d = sub(x, C), k = cell(unit(d)); if (len(d) < 0.16) R[k] = Math.max(R[k], len(d)); }
    const m = q.reduce((s, i) => s + tap(M.face_A_1, H.TEXCOORD_0[i * 2], H.TEXCOORD_0[i * 2 + 1], 0), 0) / 3; if (m < 0.35 || p[0][1] < 1.585) continue;
    const a = len(cross(sub(p[1], p[0]), sub(p[2], p[0]))) / 2 * smooth(0.3, 0.8, m); area += a; tris.push({ q, p, sum: area });
  }
  for (let k = 0; k < 2; k++) for (let i = 0; i < R.length; i++) if (!R[i]) { let s = 0, c = 0; for (const o of [-1, 1, -G * 2, G * 2]) if (R[i + o]) { s += R[i + o]; c++; } if (c) R[i] = s / c; }
  const COUNT = 6500, SEGM = 7, pos = [], nor = [], col = [], uv = [], idx = [], ws = [], headW = { [B.Head]: 1 };
  for (let s = 0; s < COUNT; s++) {
    const r = rnd() * area; let a = 0, b = tris.length - 1; while (a < b) { const m = (a + b) >> 1; if (tris[m].sum < r) a = m + 1; else b = m; }
    const T = tris[a]; let u = rnd(), v = rnd(); if (u + v > 1) { u = 1 - u; v = 1 - v; }
    let p = add(add(T.p[0], sub(T.p[1], T.p[0]), u), sub(T.p[2], T.p[0]), v); const n0 = unit(sub(p, C));
    const topness = smooth(0.35, 0.8, n0[1]), front = smooth(-0.1, 0.8, n0[2]), layer = Math.pow(rnd(), 0.8);
    // пучки: соседние пряди сходятся к одному направлению, как у мокрых волос
    const cx = noise(p[0] * 75, p[1] * 75, p[2] * 75) - 0.5, cy = noise(p[0] * 75 + 40, p[1] * 75, p[2] * 75) - 0.5;
    const L = mix(0.030, 0.076, topness) * (0.75 + 0.5 * rnd()) * mix(1, 0.8, front), lift = mix(0.04, 0.40, topness) * (0.6 + 0.8 * layer), part = p[0] > 0.022 ? 1 : -1;
    const want = [part * (0.35 + 0.25 * topness) + cx * 2.4, -0.42 * (1 - topness) - 0.1 + cy * 1.3, -1.0 + 0.35 * front];
    const w0 = (0.00085 + 0.0008 * rnd()) * mix(0.9, 1.25, topness), tint = clamp(0.25 + 0.75 * noise(p[0] * 60, p[1] * 60, p[2] * 60 + 9) + (rnd() - 0.5) * 0.7);
    let d = unit(add(n0, want, 0.55)); const first = pos.length / 3; let q = add(p, n0, -0.002);
    for (let k = 0; k <= SEGM; k++) {
      const t = k / SEGM, o = unit(sub(q, C)), side = unit(cross(d, o)), w = w0 * (1 - 0.82 * t * t) * (k ? 1 : 0.8);
      const soft = unit(add(o, d, -0.25)), sun = mix3([0.026, 0.014, 0.008], [0.25, 0.135, 0.060], clamp(tint * 0.55 + t * 0.55 * topness + 0.05) ** 1.5), root0 = 0.45 + 0.55 * smooth(0, 0.35, t) * (0.6 + 0.4 * layer);
      for (const e of [-1, 1]) { pos.push(...add(q, side, w * e)); nor.push(...unit(add(soft, side, e * 0.55))); col.push(sun[0] * root0, sun[1] * root0, sun[2] * root0); uv.push(e * 0.5 + 0.5, t); ws.push(headW); }
      if (k < SEGM) { const i = first + k * 2; idx.push(i, i + 1, i + 2, i + 1, i + 3, i + 2); }
      const tan = unit(sub(want, o.map((x) => x * dot(want, o)))); d = unit(add(add(mix3(d, tan, 0.42), o, lift * (0.55 - 0.95 * t)), [0, -1, 0], 0.12 + 0.2 * t));
      q = add(q, d, L / SEGM);
      const f = sub(q, C), min = (R[cell(unit(f))] || 0.09) + 0.0025 + layer * 0.011 * smooth(0, 0.5, t) * (0.4 + topness); if (len(f) < min) q = add(C, unit(f), min);
    }
  }
  const uvs = new Float32Array(uv);
  return { name: 'Hair', pos: new Float32Array(pos), nor: new Float32Array(nor), col: new Float32Array(col), uv: [uvs], idx: new Uint32Array(idx), ...packWeights(ws) };
}
const locks = hair();
const prims = [head, body, cloth, locks, eye, lash];
writeGlb(join(SRC, 'SurferRig.glb'), 'SurferRig', prims, BONES.map((b, i) => ({ name: 'B' + String(i).padStart(2, '0'), at: b.at })));
console.log('шорты', cloth.idx.length / 3, 'волосы', locks.idx.length / 3, 'кожа', (head.idx.length + body.idx.length) / 3, 'глаза', JSON.stringify(eyeInfo));

// --- Суставы для C++ ---
const mid = (a) => ['index_01_', 'pinky_01_'].map((n) => at(n + a)), v3 = (p) => `{${p.map((x) => +x.toFixed(5)).join(', ')}}`;
const palm = (s) => { const [i, p] = mid(s), w = at('hand_' + s), n = unit(cross(sub(i, w), sub(p, w))), th = sub(at('thumb_02_' + s), w); return dot(n, th) > 0 ? n : n.map((x) => -x); };
writeFileSync(join(ROOT, 'Source/CrestUnreal/Sim/HumanRest.h'), `#pragma once
// Создаётся Scripts/human.mjs: суставы человека в исходной стойке, метры, лицом к +Z, левая сторона — +X.
#include "Math.h"

namespace crest { namespace human {
enum Bone { ${BONES.map((b) => b.name).join(', ')}, BoneCount };
inline const V3 Rest[BoneCount] = { ${BONES.map((b) => v3(b.at)).join(', ')} };
/** Тыльная сторона ладони и направление пальцев, левая и правая рука */
inline const V3 PalmIn[2] = { ${v3(palm('l'))}, ${v3(palm('r'))} };
inline const V3 Knuckles[2] = { ${v3(at('middle_01_l'))}, ${v3(at('middle_01_r'))} };
}}
`);

// --- Текстуры ---
if (process.argv.includes('tex')) {
  const png = (name, d, k) => { const raw = Buffer.alloc(k * (k * 4 + 1)); for (let y = 0; y < k; y++) Buffer.from(d.buffer, y * k * 4, k * 4).copy(raw, y * (k * 4 + 1) + 1); const ch = (t, b) => { const o = Buffer.alloc(12 + b.length); o.writeUInt32BE(b.length, 0); o.write(t, 4, 'latin1'); b.copy(o, 8); o.writeUInt32BE(crc32(o.subarray(4, 8 + b.length)) >>> 0, 8 + b.length); return o; }, q = Buffer.alloc(13); q.writeUInt32BE(k, 0); q.writeUInt32BE(k, 4); q[8] = 8; q[9] = 6; writeFileSync(join(SRC, name + '.png'), Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), ch('IHDR', q), ch('IDAT', deflateSync(raw, { level: 5 })), ch('IEND', Buffer.alloc(0))])); };
  const sr = (x) => { x = clamp(x); return 255 * (x < 0.0031308 ? x * 12.92 : 1.055 * Math.pow(x, 1 / 2.4) - 0.055); };
  const joints = ['lowerarm_l', 'lowerarm_r', 'calf_l', 'calf_r'].map(at), nail = (u, v) => tap(M.HandAdjustment_Region, u, v, 1);
  /** Кожа в точке: линейный цвет и шероховатость */
  function paint(p, n, u, v, isHead, w) {
    const big = noise(p[0] * 9, p[1] * 9, p[2] * 9) - 0.5, mid2 = noise(p[0] * 38, p[1] * 38, p[2] * 38) - 0.5, small = noise(p[0] * 190, p[1] * 190, p[2] * 190) - 0.5, grain = noise(p[0] * 700, p[1] * 700, p[2] * 700) - 0.5;
    // загар сильнее там, куда светит солнце: плечи, спина, верх лица
    const sun = clamp(0.5 + n[1] * 0.35 + smooth(0.6, 1.45, p[1]) * 0.3 - 0.15);
    let c = mix3([0.360, 0.196, 0.120], [0.255, 0.121, 0.064], clamp(sun + big * 0.5)), rough = 0.46 + small * 0.10, red = 0.12 + mid2 * 0.22;
    for (const j of joints) red += 0.32 * smooth(0.075, 0.02, len(sub(p, j)));
    if (isHead) {
      const lips = tap(M.SkinAccentRegions_002, u, v, 0), nose = tap(M.SkinAccentRegions_002, u, v, 2), lid = tap(M.SkinAccentRegions_002, u, v, 1), cheek = tap(M.SkinAccentRegions_001, u, v, 0), ear = tap(M.SkinAccentRegions_001, u, v, 2);
      red += 0.5 * nose + 0.38 * cheek + 0.45 * ear;
      const frk = smooth(0.70, 0.80, noise(p[0] * 330 + 7, p[1] * 330, p[2] * 330)) * (nose + cheek) * 0.5; c = mix3(c, [0.17, 0.075, 0.035], frk * 0.5);
      // щетина: точки и синеватая тень
      const beard = clamp(Math.max(tap(M.face_D_1, u, v, 0), tap(M.face_D_1, u, v, 2) * 1.1, tap(M.face_H_1, u, v, 1), tap(M.face_G_1, u, v, 2) * 1.4, smooth(1.615, 1.585, p[1]) * smooth(0.03, 0.07, p[2]) * smooth(1.535, 1.56, p[1])) * (1 - lips) * smooth(1.66, 1.635, p[1]));
      c = mix3(c, [0.10, 0.062, 0.045], beard * (0.24 + 0.55 * smooth(0.6, 0.78, noise(p[0] * 1500, p[1] * 1500, p[2] * 1500)))); rough += beard * 0.08;
      // брови: косые волоски
      const br = tap(M.face_G_1, u, v, 1), st = noise(p[0] * 2300 - p[1] * 1500 * Math.sign(p[0]), p[1] * 420, 5); c = mix3(c, [0.030, 0.017, 0.010], smooth(0.12, 0.7, br) * (0.5 + 0.5 * smooth(0.3, 0.6, st)) * 0.9);
      // кожа под волосами
      const scalp = smooth(0.15, 0.75, tap(M.face_A_1, u, v, 0)) * smooth(1.575, 1.60, p[1]); c = mix3(c, [0.034, 0.020, 0.012], scalp * 0.93); rough += scalp * 0.2;
      c = mix3(c, [0.30, 0.105, 0.078], lips * 0.8); rough = mix(rough, 0.34, lips); c = mix3(c, [0.20, 0.085, 0.06], lid * 0.35);
    } else {
      const palmA = tap(M.HandAdjustment_Region, u, v, 0), sole = tap(M.HandAdjustment_Region, u, v, 2), light = Math.max(palmA, sole) * (1 - nail(u, v)); c = mix3(c, [0.40, 0.215, 0.15], light * 0.75); rough += light * 0.06;
      const nl = smooth(0.4, 0.8, tap(M.body_C_2, u, v, 1)); c = mix3(c, [0.56, 0.32, 0.25], nl * 0.8); rough = mix(rough, 0.26, nl);
      for (const s of [-1, 1]) { const d = len(sub(p, [0.104 * s, 1.322, p[2]])); if (p[2] > 0.05) c = mix3(c, [0.17, 0.066, 0.045], smooth(0.0145, 0.0095, d) * (0.75 + small)); }
      const nv = Math.hypot(p[0] * 1.5, p[1] - 1.055); if (p[2] > 0.05) c = mix3(c, [0.10, 0.042, 0.026], smooth(0.0095, 0.003, nv) * 0.85);
      const spots = smooth(0.79, 0.85, noise(p[0] * 210 + 3, p[1] * 210, p[2] * 210)) * smooth(1.2, 1.42, p[1]); c = mix3(c, [0.14, 0.06, 0.03], spots * 0.5);
      // волоски на голенях и предплечьях
      const fuzz = Math.max(smooth(0.52, 0.45, p[1]) * smooth(0.10, 0.17, p[1]), smooth(0.33, 0.39, Math.abs(p[0]))) * smooth(0.66, 0.8, noise(p[0] * 1100, p[1] * 170, p[2] * 1100)); c = mix3(c, [0.06, 0.032, 0.018], fuzz * 0.42 * (1 - light));
    }
    red = clamp(red, -0.1, 0.9); c = [c[0] * (1 + red * 0.10), c[1] * (1 - red * 0.27), c[2] * (1 - red * 0.25)];
    const k = 1 + small * 0.09 + grain * 0.12 + big * 0.08, cav = clamp(0.90 + 0.1 * smooth(0.2, 0.6, w), 0, 1); return [c[0] * k * cav ** 0.6, c[1] * k * cav, c[2] * k * cav, rough];
  }
  for (const [name, want] of [['T_Skin', false], ['T_SkinBody', true]]) {
    const K = 2048, d = new Uint8Array(K * K * 4), done = new Uint8Array(K * K);
    for (let t = 0; t < skin.length; t += 3) {
      const q = [skin[t], skin[t + 1], skin[t + 2]]; if (isBody(q) !== want) continue;
      const U = q.map((i) => [(H.TEXCOORD_0[i * 2] - (want ? 1 : 0)) * K, H.TEXCOORD_0[i * 2 + 1] * K]), P = q.map(pt), N = q.map(nr), S = q.map((i) => shade(i)[0]), den = (U[1][1] - U[2][1]) * (U[0][0] - U[2][0]) + (U[2][0] - U[1][0]) * (U[0][1] - U[2][1]); if (!den) continue;
      for (let y = Math.max(0, Math.floor(Math.min(U[0][1], U[1][1], U[2][1])) - 1); y <= Math.min(K - 1, Math.max(U[0][1], U[1][1], U[2][1]) + 1); y++) for (let x = Math.max(0, Math.floor(Math.min(U[0][0], U[1][0], U[2][0])) - 1); x <= Math.min(K - 1, Math.max(U[0][0], U[1][0], U[2][0]) + 1); x++) {
        const X = x + 0.5, Y = y + 0.5, a = ((U[1][1] - U[2][1]) * (X - U[2][0]) + (U[2][0] - U[1][0]) * (Y - U[2][1])) / den, b = ((U[2][1] - U[0][1]) * (X - U[2][0]) + (U[0][0] - U[2][0]) * (Y - U[2][1])) / den, c = 1 - a - b, inside = Math.min(a, b, c) >= 0, o = y * K + x;
        if (Math.min(a, b, c) < -0.6 || done[o] === 2 || (done[o] && !inside)) continue;
        const f = (Q) => [0, 1, 2].map((e) => Q[0][e] * a + Q[1][e] * b + Q[2][e] * c), r = paint(f(P), unit(f(N)), X / K, Y / K, !want, S[0] * a + S[1] * b + S[2] * c);
        done[o] = inside ? 2 : 1; d[o * 4] = sr(r[0]); d[o * 4 + 1] = sr(r[1]); d[o * 4 + 2] = sr(r[2]); d[o * 4 + 3] = 255 * clamp(r[3]);
      }
    }
    // запас цвета за швами
    for (let k = 0; k < 6; k++) { const was = done.slice(); for (let y = 1; y < K - 1; y++) for (let x = 1; x < K - 1; x++) { const o = y * K + x; if (was[o]) continue; for (const s of [-1, 1, -K, K]) if (was[o + s]) { d.copyWithin(o * 4, (o + s) * 4, (o + s) * 4 + 4); done[o] = 1; break; } } }
    png(name, d, K);
  }
  { // глаз: белок с сосудами, серо-голубая радужка, зрачок
    const K = 512, d = new Uint8Array(K * K * 4), iris = 0.47;
    for (let y = 0; y < K; y++) for (let x = 0; x < K; x++) {
      const X = (x / K - 0.5) / 0.48, Y = (y / K - 0.5) / 0.48, r = Math.hypot(X, Y), o = (y * K + x) * 4, s = [0, 1, 2].map((e) => (tap(M.EyeSclera_D, 0.5 + X * 0.36, 0.5 + Y * 0.36, e)) ** 2.2);
      const q = r / iris, i = [0, 1, 2].map((e) => (tap(M.Iris001_01_D, 0.5 + X / iris * 0.46, 0.5 + Y / iris * 0.46, e)) ** 2.2), l = (i[0] + i[1] + i[2]) / 3, blue = mix3([l * 4.2, l * 3.9, l * 2.6], [l * 2.1, l * 4.0, l * 4.9], smooth(0.42, 0.7, q)).map((v) => v * mix(1, 0.22, smooth(0.8, 1, q)));
      let c = mix3(blue, s.map((v) => v * 0.8), smooth(0.96, 1.06, q)); c = mix3([0.002, 0.002, 0.002], c, smooth(0.30, 0.35, q));
      d[o] = sr(c[0]); d[o + 1] = sr(c[1]); d[o + 2] = sr(c[2]); d[o + 3] = 255;
    }
    png('T_Eye', d, K);
  }
}

// --- Просмотр без Unreal: Saved/human.png ---
{
  const tint = (p, file) => { const m = readPng(join(SRC, file + '.png')), c = new Float32Array(p.pos.length); for (let i = 0; i < p.pos.length / 3; i++) for (let e = 0; e < 3; e++) c[i * 3 + e] = tap(m, p.uv[0][i * 2], p.uv[0][i * 2 + 1], e) ** 2.2 * 1.6; return { ...p, col: c }; };
  const list = [tint(head, 'T_Skin'), tint(body, 'T_SkinBody'), tint(eye, 'T_Eye'), { ...cloth, col: cloth.col.map((v, i) => v * [0.55, 0.01, 0.03][i % 3]) }, { ...locks, col: locks.col.map((v) => v * 1.6) }, lash];
  render(join(ROOT, 'Saved/human.png'), list, [{ yaw: 0.35, at: [0, 0.9, 0], span: 1.9 }, { yaw: Math.PI - 0.5, at: [0, 0.9, 0], span: 1.9 }, { yaw: 0.45, at: [0, 1.67, 0.03], span: 0.3 }, { yaw: 2.7, at: [0, 0.80, 0], span: 0.62 }], 640);
}
