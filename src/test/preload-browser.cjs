'use strict';
// Real browser image decoding with a simulated native bridge; no user files.
const {chromium}=require('playwright');
const assert=require('node:assert/strict');
const path=require('node:path');
const {pathToFileURL}=require('node:url');
(async()=>{
 const browser=await chromium.launch(process.env.CHROMIUM?{executablePath:process.env.CHROMIUM}:{});
 try{
  const p=await browser.newPage({viewport:{width:1120,height:750}});
  const errors=[];p.on('pageerror',e=>errors.push(e.message));
  await p.addInitScript(()=>{
   let png;
   let selected=-1,serial=0;
   window.testCalls=[];
   window.webkit={messageHandlers:{kadr:{async postMessage([cmd,album,index,limit]){
    window.testCalls.push([cmd,index,limit]);
    if(cmd==='settingsGet')return ['ru','dark','no','yes'];
    if(cmd==='folder')return ['Album',['a.png','b.png','c.png'],'a.png',1,true];
    if(cmd==='read'||cmd==='preload'){
     if(!png){const c=document.createElement('canvas');c.width=640;c.height=480;const ctx=c.getContext('2d');ctx.fillStyle='#885544';ctx.fillRect(0,0,640,480);png=c.toDataURL().split(',')[1];}
     if(cmd==='preload'){await new Promise(r=>setTimeout(r,80));return [++serial,png];}
     if(limit!==220){await new Promise(r=>setTimeout(r,80));selected=index;}
     return png;
    }
    if(cmd==='activatePreload'){selected=index;return true;}
    if(cmd==='trash'){if(selected!==index)throw new Error('WRONG TARGET');return 'trashed';}
    return null;
   }}}};
  });
  await p.goto(pathToFileURL(path.resolve(__dirname,'../Kadr.html')).href);
  await p.click('#open');
  await p.waitForFunction(()=>!document.getElementById('photo').hidden&&preloadCache.size===2);
  assert.equal(await p.locator('#fileName').textContent(),'a.png');
  await p.evaluate(()=>testCalls.length=0);
  await p.click('#next');
  await p.waitForFunction(()=>!document.getElementById('photo').hidden&&document.getElementById('fileName').textContent==='b.png');
  const calls=await p.evaluate(()=>testCalls);
  assert.ok(calls.some(c=>c[0]==='activatePreload'&&c[1]===1));
  assert.ok(!calls.some(c=>c[0]==='read'&&c[1]===1&&c[2]!==220));
  assert.equal(await p.locator('#meta').textContent(),'640 × 480');
  await p.click('#close');
  assert.equal(await p.evaluate(()=>preloadCache.size),0);
  assert.deepEqual(errors,[]);
  console.log('PASS real Chromium: preload image decoding, cache URL reuse, native activation and cache clearing');
 }finally{await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
