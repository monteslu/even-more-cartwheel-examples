#!/usr/bin/env node
// glb-mask.mjs <file.glb> [cutoff]: every material with alpha made alpha-tested (MASK, two-sided) in place: Blender's
// exporter writes a cut-out leaf as BLEND, which the engine sorts and draws after the opaque scene.
import { readFileSync, writeFileSync } from 'node:fs';
const [file, cut = '0.45'] = process.argv.slice(2);
const b = readFileSync(file), jl = b.readUInt32LE(12);
const j = JSON.parse(b.toString('utf8', 20, 20 + jl));
for (const m of j.materials) if (m.alphaMode && m.alphaMode !== 'OPAQUE') m.alphaMode = 'MASK', m.alphaCutoff = +cut, m.doubleSided = true;
let js = Buffer.from(JSON.stringify(j));
js = Buffer.concat([js, Buffer.alloc((4 - (js.length % 4)) % 4, 0x20)]);
const rest = b.subarray(20 + jl), h = Buffer.alloc(20);
h.writeUInt32LE(0x46546c67, 0), h.writeUInt32LE(2, 4), h.writeUInt32LE(20 + js.length + rest.length, 8), h.writeUInt32LE(js.length, 12), h.writeUInt32LE(0x4e4f534a, 16);
writeFileSync(file, Buffer.concat([h, js, rest]));
