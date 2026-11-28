// Capture the running Web game after the asynchronous scan swap, not its loading material.
import {launch, BASE, OUT, clickButton} from '../../../ashen-watch/tools/lib.mjs';
import fs from 'node:fs/promises';
import path from 'node:path';
const {page,browser,errors}=await launch({channel:'chromium',headless:true,width:1280,height:720});
try {
  await page.addInitScript(()=>localStorage.setItem('ashen-watch/settings',JSON.stringify({quality:'high'})));
  await page.goto(BASE+'?preset=dev',{waitUntil:'domcontentloaded',timeout:90000});
  await page.waitForFunction(()=>!!window.__awDev?.view?.scene,null,{timeout:90000});
  await page.evaluate(async()=>{await window.__awTexReady;window.__awDev.fakeLock(true)});
  await clickButton(page,'新游戏'); await clickButton(page,'开始');
  const csv=await fs.readFile(new URL('./views.csv',import.meta.url),'utf8'), readings=[];
  const sim=([x,y,z])=>[x/100,z/100,-y/100];
  for(const row of csv.trim().split('\n').filter(l=>l.startsWith('spawn-'))){
    const [name,...coords]=row.split(','), v=coords.map(Number), pos=sim(v.slice(0,3)), look=sim(v.slice(3,6));
    await page.evaluate(({pos,look})=>{const d=window.__awDev;d.input.locked=false;d.screens.closeAll();d.hud(false);document.querySelector('#debug').style.display='none';d.view.cinematicDof=false;d.fixedCam(pos,look)},{pos,look});
    await page.waitForTimeout(800);
    const state=await page.evaluate(()=>{const d=window.__awDev,v=d.view,scans=[];v.scene.traverse(o=>{for(const m of [].concat(o.material||[])){if(!m.map?.image?.src?.includes('worn_tile_floor_diff'))continue; const maps=Object.fromEntries(['map','normalMap','roughnessMap','aoMap'].map(k=>[k,{file:m[k]?.image?.src?.split('/').pop(),width:m[k]?.image?.width,height:m[k]?.image?.height}]));if(!scans.length)scans.push(maps)}});return {vfov:v.camera.fov,phase:d.session.world.phase,scans,gpu:window.__awProbe.gpu()}});
    if(state.scans[0]?.map?.width!==1024)throw Error('Web scan was not loaded: '+JSON.stringify(state));
    await page.locator('canvas').first().screenshot({path:path.join(OUT,name+'.png')});readings.push({name,pos,look,...state});
  }
  if(errors.length)throw Error(errors.join('\n'));await fs.writeFile(path.join(OUT,'web.json'),JSON.stringify(readings,null,2)+'\n');
} catch(e) {console.error(errors.slice(0,15), await page.evaluate(()=>({text:document.body.innerText.slice(0,400),state:window.__awLoad})).catch(()=>null));throw e;} finally {await browser.close()}
