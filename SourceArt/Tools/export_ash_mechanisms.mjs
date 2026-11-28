#!/usr/bin/env node
/**
 * Standalone source exporter for the Ash mechanism replacement props.
 *
 * Outputs Saved/MechanismExport/AshMechanisms.glb plus a manifest consumed by
 * import_ash_mechanisms.py. It never loads an Unreal map and does not need UBT.
 *
 * Geometry conventions match the existing Three -> Interchange pipeline:
 *   glTF (x,y,z) metres -> Unreal (x,z,y) centimetres (Interchange conversion).
 *
 * Run:
 *   node SourceArt/Tools/export_ash_mechanisms.mjs
 * Optional:
 *   ASH_THREE_ROOT=/path/to/ashen-watch node ...
 */
import fs from 'node:fs/promises';
import path from 'node:path';
import { pathToFileURL, fileURLToPath } from 'node:url';
import { createRequire } from 'node:module';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const UE_ROOT = path.resolve(HERE, '../..');
const THREE_ROOT = path.resolve(process.env.ASH_THREE_ROOT || path.join(UE_ROOT, '..', 'ashen-watch'));
const OUT_DIR = path.join(UE_ROOT, 'Saved', 'MechanismExport');
const OUT_GLB = path.join(OUT_DIR, 'AshMechanisms.glb');
const OUT_MANIFEST = path.join(OUT_DIR, 'mechanisms.json');
const CHEST_GLB = path.join(THREE_ROOT, 'public', 'models', 'props', 'chest.glb');

const moduleFile = (p) => pathToFileURL(path.join(THREE_ROOT, 'node_modules', 'three', p)).href;
const THREE = await import(moduleFile('build/three.module.js'));
const { mergeGeometries } = await import(moduleFile('examples/jsm/utils/BufferGeometryUtils.js'));
const { RoundedBoxGeometry } = await import(moduleFile('examples/jsm/geometries/RoundedBoxGeometry.js'));
const { GLTFExporter } = await import(moduleFile('examples/jsm/exporters/GLTFExporter.js'));

await fs.mkdir(OUT_DIR, { recursive: true });

// GLTFExporter uses FileReader for its GLB packaging. Node has Blob but not
// FileReader, so provide the small async surface the exporter consumes.
if (typeof globalThis.FileReader === 'undefined') {
  globalThis.FileReader = class FileReader {
    readAsArrayBuffer(blob) {
      blob.arrayBuffer().then((buffer) => {
        this.result = buffer;
        if (this.onloadend) this.onloadend();
      }, (error) => {
        this.error = error;
        if (this.onerror) this.onerror(error);
        if (this.onloadend) this.onloadend();
      });
    }
    readAsDataURL(blob) {
      blob.arrayBuffer().then((buffer) => {
        this.result = `data:${blob.type || 'application/octet-stream'};base64,${Buffer.from(buffer).toString('base64')}`;
        if (this.onloadend) this.onloadend();
      }, (error) => {
        this.error = error;
        if (this.onerror) this.onerror(error);
        if (this.onloadend) this.onloadend();
      });
    }
  };
}

const MATERIALS = {
  iron: new THREE.MeshStandardMaterial({ name: 'AW_Mechanism_Iron', color: 0x2a2b2e, roughness: 0.85, metalness: 0.83 }),
  ironHighlight: new THREE.MeshStandardMaterial({ name: 'AW_Mechanism_IronHighlight', color: 0x3b3b3c, roughness: 0.42, metalness: 0.9 }),
  timber: new THREE.MeshStandardMaterial({ name: 'AW_Mechanism_Timber', color: 0x7a6248, roughness: 0.88, metalness: 0 }),
  stoneScar: new THREE.MeshStandardMaterial({ name: 'AW_Mechanism_StoneScar', color: 0x817869, roughness: 1, metalness: 0 }),
  chestAtlas: new THREE.MeshStandardMaterial({ name: 'AW_Mechanism_ChestAtlas', color: 0x7a6a52, roughness: 0.8, metalness: 1, side: THREE.DoubleSide }),
};

function mesh(name, geometry, material) {
  const m = new THREE.Mesh(geometry, material);
  m.name = name;
  return m;
}

function translated(geometry, x, y, z) {
  return geometry.translate(x, y, z);
}

