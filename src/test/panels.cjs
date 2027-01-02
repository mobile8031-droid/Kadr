'use strict';
// Run with Node.js, Playwright and Chromium. Uses a synthetic image in memory.
const {chromium}=require('playwright');
const assert=require('node:assert/strict');
const path=require('node:path');
const {pathToFileURL}=require('node:url');
(async()=>{
 const browser=await chromium.launch(process.env.CHROMIUM ? {executablePath:process.env.CHROMIUM} : {});
 try{
 const p=await browser.newPage({viewport:{width:1120,height:750}});
 const errors=[];
 p.on('pageerror',e=>errors.push(e.message));
 await p.addInitScript(()=>{
  let png;
  window.webkit={messageHandlers:{kadr:{async postMessage([cmd]){
   if(cmd==='preload')return null;
  if(cmd==='settingsGet')return ['ru','dark','no','yes'];
   if(cmd==='folder')return ['Альбом',['1.png','2.png','3.png'],'',1,true];
   if(cmd==='read'){
    if(!png){
     const c=document.createElement('canvas');c.width=1800;c.height=1800;
     const ctx=c.getContext('2d');ctx.fillStyle='#eeeeee';ctx.fillRect(0,0,1800,1800);
     png=c.toDataURL().split(',')[1];
    }
    return png;
   }
   return null;
  }}}};
 });
 await p.goto(pathToFileURL(path.resolve(process.argv[2] || path.join(__dirname,'../Kadr.html'))).href);
 const box=id=>p.locator('#'+id).boundingBox();
 const visible=async val=>p.waitForFunction(v=>['topBar','bottomBar'].every(id=>Number(getComputedStyle(document.getElementById(id)).opacity)===v),val,{timeout:4200});
 await p.click('#open');
 await p.mouse.move(465,320);
 await p.waitForSelector('#photo:visible');
 const frame=await box('photo');
 assert.equal(frame.height,750);
 assert.equal((await box('topBar')).height,52);
 assert.equal((await box('bottomBar')).height,113);
 assert.equal((await box('trash')).height,36);
 assert.equal((await box('download')).height,36);
 assert.equal((await box('zoomIn')).height,40);
 const thumb=await p.locator('#strip .thumb').first().boundingBox();
 assert.equal(thumb.height,64);
 assert.equal(thumb.width,76);
 assert.equal(thumb.y+thumb.height,747);
 await visible(0);
 assert.deepEqual(frame,await box('photo'));
 await p.mouse.move(510,330);
 await visible(1);
 await p.hover('#download');
 await p.waitForTimeout(2330);
 assert.equal(await p.locator('body.quiet').count(),0);
 await p.mouse.move(410,340);
 await visible(0);
 await p.keyboard.press('Tab'); await visible(1);
 await p.waitForTimeout(2360);
 assert.equal(await p.locator('body.quiet').count(),0);
 await p.mouse.click(400,340);
 await p.keyboard.press('t');
 assert.equal((await box('bottomBar')).height,45);
 assert.deepEqual(frame,await box('photo'));
 await p.keyboard.press('t');
 await p.keyboard.press('ArrowRight');
 await p.waitForSelector('#photo:visible');
 assert.equal(await p.locator('#fileName').textContent(),'2.png');
 await p.click('#zoomIn');
 const zoom=await box('photo');assert.ok(zoom.height>750);
 await p.mouse.move(411,315);
 await visible(0);assert.deepEqual(zoom,await box('photo'));
 await p.mouse.move(412,315);
 await visible(1);
 for(const [width,height] of [[640,420],[640,650],[701,600],[810,700],[980,700],[1440,900]]){
  await p.setViewportSize({width,height});
  await p.waitForTimeout(75);
  const stage=await box('stage');
  assert.deepEqual(stage,{x:0,y:0,width,height});
  for(const name of ['openMore','ordered','shuffled','playShow','delay','helpBtn','settingsBtn','close','zoomIn','rotate','download','trash','filterAll','filterPhoto','filterVideo']){
   const b=await box(name);
   assert.ok(b.x>=0 && b.y>=0 && b.x+b.width<=width && b.y+b.height<=height,JSON.stringify({name,b,width,height}));
  }
 }
 await p.click('#close');await p.waitForSelector('#home:visible');
 assert.equal(await p.locator('body.quiet').count(),0);
 assert.deepEqual(errors,[]);
 console.log('PASS: full stage at 7 sizes, fade, reveal, hover, keyboard focus, strip, next photo, zoom stability, close.');
 }finally{await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
