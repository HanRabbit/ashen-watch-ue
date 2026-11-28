#!/usr/bin/env node
/**
 * Generates the original-day oracle from the pinned Three.js revision.
 * Uses rolldown because this host has no esbuild binary.
 *
 * Usage:
 *   node Tools/sim/day-oracle.mjs
 *   node Tools/sim/day-oracle.mjs --check
 *   node Tools/sim/day-oracle.mjs --source-root /tmp/aw-clean --stdout
 */
import { execFileSync } from 'node:child_process';
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const SCRIPT_DIR = path.dirname(fileURLToPath(import.meta.url));
const UE_ROOT = path.resolve(SCRIPT_DIR, '..', '..');
const PINNED = 'a7de377916c5c39f15acfefe524a07599197eacd';

function usage() {
	console.error('usage: node Tools/sim/day-oracle.mjs [--check] [--stdout] [--source-root DIR] [--rolldown FILE]');
	process.exit(2);
}

function parseArgs(argv) {
	const args = {
		sourceRoot: process.env.ASH_DAY_SOURCE_ROOT ?? '/tmp/aw-clean',
		rolldown: process.env.ASH_ROLLDOWN ?? path.resolve(UE_ROOT, '../ashen-watch/node_modules/.bin/rolldown'),
		out: path.join(SCRIPT_DIR, 'day-golden.tsv'),
		check: false,
		stdout: false,
	};
	for (let i = 0; i < argv.length; i++) {
		const arg = argv[i];
		const value = () => {
			const next = argv[++i];
			if (!next) usage();
			return next;
		};
		if (arg === '--source-root') args.sourceRoot = path.resolve(value());
		else if (arg === '--rolldown') args.rolldown = path.resolve(value());
		else if (arg === '--out') args.out = path.resolve(value());
		else if (arg === '--check') args.check = true;
		else if (arg === '--stdout') args.stdout = true;
		else if (arg === '--help' || arg === '-h') usage();
		else throw new Error(`unknown argument: ${arg}`);
	}
	return args;
}

function git(root, ...args) {
	return execFileSync('git', ['-C', root, ...args], { encoding: 'utf8' }).trim();
}

function verifySource(root) {
	const head = git(root, 'rev-parse', 'HEAD');
	if (head !== PINNED) throw new Error(`source root must be ${PINNED}; got ${head}`);
	if (git(root, 'status', '--porcelain', '--', 'src')) throw new Error('source root has dirty src/ files');
}

async function loadOriginal(root, rolldown) {
	const temp = mkdtempSync(path.join(tmpdir(), 'ashen-day-oracle-'));
	try {
		const entry = path.join(temp, 'entry.ts');
		const bundle = path.join(temp, 'bundle.mjs');
		const from = (name) => JSON.stringify(path.join(root, 'src', name));
		writeFileSync(entry, [
			`export { FIXED_DT, LANTERN, PHASE, REPAIR_COST, WALL_LAMP, BRAZIER, HEARTH } from ${from('config.ts')};`,
			`export { newWorld, cloneWorld } from ${from('sim/state.ts')};`,
			`export { step, pickTarget, describe, confirmRepair, canRepairNow, repairGap } from ${from('sim/sim.ts')};`,
			`export { INTERACTS } from ${from('sim/level.ts')};`,
		].join('\n'));
		execFileSync(rolldown, [entry, '-f', 'esm', '-o', bundle], { stdio: 'pipe' });
		return await import(pathToFileURL(bundle).href);
	} finally {
		rmSync(temp, { recursive: true, force: true });
	}
}