function rounded(w, h, d, radius = Math.min(w, h, d) * 0.12, segments = 2) {
  return new RoundedBoxGeometry(w, h, d, segments, radius);
}

function rod(points, radius) {
  const curve = new THREE.CatmullRomCurve3(points.map((p) => new THREE.Vector3(...p)), false, 'centripetal');
  return new THREE.TubeGeometry(curve, 18, radius, 7, false);
}

function mergeAll(parts) {
  const normalized = parts.map((source) => {
    const g = source.index ? source.toNonIndexed() : source;
    if (!g.getAttribute('normal')) g.computeVertexNormals();
    if (!g.getAttribute('uv')) {
      g.setAttribute('uv', new THREE.Float32BufferAttribute(new Float32Array(g.attributes.position.count * 2), 2));
    }
    return g;
  });
  const merged = mergeGeometries(normalized, false);
  normalized.forEach((g, i) => { if (g !== parts[i]) g.dispose(); });
  return merged;
}

function readGlb(fileBuffer) {
  const view = new DataView(fileBuffer.buffer, fileBuffer.byteOffset, fileBuffer.byteLength);
  if (view.getUint32(0, true) !== 0x46546c67) throw new Error('Not a GLB: ' + CHEST_GLB);
  const version = view.getUint32(4, true);
  if (version !== 2) throw new Error(`Unsupported GLB version ${version}`);
  let offset = 12;
  let json = null;
  let bin = null;
  while (offset < fileBuffer.byteLength) {
    const length = view.getUint32(offset, true);
    const type = view.getUint32(offset + 4, true);
    const start = offset + 8;
    if (type === 0x4e4f534a) json = JSON.parse(Buffer.from(fileBuffer.subarray(start, start + length)).toString('utf8'));
    else if (type === 0x004e4942) bin = fileBuffer.subarray(start, start + length);
    offset = start + length;
  }
  if (!json || !bin) throw new Error('GLB is missing JSON or BIN chunk');
  return { json, bin };
}

function accessor(gltf, index) {
  const a = gltf.json.accessors[index];
  const bv = gltf.json.bufferViews[a.bufferView];
  const components = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type];
  const Type = {
    5120: Int8Array,
    5121: Uint8Array,
    5122: Int16Array,
    5123: Uint16Array,
    5125: Uint32Array,
    5126: Float32Array,
  }[a.componentType];
  if (!components || !Type) throw new Error('Unsupported accessor');
  const start = (bv.byteOffset || 0) + (a.byteOffset || 0);
  const stride = bv.byteStride || 0;
  if (!stride || stride === Type.BYTES_PER_ELEMENT * components) {
    return { array: new Type(gltf.bin.buffer, gltf.bin.byteOffset + start, a.count * components), count: a.count, components };
  }
  const copy = new Type(a.count * components);
  const source = new DataView(gltf.bin.buffer, gltf.bin.byteOffset);
  for (let i = 0; i < a.count; i++) {
    for (let c = 0; c < components; c++) {
      const at = start + i * stride + c * Type.BYTES_PER_ELEMENT;
      let value;
      if (Type === Float32Array) value = source.getFloat32(at, true);
      else if (Type === Uint16Array) value = source.getUint16(at, true);
      else if (Type === Uint32Array) value = source.getUint32(at, true);
      else if (Type === Uint8Array) value = source.getUint8(at);
      else if (Type === Int16Array) value = source.getInt16(at, true);
      else value = source.getInt8(at);
      copy[i * components + c] = value;
    }
  }
  return { array: copy, count: a.count, components };
}

function nodeMatrix(node) {
  const m = new THREE.Matrix4();
  if (node.matrix) return m.fromArray(node.matrix);
  const t = node.translation || [0, 0, 0];
  const r = node.rotation || [0, 0, 0, 1];
  const s = node.scale || [1, 1, 1];
  return m.compose(
    new THREE.Vector3(...t),
    new THREE.Quaternion(...r),
    new THREE.Vector3(...s),
  );
}

