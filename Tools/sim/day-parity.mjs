#!/usr/bin/env node
/**
 * True original-vs-C++ day parity check without UE/UBT.
 *
 * 1. Rolldown-bundles the pinned Three.js a7de377 sources and emits their day
 *    observations through day-oracle.mjs.
 * 2. Compiles the real Day/Night/WindChain simulation sources with the tiny
 *    standalone Core shim in Tools/sim/day_standalone.
 * 3. Runs the C++ harness and byte-compares the same TSV observations.
 *
 * A fresh source oracle is the default. --use-golden is useful when the clean
 * Three.js checkout is unavailable; it compares against day-golden.tsv instead.
 */
import { execFileSync, spawnSync } from 'node:child_process';
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const SCRIPT_DIR = path.dirname(fileURLToPath(import.meta.url));
const UE_ROOT = path.resolve(SCRIPT_DIR, '..', '..');
const SOURCE = path.join(UE_ROOT, 'Source', 'AshenSim');
const GOLDEN = path.join(SCRIPT_DIR, 'day-golden.tsv');

function usage() {
	console.error('usage: node Tools/sim/day-parity.mjs [--source-root DIR] [--rolldown FILE] [--cxx FILE] [--use-golden] [--write-golden]');
	process.exit(2);
}

function parseArgs(argv) {
	const args = {
		sourceRoot: process.env.ASH_DAY_SOURCE_ROOT ?? '/tmp/aw-clean',
		rolldown: process.env.ASH_ROLLDOWN ?? path.resolve(UE_ROOT, '../ashen-watch/node_modules/.bin/rolldown'),
		cxx: process.env.CXX ?? 'clang++',
		useGolden: false,
		writeGolden: false,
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
		else if (arg === '--cxx') args.cxx = value();
		else if (arg === '--use-golden') args.useGolden = true;
		else if (arg === '--write-golden') args.writeGolden = true;
		else if (arg === '--help' || arg === '-h') usage();
		else throw new Error(`unknown argument: ${arg}`);
	}
	return args;
}

const args = parseArgs(process.argv.slice(2));
const temp = mkdtempSync(path.join(tmpdir(), 'ashen-day-parity-'));
try {
	let original;
	if (args.useGolden) {
		if (!existsSync(GOLDEN)) throw new Error(`missing golden file: ${GOLDEN}`);
		original = readFileSync(GOLDEN, 'utf8');
		console.log(`original: ${GOLDEN}`);
	} else {
		original = execFileSync(process.execPath, [
			path.join(SCRIPT_DIR, 'day-oracle.mjs'),
			'--source-root', args.sourceRoot,
			'--rolldown', args.rolldown,
			'--stdout',
		], { encoding: 'utf8', maxBuffer: 16 * 1024 * 1024 });
		console.log(`original: ${args.sourceRoot} @ a7de377 via rolldown`);
	}
	if (args.writeGolden) {
		writeFileSync(GOLDEN, original);
		console.log(`wrote: ${GOLDEN}`);
	}

	const binary = path.join(temp, process.platform === 'win32' ? 'day-parity.exe' : 'day-parity');
	const compileArgs = [
		'-std=c++20',
		'-O2',
		'-Wno-format-security',
		'-DASHEN_COLLISION_STANDALONE',
		`-I${path.join(SCRIPT_DIR, 'day_standalone')}`,
		`-I${path.join(SOURCE, 'Public')}`,
		path.join(SOURCE, 'Private', 'AshCollision.cpp'),
		path.join(SOURCE, 'Private', 'AshLevel.cpp'),
		path.join(SOURCE, 'Private', 'AshDay.cpp'),
		path.join(SOURCE, 'Private', 'AshNight.cpp'),
		path.join(SOURCE, 'Private', 'AshWindChain.cpp'),
		path.join(SOURCE, 'Private', 'AshReliefWatch.cpp'),
		path.join(SCRIPT_DIR, 'day-parity-harness.cpp'),
		'-o', binary,
	];
	const compile = execFileSync(args.cxx, compileArgs, { encoding: 'utf8', stdio: 'pipe' });
	if (compile.trim()) process.stdout.write(compile);
	const actual = execFileSync(binary, [], { encoding: 'utf8', maxBuffer: 16 * 1024 * 1024 });

	writeFileSync(path.join(temp, 'original.tsv'), original);
	writeFileSync(path.join(temp, 'actual.tsv'), actual);
	if (original !== actual) {
		const diff = spawnSync('diff', ['-u', 'original.tsv', 'actual.tsv'], {
			cwd: temp,
			encoding: 'utf8',
		});
		if (diff.stdout) console.error(diff.stdout);
		if (diff.stderr) console.error(diff.stderr);
		process.exitCode = 1;
	} else {
		const rows = original.split('\n').filter(Boolean).length;
		console.log(`C++: ${args.cxx}`);
		console.log(`PASS: ${rows} day observations match the original`);
	}
} finally {
	rmSync(temp, { recursive: true, force: true });
}
