'use strict';
// Browser-side layout test, using a simulated AVKit bridge. No user files.
const {chromium}=require('playwright');
const assert=require('node:assert/strict');
const path=require('node:path');
const {pathToFileURL}=require('node:url');
(async()=>{
 const browser=await chromium.launch(process.env.CHROMIUM ? {executablePath:process.env.CHROMIUM}: {});
 try{
  const p=await browser.newPage({viewport:{width:1120,height:750}});
  const errors=[];p.on('pageerror',e=>errors.push(e.message));
  await p.addInitScript(()=>{
   window.calls=[];
   window.webkit={messageHandlers:{kadr:{async postMessage(args){
    window.calls.push(args);
    if(args[0]==='settingsGet')return ['ru','dark','no','yes'];
    if(args[0]==='folder')return ['Альбом',['a.png','b.mp4','c.MOV'],'b.mp4',2,true];
    if(args[0]==='videoOpen'||args[0]==='videoStatus')return 1;
    if(args[0]==='read'){
     const c=document.createElement('canvas');c.width=240;c.height=180;
     return c.toDataURL().split(',')[1];
    }
    return null;
   }}}};
  });
  await p.goto(pathToFileURL(path.resolve(__dirname,'../Kadr.html')).href);
  await p.click('#open');
  await p.waitForFunction(()=>!document.getElementById('trash').disabled);
  assert.equal(await p.locator('#fileName').textContent(),'b.mp4');
  const box=id=>p.locator('#'+id).boundingBox();
  for(const [width,height] of [[640,420],[701,600],[1120,750],[1440,900]]){
   await p.setViewportSize({width,height});await p.waitForTimeout(100);
   const v=await box('videoSurface'),top=await box('topBar'),bottom=await box('bottomBar'),prev=await box('prev'),next=await box('next');
   assert.ok(v.y>=top.height && v.y+v.height<=bottom.y);
   assert.ok(v.x>=prev.x+prev.width && v.x+v.width<=next.x);
   const n=await p.evaluate(()=>window.calls.filter(a=>a[0]==='videoLayout').at(-1));
   assert.deepEqual(n.slice(3),[v.x,height-v.y-v.height,v.width,v.height]);
  }
  await p.mouse.move(400,200);await p.waitForTimeout(2300);
  assert.equal(await p.locator('body.quiet').count(),0);
  await p.click('#stripToggle');await p.waitForTimeout(50);
  assert.ok((await box('videoSurface')).height>600);
  await p.click('#helpBtn');
  assert.ok(await p.locator('#help').isVisible());
  assert.ok(await p.evaluate(()=>window.calls.some(a=>a[0]==='videoHide')));
  await p.click('#helpClose');await p.click('#next');
  assert.equal(await p.locator('#fileName').textContent(),'c.MOV');
  await p.click('#next');
  await p.waitForSelector('#photo:visible');
  assert.equal(await p.locator('#fileName').textContent(),'a.png');
  assert.deepEqual(errors,[]);
  console.log('PASS: native video rectangle matches UI at four window sizes; navigation arrows/panels clear, strip, help, wrap to photo.');
 }finally{await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