function chestPartGeometry(gltf, nodeName) {
  const nodeIndex = gltf.json.nodes.findIndex((n) => n.name === nodeName);
  if (nodeIndex < 0) throw new Error('Missing chest node: ' + nodeName);
  const node = gltf.json.nodes[nodeIndex];
  const sourceMesh = gltf.json.meshes[node.mesh];
  const geometries = sourceMesh.primitives.map((primitive) => {
    const pos = accessor(gltf, primitive.attributes.POSITION);
    const nor = accessor(gltf, primitive.attributes.NORMAL);
    const uv = accessor(gltf, primitive.attributes.TEXCOORD_0);
    const idx = accessor(gltf, primitive.indices);
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.BufferAttribute(pos.array, 3));
    g.setAttribute('normal', new THREE.BufferAttribute(nor.array, 3));
    g.setAttribute('uv', new THREE.BufferAttribute(uv.array, 2));
    g.setIndex(new THREE.BufferAttribute(idx.array, 1));
    g.applyMatrix4(nodeMatrix(node));
    return g;
  });
  if (geometries.length === 1) return geometries[0];
  const merged = mergeAll(geometries);
  geometries.forEach((g) => g.dispose());
  if (!merged) throw new Error('Could not merge chest node ' + nodeName);
  return merged;
}

const scene = new THREE.Scene();
scene.name = 'AshMechanisms';

// ---------------------------------------------------------------------------
// 1. North-arch wind chain. The ring local Y axis is the hole axis after the
// Interchange coordinate conversion, exactly what the runtime actor needs.
// ---------------------------------------------------------------------------
const link = new THREE.TorusGeometry(1, 0.194, 8, 20);
link.scale(0.034, 0.052, 0.048);
scene.add(mesh('SM_AW_Mechanism_WindChainLink', link, MATERIALS.iron));

const chainX = (1.82 + 2.92) / 2;
const groupWallZ = 27.32; // source frame, kept only for the authored local offsets
const wallStartX = -0.26;
const hookX = 0.28;
const ironParts = [];
const startPlate = rounded(0.125, 0.173, 0.018, 0.008, 2).translate(wallStartX, 2.39, 0.007);
const hookPlate = rounded(0.115, 0.17, 0.018, 0.008, 2).translate(hookX, 1.64, 0.007);
ironParts.push(startPlate, hookPlate);
ironParts.push(rod([[wallStartX, 2.42, 0.010], [wallStartX, 2.43, 0.100], [wallStartX, 2.40, 0.145], [wallStartX, 2.35, 0.115], [wallStartX, 2.35, 0.0]], 0.016));
ironParts.push(rod([[hookX, 1.67, 0.0], [hookX, 1.65, 0.09], [hookX - 0.007, 1.585, 0.13], [hookX + 0.024, 1.61, 0.155], [hookX + 0.032, 1.65, 0.15]], 0.015));
for (const [px, py] of [[wallStartX, 2.455], [wallStartX, 2.325], [hookX, 1.70], [hookX, 1.58]]) {
  const rivet = new THREE.SphereGeometry(0.014, 8, 6);
  rivet.scale(1, 1, 0.62).translate(px, py, 0.018);
  ironParts.push(rivet);
}
const fittings = mergeAll(ironParts);
ironParts.forEach((g) => g.dispose());
if (!fittings) throw new Error('Could not merge wind-chain fittings');
scene.add(mesh('SM_AW_Mechanism_WindChainFittings', fittings, MATERIALS.iron));

const scars = new THREE.BufferGeometry();
const scarPositions = [];
for (const [dx, dy, width, tilt] of [[-0.04, 1.26, 0.062, 0.012], [0.014, 1.30, 0.045, -0.014], [0.045, 1.35, 0.029, 0.010]]) {
  scarPositions.push(
    wallStartX + dx - width, dy, 0.002, wallStartX + dx, dy - 0.009, 0.009, wallStartX + dx + width, dy + tilt, 0.002,
    wallStartX + dx - width, dy, 0.002, wallStartX + dx + width, dy + tilt, 0.002, wallStartX + dx - 0.013, dy + 0.007, 0.004,
  );
}
scars.setAttribute('position', new THREE.Float32BufferAttribute(scarPositions, 3));
scars.computeVertexNormals();
scene.add(mesh('SM_AW_Mechanism_WindChainScars', scars, MATERIALS.stoneScar));

