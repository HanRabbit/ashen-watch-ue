#!/usr/bin/env node
/**
 * Regenerates the UE level data include and a dense oracle fixture directly
 * from /tmp/aw-clean at the pinned Three.js revision.
 *
 * Usage:
 *   node Tools/sim/level-oracle.mjs
 *   node Tools/sim/level-oracle.mjs --check
 *   node Tools/sim/level-oracle.mjs --source-root /path/to/ashen-watch
 *
 * ROLLDOWN_BIN can point at rolldown if it is not found beside the source checkout.
 * The script uses only Node built-ins and the bundled rolldown executable.
 */
import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const SCRIPT_DIR = path.dirname(fileURLToPath(import.meta.url));
const UE_ROOT = path.resolve(SCRIPT_DIR, '../..');
const PINNED_REVISION = 'a7de377916c5c39f15acfefe524a07599197eacd';
const SUPPORT_YS = [-3.25, -2.5, -1.5, -1, -0.5, 0, 0.45, 0.95, 2, 4, 10];
const FLOOR_CODES = new Map([['B1', 0], ['1F', 1], ['2F', 2]]);
const REGION_CODES = new Map([
  ['gatehouse', 0], ['courtyard', 1], ['platform', 2], ['chapel', 3],
  ['cellar', 4], ['passage', 5], ['store', 6], ['walk', 7], ['bridge', 8], ['gallery', 9],
]);

function usage() {
  console.error('usage: node Tools/sim/level-oracle.mjs [--check] [--source-root DIR] [--rolldown FILE]');
  process.exit(2);
}

function parseArgs(argv) {
  const options = { check: false, sourceRoot: process.env.ASH_LEVEL_SOURCE_ROOT ?? '/tmp/aw-clean', rolldown: process.env.ROLLDOWN_BIN ?? '' };
  for (let i = 0; i < argv.length; i++) {
    const arg = argv[i];
    if (arg === '--check') options.check = true;
    else if (arg === '--source-root') options.sourceRoot = argv[++i] ?? usage();
    else if (arg === '--rolldown') options.rolldown = argv[++i] ?? usage();
    else if (arg === '--help' || arg === '-h') usage();
    else throw new Error(`unknown argument: ${arg}`);
  }
  return options;
}

function findRolldown(explicit) {
  if (explicit) return explicit;
  const candidates = [
    path.resolve(UE_ROOT, '../ashen-watch/node_modules/.bin/rolldown'),
    path.resolve(UE_ROOT, 'node_modules/.bin/rolldown'),
  ];
  const found = candidates.find(existsSync);
  if (!found) throw new Error('rolldown not found; pass --rolldown or set ROLLDOWN_BIN');
  return found;
}

function runOrThrow(command, args, options = {}) {
  const result = spawnSync(command, args, { encoding: 'utf8', ...options });
  if (result.error) throw result.error;
  if (result.status !== 0) {
    throw new Error(`${command} ${args.join(' ')} failed (${result.status})\n${result.stdout ?? ''}${result.stderr ?? ''}`);
  }
  return result.stdout ?? '';
}

function assertPinnedRevision(sourceRoot) {
  const revision = runOrThrow('git', ['-C', sourceRoot, 'rev-parse', 'HEAD']).trim();
  if (revision !== PINNED_REVISION) {
    throw new Error(`source root must be ${PINNED_REVISION}; got ${revision}`);
  }
  return revision.slice(0, 7);
}

const harnessSource = (levelFile, baileyFile, northFile, courtFile) => `
export {
  AREAS, B1_Y, F2_Y, RAISED_Y, STAIRS, S1_SHAFT, S2_SHAFT, STEP_RAMP,
  CHAPEL_SLABS, PLATFORM_SLAB, B1_CEILINGS, DECK_SLABS, cutRect,
  regionAt, regionAt3, surfacesAt, supportY, groundY, ceilingY, floorCandidates,
} from ${JSON.stringify(levelFile)};
export {
  BAILEY_GROUND_Y, BAILEY_OUTLINE, BAILEY_WING_SEAM_Z, BAILEY_PORTAL,
  BAILEY_PORTAL_HEAD, baileyGroundContains, baileyCeilingY,
} from ${JSON.stringify(baileyFile)};
export {
  NORTH_OPENING, NORTH_WALK_BEARING, NORTH_OUTLINE, NORTH_ARCHES,
  northGroundContains, northCeilingY,
} from ${JSON.stringify(northFile)};
export { COURT_FOOTPRINT, MAIN_COURT, WEST_ARCH_HEADS } from ${JSON.stringify(courtFile)};
`;

