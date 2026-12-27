// Чтение .glb: первая сетка со скелетом
import { readFileSync } from 'node:fs';
export function readGlb(path) {
  const b = readFileSync(path), jl = b.readUInt32LE(12), j = JSON.parse(b.subarray(20, 20 + jl)), base = 28 + jl;
  const N = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4, MAT4: 16 }, C = { 5121: [Uint8Array, 1], 5123: [Uint16Array, 2], 5125: [Uint32Array, 4], 5126: [Float32Array, 4] };
  const get = (i) => { const a = j.accessors[i], v = j.bufferViews[a.bufferView], [T, s] = C[a.componentType], n = N[a.type], st = v.byteStride || n * s, o = base + (v.byteOffset || 0) + (a.byteOffset || 0), out = new T(a.count * n), d = new DataView(b.buffer, b.byteOffset);
    for (let k = 0; k < a.count; k++) for (let e = 0; e < n; e++) { const p = o + k * st + e * s; out[k * n + e] = s === 1 ? d.getUint8(p) : s === 2 ? d.getUint16(p, true) : T === Float32Array ? d.getFloat32(p, true) : d.getUint32(p, true); }
    return a.normalized ? Float32Array.from(out, (v2) => v2 / (s === 1 ? 255 : 65535)) : out; };
  const prims = j.meshes[0].primitives.map((p) => ({ ...Object.fromEntries(Object.entries(p.attributes).map(([k, i]) => [k, get(i)])), idx: get(p.indices), material: p.material }));
  const sk = j.skins[0], m = get(sk.inverseBindMatrices), parent = new Map(); j.nodes.forEach((n, i) => n.children?.forEach((c) => parent.set(c, i)));
  const bones = sk.joints.map((n, i) => { const M = m.subarray(i * 16, i * 16 + 16), s = M[0] ** 2 + M[1] ** 2 + M[2] ** 2; return { name: j.nodes[n].name, parent: sk.joints.indexOf(parent.get(n)), at: [0, 1, 2].map((r) => -(M[r * 4] * M[12] + M[r * 4 + 1] * M[13] + M[r * 4 + 2] * M[14]) / s) }; });
  return { prims, bones };
}

// Чтение PNG 8 бит RGB/RGBA: { w, h, n, d }
import { inflateSync } from 'node:zlib';
export function readPng(path) {
  const b = readFileSync(path), w = b.readUInt32BE(16), h = b.readUInt32BE(20), n = b[25] === 6 ? 4 : 3, parts = [];
  for (let o = 8; o < b.length;) { const l = b.readUInt32BE(o), t = b.toString('latin1', o + 4, o + 8); if (t === 'IDAT') parts.push(b.subarray(o + 8, o + 8 + l)); o += 12 + l; }
  const r = inflateSync(Buffer.concat(parts)), st = w * n, d = new Uint8Array(st * h);
  for (let y = 0; y < h; y++) {
    const f = r[y * (st + 1)], i = y * (st + 1) + 1, o = y * st;
    for (let x = 0; x < st; x++) {
      const a = x >= n ? d[o + x - n] : 0, u = y ? d[o + x - st] : 0, c = x >= n && y ? d[o + x - st - n] : 0;
      let p = 0;
      if (f === 1) p = a; else if (f === 2) p = u; else if (f === 3) p = (a + u) >> 1; else if (f === 4) { const q = a + u - c, pa = Math.abs(q - a), pb = Math.abs(q - u), pc = Math.abs(q - c); p = pa <= pb && pa <= pc ? a : pb <= pc ? u : c; }
      d[o + x] = r[i + x] + p;
    }
  }
  return { w, h, n, d };
}