// ---------------------------------------------------------------------------
// 2. Altar chest. Preserve the source chest's 4k texture atlas and UVs, but
// split the body and lid and bake the lid around its real back-edge hinge.
// Scale 0.75 matches the original loadProp({size: 0.72}) fit.
// ---------------------------------------------------------------------------
const chestBuffer = await fs.readFile(CHEST_GLB);
const chest = readGlb(chestBuffer);
const chestScale = 0.75;
const hingeSource = new THREE.Vector3(0, 0.4205016791820526, -0.2571077048778534);
const baseParts = [
  chestPartGeometry(chest, 'treasure_chest_bottom'),
  chestPartGeometry(chest, 'treasure_chest_handle_left'),
  chestPartGeometry(chest, 'treasure_chest_handle_right'),
];
const chestBase = mergeAll(baseParts);
baseParts.forEach((g) => g.dispose());
if (!chestBase) throw new Error('Could not merge chest base');
chestBase.applyMatrix4(new THREE.Matrix4().makeScale(chestScale, chestScale, chestScale));
scene.add(mesh('SM_AW_Mechanism_ChestBase', chestBase, MATERIALS.chestAtlas));

const lidGeometry = chestPartGeometry(chest, 'treasure_chest_lid');
const inverseHinge = new THREE.Matrix4().makeTranslation(-hingeSource.x, -hingeSource.y, -hingeSource.z);
const chestLid = lidGeometry.applyMatrix4(inverseHinge).applyMatrix4(new THREE.Matrix4().makeScale(chestScale, chestScale, chestScale));
lidGeometry.dispose();
scene.add(mesh('SM_AW_Mechanism_ChestLid', chestLid, MATERIALS.chestAtlas));

const chestLockParts = [
  rounded(0.10, 0.12, 0.04, 0.012, 2),
  new THREE.TorusGeometry(0.021, 0.006, 6, 12).translate(0, -0.012, -0.022),
  rounded(0.074, 0.028, 0.012, 0.006, 2).translate(0, 0.038, -0.023),
];
for (const x of [-0.036, 0.036]) {
  const rivet = new THREE.SphereGeometry(0.008, 7, 5).scale(1, 1, 0.55).translate(x, 0.035, -0.023);
  chestLockParts.push(rivet);
}
const chestLock = mergeAll(chestLockParts);
chestLockParts.forEach((g) => g.dispose());
scene.add(mesh('SM_AW_Mechanism_ChestLock', chestLock, MATERIALS.iron));

const clapperParts = [];
clapperParts.push(new THREE.CylinderGeometry(0.014, 0.022, 0.26, 8).rotateZ(Math.PI / 2).translate(0.02, 0, 0));
clapperParts.push(new THREE.SphereGeometry(0.055, 10, 8).scale(1.6, 1, 1).translate(0.17, 0, 0));
clapperParts.push(new THREE.TorusGeometry(0.045, 0.012, 6, 12).translate(-0.16, 0, 0));
const chestClapper = mergeAll(clapperParts);
clapperParts.forEach((g) => g.dispose());
scene.add(mesh('SM_AW_Mechanism_ChestClapper', chestClapper, MATERIALS.iron));

// ---------------------------------------------------------------------------
// 3. Gatehouse sliding bolt and brackets. Local +X follows the existing door
// leaf width; the actor supplies the live hinge transform from the door tag.
// ---------------------------------------------------------------------------
const boltBarParts = [
  new THREE.CylinderGeometry(0.028, 0.028, 0.72, 10).rotateZ(Math.PI / 2),
];
for (const x of [-0.29, 0.29]) {
  boltBarParts.push(new THREE.CylinderGeometry(0.038, 0.038, 0.035, 10).rotateZ(Math.PI / 2).translate(x, 0, 0));
}
const boltBar = mergeAll(boltBarParts);
boltBarParts.forEach((g) => g.dispose());
scene.add(mesh('SM_AW_Mechanism_GatehouseBoltBar', boltBar, MATERIALS.iron));

const bracketParts = [
  rounded(0.09, 0.16, 0.06, 0.012, 2),
  new THREE.TorusGeometry(0.031, 0.009, 6, 12).translate(0, 0, 0.045),
];
const bracket = mergeAll(bracketParts);
bracketParts.forEach((g) => g.dispose());
scene.add(mesh('SM_AW_Mechanism_GatehouseBoltBracket', bracket, MATERIALS.iron));