async function loadOracle(sourceRoot, rolldown) {
  const sim = path.join(sourceRoot, 'src/sim');
  const forFile = (name) => {
    const file = path.join(sim, name);
    if (!existsSync(file)) throw new Error(`missing source file: ${file}`);
    return file;
  };
  const temp = await mkdtemp(path.join(tmpdir(), 'ashen-level-oracle-'));
  try {
    const harness = path.join(temp, 'harness.ts');
    const bundle = path.join(temp, 'harness.mjs');
    await writeFile(harness, harnessSource(
      forFile('level.ts'), forFile('baileyApron.ts'), forFile('northCourt.ts'), forFile('courtPlan.ts'),
    ));
    runOrThrow(rolldown, [harness, '-f', 'esm', '-o', bundle, '--platform', 'node', '--logLevel', 'silent'], { stdio: 'pipe' });
    return await import(pathToFileURL(bundle).href + '?v=' + Date.now());
  } finally {
    await rm(temp, { recursive: true, force: true });
  }
}

function num(value) {
  if (Object.is(value, -0)) return '0';
  if (Number.isFinite(value)) return String(value);
  if (value === Infinity) return 'Infinity';
  if (value === -Infinity) return '-Infinity';
  throw new Error(`non-finite generated value: ${value}`);
}

function goldenNum(value, infinityWord = 'inf') {
  if (value === Infinity) return infinityWord;
  if (value === -Infinity) return '-' + infinityWord;
  return num(value);
}

function rect(r) {
  return `{ ${num(r.x0)}, ${num(r.z0)}, ${num(r.x1)}, ${num(r.z1)} }`;
}

function floorEnum(value) {
  const name = value === '1F' ? 'F1' : value === '2F' ? 'F2' : value;
  return `EFloor::${name}`;
}

function floorCode(value) {
  if (value === null) return '-1';
  const code = FLOOR_CODES.get(value);
  if (code === undefined) throw new Error(`unknown floor: ${value}`);
  return String(code);
}

function regionCode(value) {
  const code = REGION_CODES.get(value);
  if (code === undefined) throw new Error(`unknown region: ${value}`);
  return String(code);
}

