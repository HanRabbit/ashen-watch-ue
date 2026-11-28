// Record the source game's no-repairs playthrough. Only release inputs, no warp,
// world injection, time multiplier, remote repair, or unlimited lamp on either side.
import {execFileSync as run} from 'node:child_process';
import {mkdtempSync,rmSync,writeFileSync,readFileSync} from 'node:fs';
import path from 'node:path'; import {tmpdir} from 'node:os'; import {pathToFileURL} from 'node:url';
const root=path.resolve(process.argv[2]||'.'), temp=mkdtempSync(path.join(tmpdir(),'ashen-replay-'));
try {
 const git=(...args)=>run('git',['-C',root,...args],{encoding:'utf8'}).trim();
 if(git('rev-parse','HEAD')!=='a7de377916c5c39f15acfefe524a07599197eacd'||git('status','--porcelain','--','src','tests'))throw Error('Use original clean revision');
 const src=readFileSync(path.join(root,'tests/playthrough.test.ts'),'utf8').split("describe('整夜")[0]
 .replace("import { describe, expect, it } from 'vitest';",`import assert from 'node:assert/strict';const expect=v=>({toBe:w=>assert.equal(v,w),toBeGreaterThan:w=>assert.ok(v>w),toMatchObject:w=>{for(const k in w)assert.equal(v[k],w[k])}});`)
 .replaceAll("'../src/",`'${root}/src/`).replace("'./driver'",`'${root}/tests/driver.ts'`)
 .replace('d.w.lantern.on = true; d.w.lantern.oil = 300;',"d.use('refuel'); d.tick({},[{type:'toggleLantern'}]);");
 writeFileSync(path.join(temp,'trace.ts'),src+`
 const rows=[]; let ticks=0;const tick=Driver.prototype.tick;
 Driver.prototype.tick=function(p={},actions=[]){
 const a=actions[0]?.type??'', key=[+(p.forward??0),+(p.sprint??false),+(p.raise??false),+this.yaw.toFixed(10),({'':0,interact:1,toggleLantern:2,boardClosed:3,eat:4})[a]];
 if(key[4]===undefined)throw Error(a); const prev=rows.at(-1); if(prev && key[4]===0 && key.every((x,i)=>prev[i]===x))prev[5]++;else rows.push([...key,1]);ticks++;
 // The released overlay writes boardRead before resuming (main.ts boardClosed);
 // Driver's synthetic boardClosed action is otherwise one phase tick later.
 if(a==='boardClosed'){this.w.quest.boardRead=true;actions=[];}
 return tick.call(this,p,actions);};
 const d=playthrough([]);finish(d);export default {rows,ticks,hp:d.w.player.hp,oil:d.w.lantern.oil,played:d.w.played,wood:d.w.inv.wood,iron:d.w.inv.iron,night:d.w.nightT,x:d.w.player.x,z:d.w.player.z};`);
 const bundle=path.join(temp,'trace.mjs');run(path.join(root,'node_modules/.bin/rolldown'),[path.join(temp,'trace.ts'),'--platform','node','-f','esm','-o',bundle]);
 const {rows,...oracle}=(await import(pathToFileURL(bundle))).default;
 writeFileSync(path.resolve(import.meta.dirname,'../../Source/AshenWatchTests/Private/AshNightReplay.inl'),`// Generated original no-repair route. ${JSON.stringify(oracle)}\n`+rows.map(row=>`{${row.join(',')}},`).join('\n')+'\n');
 console.log(oracle,'input spans',rows.length);
} finally {rmSync(temp,{recursive:true,force:true});}
