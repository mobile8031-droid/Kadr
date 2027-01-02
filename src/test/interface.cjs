// Run with Node.js 18+ from the source directory. No real photos are accessed.
'use strict';
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const html = fs.readFileSync(require('node:path').join(__dirname, '..', 'Kadr.html'), 'utf8');
const js = html.split('<script>')[1].split('</script>')[0];
let clock=1200;
class Element {
  constructor(id){
    this.id=id; this.listeners={}; const classes=new Set();
    this.classList={add:(...args)=>args.forEach(k=>classes.add(k)),
      remove:(...args)=>args.forEach(k=>classes.delete(k)),
      toggle:(name,on)=>on?classes.add(name):classes.delete(name),
      contains:name=>classes.has(name)};
    this.style={}; this.children=[]; this.attributes={};
    this.hidden=false;this.clientWidth=960;this.clientHeight=480;
    this.naturalWidth=1360;this.naturalHeight=720;this.offsetWidth=960;
  }
  set src(value){this._src=value;queueMicrotask(()=>this.onload?.())}
  get src(){return this._src}
  setAttribute(k,v){this.attributes[k]=v}
  hasAttribute(k){return k in this.attributes}
  removeAttribute(k){delete this.attributes[k]}
  showModal(){this.open=true;this.setAttribute('open','')}
  close(){this.open=false;this.removeAttribute('open')}
  addEventListener(name,fn){this.listeners[name]=fn}
  click(){if(!this.disabled)return this.listeners.click?.({target:this})}
  closest(){return null}
  contains(node){return node===this || this.children.includes(node)}
  matches(selector){return selector===':hover' && !!this.hovered}
  append(el){this.children.push(el)}
  replaceChildren(...els){this.children=els[0]?.id==='frag'?els[0].children:els}
  getContext(){return {drawImage(){}}}
  toDataURL(){return 'data:image/jpeg;base64,QQ=='}
}
const ids={};
for(const m of html.matchAll(/\bid="([^"]+)"/g))ids[m[1]]=new Element(m[1]);
const doc=Object.assign(new Element('doc'),{
  getElementById:name=>ids[name], body:new Element('body'),
  createDocumentFragment:()=>new Element('frag'),createElement:name=>new Element(name)
});
const calls=[],results=[],events=[];
let heldRead=null;
function holdNextRead(index){
  let release;
  const wait=new Promise(r=>release=r);
  heldRead={index,wait};
  return release;
}
const files=['Лето 11.png','Лето 3.png','Лето 2.png','Лето 1.png'];
let album=22, pack=['Папка',files,'',album,true];
const bridge={async postMessage(args){
  const [cmd,token,id,size]=args;
  if(cmd==='preload')return null;
  if(cmd==='settingsGet')return ['ru','dark','no','yes'];
  events.push([cmd,id,size]);
  if(cmd==='pending'||cmd==='ready'||cmd==='save'||cmd==='forget')return null;
  if(cmd==='folder'||cmd==='resume')return pack;
  assert.equal(token,album);
  assert.ok(files[id]);
  if(cmd==='read'){
    assert.ok([220,8192,0].includes(size));
    if(size!==220 && heldRead && heldRead.index===id){
      const gate=heldRead;heldRead=null;await gate.wait;
    }
    return 'QQ==';
  }
  calls.push([cmd,id]);
  assert.ok(results.length,'unexpected file action');
  const r=results.shift();
  if(r instanceof Error)throw r;
  return r;
}};
const context=vm.createContext({
  console, document:doc, Image:Element, HTMLButtonElement:Element,HTMLDialogElement:Element,
  window:Object.assign(new Element('window'),{webkit:{messageHandlers:{kadr:bridge}},matchMedia:()=>({matches:false})}),
  atob, URL, Blob, Uint8Array,performance:{now:()=>clock},
  setTimeout:(f,n)=>{let t=setTimeout(f,n);t.unref();return t},clearTimeout
});
const execute=s=>vm.runInContext(s,context);
const tick=async()=>{await new Promise(r=>setImmediate(r));clock+=1000};
const key=(code,opts={})=>doc.listeners.keydown({target:doc,code,key:code,preventDefault(){},...opts});
const check=(file,number)=>{
  assert.equal(ids.fileName.textContent,file);assert.equal(ids.counter.textContent,number);
  assert.equal(ids.trash.disabled,false);assert.equal(ids.download.disabled,false);
  assert.equal(ids.photo.hidden,false);
};
(async()=>{
  execute(js);await tick();
  if(process.argv.includes('--dates')){
    pack.push(['2026-03-01','2026-02-01','2026-02-01','']);
    await ids.open.click();await tick();
    const sequence=()=>execute('order.map(i=>i.index).join(",")');
    check(files[0],'1 из 4');
    assert.equal(sequence(),'0,2,1,3');
    ids.ordered.click();await tick();check(files[0],'3 из 4');
    assert.equal(sequence(),'2,1,0,3');
    ids.ordered.click();await tick();check(files[0],'4 из 4');
    assert.equal(sequence(),'3,2,1,0');
    ids.ordered.click();await tick();ids.next.click();await tick();check(files[2],'2 из 4');
    console.log('PASS date order, ties, missing dates, name order, current item and navigation');
    return;
  }
  key('Delete');assert.equal(calls.length,0);
  await ids.open.click();await tick();check(files[3],'1 из 4');
  assert.equal(ids.strip.children.length,4);
  if(process.argv.includes('--realtime')){
    ids.playShow.click();
    for(const seconds of [5,10,15]){
      const before=ids.fileName.textContent;
      ids.delay.value=String(seconds);ids.delay.listeners.change();
      const start=Date.now();
      while(ids.fileName.textContent===before && Date.now()-start < seconds*1000+1200)
        await new Promise(r=>setTimeout(r,25));
      const elapsed=Date.now()-start;
      assert.notEqual(ids.fileName.textContent,before);
      assert.ok(elapsed>=seconds*1000-10 && elapsed<seconds*1000+1200);
      console.log('PASS',seconds,'seconds, elapsed',elapsed,'ms');
    }
    ids.playShow.click();return;
  }
  assert.ok(!ids.showTools.hidden);
  const stopped=()=>{assert.equal(execute('slideTimer'),null);
    assert.equal(ids.playShow.attributes['aria-pressed'],'false')};
  const delay=n=>{ids.delay.value=String(n);ids.delay.listeners.change()};
  const advance=async ms=>{
    const timer=execute('slideTimer');
    assert.equal(timer._idleTimeout,ms);
    const fire=timer._onTimeout;clearTimeout(timer);fire();await tick();
  };
  stopped();ids.playShow.click();
  assert.equal(ids.showLabel.textContent,'Пауза');
  assert.equal(execute('slideTimer._idleTimeout'),5000);
  const old=execute('slideTimer');delay(10);
  assert.ok(old._destroyed);
  await advance(10000);check(files[2],'2 из 4');
  delay(15);await advance(15000);check(files[1],'3 из 4');
  ids.playShow.click();stopped();delay(5);stopped();
  key('KeyP');key('KeyP',{repeat:true});await advance(5000);check(files[0],'4 из 4');
  await advance(5000);check(files[3],'1 из 4');
  ids.shuffled.click();
  const sequence=new Set();
  for(let i=0;i<4;i++){sequence.add(ids.fileName.textContent);await advance(5000)}
  assert.equal(sequence.size,4);ids.ordered.click();
  const before=execute('slideTimer');
  key('ArrowRight');await tick();assert.ok(before._destroyed);
  doc.hidden=true;doc.listeners.visibilitychange();assert.equal(execute('slideTimer'),null);
  doc.hidden=false;doc.listeners.visibilitychange();await advance(5000);
  key('Escape');stopped();assert.ok(!ids.viewer.hidden);
  ids.playShow.click();ids.helpBtn.click();stopped();ids.helpClose.click();
  ids.playShow.click();await ids.openMore.click();await tick();stopped();
  ids.playShow.click();ids.close.click();stopped();assert.ok(ids.showTools.hidden);
  await ids.open.click();await tick();check(files[3],'1 из 4');stopped();
  console.log('PASS: start, pause, interval change, loop, shuffle, visibility, navigation, help, folder switch and close.');
  const quiet=()=>doc.body.classList.contains('quiet');
  const layout=()=>JSON.stringify(ids.photo.style);
  const originalLayout=layout();
  const idle=()=>execute('clearTimeout(panelTimer); fadePanels()');
  assert.equal(execute('panelTimer._idleTimeout'),2000);
  idle();assert.ok(quiet());
  doc.listeners.pointermove({buttons:0});assert.ok(!quiet());
  for(const panel of [ids.topBar,ids.bottomBar]){
    panel.hovered=true;panel.listeners.pointerenter();
    doc.listeners.pointermove({buttons:0});idle();assert.ok(!quiet());
    panel.hovered=false;panel.listeners.pointerleave();
    assert.equal(execute('panelTimer._idleTimeout'),2000);
    idle();assert.ok(quiet());
  }
  key('Tab');doc.activeElement=ids.bottomBar;ids.bottomBar.listeners.focusin();
  idle();assert.ok(!quiet());
  doc.activeElement=doc.body;ids.bottomBar.listeners.focusout();idle();assert.ok(quiet());
  key('KeyT');assert.ok(ids.strip.hidden&&!quiet());key('KeyT');assert.ok(!ids.strip.hidden);
  assert.equal(layout(),originalLayout);
  doc.listeners.pointerdown({});ids.rotate.click();ids.zoomIn.click();
  const zoomed=layout();idle();assert.ok(quiet());doc.listeners.pointermove({buttons:0});
  assert.equal(layout(),zoomed);
  console.log('PASS: 2s timer, hover on both panels, keyboard, show/hide, strip, unchanged image position and zoom.');
  ids.playShow.click();
  let resolveCopy;
  results.push(new Promise(r=>resolveCopy=r));
  const pendingCopy=ids.download.click();
  assert.equal(ids.download.attributes['aria-busy'],'true');
  assert.ok(ids.download.disabled && ids.trash.disabled);
  await tick();
  assert.equal(ids.download.attributes['aria-busy'],'true');
  resolveCopy('copied');
  await pendingCopy;assert.deepEqual(calls.at(-1),['download',3]);
  assert.ok(!ids.download.hasAttribute('aria-busy') && !ids.download.disabled);
  stopped();assert.match(ids.toast.textContent,/Копия сохранена/);
  results.push(null);
  await ids.download.click();assert.ok(!ids.download.hasAttribute('aria-busy') && !ids.download.disabled);
  results.push(new Error('COPY'));await ids.download.click();assert.match(ids.toast.textContent,/Не удалось/);
  assert.ok(!ids.download.hasAttribute('aria-busy') && !ids.download.disabled);
  key('ArrowRight');await tick();check(files[2],'2 из 4');
  const n=calls.length;
  doc.hidden=true;key('Delete');doc.hidden=false;
  ids.trash.listeners.click({target:ids.trash,detail:2});
  let blocked=false;
  key('Enter',{target:ids.trash,repeat:true,preventDefault(){blocked=true}});
  assert.ok(blocked);
  assert.equal(calls.length,n);
  ids.helpBtn.click();key('Delete');ids.helpClose.click();
  key('Delete',{repeat:true});key('Backspace',{metaKey:true});key('Backspace',{shiftKey:true});
  assert.equal(calls.length,n);
  results.push(null);await ids.trash.click();await new Promise(r=>setImmediate(r));check(files[2],'2 из 4');
  key('Delete');assert.equal(calls.length,n+1);
  await tick();
  const beforeError=execute("order");
  let deny;
  results.push(new Promise((_,reject)=>deny=reject));
  key('Backspace');await tick();
  assert.equal(ids.fileName.textContent,files[1]);
  assert.equal(ids.photo.hidden,false);
  assert.ok(ids.trash.disabled && ids.download.disabled);
  assert.equal(execute("originals.length"),4);
  deny(new Error('TRASH'));await tick();check(files[2],'2 из 4');
  assert.equal(execute("order"),beforeError);
  assert.match(ids.toast.textContent,/Корзину/);
  results.push(new Error('CHANGED'));key('Delete');await tick();check(files[2],'2 из 4');
  assert.match(ids.toast.textContent,/изменился/);
  let finish;
  const retained=execute("new Map(miniatures)");
  const removed=execute("order[pos]");
  assert.equal(retained.size,4);
  events.length=0;
  results.push(new Promise(r=>finish=r));
  key('Delete');assert.ok(ids.trash.disabled&&ids.download.disabled);
  key('ArrowRight');key('Delete');ids.close.click();ids.trash.click();ids.shuffled.click();
  await tick();
  assert.equal(ids.fileName.textContent,files[1]);assert.equal(calls.length,n+4);
  assert.equal(ids.photo.hidden,false);
  assert.equal(execute("loadedItem===order[pos]"),true);
  assert.equal(execute("originals.length"),4);
  assert.ok(ids.trash.disabled&&ids.download.disabled);
  assert.deepEqual(events.slice(0,2),[['trash',2,undefined],['read',1,0]]);
  execute('savePosition()');assert.ok(!events.some(([cmd])=>cmd==='save'));
  const loaded=ids.photo.src;
  finish('trashed');await tick();check(files[1],'2 из 3');
  assert.equal(ids.photo.src,loaded);
  assert.equal(events.filter(([cmd])=>cmd==='read').length,1);
  assert.equal(execute("miniatures.size"),3);
  assert.ok(!execute("miniatures").has(removed));
  for(const [item,src] of retained)if(item!==removed)assert.equal(execute("miniatures").get(item),src);
  assert.equal(execute('originals.length'),3);
  console.log('PASS: neighbor visible while move pending, original restored on failure, no double read or premature save.');
  assert.equal(ids.strip.children.length,3);
  assert.deepEqual(calls.at(-1),['trash',2]);
  key('Delete',{repeat:true});key('Backspace',{repeat:true});assert.equal(calls.length,n+4);
  ids.shuffled.click();await tick();check(files[1],'1 из 3');
  const next=execute('order[1].name');
  results.push('trashed');await ids.trash.click();await tick();check(next,'1 из 2');
  assert.deepEqual(calls.at(-1),['trash',1]);assert.equal(ids.shuffled.attributes['aria-pressed'],'true');
  ids.ordered.click();key('End');await tick();check(files[0],'2 из 2');
  results.push('trashed');key('Backspace');await tick();check(files[3],'1 из 1');
  assert.ok(ids.next.hidden&&ids.prev.hidden);ids.playShow.click();stopped();
  results.push('trashed');key('Delete');await tick();
  assert.ok(!ids.home.hidden&&ids.viewer.hidden&&ids.resume.hidden);
  assert.deepEqual(calls.slice(-2),[['trash',0],['trash',3]]);
  assert.equal(results.length,0);
  assert.ok(!html.includes('после подтверждения'));
  assert.equal(execute('order.length'),0);assert.ok(!quiet());
  console.log('PASS: copy, errors, focus, cancellation, repeat guard, shuffled and ordered deletion, stable indexes, last photo.');
  await ids.open.click();await tick();check(files[3],'1 из 4');
  const late=holdNextRead(2);
  results.push(new Error('TRASH'));key('Delete');await tick();
  check(files[3],'1 из 4');assert.equal(heldRead,null);
  const oldURL=ids.photo.src;
  late();await tick();check(files[3],'1 из 4');
  assert.equal(ids.photo.src,oldURL);
  const slow=holdNextRead(2);
  results.push('trashed');key('Delete');await tick();
  assert.equal(ids.fileName.textContent,files[2]);
  assert.ok(ids.photo.hidden && ids.trash.disabled && ids.download.disabled);
  const seen=calls.length;
  key('Backspace');ids.trash.click();assert.equal(calls.length,seen);
  slow();await tick();check(files[2],'1 из 3');
  console.log('PASS: stale read ignored on rollback, and deletion remains locked until the next image loads.');
  if(process.argv.includes('--slow-trash')){
    events.length=0;
    const start=Date.now();
    results.push(new Promise(r=>setTimeout(()=>r('trashed'),1600)));
    const operation=ids.trash.click();await tick();
    assert.equal(ids.fileName.textContent,files[1]);
    assert.equal(ids.photo.hidden,false);
    assert.equal(execute('fileBusy'),true);
    assert.equal(execute('originals.length'),3);
    await new Promise(r=>setTimeout(r,800));
    assert.ok(ids.toast.textContent.includes(files[2]));
    assert.match(ids.toast.textContent,/Перемещаю/);
    assert.ok(ids.download.disabled && ids.trash.disabled);
    assert.equal(events.filter(([cmd])=>cmd==='save').length,0);
    key('Delete');ids.trash.click();key('Backspace');key('ArrowRight');
    assert.equal(calls.length,seen+1);
    await operation;check(files[1],'1 из 2');
    assert.equal(calls.length,seen+1);
    assert.ok(Date.now()-start>=1580);
    assert.equal(events.filter(([cmd])=>cmd==='read').length,1);
    assert.equal(events.filter(([cmd])=>cmd==='save').length,1);
    assert.ok(ids.toast.textContent.includes(files[2]));
    clock+=649;key('Delete');assert.equal(calls.length,seen+1);
    console.log('PASS: simulated 1600ms Trash, neighbor loaded while pending, no extra moves and 650ms guard preserved.');
  }
})().catch(err=>{console.error(err);process.exitCode=1});