function generateData(L, revision) {
  const ground = [
    ...L.CHAPEL_SLABS.map((s) => ({ rect: s, y: s.h, floor: '1F' })),
    { rect: L.PLATFORM_SLAB, y: L.PLATFORM_SLAB.h, floor: '1F' },
    ...L.COURT_FOOTPRINT.flatMap((r) => L.cutRect(r, { ...L.S1_SHAFT, x1: L.MAIN_COURT.x1 }))
      .map((r) => ({ rect: r, y: 0, floor: '1F' })),
    { rect: { x0: -3.5, z0: -8.5, x1: 3.5, z1: 0 }, y: 0, floor: '1F' },
    { rect: L.AREAS.cellar, y: L.B1_Y, floor: 'B1' },
    { rect: L.AREAS.passage, y: L.B1_Y, floor: 'B1' },
    { rect: L.AREAS.store, y: L.B1_Y, floor: 'B1' },
    { rect: { x0: 8.4, z0: 2.5, x1: 10.0, z1: 28.5 }, y: L.F2_Y, floor: '2F' },
    { rect: L.AREAS.northWalk, y: L.F2_Y, floor: '2F' },
    { rect: { x0: -10.0, z0: 2.5, x1: -8.4, z1: 28.5 }, y: L.F2_Y, floor: '2F' },
    { rect: { x0: 8.4, z0: 19.5, x1: 13.5, z1: 21.0 }, y: L.F2_Y, floor: '2F' },
    { rect: { x0: 13.5, z0: 20.0, x1: 24.0, z1: 22.0 }, y: L.F2_Y, floor: '2F' },
  ];
  const northDeck = { x0: L.MAIN_COURT.x0, z0: 26.9, x1: L.MAIN_COURT.x1, z1: L.NORTH_OPENING.z1 };
  const northLimit = Math.max(...L.NORTH_OUTLINE.map((p) => p.z));
  const stairRuns = L.STAIRS.flatMap((stair, index) => stair.runs.map((run) => ({ stairIndex: index, run })));
  const stairLandings = L.STAIRS.flatMap((stair, index) => stair.landings.map((landing) => ({ stairIndex: index, landing })));
  const lines = [];
  lines.push('// Generated by Tools/sim/level-oracle.mjs. Do not edit by hand.');
  lines.push(`// Source: /tmp/aw-clean ${revision} src/sim/{level,baileyApron,northCourt,courtPlan}.ts`);
  lines.push('');
  lines.push('struct FRect { double X0; double Z0; double X1; double Z1; };');
  lines.push('struct FSupportSurface { FRect Rect; double Y; EFloor Floor; };');
  lines.push('struct FSlabSurface { FRect Rect; double Bottom; double Top; };');
  lines.push('struct FStairRun { int32 StairIndex; FRect Rect; bool bAxisX; double From; double To; };');
  lines.push('struct FStairLanding { int32 StairIndex; FRect Rect; double Y; };');
  lines.push('struct FStairInfo { double MidY; EFloor LowFloor; EFloor HighFloor; };');
  lines.push('struct FPoint2 { double X; double Z; };');
  lines.push('struct FArchProfile { double X0; double X1; FPoint2 Points[17]; };');
  lines.push('struct FArchHead { FRect Rect; double Bottom; };');
  lines.push('');
  lines.push(`static constexpr double RaisedY = ${num(L.RAISED_Y)};`);
  lines.push(`static constexpr double B1Y = ${num(L.B1_Y)};`);
  lines.push(`static constexpr double F2Y = ${num(L.F2_Y)};`);
  lines.push(`static constexpr double NorthWalkBearing = ${num(L.NORTH_WALK_BEARING)};`);
  lines.push(`static constexpr double BaileyGroundY = ${num(L.BAILEY_GROUND_Y)};`);
  lines.push(`static constexpr double BaileyWingSeamZ = ${num(L.BAILEY_WING_SEAM_Z)};`);
  lines.push(`static constexpr double BaileyPortalX0 = ${num(L.BAILEY_PORTAL.x0)};`);
  lines.push(`static constexpr double BaileyPortalX1 = ${num(L.BAILEY_PORTAL.x1)};`);
  lines.push(`static constexpr double BaileyPortalZ0 = ${num(L.BAILEY_PORTAL.z0)};`);
  lines.push(`static constexpr double BaileyPortalZ1 = ${num(L.BAILEY_PORTAL.z1)};`);
  lines.push(`static constexpr double BaileyPortalBearing = ${num(L.BAILEY_PORTAL.bearing)};`);
  lines.push(`static constexpr double BaileyZMin = ${num(L.BAILEY_OUTLINE[0].z)};`);
  lines.push(`static constexpr double BaileyMinX = ${num(L.BAILEY_OUTLINE[5].x)};`);
  lines.push(`static constexpr double BaileyMaxX = ${num(L.BAILEY_OUTLINE[0].x)};`);
  lines.push(`static constexpr double NorthLimit = ${num(northLimit)};`);
  lines.push(`static constexpr double NorthArchZ0 = ${num(L.NORTH_ARCHES[0].z0)};`);
  lines.push(`static constexpr double NorthArchZ1 = ${num(L.NORTH_ARCHES[0].z1)};`);
  lines.push('');
  lines.push(`static constexpr FRect MainCourt = ${rect(L.MAIN_COURT)};`);
  lines.push(`static constexpr FRect GatehouseArea = ${rect(L.AREAS.gatehouse)};`);
  lines.push(`static constexpr FRect CellarArea = ${rect(L.AREAS.cellar)};`);
  lines.push(`static constexpr FRect PassageArea = ${rect(L.AREAS.passage)};`);
  lines.push(`static constexpr FRect StoreArea = ${rect(L.AREAS.store)};`);
  lines.push(`static constexpr FRect NorthWalkArea = ${rect(L.AREAS.northWalk)};`);
  lines.push(`static constexpr FRect BridgeArea = ${rect(L.AREAS.bridge)};`);
  lines.push(`static constexpr FRect GalleryArea = ${rect(L.AREAS.gallery)};`);
  lines.push(`static constexpr FRect StepRamp = ${rect(L.STEP_RAMP)};`);
  lines.push(`static constexpr FRect S1Shaft = ${rect(L.S1_SHAFT)};`);
  lines.push(`static constexpr FRect S2Shaft = ${rect(L.S2_SHAFT)};`);
  lines.push(`static constexpr FRect NorthOpening = ${rect(L.NORTH_OPENING)};`);
  lines.push(`static constexpr FRect NorthDeck = ${rect(northDeck)};`);
  lines.push('');
  lines.push('static constexpr FSupportSurface GroundSurfaces[] = {');
  for (const s of ground) lines.push(`\t{ ${rect(s.rect)}, ${num(s.y)}, ${floorEnum(s.floor)} },`);
  lines.push('};');
  lines.push('');
  lines.push('static constexpr FSlabSurface B1Ceilings[] = {');
  for (const s of L.B1_CEILINGS) lines.push(`\t{ ${rect(s)}, ${num(s.y0)}, ${num(s.h)} },`);
  lines.push('};');
  lines.push('');
  lines.push('static constexpr FSlabSurface DeckSlabs[] = {');
  for (const s of L.DECK_SLABS) lines.push(`\t{ ${rect(s)}, ${num(s.y0)}, ${num(s.h)} },`);
  lines.push('};');
  lines.push('');
  lines.push('static constexpr FStairRun StairRuns[] = {');
  for (const { stairIndex, run } of stairRuns) {
    lines.push(`\t{ ${stairIndex}, ${rect(run)}, ${run.axis === 'x' ? 'true' : 'false'}, ${num(run.from)}, ${num(run.to)} },`);
  }
  lines.push('};');
  lines.push('');
  lines.push('static constexpr FStairLanding StairLandings[] = {');
  for (const { stairIndex, landing } of stairLandings) {
    lines.push(`\t{ ${stairIndex}, ${rect(landing)}, ${num(landing.y)} },`);
  }
  lines.push('};');
  lines.push('');
  lines.push('static constexpr FStairInfo StairInfos[] = {');
  for (const s of L.STAIRS) {
    lines.push(`\t{ ${num(s.midY)}, ${floorEnum(s.lowFloor)}, ${floorEnum(s.highFloor)} },`);
  }
  lines.push('};');
  lines.push('');
  lines.push('static constexpr FPoint2 BaileyOutline[] = {');
  for (const p of L.BAILEY_OUTLINE) lines.push(`\t{ ${num(p.x)}, ${num(p.z)} },`);
  lines.push('};');
  lines.push('');
  lines.push('static constexpr FPoint2 NorthOutline[] = {');
  for (const p of L.NORTH_OUTLINE) lines.push(`\t{ ${num(p.x)}, ${num(p.z)} },`);
  lines.push('};');
  lines.push('');
  lines.push('static constexpr FArchProfile NorthArches[] = {');
  for (const arch of L.NORTH_ARCHES) {
    lines.push(`\t{ ${num(arch.x0)}, ${num(arch.x1)}, {`);
    for (const p of arch.profile) lines.push(`\t\t{ ${num(p.x)}, ${num(p.h)} },`);
    lines.push('\t} },');
  }
  lines.push('};');
  lines.push('');
  lines.push('static constexpr FArchHead BaileyPortalHeads[] = {');
  for (const b of L.BAILEY_PORTAL_HEAD) lines.push(`\t{ ${rect(b)}, ${num(b.y0)} },`);
  lines.push('};');
  lines.push('');
  lines.push('static constexpr FArchHead WestArchHeads[] = {');
  for (const b of L.WEST_ARCH_HEADS) lines.push(`\t{ ${rect(b)}, ${num(b.y0)} },`);
  lines.push('};');
  lines.push('');
  return { text: lines.join('\n'), ground };
}