const FLOOR = { B1: 'B1', '1F': '1F', '2F': '2F' };
const IDS = {
	lantern: 'lantern', board: 'board', refuel: 'refuel', hearth: 'hearth', woodpile: 'woodpile',
	pot: 'pot', ghDoor: 'ghDoor', bolt: 'bolt', bell: 'bell', shelf: 'shelf', lamp: 'lamp',
	gate: 'gate', crate: 'crate', chapelFront: 'chapelFront', flask: 'flask', chest: 'chest',
	cellar: 'cellar', cot: 'cot', brazierChapel: 'brazierChapel', brazierSide: 'brazierSide',
};
const STANDS = {
	lantern: { x: 0.9, z: -5.6 },
	board: { x: 1.9, z: -1.6 },
	refuel: { x: 1.4, z: -4.5 },
	hearth: { x: -1.3, z: -4.4 },
	pot: { x: -1.5, z: -2.0 },
	woodpile: { x: -1.3, z: -6.3 },
	ghDoor: { x: -0.2, z: -1.0 },
	bolt: { x: 0.4, z: -1.1 },
	bell: { x: 1.4, z: 1.5 },
	shelf: { x: -8.2, z: 6.2 },
	lamp: { x: -5.0, z: 27.4 },
	gate: { x: 23.2, z: 21.15 },
	crate: { x: 12.1, y: 0.45, z: 19.4 },
	chapelFront: { x: 12.6, y: 0.45, z: 16.5 },
	flask: { x: 15.8, z: 13.0 },
	chest: { x: 27.6, y: 0.45, z: 16.5 },
	cellar: { x: 5.9, z: 8.0 },
	cot: { x: 0.6, z: -6.5 },
	brazierChapel: { x: 26.2, y: 0.45, z: 18.5 },
	brazierSide: { x: -9.2, z: 15.2 },
};

function place(w, point, stand) {
	const floor = point.floor;
	const y = stand.y ?? (point.floor === 'B1' ? -3 : point.floor === '2F' ? 4 : 0);
	Object.assign(w.player, { x: stand.x, y, z: stand.z, floor });
	w.player.yaw = Math.atan2(point.x - stand.x, point.z - stand.z);
	return { forward: 0, strafe: 0, sprint: false, raise: false, yaw: w.player.yaw, pitch: 0, actions: [] };
}

function makeHooks() {
	const events = [];
	const snapshots = [];
	return {
		events,
		snapshots,
		hooks: { emit: (e) => events.push(e), snapshot: (w) => snapshots.push(w), ui: { repair: null, board: false } },
	};
}

function mkWorld(R, phase = 'tutorial') {
	const w = R.newWorld();
	w.phase = phase;
	return w;
}

function targetAt(R, w, id) {
	const point = R.INTERACTS.find((it) => it.id === id);
	const stand = STANDS[id];
	const input = place(w, point, stand);
	return R.pickTarget(w);
}

function useTarget(R, w, id, hooks, actions = []) {
	const point = R.INTERACTS.find((it) => it.id === id);
	const stand = STANDS[id];
	const input = place(w, point, stand);
	input.actions = [{ type: 'interact' }, ...actions];
	R.step(w, input, R.FIXED_DT, hooks);
	return input;
}

function tick(R, w, hooks, seconds, input = {}) {
	const n = Math.round(seconds / R.FIXED_DT);
	const full = { forward: 0, strafe: 0, sprint: false, raise: false, yaw: w.player.yaw, pitch: 0, actions: [], ...input };
	for (let i = 0; i < n; i++) R.step(w, full, R.FIXED_DT, hooks);
}

function b(v) { return v ? 'true' : 'false'; }
function n(v) { return Number.isFinite(v) ? v.toFixed(6) : 'nan'; }

