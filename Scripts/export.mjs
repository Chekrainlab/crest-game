// Выгрузка моделей из браузерной игры для Unreal. Запуск из папки crest-surf:
//   node ../crest-unreal/Scripts/export.mjs        — всё (около 15 с, долго считается берег)
//   node ../crest-unreal/Scripts/export.mjs rig    — только сетка воды, частицы, сёрфер и доска
import { mkdirSync, writeFileSync } from 'node:fs';
import { deflateSync, crc32 } from 'node:zlib';
import { join, dirname } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const OUT = join(dirname(fileURLToPath(import.meta.url)), '..', 'Source_Assets'), ONLY_RIG = process.argv[2] === 'rig';
mkdirSync(OUT, { recursive: true });
const { createServer } = await import(pathToFileURL(join(process.cwd(), 'node_modules/vite/dist/node/index.js')).href);
const server = await createServer({ root: process.cwd(), server: { middlewareMode: true, hmr: false, ws: false }, appType: 'custom', logLevel: 'error' });
const T = await server.ssrLoadModule('three');

// --- Запись файлов ---
/** bones — [{ name, at: [x, y, z] }]: плоский скелет под общим корнем, без поворотов */
function glb(name, prims, bones) {
  const chunks = [], views = [], acc = [], prim = [], materials = [];
  let off = 0;
  const add = (arr, type, target, minmax) => {
    const b = Buffer.from(arr.buffer, arr.byteOffset, arr.byteLength), n = type === 'SCALAR' ? 1 : type === 'MAT4' ? 16 : +type.slice(3), pad = (4 - (b.length % 4)) % 4;
    views.push({ buffer: 0, byteOffset: off, byteLength: b.length, ...(target ? { target } : {}) });
    const a = { bufferView: views.length - 1, componentType: arr instanceof Uint32Array ? 5125 : arr instanceof Uint16Array ? 5123 : 5126, count: arr.length / n, type };
    if (minmax) { a.min = [1e9, 1e9, 1e9]; a.max = [-1e9, -1e9, -1e9]; for (let i = 0; i < arr.length; i++) { a.min[i % 3] = Math.min(a.min[i % 3], arr[i]); a.max[i % 3] = Math.max(a.max[i % 3], arr[i]); } }
    chunks.push(b, Buffer.alloc(pad)); off += b.length + pad;
    acc.push(a);
    return acc.length - 1;
  };
  for (const p of prims) {
    const at = { POSITION: add(p.pos, 'VEC3', 34962, true), NORMAL: add(p.nor, 'VEC3', 34962) };
    (p.uv ?? []).forEach((u, i) => { at['TEXCOORD_' + i] = add(u, 'VEC2', 34962); });
    if (p.col) at.COLOR_0 = add(p.col, 'VEC3', 34962);
    if (p.joint) { at.JOINTS_0 = add(p.joint, 'VEC4', 34962); at.WEIGHTS_0 = add(p.weight, 'VEC4', 34962); }
    materials.push({ name: p.name, doubleSided: true });
    prim.push({ attributes: at, indices: add(p.idx, 'SCALAR', 34963), material: materials.length - 1 });
  }
  const json = { asset: { version: '2.0' }, scene: 0, scenes: [{ nodes: [0] }], nodes: [{ mesh: 0, name }], meshes: [{ name, primitives: prim }], materials, accessors: acc, bufferViews: views };
  if (bones) {
    json.nodes[0].skin = 0;
    json.scenes[0].nodes.push(1);
    json.nodes.push({ name: 'Root', children: bones.map((_, i) => i + 2) }, ...bones.map((b) => ({ name: b.name, translation: b.at })));
    const inv = new Float32Array((bones.length + 1) * 16);
    [[0, 0, 0], ...bones.map((b) => b.at)].forEach((p, i) => inv.set([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -p[0], -p[1], -p[2], 1], i * 16));
    json.skins = [{ joints: [1, ...bones.map((_, i) => i + 2)], skeleton: 1, inverseBindMatrices: add(inv, 'MAT4') }];
  }
  json.buffers = [{ byteLength: off }];
  let j = Buffer.from(JSON.stringify(json)); j = Buffer.concat([j, Buffer.alloc((4 - (j.length % 4)) % 4, 32)]);
  const head = Buffer.alloc(20), bh = Buffer.alloc(8);
  head.writeUInt32LE(0x46546c67, 0); head.writeUInt32LE(2, 4); head.writeUInt32LE(28 + j.length + off, 8); head.writeUInt32LE(j.length, 12); head.writeUInt32LE(0x4e4f534a, 16);
  bh.writeUInt32LE(off, 0); bh.writeUInt32LE(0x004e4942, 4);
  writeFileSync(join(OUT, name + '.glb'), Buffer.concat([head, j, bh, ...chunks]));
  console.log(name, prims.map((p) => `${p.name}: ${p.idx.length / 3} tris`).join(', '));
}
function png(name, data, size) {
  const raw = Buffer.alloc(size * (size * 4 + 1));
  for (let y = 0; y < size; y++) Buffer.from(data.buffer, data.byteOffset + y * size * 4, size * 4).copy(raw, y * (size * 4 + 1) + 1);
  const chunk = (t, d) => { const b = Buffer.alloc(12 + d.length); b.writeUInt32BE(d.length, 0); b.write(t, 4, 'latin1'); d.copy(b, 8); b.writeUInt32BE(crc32(b.subarray(4, 8 + d.length)) >>> 0, 8 + d.length); return b; };
  const h = Buffer.alloc(13); h.writeUInt32BE(size, 0); h.writeUInt32BE(size, 4); h[8] = 8; h[9] = 6;
  writeFileSync(join(OUT, name + '.png'), Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', h), chunk('IDAT', deflateSync(raw, { level: 6 })), chunk('IEND', Buffer.alloc(0))]));
}
const smooth = (a, b, x) => { const t = Math.min(1, Math.max(0, (x - a) / (b - a))); return t * t * (3 - 2 * t); };
const [{ BOARDS }, { SPOTS }, { SurferMesh }, { BoardMesh }, { BIND, J }] = await Promise.all(['/src/config/boards.ts', '/src/config/spots.ts', '/src/surfer/surferMesh.ts', '/src/render/boardMesh.ts', '/src/surfer/skeleton.ts'].map((p) => server.ssrLoadModule(p)));

// --- Сетка воды: в UV0 место на профиле u и сдвиг вдоль гребня, в UV1 шаги; форму даёт Shaders/Wave.ush ---
{
  const DETAIL = 11, us = [], zs = [0], far = [];
  for (let d = 0, st = 1 / DETAIL; d < 520; st *= 1.11) { d += st; far.push(d); }
  far.slice().reverse().forEach((d) => us.push(-d));
  for (let i = 0; i <= 22 * DETAIL; i++) us.push(i / DETAIL);
  far.forEach((d) => us.push(22 + d));
  for (let d = 0, st = 0.28; d < 9000;) { d += st; if (d > 45) st *= 1.045; zs.push(d); zs.unshift(-d); }
  const nu = us.length, nz = zs.length, n = nu * nz, pos = new Float32Array(n * 3), nor = new Float32Array(n * 3), uv0 = new Float32Array(n * 2), uv1 = new Float32Array(n * 2), idx = new Uint32Array((nu - 1) * (nz - 1) * 6);
  const gap = (a, i) => (a[Math.min(a.length - 1, i + 1)] - a[Math.max(0, i - 1)]) / 2;
  for (let j = 0, o = 0; j < nz; j++) for (let i = 0; i < nu; i++, o++) {
    pos.set([us[i] * 9, 0, zs[j]], o * 3); nor[o * 3 + 1] = 1; uv0.set([us[i], zs[j]], o * 2); uv1.set([gap(us, i), gap(zs, j)], o * 2);
  }
  let k = 0;
  for (let j = 0; j < nz - 1; j++) for (let i = 0; i < nu - 1; i++) { const a = j * nu + i, b = a + 1, q = a + nu, d = q + 1; idx.set([a, q, b, b, q, d], k); k += 6; }
  glb('Grid', [{ name: 'Water', pos, nor, uv: [uv0, uv1], idx }]);
}

// --- Карточки брызг: UV0 — угол, UV1 — номер частицы (столбец, строка) ---
{
  const N = 12288, pos = new Float32Array(N * 12), nor = new Float32Array(N * 12), uv0 = new Float32Array(N * 8), uv1 = new Float32Array(N * 8), idx = new Uint32Array(N * 6);
  for (let i = 0; i < N; i++) {
    [[0, 0], [1, 0], [1, 1], [0, 1]].forEach(([x, y], m) => { const o = i * 4 + m; pos.set([x * 0.5, y * 0.5, i * 0.01], o * 3); nor[o * 3 + 2] = 1; uv0.set([x, y], o * 2); uv1.set([i % 128, Math.floor(i / 128)], o * 2); });
    idx.set([0, 1, 2, 0, 2, 3].map((m) => i * 4 + m), i * 6);
  }
  glb('Quads', [{ name: 'Quads', pos, nor, uv: [uv0, uv1], idx }]);
}

// --- Сёрфер в стойке привязки, с костями ---
{
  const g = new SurferMesh().mesh.geometry, P = g.attributes.position, n = P.count, all = Array.from(g.index.array);
  const uv0 = new Float32Array(n * 2), uv1 = new Float32Array(n * 2), joint = Uint16Array.from(g.attributes.skinIndex.array, (b) => b + 1);
  for (let i = 0; i < n; i++) { uv0.set([P.array[i * 3], P.array[i * 3 + 1]], i * 2); uv1[i * 2] = P.array[i * 3 + 2]; if (P.array[i * 3 + 1] === undefined) throw new Error('mesh'); }
  const FROM = ['pelvis', 'chest', 'neck', 'shL', 'shR', 'elL', 'elR', 'hpL', 'hpR', 'knL', 'knR', 'anL', 'anR'];
  glb('SurferRig', g.groups.map((gr, i) => {
    const map = new Map(), id = all.slice(gr.start, gr.start + gr.count).map((q) => { if (!map.has(q)) map.set(q, map.size); return map.get(q); }), keys = [...map.keys()];
    const pick = (src, w, C = Float32Array) => { const o = new C(keys.length * w); keys.forEach((q, r) => { for (let e = 0; e < w; e++) o[r * w + e] = src[q * w + e]; }); return o; };
    return { name: ['Skin', 'Cloth', 'Hair', 'Eye'][i], pos: pick(P.array, 3), nor: pick(g.attributes.normal.array, 3), col: pick(g.attributes.color.array, 3), uv: [pick(uv0, 2), pick(uv1, 2)], joint: pick(joint, 4, Uint16Array), weight: pick(g.attributes.skinWeight.array, 4), idx: new Uint32Array(id) };
  }), FROM.map((k, i) => ({ name: 'B' + String(i).padStart(2, '0'), at: BIND[J[k]].toArray() })));
  const prims = new BoardMesh(BOARDS.short).group.children.map((ch, i) => {
    const e = ch.geometry, q = e.attributes.position.count, uv = new Float32Array(q * 2), cc = e.attributes.color ? new Float32Array(e.attributes.color.array) : new Float32Array(q * 3).fill(0.02);
    for (let r = 0; r < q; r++) uv.set([e.attributes.position.getX(r), e.attributes.position.getZ(r)], r * 2);
    return { name: i ? 'Fins' : 'Board', pos: new Float32Array(e.attributes.position.array), nor: new Float32Array(e.attributes.normal.array), col: cc, uv: [uv], idx: e.index ? new Uint32Array(e.index.array) : Uint32Array.from({ length: q }, (_, r) => r) };
  });
  glb('Shortboard', prims);
}

if (!ONLY_RIG) {
// --- Берег: горы с размывом водой ---
{
  const NX = 520, NZ = 860, X0 = 330, Z0 = -900, CELL = 7, h = new Float32Array(NX * NZ);
  let sd = 11; const rnd = () => (sd = (sd * 16807) % 2147483647) / 2147483647;
  const lat = Array.from({ length: 65536 }, rnd), val = (x, y) => { const ix = Math.floor(x), iy = Math.floor(y), a = x - ix, b = y - iy, u = a * a * (3 - 2 * a), v = b * b * (3 - 2 * b), at = (p, q) => lat[((q & 255) << 8) | (p & 255)]; return (at(ix, iy) * (1 - u) + at(ix + 1, iy) * u) * (1 - v) + (at(ix, iy + 1) * (1 - u) + at(ix + 1, iy + 1) * u) * v; };
  const ridge = (x, y) => { let sum = 0, a = 0.5, w = 1; for (let o = 0; o < 7; o++) { const n = (1 - Math.abs(val(x, y) * 2 - 1)) ** 2 * w; sum += n * a; w = Math.min(1, n * 1.7); x = x * 2.03 + 17; y = y * 2.03 + 5; a *= 0.5; } return sum; };
  const peaks = [[950, 1500, 760, 640], [1500, 2700, 1000, 820], [1900, 700, 800, 560], [1150, 4100, 900, 600], [2500, 1700, 1100, 900]];
  for (let j = 0; j < NZ; j++) for (let i = 0; i < NX; i++) {
    const x = X0 + i * CELL, z = Z0 + j * CELL, coast = 420 + 70 * val(z / 420, 3) + 40 * val(z / 130, 9) + Math.max(0, -z) * 0.25;
    let e = 0; for (const [px, pz, r, top] of peaks) { const d = Math.hypot(x - px, z - pz) / r; e += top * Math.exp(-d * d * 2.2); }
    const inland = x - coast, rise = smooth(40, 520, inland);
    h[j * NX + i] = inland < 0 ? inland * 0.06 : Math.min(4, inland * 0.075) + rise * (30 + e * (0.35 + 1.05 * ridge(x / 520, z / 520)));
  }
  // Капли дождя промывают овраги
  const g = (x, y) => { const ix = Math.floor(x), iy = Math.floor(y), a = x - ix, b = y - iy, o = iy * NX + ix, p = h[o], q = h[o + 1], r = h[o + NX], w = h[o + NX + 1]; return [(q - p) * (1 - b) + (w - r) * b, (r - p) * (1 - a) + (w - q) * a, p * (1 - a) * (1 - b) + q * a * (1 - b) + r * (1 - a) * b + w * a * b]; };
  for (let k = 0; k < 420000; k++) {
    let x = 2 + rnd() * (NX - 5), y = 2 + rnd() * (NZ - 5), dx = 0, dy = 0, sp = 1, wat = 1, sed = 0;
    for (let l = 0; l < 48; l++) {
      const ix = Math.floor(x), iy = Math.floor(y), a = x - ix, b = y - iy, [gx, gy, ho] = g(x, y);
      if (ho < 5) break;
      dx = dx * 0.08 - gx * 0.92; dy = dy * 0.08 - gy * 0.92; const L = Math.hypot(dx, dy) || 1; dx /= L; dy /= L;
      const nx = x + dx, ny = y + dy; if (nx < 1 || ny < 1 || nx > NX - 3 || ny > NZ - 3) break;
      const dh = g(nx, ny)[2] - ho, cap = Math.max(-dh, 0.02) * sp * wat * 3.2, o = iy * NX + ix;
      const put = sed > cap || dh > 0 ? (dh > 0 ? Math.min(dh, sed) : (sed - cap) * 0.3) : -Math.min((cap - sed) * 0.3, -dh);
      sed -= put; h[o] += put * (1 - a) * (1 - b); h[o + 1] += put * a * (1 - b); h[o + NX] += put * (1 - a) * b; h[o + NX + 1] += put * a * b;
      sp = Math.sqrt(Math.max(0, sp * sp - dh * 0.6)); wat *= 0.975; x = nx; y = ny;
    }
  }
  const n = NX * NZ, pos = new Float32Array(n * 3), nor = new Float32Array(n * 3), uv = new Float32Array(n * 2), uv1 = new Float32Array(n * 2), idx = new Uint32Array((NX - 1) * (NZ - 1) * 6), at = (i, j) => h[Math.min(NZ - 1, Math.max(0, j)) * NX + Math.min(NX - 1, Math.max(0, i))];
  for (let j = 0, o = 0; j < NZ; j++) for (let i = 0; i < NX; i++, o++) {
    const gx = (at(i + 1, j) - at(i - 1, j)) / (2 * CELL), gz = (at(i, j + 1) - at(i, j - 1)) / (2 * CELL), l = 1 / Math.hypot(gx, 1, gz), curve = at(i + 2, j) + at(i - 2, j) + at(i, j + 2) + at(i, j - 2) - 4 * at(i, j);
    pos.set([X0 + i * CELL, h[o], Z0 + j * CELL], o * 3); nor.set([-gx * l, l, -gz * l], o * 3); uv.set([(X0 + i * CELL) / 100, (Z0 + j * CELL) / 100], o * 2); uv1.set([Math.min(1, Math.max(0, 0.5 + curve / 60)), h[o] / 1000], o * 2);
  }
  let k = 0; for (let j = 0; j < NZ - 1; j++) for (let i = 0; i < NX - 1; i++) { const a = j * NX + i, b = a + 1, q = a + NX, d = q + 1; idx.set([a, q, b, b, q, d], k); k += 6; }
  glb('Land', [{ name: 'Land', pos, nor, uv: [uv, uv1], idx }]);
}

  const tex = await server.ssrLoadModule('/src/render/textures.ts');
  png('T_Waves', tex.createWaveTexture(1024).image.data, 1024); png('T_Foam', tex.createFoamTexture(1024).image.data, 1024);
}
writeFileSync(join(OUT, 'scene.json'), JSON.stringify({ sun: SPOTS.giant.look.sunDirection }, null, 1));
await server.close();
process.exit(0);
