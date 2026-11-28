#!/usr/bin/env node

import { execFileSync, spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const scriptDir = dirname(fileURLToPath(import.meta.url));
const ueRoot = resolve(scriptDir, '..', '..');

function parseArgs(argv) {
	const args = {
		webRepo: resolve(ueRoot, '..', 'ashen-watch'),
		ref: 'a7de377',
		esbuild: process.env.ASHEN_ESBUILD ?? '',
		rolldown: process.env.ASHEN_ROLLDOWN ?? '',
		tolerance: 2e-12,
		dump: '',
	};
	for (let i = 0; i < argv.length; i++) {
		const arg = argv[i];
		const value = () => {
			const next = argv[++i];
			if (!next) throw new Error(`${arg} requires a value`);
			return next;
		};
		if (arg === '--web-repo') args.webRepo = resolve(value());
		else if (arg === '--ref') args.ref = value();
		else if (arg === '--esbuild') args.esbuild = resolve(value());
		else if (arg === '--rolldown') args.rolldown = resolve(value());
		else if (arg === '--tolerance') args.tolerance = Number(value());
		else if (arg === '--dump') args.dump = resolve(value());
		else if (arg === '--help' || arg === '-h') {
			console.log(`Usage: node Tools/sim/compare-collision.mjs [options]

  --web-repo <path>  Clean Three.js repository (default: sibling ashen-watch)
  --ref <git-ref>    Source revision (default: a7de377)
  --esbuild <path>   Prefer an esbuild binary
  --rolldown <path>  Prefer a rolldown binary
  --tolerance <n>    Absolute/relative numeric tolerance (default: 2e-12)
  --dump <path>      Write both TS and C++ result JSON for inspection`);
			process.exit(0);
		}
		else throw new Error(`Unknown argument: ${arg}`);
	}
	if (!Number.isFinite(args.tolerance) || args.tolerance < 0) throw new Error('Invalid --tolerance');
	return args;
}

function run(command, args, options = {}) {
	const result = spawnSync(command, args, {
		encoding: 'utf8',
		input: options.input,
		maxBuffer: 128 * 1024 * 1024,
	});
	if (result.error) throw result.error;
	if (result.status !== 0) {
		throw new Error(`${command} failed (${result.status})\n${result.stdout ?? ''}${result.stderr ?? ''}`);
	}
	return result.stdout;
}

function selectBundler(args) {
	if (args.esbuild) return { name: 'esbuild', executable: args.esbuild };
	if (args.rolldown) return { name: 'rolldown', executable: args.rolldown };
	const roots = [args.webRepo, join(ueRoot, '..', 'ashen-watch')];
	for (const root of roots) {
		const esbuild = join(root, 'node_modules', '.bin', 'esbuild');
		if (existsSync(esbuild)) return { name: 'esbuild', executable: esbuild };
	}
	for (const root of roots) {
		const rolldown = join(root, 'node_modules', '.bin', 'rolldown');
		if (existsSync(rolldown)) return { name: 'rolldown', executable: rolldown };
	}
	throw new Error(`No esbuild/rolldown found in ${args.webRepo} or the sibling ashen-watch node_modules/.bin.`);
}

function bundle(entry, outfile, bundler) {
	if (bundler.name === 'esbuild') {
		run(bundler.executable, [
			entry,
			'--bundle',
			'--platform=node',
			'--format=esm',
			'--target=node20',
			`--outfile=${outfile}`,
			'--log-level=warning',
		]);
	} else {
		run(bundler.executable, [
			entry,
			'-f', 'esm',
			'-o', outfile,
			'--platform', 'node',
			'--logLevel', 'warn',
		]);
	}
}

const doorPatterns = [
	[false, false, false],
	[true, false, false],
	[false, true, false],
	[false, false, true],
	[true, true, false],
	[false, true, true],
	[true, false, true],
	[true, true, true],
];

function doors([gatehouse, gate, chapelFront]) {
	return { gatehouse, gate, chapelFront };
}

function box(x0, z0, x1, z1, y0, h, los = true, kind = 'wall', tag = null) {
	return { x0, z0, x1, z1, y0, h, los, kind, tag };
}

function makeCases() {
	const allClosed = doors([false, false, false]);
	const allOpen = doors([true, true, true]);
	const filterCases = [];
	for (const y of [-3, -1.5, 0, 0.45, 2, 4]) {
		filterCases.push({ y, doors: allClosed }, { y, doors: allOpen });
	}
	for (const pattern of doorPatterns) filterCases.push({ y: 0, doors: doors(pattern) });
	for (const pattern of doorPatterns) filterCases.push({ y: 4, doors: doors(pattern) });

	const pointPositions = [
		[0, -5.5], [0, -0.2], [0, 0.25], [3, 13], [22.7, 13.8],
		[13.25, 16.5], [24, 21.2], [9.5, 9.9], [-9, 23], [7, 16.5],
	];
	const pointCases = [];
	for (const y of [-3, 0, 0.45, 4]) {
		for (const [x, z] of pointPositions) {
			pointCases.push({ x, z, radius: 0.3, y, doors: allClosed });
			pointCases.push({ x, z, radius: 0.3, y, doors: allOpen });
		}
	}

	const openingCases = [
		{ x: -1.15, z: -0.31, nx: 0, nz: 1, radius: 0.3, y: 0, only: 0, reach: 1.2, ahead: 0.9, doors: allClosed },
		{ x: -1.15, z: -0.31, nx: 0, nz: 1, radius: 0.3, y: 0, only: 0, reach: 1.2, ahead: 0.9, doors: doors([true, false, false]) },
		{ x: 1.15, z: -0.31, nx: 0, nz: 1, radius: 0.3, y: 0, only: 0, reach: 1.2, ahead: 0.9, doors: doors([true, false, false]) },
		{ x: -1.15, z: -0.31, nx: 0.15, nz: 0.9886859966642595, radius: 0.3, y: 0, only: 1, reach: 1.2, ahead: 0.9, doors: allOpen },
		{ x: -1.15, z: -0.31, nx: 0.15, nz: 0.9886859966642595, radius: 0.3, y: 0, only: -1, reach: 1.2, ahead: 0.9, doors: allOpen },
		{ x: 13.65, z: 16.5, nx: -1, nz: 0, radius: 0.3, y: 0.45, only: 0, reach: 1.2, ahead: 0.9, doors: allClosed },
		{ x: 13.65, z: 16.5, nx: -1, nz: 0, radius: 0.3, y: 0.45, only: 0, reach: 1.2, ahead: 0.9, doors: doors([false, false, true]) },
		{ x: 24.3, z: 21.2, nx: -1, nz: 0, radius: 0.3, y: 4, only: 0, reach: 1.2, ahead: 0.9, doors: allClosed },
		{ x: 24.3, z: 21.2, nx: -1, nz: 0, radius: 0.3, y: 4, only: 0, reach: 1.2, ahead: 0.9, doors: doors([false, true, false]) },
		{ x: -1.15, z: -0.31, nx: 0, nz: 1, radius: 0.3, y: 0, only: 0, reach: 0.4, ahead: 0.2, doors: allOpen },
	];

	const primitive = box(-1, -2, 2, 1, 0, 3, true, 'wall', 'parity');
	const raised = box(0, 0, 2, 1, 1, 3, false, 'prop', 'parity');
	const boxPoints = [
		{ x: 0, z: 0, radius: 0.3, box: primitive },
		{ x: 2.2, z: 1.1, radius: 0.3, box: primitive },
		{ x: 2.3, z: 1.1, radius: 0.3, box: primitive },
		{ x: -1, z: -2, radius: 0.3, box: primitive },
		{ x: 4, z: 4, radius: 2, box: primitive },
		{ x: 4, z: 4, radius: 2.9, box: primitive },
		{ x: 4, z: 4, radius: 3, box: primitive },
		{ x: 1, z: 0.5, radius: 0.001, box: primitive },
	];
	const bodyPoints = [
		{ x: 1, y: 0, z: 0.5, radius: 0.3, box: raised },
		{ x: 1, y: 0.9, z: 0.5, radius: 0.3, box: raised },
		{ x: 1, y: 1.0, z: 0.5, radius: 0.3, box: raised },
		{ x: 1, y: 1.1, z: 0.5, radius: 0.3, box: raised },
		{ x: 1, y: 2.6, z: 0.5, radius: 0.3, box: raised },
		{ x: 1, y: 2.7, z: 0.5, radius: 0.3, box: raised },
		{ x: 1, y: 2.8, z: 0.5, radius: 0.3, box: raised },
		{ x: 3, y: 1.5, z: 2, radius: 0.3, box: primitive },
	];
	const segment2Cases = [
		{ ax: -2, az: 0.5, bx: 3, bz: 0.5, box: primitive },
		{ ax: 3, az: 0.5, bx: -2, bz: 0.5, box: primitive },
		{ ax: -2, az: 2, bx: 3, bz: 2, box: primitive },
		{ ax: 0.5, az: -3, bx: 0.5, bz: 3, box: primitive },
		{ ax: 0.5, az: 0.5, bx: 1.5, bz: 0.5, box: primitive },
		{ ax: 3, az: 3, bx: 4, bz: 4, box: primitive },
		{ ax: -1, az: -2, bx: 2, bz: 1, box: primitive },
		{ ax: -1, az: 1, bx: 2, bz: -2, box: primitive },
		{ ax: 0, az: -2, bx: 0, bz: 1, box: primitive },
	];
	const segment3Cases = [
		{ ax: -2, ay: 2, az: 0.5, bx: 3, by: 2, bz: 0.5, box: raised },
		{ ax: -2, ay: 0.5, az: 0.5, bx: 3, by: 0.5, bz: 0.5, box: raised },
		{ ax: -2, ay: 2, az: 2, bx: 3, by: 2, bz: 2, box: raised },
		{ ax: 0.5, ay: -1, az: 0.5, bx: 0.5, by: 4, bz: 0.5, box: raised },
		{ ax: 0.5, ay: 1, az: 0.5, bx: 0.5, by: 3, bz: 0.5, box: raised },
		{ ax: 0.5, ay: 4, az: 0.5, bx: 0.5, by: 3, bz: 0.5, box: raised },
		{ ax: 3, ay: 3, az: 3, bx: 4, by: 4, bz: 4, box: raised },
		{ ax: 0, ay: 0.5, az: 0, bx: 2, by: 4, bz: 1, box: raised },
		{ ax: -1, ay: 2, az: -2, bx: 2, by: 2, bz: 1, box: raised },
	];

	const losCases = [
		{ a: [0, 1.7, -5.5], b: [0, 1.7, -2.2], doors: allClosed, ignore: -1 },
		{ a: [0, 1.7, -2.2], b: [0, 1.7, 2.2], doors: allClosed, ignore: -1 },
		{ a: [0, 1.7, -2.2], b: [0, 1.7, 2.2], doors: doors([true, false, false]), ignore: -1 },
		{ a: [0, 1.7, -2.2], b: [0, 1.7, 2.2], doors: allClosed, ignore: 0 },
		{ a: [0, 1.7, 13], b: [6, 1.7, 13], doors: allOpen, ignore: -1 },
		{ a: [0, 3.0, 13], b: [6, 3.0, 13], doors: allOpen, ignore: -1 },
		{ a: [20, 2, 13.8], b: [25, 2, 13.8], doors: allOpen, ignore: -1 },
		{ a: [20, 2, 19.2], b: [25, 2, 19.2], doors: allOpen, ignore: -1 },
		{ a: [13.65, 1.2, 16.5], b: [18, 1.2, 16.5], doors: allClosed, ignore: -1 },
		{ a: [13.65, 1.2, 16.5], b: [18, 1.2, 16.5], doors: doors([false, false, true]), ignore: -1 },
		{ a: [24.3, 5, 21.2], b: [26, 5, 21.2], doors: allClosed, ignore: -1 },
		{ a: [24.3, 5, 21.2], b: [26, 5, 21.2], doors: doors([false, true, false]), ignore: -1 },
		{ a: [5, -2, 10], b: [6, 1, 10], doors: allOpen, ignore: -1 },
		{ a: [5, -2, 10], b: [5, -2, 13], doors: allOpen, ignore: -1 },
		{ a: [15, -2, 18], b: [15, 1, 18], doors: allOpen, ignore: -1 },
		{ a: [-9, 4.8, 23], b: [-9, 4.8, 28], doors: allOpen, ignore: -1 },
		{ a: [-9, 5.2, 23], b: [-9, 5.2, 28], doors: allOpen, ignore: -1 },
		{ a: [0, 1.7, 3], b: [0, 1.7, 6], doors: allOpen, ignore: -1 },
		{ a: [0, 1.7, -5.5], b: [0, 1.8, -5.6], doors: allClosed, ignore: -1 },
		{ a: [0, 1.7, -5.5], b: [0, 1.7, -5.5], doors: allClosed, ignore: -1 },
	];

	const cameraCases = [
		{ ax: 0, az: -5, ay: 1.7, bx: 0, bz: -2, by: 1.7, doors: allClosed },
		{ ax: 0, az: -2.2, ay: 1.7, bx: 0, bz: 2.2, by: 1.7, doors: allClosed },
		{ ax: 0, az: -2.2, ay: 1.7, bx: 0, bz: 2.2, by: 1.7, doors: doors([true, false, false]) },
		{ ax: 0, az: 0, ay: 3, bx: 0, bz: 2, by: 3, doors: allClosed },
		{ ax: 13.65, az: 16.5, ay: 1.2, bx: 18, bz: 16.5, by: 1.2, doors: allClosed },
		{ ax: 13.65, az: 16.5, ay: 1.2, bx: 18, bz: 16.5, by: 1.2, doors: doors([false, false, true]) },
		{ ax: 0, az: 13, ay: 1.7, bx: 3, bz: 13, by: 1.7, doors: allClosed },
		{ ax: 20, az: 13.8, ay: 2, bx: 25, bz: 13.8, by: 2, doors: allClosed },
		{ ax: -9, az: 23, ay: 4.8, bx: -9, bz: 28, by: 4.8, doors: allClosed },
		{ ax: -9, az: 23, ay: 5.2, bx: -9, bz: 28, by: 5.2, doors: allClosed },
		{ ax: 5, az: -2, ay: -2, bx: 5, bz: 2, by: -2, doors: allClosed },
		{ ax: 5, az: -2, ay: -2, bx: 5, bz: 2, by: 1, doors: allClosed },
		{ ax: 24.3, az: 21.2, ay: 5, bx: 26, bz: 21.2, by: 5, doors: allClosed },
		{ ax: 24.3, az: 21.2, ay: 5, bx: 26, bz: 21.2, by: 5, doors: doors([false, true, false]) },
		{ ax: 0, az: 0, ay: 1.7, bx: 0, bz: 0, by: 1.7, doors: allClosed },
		{ ax: 3, az: 13, ay: 1.7, bx: 3, bz: 13, by: 1.7, doors: allClosed },
	];

	const moveCases = [
		{ x: 0, z: -5.5, dx: 0.1, dz: 0.1, radius: 0.3, y: 0, doors: allClosed },
		{ x: 0, z: -5.5, dx: 0, dz: 1.2, radius: 0.3, y: 0, doors: allClosed },
		{ x: -2.5, z: -5, dx: -1, dz: 0, radius: 0.3, y: 0, doors: allClosed },
		{ x: 1, z: 13, dx: 1.5, dz: 0, radius: 0.3, y: 0, doors: allClosed },
		{ x: 21.5, z: 13.8, dx: 1.5, dz: 0, radius: 0.3, y: 0.45, doors: allClosed },
		{ x: 24.3, z: 21.2, dx: -1, dz: 0, radius: 0.3, y: 4, doors: allClosed },
		{ x: 24.3, z: 21.2, dx: -1, dz: 0, radius: 0.3, y: 4, doors: doors([false, true, false]) },
		{ x: 0, z: -2.2, dx: 0, dz: 0.8, radius: 0.3, y: 0, doors: allClosed },
		{ x: 0, z: -2.2, dx: 0, dz: 0.8, radius: 0.3, y: 0, doors: doors([true, false, false]) },
		{ x: -9, z: 23, dx: 1, dz: 0, radius: 0.3, y: 4.8, doors: allClosed },
		{ x: 5, z: 10, dx: 2, dz: 0, radius: 0.3, y: -3, doors: allClosed },
		{ x: 15, z: 18, dx: 0, dz: 2, radius: 0.3, y: -3, doors: allClosed },
		{ x: 0, z: 0, dx: 0, dz: 0, radius: 0.3, y: 0, doors: allClosed },
		{ x: 0, z: 0, dx: 5, dz: 5, radius: 0.05, y: 0, doors: allClosed },
		{ x: 1, z: 13, dx: 1.5, dz: 0, radius: 0.35, y: 0, doors: allClosed },
		{ x: 0, z: -5.5, dx: 0.2, dz: 0.3, radius: 0.35, y: 0, doors: allClosed },
	];

	const playerCases = [
		{ x: -1.15, z: -0.31, y: 0, dx: 0, dz: 0.2, radius: 0.3, doors: allClosed },
		{ x: -1.15, z: -0.31, y: 0, dx: 0, dz: 0.2, radius: 0.3, doors: doors([true, false, false]) },
		{ x: 1.15, z: -0.31, y: 0, dx: 0, dz: 0.2, radius: 0.3, doors: doors([true, false, false]) },
		{ x: -1.15, z: -0.31, y: 0, dx: 0.08, dz: 0.2, radius: 0.3, doors: allOpen },
		{ x: -1.15, z: -0.31, y: 0, dx: -0.08, dz: 0.2, radius: 0.3, doors: allOpen },
		{ x: 0, z: -5.5, y: 0, dx: 0.2, dz: 0.3, radius: 0.3, doors: allClosed },
		{ x: -2.5, z: -5, y: 0, dx: -1, dz: 0, radius: 0.3, doors: allClosed },
		{ x: 1, z: 13, y: 0, dx: 1.5, dz: 0, radius: 0.3, doors: allClosed },
		{ x: 21.5, z: 13.8, y: 0.45, dx: 1.5, dz: 0, radius: 0.3, doors: allClosed },
		{ x: 24.3, z: 21.2, y: 4, dx: -1, dz: 0, radius: 0.3, doors: allClosed },
		{ x: 24.3, z: 21.2, y: 4, dx: -1, dz: 0, radius: 0.3, doors: doors([false, true, false]) },
		{ x: 13.65, z: 16.5, y: 0.45, dx: -0.5, dz: 0, radius: 0.3, doors: allClosed },
		{ x: 13.65, z: 16.5, y: 0.45, dx: -0.5, dz: 0, radius: 0.3, doors: doors([false, false, true]) },
		{ x: 5, z: 10, y: -3, dx: 2, dz: 0, radius: 0.3, doors: allClosed },
		{ x: 15, z: 18, y: -3, dx: 0, dz: 2, radius: 0.3, doors: allClosed },
		{ x: 0, z: 0, y: 0, dx: 0, dz: 0, radius: 0.3, doors: allClosed },
		{ x: -1.15, z: -0.31, y: 0, dx: 0, dz: 0.2, radius: 0.35, doors: allClosed },
		{ x: -1.15, z: -0.31, y: 0, dx: 0, dz: 0.2, radius: 0.35, doors: doors([true, false, false]) },
		{ x: 0, z: -5.5, y: 0, dx: 0.2, dz: 0.3, radius: 0.35, doors: allClosed },
		{ x: 1, z: 13, y: 0, dx: 1.5, dz: 0, radius: 0.35, doors: allClosed },
	];

	return {
		filterCases,
		pointCases,
		openingCases,
		boxPointCases: boxPoints,
		bodyPointCases: bodyPoints,
		segment2Cases,
		segment3Cases,
		losCases,
		cameraCases,
		moveCases,
		playerCases,
	};
}

function cppNumber(value) {
	if (!Number.isFinite(value)) throw new Error(`Non-finite case value ${value}`);
	return String(value);
}

function cppBox(value) {
	const kind = value.kind === 'prop' ? 'EBoxKind::Prop' : value.kind === 'slab' ? 'EBoxKind::Slab' : 'EBoxKind::Wall';
	return `{ ${cppNumber(value.x0)}, ${cppNumber(value.z0)}, ${cppNumber(value.x1)}, ${cppNumber(value.z1)}, `
		+ `${cppNumber(value.y0 ?? 0)}, ${cppNumber(value.h)}, ${value.los ? 'true' : 'false'}, ${kind}, `
		+ `${value.tag == null ? 'nullptr' : JSON.stringify(value.tag)} }`;
}

function cppDoors(value) {
	return `{ ${value.gatehouse ? 'true' : 'false'}, ${value.gate ? 'true' : 'false'}, ${value.chapelFront ? 'true' : 'false'} }`;
}

function cppArray(name, values, mapper) {
	const lines = [`inline constexpr Parity::${name} ${name}Values[] = {`];
	for (const value of values) lines.push(`\t${mapper(value)},`);
	lines.push('};', `inline constexpr std::size_t ${name}ValuesCount = sizeof(${name}Values) / sizeof(${name}Values[0]);`, '');
	return lines.join('\n');
}

function makeCaseHeader(cases) {
	return [
		'// Generated by Tools/sim/compare-collision.mjs.',
		'namespace ParityCases',
		'{',
		cppArray('FilterCase', cases.filterCases, (v) => `{ ${cppNumber(v.y)}, ${cppDoors(v.doors)} }`),
		cppArray('PointCase', cases.pointCases, (v) => `{ ${cppNumber(v.x)}, ${cppNumber(v.z)}, ${cppNumber(v.radius)}, ${cppNumber(v.y)}, ${cppDoors(v.doors)} }`),
		cppArray('OpeningCase', cases.openingCases, (v) => `{ ${cppNumber(v.x)}, ${cppNumber(v.z)}, ${cppNumber(v.nx)}, ${cppNumber(v.nz)}, ${cppNumber(v.radius)}, ${cppNumber(v.y)}, ${v.only}, ${cppNumber(v.reach)}, ${cppNumber(v.ahead)}, ${cppDoors(v.doors)} }`),
		cppArray('BoxPointCase', cases.boxPointCases, (v) => `{ ${cppNumber(v.x)}, ${cppNumber(v.z)}, ${cppNumber(v.radius)}, ${cppBox(v.box)} }`),
		cppArray('BodyPointCase', cases.bodyPointCases, (v) => `{ ${cppNumber(v.x)}, ${cppNumber(v.y)}, ${cppNumber(v.z)}, ${cppNumber(v.radius)}, ${cppBox(v.box)} }`),
		cppArray('Segment2Case', cases.segment2Cases, (v) => `{ ${cppNumber(v.ax)}, ${cppNumber(v.az)}, ${cppNumber(v.bx)}, ${cppNumber(v.bz)}, ${cppBox(v.box)} }`),
		cppArray('Segment3Case', cases.segment3Cases, (v) => `{ ${cppNumber(v.ax)}, ${cppNumber(v.ay)}, ${cppNumber(v.az)}, ${cppNumber(v.bx)}, ${cppNumber(v.by)}, ${cppNumber(v.bz)}, ${cppBox(v.box)} }`),
		cppArray('LosCase', cases.losCases, (v) => `{ { ${v.a.map(cppNumber).join(', ')} }, { ${v.b.map(cppNumber).join(', ')} }, ${cppDoors(v.doors)}, ${v.ignore} }`),
		cppArray('CameraCase', cases.cameraCases, (v) => `{ ${cppNumber(v.ax)}, ${cppNumber(v.az)}, ${cppNumber(v.ay)}, ${cppNumber(v.bx)}, ${cppNumber(v.bz)}, ${cppNumber(v.by)}, ${cppDoors(v.doors)} }`),
		cppArray('MoveCase', cases.moveCases, (v) => `{ ${cppNumber(v.x)}, ${cppNumber(v.z)}, ${cppNumber(v.dx)}, ${cppNumber(v.dz)}, ${cppNumber(v.radius)}, ${cppNumber(v.y)}, ${cppDoors(v.doors)} }`),
		cppArray('PlayerCase', cases.playerCases, (v) => `{ ${cppNumber(v.x)}, ${cppNumber(v.z)}, ${cppNumber(v.y)}, ${cppNumber(v.dx)}, ${cppNumber(v.dz)}, ${cppNumber(v.radius)}, ${cppDoors(v.doors)} }`),
		`inline constexpr std::size_t FilterCasesCount = FilterCaseValuesCount;`,
		`inline constexpr std::size_t PointCasesCount = PointCaseValuesCount;`,
		`inline constexpr std::size_t OpeningCasesCount = OpeningCaseValuesCount;`,
		`inline constexpr std::size_t BoxPointCasesCount = BoxPointCaseValuesCount;`,
		`inline constexpr std::size_t BodyPointCasesCount = BodyPointCaseValuesCount;`,
		`inline constexpr std::size_t Segment2CasesCount = Segment2CaseValuesCount;`,
		`inline constexpr std::size_t Segment3CasesCount = Segment3CaseValuesCount;`,
		`inline constexpr std::size_t LosCasesCount = LosCaseValuesCount;`,
		`inline constexpr std::size_t CameraCasesCount = CameraCaseValuesCount;`,
		`inline constexpr std::size_t MoveCasesCount = MoveCaseValuesCount;`,
		`inline constexpr std::size_t PlayerCasesCount = PlayerCaseValuesCount;`,
		`inline constexpr Parity::FilterCase FilterCases[] = { ${cases.filterCases.map((v) => `{ ${cppNumber(v.y)}, ${cppDoors(v.doors)} }`).join(', ')} };`,
		`inline constexpr Parity::PointCase PointCases[] = { ${cases.pointCases.map((v) => `{ ${cppNumber(v.x)}, ${cppNumber(v.z)}, ${cppNumber(v.radius)}, ${cppNumber(v.y)}, ${cppDoors(v.doors)} }`).join(', ')} };`,
		`inline constexpr Parity::OpeningCase OpeningCases[] = { ${cases.openingCases.map((v) => `{ ${cppNumber(v.x)}, ${cppNumber(v.z)}, ${cppNumber(v.nx)}, ${cppNumber(v.nz)}, ${cppNumber(v.radius)}, ${cppNumber(v.y)}, ${v.only}, ${cppNumber(v.reach)}, ${cppNumber(v.ahead)}, ${cppDoors(v.doors)} }`).join(', ')} };`,
		`inline constexpr Parity::BoxPointCase BoxPointCases[] = { ${cases.boxPointCases.map((v) => `{ ${cppNumber(v.x)}, ${cppNumber(v.z)}, ${cppNumber(v.radius)}, ${cppBox(v.box)} }`).join(', ')} };`,
		`inline constexpr Parity::BodyPointCase BodyPointCases[] = { ${cases.bodyPointCases.map((v) => `{ ${cppNumber(v.x)}, ${cppNumber(v.y)}, ${cppNumber(v.z)}, ${cppNumber(v.radius)}, ${cppBox(v.box)} }`).join(', ')} };`,
		`inline constexpr Parity::Segment2Case Segment2Cases[] = { ${cases.segment2Cases.map((v) => `{ ${cppNumber(v.ax)}, ${cppNumber(v.az)}, ${cppNumber(v.bx)}, ${cppNumber(v.bz)}, ${cppBox(v.box)} }`).join(', ')} };`,
		`inline constexpr Parity::Segment3Case Segment3Cases[] = { ${cases.segment3Cases.map((v) => `{ ${cppNumber(v.ax)}, ${cppNumber(v.ay)}, ${cppNumber(v.az)}, ${cppNumber(v.bx)}, ${cppNumber(v.by)}, ${cppNumber(v.bz)}, ${cppBox(v.box)} }`).join(', ')} };`,
		`inline constexpr Parity::LosCase LosCases[] = { ${cases.losCases.map((v) => `{ { ${v.a.map(cppNumber).join(', ')} }, { ${v.b.map(cppNumber).join(', ')} }, ${cppDoors(v.doors)}, ${v.ignore} }`).join(', ')} };`,
		`inline constexpr Parity::CameraCase CameraCases[] = { ${cases.cameraCases.map((v) => `{ ${cppNumber(v.ax)}, ${cppNumber(v.az)}, ${cppNumber(v.ay)}, ${cppNumber(v.bx)}, ${cppNumber(v.bz)}, ${cppNumber(v.by)}, ${cppDoors(v.doors)} }`).join(', ')} };`,
		`inline constexpr Parity::MoveCase MoveCases[] = { ${cases.moveCases.map((v) => `{ ${cppNumber(v.x)}, ${cppNumber(v.z)}, ${cppNumber(v.dx)}, ${cppNumber(v.dz)}, ${cppNumber(v.radius)}, ${cppNumber(v.y)}, ${cppDoors(v.doors)} }`).join(', ')} };`,
		`inline constexpr Parity::PlayerCase PlayerCases[] = { ${cases.playerCases.map((v) => `{ ${cppNumber(v.x)}, ${cppNumber(v.z)}, ${cppNumber(v.y)}, ${cppNumber(v.dx)}, ${cppNumber(v.dz)}, ${cppNumber(v.radius)}, ${cppDoors(v.doors)} }`).join(', ')} };`,
		'} // namespace ParityCases',
		'',
	].join('\n');
}

function makeReferenceEntry() {
	return `
import { readFileSync } from 'node:fs';
import {
  bodyOverlapsBox, cameraClearT, circleBlocked, circleOverlapsBox, cylsAt, findOpening,
  hasLineOfSight, moveCircle, segBox3T, segBoxT, solidBoxes,
} from './src/sim/collision.ts';
import { B1_FOUNDATION_BACKING, COLUMNS, DOORS, PROPS, SLABS, STAIR_MASS, WALLS, WELL } from './src/sim/level.ts';

const cases = JSON.parse(readFileSync(process.argv[2], 'utf8'));
const door = (d) => ({ gatehouse: d.gatehouse, gate: d.gate, chapelFront: d.chapelFront });
const finite = (x) => Number.isFinite(x) ? x : null;
const canonBox = (b) => ({ x0: b.x0, z0: b.z0, x1: b.x1, z1: b.z1, y0: b.y0 ?? 0, h: b.h, los: b.los, kind: b.kind, tag: b.tag ?? null });
const canonCyl = (c) => ({ x: c.x, z: c.z, r: c.r, losR: c.losR, y0: c.y0, h: c.h });
const ignoreDoor = (i) => i < 0 ? undefined : ['gatehouse', 'gate', 'chapelFront'][i];

function doorAssist(p, x0, z0, dx, dz, radius, boxes) {
  const len = Math.hypot(dx, dz);
  if (len < 1e-6) return;
  const cx = p.x - (x0 + dx), cz = p.z - (z0 + dz);
  const push = Math.hypot(cx, cz);
  if (push < len * 0.8) return;
  const tx0 = x0 + dx, tz0 = z0 + dz;
  for (const b of boxes) if (b.kind === 'prop' && circleOverlapsBox(tx0, tz0, radius, b)) return;
  for (const c of cylsAt(p.y ?? 0)) if (Math.hypot(tx0 - c.x, tz0 - c.z) < c.r + radius) return;
  const nx = cx / push, nz = cz / push;
  const tx = nz, tz = -nx;
  const along = (dx * tx + dz * tz) / len;
  const side = findOpening(p, nx, nz, radius, boxes, Math.abs(along) > 0.25 ? Math.sign(along) : 0, 1.2, 0.9, cylsAt(p.y ?? 0));
  if (!side) return;
  const slid = ((p.x - x0) * tx + (p.z - z0) * tz) * side;
  const add = Math.max(0, len - slid);
  moveCircle(p, tx * side * add, tz * side * add, radius, boxes, cylsAt(p.y ?? 0));
}

function movePlayer(c) {
  const p = { x: c.x, z: c.z, y: c.y };
  const doors = door(c.doors);
  const boxes = solidBoxes(doors, c.y);
  const cyls = cylsAt(c.y);
  moveCircle(p, c.dx, c.dz, c.radius, boxes, cyls);
  doorAssist(p, c.x, c.z, c.dx, c.dz, c.radius, boxes);
  return { x: p.x, z: p.z };
}

const result = {
  stats: {
    walls: WALLS.length,
    props: PROPS.length,
    stairMass: STAIR_MASS.length,
    slabs: SLABS.length,
    b1FoundationBacking: B1_FOUNDATION_BACKING.length,
    well: 1,
    columns: COLUMNS.length,
    doors: Object.keys(DOORS).length,
  },
  filters: cases.filterCases.map((c) => ({
    boxes: solidBoxes(door(c.doors), c.y).map(canonBox),
    cyls: cylsAt(c.y).map(canonCyl),
  })),
  points: cases.pointCases.map((c) => circleBlocked(
    c.x, c.z, c.radius, solidBoxes(door(c.doors), c.y), cylsAt(c.y))),
  openings: cases.openingCases.map((c) => findOpening(
    { x: c.x, z: c.z }, c.nx, c.nz, c.radius, solidBoxes(door(c.doors), c.y),
    c.only, c.reach, c.ahead, cylsAt(c.y))),
  boxPoints: cases.boxPointCases.map((c) => circleOverlapsBox(c.x, c.z, c.radius, c.box)),
  bodyPoints: cases.bodyPointCases.map((c) => bodyOverlapsBox({ x: c.x, y: c.y, z: c.z }, c.radius, c.box)),
  seg2d: cases.segment2Cases.map((c) => finite(segBoxT(c.ax, c.az, c.bx, c.bz, c.box))),
  seg3d: cases.segment3Cases.map((c) => finite(segBox3T(c.ax, c.ay, c.az, c.bx, c.by, c.bz, c.box))),
  los: cases.losCases.map((c) => hasLineOfSight(c.a[0], c.a[1], c.a[2], c.b[0], c.b[1], c.b[2], door(c.doors), ignoreDoor(c.ignore))),
  cameras: cases.cameraCases.map((c) => finite(cameraClearT(c.ax, c.az, c.ay, c.bx, c.bz, c.by, door(c.doors)))),
  moves: cases.moveCases.map((c) => {
    const p = { x: c.x, z: c.z };
    moveCircle(p, c.dx, c.dz, c.radius, solidBoxes(door(c.doors), c.y), cylsAt(c.y));
    return { x: p.x, z: p.z };
  }),
  players: cases.playerCases.map(movePlayer),
  doors: ['gatehouse', 'gate', 'chapelFront'].map((id) => canonBox(DOORS[id].box)),
};
process.stdout.write(JSON.stringify(result));
`;
}

function compareValues(expected, actual, path, tolerance) {
	if (typeof expected === 'number' && typeof actual === 'number') {
		const delta = Math.abs(expected - actual);
		const scale = Math.max(1, Math.abs(expected), Math.abs(actual));
		if (delta > tolerance * scale) {
			throw new Error(`${path}: TS=${expected} C++=${actual} delta=${delta}`);
		}
		return;
	}
	if (expected === null || actual === null || typeof expected !== typeof actual) {
		if (expected !== actual) throw new Error(`${path}: TS=${JSON.stringify(expected)} C++=${JSON.stringify(actual)}`);
		return;
	}
	if (Array.isArray(expected)) {
		if (!Array.isArray(actual) || expected.length !== actual.length) {
			throw new Error(`${path}: array length TS=${expected.length} C++=${actual?.length}`);
		}
		for (let i = 0; i < expected.length; i++) compareValues(expected[i], actual[i], `${path}[${i}]`, tolerance);
		return;
	}
	if (typeof expected === 'object') {
		const expectedKeys = Object.keys(expected).sort();
		const actualKeys = Object.keys(actual).sort();
		if (expectedKeys.join('|') !== actualKeys.join('|')) {
			throw new Error(`${path}: object keys TS=${expectedKeys.join(',')} C++=${actualKeys.join(',')}`);
		}
		for (const key of expectedKeys) compareValues(expected[key], actual[key], `${path}.${key}`, tolerance);
		return;
	}
	if (expected !== actual) throw new Error(`${path}: TS=${JSON.stringify(expected)} C++=${JSON.stringify(actual)}`);
}

try {
	const args = parseArgs(process.argv.slice(2));
	if (!existsSync(args.webRepo)) throw new Error(`Web repository not found: ${args.webRepo}`);
	const bundler = selectBundler(args);
	if (!existsSync(bundler.executable)) throw new Error(`${bundler.name} not found: ${bundler.executable}`);
	const exportCheckArgs = [
		join(ueRoot, 'Tools', 'sim', 'export-collision-data.mjs'),
		'--web-repo', args.webRepo,
		'--ref', args.ref,
		'--check',
	];
	if (args.esbuild) exportCheckArgs.push('--esbuild', args.esbuild);
	else if (args.rolldown) exportCheckArgs.push('--rolldown', args.rolldown);
	const dataCheck = run(process.execPath, exportCheckArgs, { encoding: 'utf8' }).trim();
	if (dataCheck) console.log(dataCheck);
	let commit = 'working-tree';
	let archive = null;
	try {
		commit = execFileSync('git', ['-C', args.webRepo, 'rev-parse', `${args.ref}^{commit}`], {
			encoding: 'utf8',
			stdio: ['ignore', 'pipe', 'ignore'],
		}).trim();
		archive = execFileSync('git', ['-C', args.webRepo, 'archive', '--format=tar', commit, 'src/sim'], {
			maxBuffer: 64 * 1024 * 1024,
			stdio: ['ignore', 'pipe', 'ignore'],
		});
	} catch {
		archive = null;
	}

	const temp = mkdtempSync(join(tmpdir(), 'ashen-collision-parity-'));
	try {
		if (archive) run('tar', ['-x', '-C', temp], { input: archive });
		else cpSync(join(args.webRepo, 'src', 'sim'), join(temp, 'src', 'sim'), { recursive: true });
		const cases = makeCases();
		const casesPath = join(temp, 'collision-parity-cases.json');
		const caseHeaderPath = join(temp, 'collision-parity-cases.inc');
		const referencePath = join(temp, 'collision-parity-reference.ts');
		const referenceBundle = join(temp, 'collision-parity-reference.mjs');
		const executable = join(temp, 'collision-parity-cpp');
		writeFileSync(casesPath, JSON.stringify(cases), 'utf8');
		writeFileSync(caseHeaderPath, makeCaseHeader(cases), 'utf8');
		writeFileSync(referencePath, makeReferenceEntry(), 'utf8');
		bundle(referencePath, referenceBundle, bundler);

		const referenceOutput = JSON.parse(run(process.execPath, [referenceBundle, casesPath], { encoding: 'utf8' }));
		const cxx = process.env.CXX || 'clang++';
		run(cxx, [
			'-std=c++17',
			'-O2',
			'-ffp-contract=off',
			'-DASHEN_COLLISION_STANDALONE=1',
			`-I${join(ueRoot, 'Source', 'AshenSim', 'Public')}`,
			`-I${temp}`,
			join(ueRoot, 'Tools', 'sim', 'collision-parity-harness.cpp'),
			join(ueRoot, 'Source', 'AshenSim', 'Private', 'AshCollision.cpp'),
			'-o', executable,
		]);
		const cppOutput = JSON.parse(run(executable, [], { encoding: 'utf8' }));
		if (args.dump) writeFileSync(args.dump, JSON.stringify({ reference: referenceOutput, cpp: cppOutput }, null, 2), 'utf8');
		compareValues(referenceOutput, cppOutput, 'root', args.tolerance);

		console.log(`Collision parity PASS: ${args.ref} (${commit.slice(0, 12)}) via ${bundler.name} ${run(bundler.executable, ['--version']).trim()}`);
		console.log(`  filters=${cases.filterCases.length} points=${cases.pointCases.length} openings=${cases.openingCases.length} `
			+ `seg2d=${cases.segment2Cases.length} seg3d=${cases.segment3Cases.length} los=${cases.losCases.length} `
			+ `cameras=${cases.cameraCases.length} moves=${cases.moveCases.length} players=${cases.playerCases.length}`);
	} finally {
		rmSync(temp, { recursive: true, force: true });
	}
} catch (error) {
	console.error(error instanceof Error ? error.message : error);
	process.exitCode = 1;
}
