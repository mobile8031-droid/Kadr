// Run with Node, Playwright and Chromium.
// All photos and system replies in this test are synthetic.
'use strict';
const fs = require('node:fs');
const assert = require('node:assert/strict');
const path = require('node:path');
const file = path.join(__dirname, '..', 'Kadr.html');
function installBridge(){
  const png = ['#bb4422','#449954','#2288cc'].map((fill,i)=>{
    const c=document.createElement('canvas');
    c.width=720+i*100;c.height=480;
    const ctx=c.getContext('2d');
    ctx.fillStyle=fill;ctx.fillRect(0,0,c.width,c.height);
    return c.toDataURL().split(',')[1];
  });
  const state=window.mock={moves:[],reads:[],saves:[],deny:true};
  window.webkit={messageHandlers:{kadr:{async postMessage([cmd,token,id,limit]){
    if(cmd==='preload')return null;
  if(cmd==='settingsGet')return ['ru','dark','no','yes'];
    if(cmd==='folder')return ['Album',['a.png','b.png','c.png'],'',1,true];
    if(cmd==='save')state.saves.push(id);
    if(cmd==='read'){
      if(limit!==220)state.reads.push(id);
      return png[id];
    }
    if(cmd==='trash'){
      state.moves.push(id);
      state.started=performance.now();
      state.done=false;
      await new Promise(resolve=>setTimeout(resolve,1600));
      state.done=true;
      if(state.deny)throw new Error('TRASH');
      return 'trashed';
    }
    return null;
  }}}};
}
async function runBrowserTest(){
 const log=[],id=k=>document.getElementById(k);
 const sleep=ms=>new Promise(r=>setTimeout(r,ms));
 const expect=(ok,msg)=>{if(!ok)throw Error(msg)};
 async function until(fn,msg){
    const start=performance.now();
    while(!fn()){if(performance.now()-start>6000)throw Error(msg);await sleep(10)}
 }
 const st=window.mock;
 const visible=w=>!id('photo').hidden && id('photo').naturalWidth===w && id('photo').getBoundingClientRect().height>0;
 const key=(name,repeat=false)=>document.dispatchEvent(new KeyboardEvent('keydown',{key:name,code:name,repeat,bubbles:true,cancelable:true}));
 try{
   id('open').click();
   await until(()=>visible(720)&&!id('trash').disabled,'open');
   key('ArrowRight');
   await until(()=>visible(820)&&!id('trash').disabled,'navigation');
   for(const deny of [true,false]){
     st.deny=deny;st.saves.length=0;st.reads.length=0;
     const prior=st.moves.length;
     if(deny)id('trash').click();else key('Delete');
     await until(()=>visible(920),'neighbor');
     await new Promise(r=>requestAnimationFrame(()=>requestAnimationFrame(r)));
     const ms=Math.round(performance.now()-st.started);
     expect(!st.done && id('trash').disabled && id('download').disabled,'must show neighbor before completion');
     key('Delete');key('Backspace',true);id('trash').click();key('ArrowRight');id('close').click();
     await sleep(650);
     expect(st.saves.length===0 && visible(920) && !st.done,'tentative selection leaked');
     expect(st.moves.length===prior+1 && st.moves[prior]===1,'wrong or duplicate move');
     expect(id('toast').textContent.includes('b.png') && !id('toast').textContent.includes('c.png'),'wrong pending label');
     await until(()=>st.done && !id('trash').disabled,'unlock');
     key('Delete');
     expect(st.moves.length===prior+1,'repeat guard');
     expect(visible(deny?820:920),'incorrect final frame');
     expect(id('counter').textContent===(deny?'2 из 3':'2 из 2'),'incorrect final index');
     expect(st.reads.join(',')===(deny?'2,1':'2'),'extra full frame read');
     expect(deny?id('toast').textContent.includes('Не удалось'):id('toast').textContent.includes('b.png'),'incorrect notification');
     log.push('PASS '+(deny?'rollback':'success')+' | neighbor visible at '+ms+' ms with simulated 1600 ms Trash');
     await sleep(720);
   }
   log.push('PASS repeat guard, album count, navigation lock and single read');
   document.body.dataset.test='pass';
 }catch(e){log.push('FAIL '+e.message);document.body.dataset.test='fail'}
 const out=document.createElement('pre');out.id='out';out.textContent=log.join('\n');
 out.style.cssText='white-space:pre-wrap;background:#151923;color:white;padding:20px;position:fixed;inset:0;z-index:100;font-size:16px';
 document.body.append(out);
}
const html=fs.readFileSync(file,'utf8')
  .replace('<script>','<script>('+installBridge.toString()+')();</script><script>')
  .replace('</body>','<script>('+runBrowserTest.toString()+')();</script></body>');
(async()=>{
 const {chromium}=require('playwright');
 const browser=await chromium.launch(process.env.CHROMIUM ? {executablePath:process.env.CHROMIUM}: {});
 try{
   const p=await browser.newPage({viewport:{width:1120,height:750}});
   const errors=[];p.on('pageerror',e=>errors.push(e.message));
   await p.setContent(html);await p.waitForSelector('#out',{timeout:18000});
   console.log(await p.locator('#out').innerText());
   assert.equal(await p.locator('body').getAttribute('data-test'),'pass');assert.deepEqual(errors,[]);
 }finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
