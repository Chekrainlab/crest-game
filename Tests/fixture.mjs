// Эталон из браузерной игры для Tests/sim_test.cpp. Запуск из папки crest-surf: node ../crest-unreal/Tests/fixture.mjs
import { createRequire } from 'node:module';
import { writeFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
const HERE = dirname(fileURLToPath(import.meta.url));
createRequire(join(process.cwd(), 'package.json'));
const { createServer } = await import(pathToFileURL(join(process.cwd(), 'node_modules/vite/dist/node/index.js')).href);
const server = await createServer({ root: process.cwd(), server: { middlewareMode: true, hmr: false, ws: false }, appType: 'custom', logLevel: 'error' });
const [{ BOARDS }, { SPOTS, spotWave }, { Session }, { Surfboard }, { WaveModel, WaveSample }, { DemoRider }] = await Promise.all(
  ['/src/config/boards.ts', '/src/config/spots.ts', '/src/game/session.ts', '/src/physics/surfboard.ts', '/src/wave/model.ts', '/src/game/demo.ts'].map((p) => server.ssrLoadModule(p)));
const out = [], put = (...a) => out.push(a.map((v) => (typeof v === 'number' ? v.toPrecision(17) : v)).join(' '));
const PH = { paddle: 0, popup: 1, ride: 2, fall: 3, done: 4 };
for (const H of [6, 9]) {
  const model = new WaveModel(spotWave(SPOTS.giant, H)), s = new WaveSample();
  let seed = 7; const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  for (let i = 0; i < 4000; i++) {
    const t = rnd() * 32; model.setTime(t);
    const p = { x: model.state.crestX + (rnd() * 8 - 4) * H * (i % 4 ? 1 : 6), y: (rnd() * 1.6 - 0.3) * H, z: (rnd() * 2 - 1) * 200 };
    model.sampleWave(p, t, s);
    put('W', H, t, p.x, p.y, p.z, s.point.x, s.point.y, s.point.z, s.normal.x, s.normal.y, s.normal.z, s.velocity.x, s.velocity.y, s.velocity.z, s.distance, s.stage);
  }
  // Заезды: автопилот и «клавиши». Команды записываем, состояние — раз в 12 шагов
  for (const mode of [0, 1]) for (const side of [1, -1]) {
    const m = new WaveModel(spotWave(SPOTS.giant, H)), b = new Surfboard(BOARDS.short), ses = new Session(m, b), demo = new DemoRider(), dt = 1 / 120;
    const c = { lean: 0, trim: 0, action: false, crouch: false, pressed: false };
    let t = ses.start(side), can = 0, key = 0; demo.reset(2);
    put('R', H, side, mode, t);
    for (let i = 0; i < 6000 && ses.phase !== 'done'; i++) {
      m.setTime(t);
      if (mode === 0) demo.drive(dt, b, m, ses, c);
      else {
        if (ses.canStand) can += dt;
        const h = ses.heightOnWave + (b.velocity.y * 0.15) / H;
        if (h > 0.62) key = -side; else if (h < 0.25) key = side;
        if (ses.phase !== 'ride') key = 0;
        c.lean += (key - c.lean) * (1 - Math.exp(-dt / 0.04)); c.trim = 0; c.crouch = false; c.action = ses.phase === 'paddle'; c.pressed = can > 0.15;
      }
      ses.control(c); b.step(m, t, dt); t += dt; ses.update(t, dt);
      put('S', c.lean, c.trim, +c.action, +c.crouch, +c.pressed, b.position.x, b.position.y, b.position.z, b.orientation.x, b.orientation.y, b.orientation.z, b.orientation.w, b.load, PH[ses.phase], ses.gap);
    }
    console.log('H', H, 'side', side, mode ? 'keys' : 'demo', ses.phase, ses.reason, 'ride', ses.rideTime.toFixed(2));
  }
}
writeFileSync(join(HERE, 'fixture.txt'), out.join('\n') + '\n');
await server.close(); process.exit(0);
