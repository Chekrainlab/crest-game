// Запись .glb со скелетом
import { writeFileSync } from 'node:fs';
/** bones — [{ name, at }]: плоский скелет под общим корнем, без поворотов; до восьми костей на точку */
export function writeGlb(path, name, prims, bones) {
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
    (p.joint ?? []).forEach((j, i) => { at['JOINTS_' + i] = add(j, 'VEC4', 34962); at['WEIGHTS_' + i] = add(p.weight[i], 'VEC4', 34962); });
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
  writeFileSync(path, Buffer.concat([head, j, bh, ...chunks]));
  console.log(name, prims.map((p) => `${p.name}: ${p.idx.length / 3} tris`).join(', '));
}
