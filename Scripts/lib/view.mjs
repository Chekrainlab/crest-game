// Простой просмотр моделей без видеокарты: треугольники → картинка PNG
import { writeFileSync } from 'node:fs';
import { deflateSync, crc32 } from 'node:zlib';
export function savePng(path, w, h, rgb) {
  const raw = Buffer.alloc(h * (w * 3 + 1));
  for (let y = 0; y < h; y++) Buffer.from(rgb.buffer, y * w * 3, w * 3).copy(raw, y * (w * 3 + 1) + 1);
  const chunk = (t, d) => { const b = Buffer.alloc(12 + d.length); b.writeUInt32BE(d.length, 0); b.write(t, 4, 'latin1'); d.copy(b, 8); b.writeUInt32BE(crc32(b.subarray(4, 8 + d.length)) >>> 0, 8 + d.length); return b; };
  const q = Buffer.alloc(13); q.writeUInt32BE(w, 0); q.writeUInt32BE(h, 4); q[8] = 8; q[9] = 2;
  writeFileSync(path, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', q), chunk('IDAT', deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]));
}
/** parts: [{pos, idx, nor, col?}]; views: [{yaw, pitch, at:[x,y,z], span}] в ряд */
export function render(path, parts, views, S = 600) {
  const W = S * views.length, img = new Uint8Array(W * S * 3).fill(120), zb = new Float32Array(W * S).fill(-1e9);
  views.forEach((v, vi) => {
    const cy = Math.cos(v.yaw), sy = Math.sin(v.yaw), cp = Math.cos(v.pitch || 0), sp = Math.sin(v.pitch || 0), k = S / v.span;
    const rot = (x, y, z) => { const a = x * cy - z * sy, c = x * sy + z * cy; return [a, y * cp - c * sp, y * sp + c * cp]; };
    for (const p of parts) for (let t = 0; t < p.idx.length; t += 3) {
      const q = [0, 1, 2].map((e) => { const i = p.idx[t + e] * 3, r = rot(p.pos[i] - v.at[0], p.pos[i + 1] - v.at[1], p.pos[i + 2] - v.at[2]), n = rot(p.nor[i], p.nor[i + 1], p.nor[i + 2]); return [S / 2 + r[0] * k, S / 2 - r[1] * k, r[2], n, i]; });
      const [A, B, C] = q, den = (B[1] - C[1]) * (A[0] - C[0]) + (C[0] - B[0]) * (A[1] - C[1]); if (Math.abs(den) < 1e-9) continue;
      const x0 = Math.max(0, Math.floor(Math.min(A[0], B[0], C[0]))), x1 = Math.min(S - 1, Math.ceil(Math.max(A[0], B[0], C[0]))), y0 = Math.max(0, Math.floor(Math.min(A[1], B[1], C[1]))), y1 = Math.min(S - 1, Math.ceil(Math.max(A[1], B[1], C[1])));
      for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) {
        const a = ((B[1] - C[1]) * (x - C[0]) + (C[0] - B[0]) * (y - C[1])) / den, b = ((C[1] - A[1]) * (x - C[0]) + (A[0] - C[0]) * (y - C[1])) / den, c = 1 - a - b;
        if (a < 0 || b < 0 || c < 0) continue;
        const z = a * A[2] + b * B[2] + c * C[2], o = y * W + x + vi * S; if (z <= zb[o]) continue; zb[o] = z;
        const n = [0, 1, 2].map((e) => a * A[3][e] + b * B[3][e] + c * C[3][e]), l = Math.hypot(...n) || 1, li = 0.28 + 0.72 * Math.max(0, (n[0] * 0.45 + n[1] * 0.6 + n[2] * 0.66) / l);
        for (let e = 0; e < 3; e++) { const cc = p.col ? a * p.col[A[4] + e] + b * p.col[B[4] + e] + c * p.col[C[4] + e] : 0.6; img[o * 3 + e] = Math.min(255, 255 * Math.pow(Math.max(0, cc * li), 1 / 2.2)); }
      }
    }
  });
  savePng(path, W, S, img);
}