function clean(value) {
  const rounded = Number(value.toFixed(12));
  return Object.is(rounded, -0) ? 0 : rounded;
}

function addBoundaries(add, rects, eps = 1e-7) {
  for (const r of rects) {
    const mx = (r.x0 + r.x1) / 2;
    const mz = (r.z0 + r.z1) / 2;
    for (const [x, z] of [
      [r.x0, r.z0], [r.x0, mz], [r.x0, r.z1], [mx, r.z0], [mx, mz], [mx, r.z1], [r.x1, r.z0], [r.x1, mz], [r.x1, r.z1],
    ]) add(x, z);
    for (const d of [eps, -eps]) {
      add(r.x0 + d, mz); add(r.x1 + d, mz); add(mx, r.z0 + d); add(mx, r.z1 + d);
    }
  }
}

function addPolygonBoundaries(add, polygon, contains, eps = 1e-7) {
  const zs = new Set(polygon.map((p) => clean(p.z)));
  for (let i = 0; i < polygon.length; i++) {
    const a = polygon[i], b = polygon[(i + 1) % polygon.length];
    for (const t of [0, 0.25, 0.5, 0.75, 1]) {
      const z = clean(a.z + (b.z - a.z) * t);
      zs.add(z);
      add(a.x + (b.x - a.x) * t, z);
    }
  }
  for (const z of zs) {
    const hits = [];
    for (let i = 0; i < polygon.length; i++) {
      const a = polygon[i], b = polygon[(i + 1) % polygon.length];
      if (z < Math.min(a.z, b.z) || z > Math.max(a.z, b.z)) continue;
      if (a.z === b.z) { hits.push(a.x, b.x); continue; }
      const t = (z - a.z) / (b.z - a.z);
      hits.push(a.x + (b.x - a.x) * t);
    }
    if (!hits.length) continue;
    const lo = Math.min(...hits), hi = Math.max(...hits);
    for (const d of [0, eps, -eps]) { add(lo + d, z); add(hi + d, z); }
    for (const x of [lo, hi]) {
      for (const d of [eps, -eps]) {
        if (contains(x, z + d)) add(x, z + d);
      }
    }
  }
}

