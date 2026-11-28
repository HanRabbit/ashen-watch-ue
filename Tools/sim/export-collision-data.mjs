#!/usr/bin/env node

import { execFileSync, spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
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
		out: join(ueRoot, 'Source', 'AshenSim', 'Private', 'AshCollisionData.inl'),
		check: false,
		stdout: false,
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
		else if (arg === '--out') args.out = resolve(value());
		else if (arg === '--check') args.check = true;
		else if (arg === '--stdout') args.stdout = true;
		else if (arg === '--help' || arg === '-h') {
			console.log(`Usage: node Tools/sim/export-collision-data.mjs [options]

  --web-repo <path>  Clean Three.js repository (default: sibling ashen-watch)
  --ref <git-ref>    Source revision (default: a7de377)
  --esbuild <path>   Prefer an esbuild binary
  --rolldown <path>  Prefer a rolldown binary
  --out <path>       Generated .inl path
  --check            Fail when --out is stale; do not write
  --stdout           Print generated source`);
			process.exit(0);
		} else {
			throw new Error(`Unknown argument: ${arg}`);
		}
	}

	return args;
}

function run(command, args, options = {}) {
	const result = spawnSync(command, args, {
		encoding: options.encoding ?? 'utf8',
		input: options.input,
		maxBuffer: 64 * 1024 * 1024,
	});
	if (result.error) throw result.error;
	if (result.status !== 0) {
		throw new Error(`${command} failed (${result.status})\n${result.stderr ?? ''}${result.stdout ?? ''}`);
	}
	return result.stdout;
}

function sha256(buffer) {
	return createHash('sha256').update(buffer).digest('hex');
}

function number(value) {
	if (!Number.isFinite(value)) throw new Error(`Non-finite level value: ${value}`);
	return Number.isInteger(value) ? String(value) : String(value);
}

function cppString(value) {
	return value == null ? 'nullptr' : JSON.stringify(value);
}

function boxKind(kind) {
	if (kind === 'prop') return 'EBoxKind::Prop';
	if (kind === 'slab') return 'EBoxKind::Slab';
	return 'EBoxKind::Wall';
}

function boxLine(box, indent = '\t') {
	if (!box || !Number.isFinite(box.x0) || !Number.isFinite(box.x1) || !Number.isFinite(box.z0) || !Number.isFinite(box.z1)
		|| !Number.isFinite(box.h)) {
		throw new Error(`Malformed collision box: ${JSON.stringify(box)}`);
	}
	const y0 = box.y0 ?? 0;
	return `${indent}{ ${number(box.x0)}, ${number(box.z0)}, ${number(box.x1)}, ${number(box.z1)}, `
		+ `${number(y0)}, ${number(box.h)}, ${box.los ? 'true' : 'false'}, ${boxKind(box.kind)}, ${cppString(box.tag)} },`;
}

function cylinderLine(cylinder, indent = '\t') {
	return `${indent}{ ${number(cylinder.x)}, ${number(cylinder.z)}, ${number(cylinder.r)}, `
		+ `${number(cylinder.losR)}, ${number(cylinder.y0)}, ${number(cylinder.h)} },`;
}

