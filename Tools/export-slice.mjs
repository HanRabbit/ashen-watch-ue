// Export the sim boxes that matter for the concept/03 slice to JSON (sim metres, x east / z north / y up).
// usage: node export-slice.mjs <path-to-ashen-watch-threejs-repo> <out.json>
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
const [repo, out] = process.argv.slice(2);
const { createServer } = await import(pathToFileURL(path.join(repo, 'node_modules/vite/dist/node/index.js')).href);
const vite = await createServer({ root: repo, server: { middlewareMode: true, watch: null }, appType: 'custom', logLevel: 'error' });
try {
  const L = await vite.ssrLoadModule('/src/sim/level.ts');
  const inView = (b) => b.x1 > -12 && b.x0 < 32 && b.z1 > 6 && b.z0 < 32;
  const slim = (b) => ({ x0: b.x0, z0: b.z0, x1: b.x1, z1: b.z1, y0: b.y0 ?? 0, h: b.h, kind: b.kind, tag: b.tag ?? '' });
  const data = {
    units: 'metres; x east, z north, y up',
    camera: { pos: [-9.35, 1.75, 26.5], look: [15.8, 5.2, 15.3] },
    walls: L.WALLS.filter(inView).map(slim),
    slabs: L.SLABS.filter(inView).filter((s) => s.y0 > -1).map(slim),
    props: L.PROPS.filter(inView).map(slim),
    well: L.WELL, lamp: L.LAMP_POS,
    chapelDoor: slim(L.DOORS.chapelFront.box), stepRamp: L.STEP_RAMP,
  };
  fs.writeFileSync(out, JSON.stringify(data));
  console.log(Object.fromEntries(['walls', 'slabs', 'props'].map((k) => [k, data[k].length])));
} finally { await vite.close(); }