function generateGolden(L, revision, ground, gridStep) {
  const points = new Map();
  const add = (x, z) => {
    if (!Number.isFinite(x) || !Number.isFinite(z)) return;
    const cx = clean(x), cz = clean(z);
    points.set(`${cx.toPrecision(15)},${cz.toPrecision(15)}`, [cx, cz]);
  };

  const x0 = -19.5, x1 = 31.5, z0 = -9, z1 = 37.5;
  const nx = Math.ceil((x1 - x0) / gridStep);
  const nz = Math.ceil((z1 - z0) / gridStep);
  for (let i = 0; i <= nx; i++) for (let j = 0; j <= nz; j++) add(x0 + i * gridStep, z0 + j * gridStep);

  addBoundaries(add, ground.map((s) => s.rect));
  addBoundaries(add, L.B1_CEILINGS);
  addBoundaries(add, L.DECK_SLABS);
  addBoundaries(add, L.BAILEY_PORTAL_HEAD);
  addBoundaries(add, L.WEST_ARCH_HEADS);
  addBoundaries(add, L.NORTH_ARCHES.map((a) => ({ x0: a.x0, z0: a.z0, x1: a.x1, z1: a.z1 })));
  addBoundaries(add, L.STAIRS.flatMap((s) => [...s.runs, ...s.landings]));
  addPolygonBoundaries(add, L.BAILEY_OUTLINE, L.baileyGroundContains);
  addPolygonBoundaries(add, L.NORTH_OUTLINE, L.northGroundContains);

  for (const { x, z } of [
    ...Object.values(L.AREAS).map((r) => ({ x: (r.x0 + r.x1) / 2, z: (r.z0 + r.z1) / 2 })),
    { x: 7, z: 9.9 }, { x: 9.2, z: 12 }, { x: 0, z: 28.6 }, { x: 0, z: 26 },
    { x: -10.9, z: 6.88 }, { x: -10.9, z: 4.79 }, { x: -9.2, z: 8.4 },
    { x: -10.25, z: 11.85 }, { x: -14.35, z: 16.15 }, { x: -15.9, z: 23.2 },
    { x: 26, z: 21.15 }, { x: 24.3, z: 21.15 }, { x: 5.5, z: 13 }, { x: 12, z: 10.3 },
  ]) add(x, z);

  let state = 0x6d2b79f5;
  const random = () => {
    state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
    return state / 0x100000000;
  };
  for (let i = 0; i < 5000; i++) add(x0 + (x1 - x0) * random(), z0 + (z1 - z0) * random());

  const sorted = [...points.values()].sort((a, b) => a[0] - b[0] || a[1] - b[1]);
  const lines = [];
  lines.push('# Ashen Watch level query oracle');
  lines.push(`# source=/tmp/aw-clean revision=${revision}`);
  lines.push(`# grid=${gridStep}m random=5000 boundaryEpsilon=1e-7`);
  lines.push(`# supportCurrentY=${SUPPORT_YS.join(',')}`);
  lines.push('# x z surfaceCount (floor y)* supportPairs (floor y)* ground ceilB1 ceilF1 ceilF2 regionAt regionB1 regionF1 regionF2 candidateCount (floor)*');
  for (const [x, z] of sorted) {
    const surfaces = L.surfacesAt(x, z);
    const supports = SUPPORT_YS.map((y) => L.supportY(x, z, y));
    const candidates = L.floorCandidates(x, z);
    const tokens = [num(x), num(z), String(surfaces.length)];
    for (const s of surfaces) tokens.push(floorCode(s.floor), num(s.y));
    for (const s of supports) tokens.push(s ? floorCode(s.floor) : '-1', s ? num(s.y) : '0');
    tokens.push(
      num(L.groundY(x, z)),
      goldenNum(L.ceilingY(x, z, 'B1')),
      goldenNum(L.ceilingY(x, z, '1F')),
      goldenNum(L.ceilingY(x, z, '2F')),
      regionCode(L.regionAt(x, z)),
      regionCode(L.regionAt3(x, z, 'B1')),
      regionCode(L.regionAt3(x, z, '1F')),
      regionCode(L.regionAt3(x, z, '2F')),
      String(candidates.length),
      ...candidates.map(floorCode),
    );
    lines.push(tokens.join(' '));
  }
  lines.push('');
  return { text: lines.join('\n'), pointCount: sorted.length };
}