function arrayBlock(name, values, comment) {
	const lines = [`// ${comment}`, `inline constexpr FCollisionBox ${name}[] = {`];
	for (const value of values) lines.push(boxLine(value));
	lines.push('};', '');
	return lines;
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

function extractLevelData(webRepo, ref, bundler) {
	if (!existsSync(webRepo)) throw new Error(`Web repository not found: ${webRepo}`);
	if (!existsSync(bundler.executable)) {
		throw new Error(`${bundler.name} not found: ${bundler.executable}`);
	}

	let commit = 'working-tree';
	let archive = null;
	try {
		commit = execFileSync('git', ['-C', webRepo, 'rev-parse', `${ref}^{commit}`], {
			encoding: 'utf8',
			stdio: ['ignore', 'pipe', 'ignore'],
		}).trim();
		archive = execFileSync('git', ['-C', webRepo, 'archive', '--format=tar', commit, 'src/sim'], {
			maxBuffer: 64 * 1024 * 1024,
			stdio: ['ignore', 'pipe', 'ignore'],
		});
	} catch {
		// A clean source checkout (for example /tmp/aw-clean/a7de377) may not
		// retain .git. Fall back to that checkout after verifying its sources.
		archive = null;
	}
	if (!existsSync(join(webRepo, 'src', 'sim', 'level.ts')) || !existsSync(join(webRepo, 'src', 'sim', 'collision.ts'))) {
		throw new Error(`Source checkout is missing src/sim/level.ts or collision.ts: ${webRepo}`);
	}

	const temp = mkdtempSync(join(tmpdir(), 'ashen-collision-export-'));
	try {
		if (archive) run('tar', ['-x', '-C', temp], { input: archive });
		else cpSync(join(webRepo, 'src', 'sim'), join(temp, 'src', 'sim'), { recursive: true });
		const levelSource = readFileSync(join(temp, 'src', 'sim', 'level.ts'));
		const collisionSource = readFileSync(join(temp, 'src', 'sim', 'collision.ts'));
		const entry = join(temp, 'collision-data-entry.ts');
		const bundle = join(temp, 'collision-data-entry.bundle.mjs');
		writeFileSync(entry, `
import { B1_FOUNDATION_BACKING, COLUMNS, DOORS, PROPS, SLABS, STAIR_MASS, WALLS, WELL } from './src/sim/level.ts';
process.stdout.write(JSON.stringify({
  WALLS, PROPS, STAIR_MASS, SLABS, B1_FOUNDATION_BACKING, WELL, COLUMNS,
  DOORS: [DOORS.gatehouse.box, DOORS.gate.box, DOORS.chapelFront.box],
}));
`, 'utf8');

		const bundlerVersion = run(bundler.executable, ['--version']).trim();
		if (bundler.name === 'esbuild') {
			run(bundler.executable, [
				entry,
				'--bundle',
				'--platform=node',
				'--format=esm',
				'--target=node20',
				`--outfile=${bundle}`,
				'--log-level=warning',
			]);
		} else {
			run(bundler.executable, [
				entry,
				'-f', 'esm',
				'-o', bundle,
				'--platform', 'node',
				'--logLevel', 'warn',
			]);
		}
		const data = JSON.parse(run(process.execPath, [bundle], { encoding: 'utf8' }));
		return {
			data,
			commit,
			bundlerName: bundler.name,
			bundlerVersion,
			levelHash: sha256(levelSource),
			collisionHash: sha256(collisionSource),
		};
	} finally {
		rmSync(temp, { recursive: true, force: true });
	}
}

function generateSource({ data, levelHash, collisionHash }, ref) {
	const expectedArrays = ['WALLS', 'PROPS', 'STAIR_MASS', 'SLABS', 'B1_FOUNDATION_BACKING', 'COLUMNS', 'DOORS'];
	for (const key of expectedArrays) {
		if (!Array.isArray(data[key])) throw new Error(`level.ts export is missing array ${key}`);
	}
	if (!data.WELL) throw new Error('level.ts export is missing WELL');

	const lines = [
		'// @generated by Tools/sim/export-collision-data.mjs -- do not edit by hand.',
		`// Three.js source @ ${ref}`,
		`// level.ts    sha256 ${levelHash}`,
		`// collision.ts sha256 ${collisionHash}`,
		'',
		'namespace Ashen::Detail',
		'{',
		'',
	];

	lines.push(...arrayBlock('GWalls', data.WALLS, `WALLS (${data.WALLS.length})`));
	lines.push(...arrayBlock('GProps', data.PROPS, `PROPS (${data.PROPS.length})`));
	lines.push(...arrayBlock('GStairMass', data.STAIR_MASS, `STAIR_MASS (${data.STAIR_MASS.length})`));
	lines.push(...arrayBlock('GSlabs', data.SLABS, `SLABS (${data.SLABS.length})`));
	lines.push(...arrayBlock('GB1FoundationBacking', data.B1_FOUNDATION_BACKING, `B1_FOUNDATION_BACKING (${data.B1_FOUNDATION_BACKING.length})`));

	lines.push(
		`// WELL`,
		`inline constexpr FCylinder GWell = ${cylinderLine(data.WELL, '').trim().replace(/,$/, '')};`,
		'',
		`// COLUMNS (${data.COLUMNS.length})`,
		'inline constexpr FCylinder GColumns[] = {',
	);
	for (const column of data.COLUMNS) lines.push(cylinderLine(column));
	lines.push('};', '', '// DOORS in Object.keys() order: gatehouse, gate, chapelFront.');
	lines.push('inline constexpr FCollisionBox GDoorBoxes[] = {');
	for (const box of data.DOORS) lines.push(boxLine(box));
	lines.push(
		'};',
		'',
		'static_assert(sizeof(GWalls) / sizeof(GWalls[0]) == ' + data.WALLS.length + ');',
		'static_assert(sizeof(GProps) / sizeof(GProps[0]) == ' + data.PROPS.length + ');',
		'static_assert(sizeof(GStairMass) / sizeof(GStairMass[0]) == ' + data.STAIR_MASS.length + ');',
		'static_assert(sizeof(GSlabs) / sizeof(GSlabs[0]) == ' + data.SLABS.length + ');',
		'static_assert(sizeof(GB1FoundationBacking) / sizeof(GB1FoundationBacking[0]) == ' + data.B1_FOUNDATION_BACKING.length + ');',
		'static_assert(sizeof(GColumns) / sizeof(GColumns[0]) == ' + data.COLUMNS.length + ');',
		'static_assert(sizeof(GDoorBoxes) / sizeof(GDoorBoxes[0]) == 3);',
		'',
		'} // namespace Ashen::Detail',
		'',
	);
	return lines.join('\n');
}

try {
	const args = parseArgs(process.argv.slice(2));
	const extracted = extractLevelData(args.webRepo, args.ref, selectBundler(args));
	const generated = generateSource(extracted, args.ref);

	if (args.stdout) process.stdout.write(generated);
	if (args.check) {
		const current = existsSync(args.out) ? readFileSync(args.out, 'utf8') : '';
		if (current !== generated) {
			console.error(`Stale generated collision data: ${args.out}`);
			process.exitCode = 1;
		} else {
			console.log(`Collision data is current: ${args.out}`);
		}
	} else if (!args.stdout) {
		mkdirSync(dirname(args.out), { recursive: true });
		writeFileSync(args.out, generated, 'utf8');
		console.log(`Wrote ${args.out}`);
	}
} catch (error) {
	console.error(error instanceof Error ? error.message : error);
	process.exitCode = 1;
}
