import assert from 'node:assert/strict';
import fs from 'node:fs';
import { gunzipSync } from 'node:zlib';
const root=new URL('./Lobby/',import.meta.url);
const expected=[90706,108678,122964];
for(let n=1;n<=3;n++) {
 const doc=JSON.parse(fs.readFileSync(new URL(`lobby-${n}.json`,root),'utf8'));
 const bytes=gunzipSync(fs.readFileSync(new URL(`lobby-${n}.bin.gz`,root)));
 const ids=new Set(doc.rows.map(r=>r.id));assert.equal(ids.size,doc.rows.length);
 assert(doc.rows.every(r=>r.parent===null||ids.has(r.parent)));
 let offset=0,triangles=0;
 for(const row of doc.rows.filter(r=>r.kind==='surface')) {
  assert.equal(row.offset,offset); assert(row.materialSlot<doc.materials.length);
  for(let t=0;t<row.triangles;t++) {
   const start=offset+t*100, slot=bytes.readUInt32LE(start+96); assert(slot<doc.materials.length);
   for(let v=0;v<24;v++) assert(Number.isFinite(bytes.readFloatLE(start+v*4)));
  }
  triangles+=row.triangles;offset+=row.triangles*100;
 }
 assert.equal(triangles,expected[n-1]);assert.equal(offset,bytes.length);assert(doc.presets.length);
}
console.log('PASS: source lobby hierarchy, triangle totals, coordinates and material-slot packing.');