async function writeOrCheck(file, content, check) {
  if (check) {
    const actual = await readFile(file, 'utf8');
    if (actual !== content) throw new Error(`generated file is stale: ${file}`);
  } else {
    await writeFile(file, content);
  }
}

async function main() {
  const options = parseArgs(process.argv.slice(2));
  const revision = assertPinnedRevision(options.sourceRoot);
  const rolldown = findRolldown(options.rolldown);
  const L = await loadOracle(options.sourceRoot, rolldown);
  const data = generateData(L, revision);
  const golden = generateGolden(L, revision, data.ground, 0.5);
  const dataFile = path.join(UE_ROOT, 'Source/AshenSim/Private/AshLevelData.inl');
  const goldenFile = path.join(UE_ROOT, 'Tools/sim/level-golden.tsv');
  await writeOrCheck(dataFile, data.text, options.check);
  await writeOrCheck(goldenFile, golden.text, options.check);
  console.log(`${options.check ? 'verified' : 'generated'} ${path.relative(UE_ROOT, dataFile)}`);
  console.log(`${options.check ? 'verified' : 'generated'} ${path.relative(UE_ROOT, goldenFile)} (${golden.pointCount} rows)`);
}

main().catch((error) => {
  console.error(error.stack ?? error.message);
  process.exit(1);
});