const knobParts = [
  new THREE.SphereGeometry(0.045, 9, 7),
  new THREE.CylinderGeometry(0.012, 0.012, 0.055, 8).translate(0, 0, 0.035),
];
const knob = mergeAll(knobParts);
knobParts.forEach((g) => g.dispose());
scene.add(mesh('SM_AW_Mechanism_GatehouseBoltKnob', knob, MATERIALS.iron));

const keeperParts = [
  rounded(0.12, 0.16, 0.07, 0.012, 2),
  new THREE.TorusGeometry(0.033, 0.008, 6, 12).translate(0, 0, -0.048),
];
const keeper = mergeAll(keeperParts);
keeperParts.forEach((g) => g.dispose());
scene.add(mesh('SM_AW_Mechanism_GatehouseBoltKeeper', keeper, MATERIALS.iron));

const ring = new THREE.TorusGeometry(0.07, 0.012, 6, 14);
scene.add(mesh('SM_AW_Mechanism_DoorRing', ring, MATERIALS.iron));

// ---------------------------------------------------------------------------
// 4. Stair-gate jam: the original leaning timber wedge and one large chain
// link, hidden once Repairs.Gate is true.
// ---------------------------------------------------------------------------
const wedge = rounded(0.12, 1.9, 0.1, 0.018, 2);
scene.add(mesh('SM_AW_Mechanism_GateJamWedge', wedge, MATERIALS.timber));
const gateChain = new THREE.TorusGeometry(0.11, 0.02, 6, 14);
scene.add(mesh('SM_AW_Mechanism_GateJamChain', gateChain, MATERIALS.iron));

// ---------------------------------------------------------------------------
// 5. Export one GLB with one named root node per Unreal static mesh.
// ---------------------------------------------------------------------------
scene.updateMatrixWorld(true);
const exporter = new GLTFExporter();
const binary = await exporter.parseAsync(scene, { binary: true, onlyVisible: false, trs: true });
await fs.writeFile(OUT_GLB, Buffer.from(binary));

function ueBox(geometry) {
  geometry.computeBoundingBox();
  const b = geometry.boundingBox;
  const corners = [];
  for (const x of [b.min.x, b.max.x]) for (const y of [b.min.y, b.max.y]) for (const z of [b.min.z, b.max.z]) {
    corners.push([x, z, y].map((v) => v * 100));
  }
  const min = [Infinity, Infinity, Infinity];
  const max = [-Infinity, -Infinity, -Infinity];
  for (const c of corners) for (let i = 0; i < 3; i++) { min[i] = Math.min(min[i], c[i]); max[i] = Math.max(max[i], c[i]); }
  return { min, max };
}

const assets = scene.children.filter((o) => o.isMesh).map((o) => {
  const g = o.geometry;
  const tris = g.index ? g.index.count / 3 : g.attributes.position.count / 3;
  return {
    name: o.name,
    triangles: Math.round(tris),
    ueBoxCm: ueBox(g),
    material: o.material.name,
  };
});

const manifest = {
  version: 1,
  glb: path.basename(OUT_GLB),
  source: {
    threeRoot: THREE_ROOT,
    chest: CHEST_GLB,
  },
  coordinateSpace: 'glTF metres; UE import converts (x,y,z) -> (x,z,y)*100',
  windChain: {
    links: 15,
    pitchM: 0.073,
    actorLocationCm: [chainX * 100, -groupWallZ * 100, 0],
    freeStartCm: [wallStartX * 100, 0.115 * 100, 2.37 * 100],
    hookCm: [hookX * 100, 0.13 * 100, 1.62 * 100],
  },
  chest: {
    scale: chestScale,
    actorLocationCm: [2910, -1650, 155],
    actorYawDeg: 90,
    lidHingeCm: [0, hingeSource.z * chestScale * 100, hingeSource.y * chestScale * 100],
  },
  assets,
};
await fs.writeFile(OUT_MANIFEST, JSON.stringify(manifest, null, 2) + '\n');
console.log(`ASH_MECHANISM_EXPORT_OK ${OUT_GLB}`);
console.log(`ASH_MECHANISM_ASSETS ${assets.length}: ${assets.map((a) => a.name).join(', ')}`);