function generate(R) {
	const rows = [];
	const add = (...values) => rows.push(values.map((v) => typeof v === 'number' ? n(v) : String(v)).join('\t'));

	add('constants',
		R.FIXED_DT, R.PHASE.dayLength, R.PHASE.duskWarnAt, R.PHASE.duskLength,
		R.LANTERN.startOil, R.LANTERN.oilPerUnit, R.LANTERN.maxOil, R.LANTERN.raiseMultiplier,
		R.LANTERN.raiseStartCost, R.WALL_LAMP.burnTime, R.BRAZIER.burnTime);

	for (const point of R.INTERACTS) {
		const w = mkWorld(R);
		const target = targetAt(R, w, point.id);
		add(`target.${point.id}`, point.id, point.x, point.y, point.z, point.floor,
			target?.id ?? 'none', b(!!target?.enabled), target?.label ?? '', target?.reason ?? '');
	}

	{
		const { hooks, events } = makeHooks();
		const w = mkWorld(R);
		tick(R, w, hooks, 30);
		add('tutorial.clock', w.phase, w.total, w.clock, w.ghosts.length);
		useTarget(R, w, 'lantern', hooks);
		add('tutorial.lantern', w.phase, w.inv.hasLantern, w.lantern.on, w.lantern.oil);
		tick(R, w, hooks, 1);
		add('tutorial.after_one_second', w.phase, w.total, w.lantern.oil);
		useTarget(R, w, 'board', hooks);
		add('tutorial.board_open', w.phase, w.quest.boardRead, hooks.ui.board, w.lantern.oil);
		const oil = w.lantern.oil;
		w.quest.boardRead = true;
		R.step(w, { forward: 0, strafe: 0, sprint: false, raise: false, yaw: w.player.yaw, pitch: 0, actions: [] }, R.FIXED_DT, hooks);
		add('tutorial.day_start', w.phase, w.total, w.clock, w.lantern.oil);
	}

	{
		const { hooks } = makeHooks();
		const w = mkWorld(R, 'day');
		useTarget(R, w, 'shelf', hooks);
		useTarget(R, w, 'crate', hooks);
		useTarget(R, w, 'flask', hooks);
		add('supplies', w.inv.wood, w.inv.iron, w.inv.oil, b(w.taken.shelf), b(w.taken.crate), b(w.taken.flask));
		useTarget(R, w, 'shelf', hooks);
		useTarget(R, w, 'crate', hooks);
		add('supplies.twice', w.inv.wood, w.inv.iron, w.inv.oil);
	}

	{
		const { hooks } = makeHooks();
		const w = mkWorld(R, 'day');
		useTarget(R, w, 'pot', hooks);
		w.player.hp = 50; w.player.cold = 200;
		R.step(w, { forward: 0, strafe: 0, sprint: false, raise: false, yaw: w.player.yaw, pitch: 0, actions: [{ type: 'eat' }] }, R.FIXED_DT, hooks);
		add('food.once', w.inv.meal, w.player.hp, w.player.cold);
		R.step(w, { forward: 0, strafe: 0, sprint: false, raise: false, yaw: w.player.yaw, pitch: 0, actions: [{ type: 'eat' }] }, R.FIXED_DT, hooks);
		add('food.twice', w.inv.meal, w.player.hp, w.player.cold);
	}

	{
		const { hooks, events } = makeHooks();
		const w = mkWorld(R, 'day');
		w.inv.wood = 4; w.inv.iron = 4;
		useTarget(R, w, 'lamp', hooks);
		add('repair.open', w.repairs.lamp, w.inv.wood, w.inv.iron, hooks.ui.repair ?? 'none');
		R.confirmRepair(w, 'lamp', hooks);
		add('repair.lamp', w.repairs.lamp, w.inv.wood, w.inv.iron);
		R.confirmRepair(w, 'lamp', hooks);
		add('repair.lamp.repeat', w.repairs.lamp, w.inv.wood, w.inv.iron);
		R.confirmRepair(w, 'gate', hooks);
		add('repair.gate', w.repairs.gate, w.inv.wood, w.inv.iron);
		const ok = R.confirmRepair(w, 'bolt', hooks);
		add('repair.bolt_fail', b(ok), w.repairs.bolt, w.inv.wood, w.inv.iron, events.at(-1)?.text ?? '');
	}

	{
		const { hooks } = makeHooks();
		const w = mkWorld(R, 'day');
		w.inv.hasLantern = true; w.lantern.on = true; w.lantern.oil = 60;
		tick(R, w, hooks, 10);
		add('lantern.lit10', w.lantern.oil, w.lantern.on, w.lantern.raised);
		tick(R, w, hooks, 10, { raise: true });
		add('lantern.raise10', w.lantern.oil, w.lantern.on, w.lantern.raised);
		R.step(w, { forward: 0, strafe: 0, sprint: false, raise: false, yaw: w.player.yaw, pitch: 0, actions: [{ type: 'toggleLantern' }] }, R.FIXED_DT, hooks);
		const offOil = w.lantern.oil;
		tick(R, w, hooks, 10);
		add('lantern.off10', w.lantern.oil, w.lantern.on, w.lantern.raised, offOil);
		R.step(w, { forward: 0, strafe: 0, sprint: false, raise: false, yaw: w.player.yaw, pitch: 0, actions: [{ type: 'toggleLantern' }] }, R.FIXED_DT, hooks);
		tick(R, w, hooks, 10, { raise: true });
		add('lantern.empty', w.lantern.oil, w.lantern.on, w.lantern.raised);
	}

	{
		const { hooks, events } = makeHooks();
		const w = mkWorld(R, 'day');
		w.inv.hasLantern = true; w.lantern.on = false; w.lantern.oil = 0; w.inv.oil = 5;
		useTarget(R, w, 'refuel', hooks);
		useTarget(R, w, 'refuel', hooks);
		useTarget(R, w, 'refuel', hooks);
		add('refuel.three', w.lantern.oil, w.inv.oil);
		useTarget(R, w, 'refuel', hooks);
		add('refuel.full', w.lantern.oil, w.inv.oil, events.at(-1)?.text ?? '');
		w.lantern.oil = 201;
		useTarget(R, w, 'refuel', hooks);
		add('refuel.overflow', w.lantern.oil, w.inv.oil);
		w.lantern.oil = 200;
		useTarget(R, w, 'refuel', hooks);
		add('refuel.exact', w.lantern.oil, w.inv.oil);
	}

	{
		const { hooks } = makeHooks();
		const w = mkWorld(R, 'day');
		w.repairs.lamp = true; w.inv.oil = 2;
		useTarget(R, w, 'lamp', hooks);
		useTarget(R, w, 'brazierChapel', hooks);
		add('fixed.lit', w.lampBurn, w.braziers.chapel, w.inv.oil);
		tick(R, w, hooks, 10);
		add('fixed.ten', w.lampBurn, w.braziers.chapel);
	}

	{
		const { hooks, snapshots } = makeHooks();
		const w = mkWorld(R, 'day');
		w.clock = 299; w.inv.hasLantern = true; w.lantern.on = true; w.lantern.oil = 100; w.lampBurn = 50;
		R.step(w, { forward: 0, strafe: 0, sprint: false, raise: false, yaw: w.player.yaw, pitch: 0, actions: [] }, 1, hooks);
		add('dusk.warning', w.phase, w.clock, w.total, b(w.duskWarned));
		w.inv.wood = 2; w.inv.iron = 2;
		R.step(w, { forward: 0, strafe: 0, sprint: false, raise: false, yaw: w.player.yaw, pitch: 0, actions: [{ type: 'confirmRepair', id: 'bolt' }] }, 60, hooks);
		add('dusk.boundary', w.phase, w.clock, w.total, w.lantern.oil, w.lampBurn, b(w.repairs.bolt), snapshots.length);
	}

	{
		const { hooks, events } = makeHooks();
		const w = mkWorld(R, 'day');
		const point = R.INTERACTS.find((it) => it.id === 'ghDoor');
		const input = place(w, point, STANDS.ghDoor);
		input.actions = [{ type: 'interact' }];
		R.step(w, input, R.FIXED_DT, hooks);
		add('door.open', b(w.doors.gatehouse));
		Object.assign(w.player, { x: 0, y: 0, z: 0.25, floor: '1F' });
		w.player.yaw = Math.atan2(point.x - w.player.x, point.z - w.player.z);
		R.step(w, { forward: 0, strafe: 0, sprint: false, raise: false, yaw: w.player.yaw, pitch: 0, actions: [{ type: 'interact' }] }, R.FIXED_DT, hooks);
		add('door.body_block', b(w.doors.gatehouse), events.at(-1)?.text ?? '');
		const clear = place(w, point, STANDS.ghDoor);
		clear.actions = [{ type: 'interact' }];
		R.step(w, clear, R.FIXED_DT, hooks);
		add('door.close', b(w.doors.gatehouse));
	}

	{
		const w = mkWorld(R, 'day');
		const bell = R.INTERACTS.find((it) => it.id === 'bell');
		const stand = { x: 2.2, z: -0.55 };
		place(w, bell, stand);
		const target = R.pickTarget(w);
		add('los.bell', target?.id ?? 'none');
	}

	return rows.join('\n') + '\n';
}

const args = parseArgs(process.argv.slice(2));
if (!existsSync(args.rolldown)) throw new Error(`rolldown not found: ${args.rolldown}`);
verifySource(args.sourceRoot);
const R = await loadOriginal(args.sourceRoot, args.rolldown);
const text = generate(R);
if (args.stdout) process.stdout.write(text);
else if (args.check) {
	const old = existsSync(args.out) ? readFileSync(args.out, 'utf8') : '';
	if (old !== text) {
		throw new Error(`${args.out} is stale; rerun node Tools/sim/day-oracle.mjs`);
	}
	console.log(`day oracle current: ${args.out}`);
} else {
	writeFileSync(args.out, text);
	console.log(`wrote ${args.out} (${text.split('\n').length - 1} rows)`);
}
