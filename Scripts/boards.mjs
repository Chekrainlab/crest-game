// Модели «рыбы» и лонгборда: node Scripts/boards.mjs → Source_Assets/Fish.glb, Longboard.glb
// Размеры те же, что в физике: Source/CrestUnreal/Sim/Board.h, BoardParams::Of. Потом CREST_ONLY=Fish,Longboard Scripts/build.sh
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { writeGlb } from './lib/out.mjs';
const SRC = join(dirname(fileURLToPath(import.meta.url)), '..', 'Source_Assets'), RINGS = 130, SIDES = 72;
const lin = (h) => [1, 3, 5].map((i) => { const c = parseInt(h.slice(i, i + 2), 16) / 255; return c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4; });
const CREAM = lin('#F4EFE4'), DARK = lin('#123A47'), TEAL = lin('#1C9C9A'), SUN = lin('#FFC23D'), WOOD = lin('#C58A4C'), GRAIN = lin('#A66E38'), RED = lin('#A8281F');

const BOARDS = {
  Fish: { length: 1.7, width: 0.54, thickness: 0.064, nose: 0.15, tail: 0.03, fin: 0.026, finX: -0.6, round: 0.55, end: 0.62, fish: true,
    // Бирюзовая палуба, две солнечные полосы вдоль, кремовые борта
    paint: (t, s, top) => { const a = Math.abs(s); if (!top || a > 0.84) return CREAM; if (t < -0.42 && t > -0.80 && a < 0.62) return DARK; return a > 0.16 && a < 0.27 ? SUN : a > 0.80 ? SUN : TEAL; } },
  Longboard: { length: 2.75, width: 0.58, thickness: 0.075, nose: 0.24, tail: 0.06, fin: 0.036, finX: -1.05, round: 1, end: 0.6, fish: false,
    // Дерево с прожилками, тёмная рейка посередине, красные нос и хвост
    paint: (t, s, top) => { const a = Math.abs(s); if (!top || a > 0.88) return CREAM; if (t > 0.74 || t < -0.90) return RED; if (t > 0.715 || t < -0.878 || a > 0.83) return CREAM; if (a < 0.035) return DARK; return Math.sin(s * 34 + 1.6 * Math.sin(t * 5 + s * 3)) > 0.55 ? GRAIN : WOOD; } },
};

function build(name, b) {
  const rocker = (x) => { const t = (2 * x) / b.length; return (t > 0 ? b.nose : b.tail) * Math.abs(t) ** 2.4; };
  const half = (t) => {
    const w = b.width / 2;
    if (t <= 0) return w * (1 - (1 - b.end) * (-t) ** 2.6);
    const sharp = Math.max(0, 1 - t ** 2.1) ** 0.8, blunt = Math.sqrt(Math.max(0, 1 - t ** 4.5));
    return w * (sharp + (blunt - sharp) * b.round);
  };
  const pos = [], col = [], idx = [];
  for (let i = 0; i <= RINGS; i++) {
    const t = -Math.cos((i / RINGS) * Math.PI), x = (t * b.length) / 2, w = Math.max(0.004, half(t)), thick = b.thickness * Math.max(0.12, Math.max(0, 1 - Math.abs(t) ** 3.2) ** 0.6);
    for (let k = 0; k < SIDES; k++) {
      const a = (k / SIDES) * Math.PI * 2, cz = Math.cos(a), cy = Math.sin(a), z = Math.sign(cz) * Math.abs(cz) ** 0.55 * w;
      const y = rocker(x) - b.thickness / 2 + thick * (cy > 0 ? 0.42 + 0.58 * cy ** 0.8 : 0.42 * (1 - (-cy) ** 0.45));
      const nx = b.fish && t < -0.86 ? x + ((-t - 0.86) / 0.14) * 0.13 * (1 - Math.abs(z) / w) : x;
      pos.push(nx, y, z); col.push(...b.paint(t, z / w, cy > 0.02));
    }
  }
  for (let i = 0; i < RINGS; i++) for (let k = 0; k < SIDES; k++) { const a = i * SIDES + k, c = i * SIDES + ((k + 1) % SIDES), d = a + SIDES, e = c + SIDES; idx.push(a, d, c, c, d, e); }
  for (const end of [0, RINGS]) for (let k = 1; k < SIDES - 1; k++) idx.push(end * SIDES, end * SIDES + k, end * SIDES + k + 1);
  const fins = [];
  const fin = (x, z, h, l, cant) => { const y = rocker(x) - b.thickness / 2 + 0.004, out = Math.sign(z) * cant * h, p = [[x + l * 0.55, y, z], [x - l * 0.45, y, z], [x - l * 0.62, y - h, z + out], [x - l * 0.2, y - h * 0.82, z + out * 0.8]]; for (const i of [0, 1, 2, 0, 2, 3]) fins.push(...p[i]); };
  const s = Math.sqrt(b.fin / 0.03);
  if (b.fish) for (const k of [1, -1]) fin(b.finX + 0.02, k * b.width * 0.27, 0.13 * s, 0.17 * s, 0.12); else fin(b.finX, 0, 0.23, 0.21, 0);
  const prim = (n, P, C, I) => {
    const nor = new Float32Array(P.length), uv = new Float32Array(P.length / 3 * 2);
    for (let q = 0; q < I.length; q += 3) {
      const [a, c, d] = [I[q] * 3, I[q + 1] * 3, I[q + 2] * 3], u = [0, 1, 2].map((e) => P[c + e] - P[a + e]), v = [0, 1, 2].map((e) => P[d + e] - P[a + e]), m = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]];
      for (const o of [a, c, d]) for (let e = 0; e < 3; e++) nor[o + e] += m[e];
    }
    for (let o = 0; o < P.length; o += 3) { const l = Math.hypot(nor[o], nor[o + 1], nor[o + 2]); if (l < 1e-12) { nor[o] = 0; nor[o + 1] = 1; nor[o + 2] = 0; } else for (let e = 0; e < 3; e++) nor[o + e] /= l; uv[o / 3 * 2] = P[o]; uv[o / 3 * 2 + 1] = P[o + 2]; }
    return { name: n, pos: new Float32Array(P), nor, col: new Float32Array(C), uv: [uv], idx: new Uint32Array(I) };
  };
  writeGlb(join(SRC, name + '.glb'), name, [prim('Board', pos, col, idx), prim('Fins', fins, fins.map(() => 0.02), fins.slice(0, fins.length / 3).map((_, i) => i))]);
}
for (const [n, b] of Object.entries(BOARDS)) build(n, b);
