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
let selected=-1, serial=0, deny=-1, active=0, peak=0, gate=null;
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
  if(cmd==='preload'){
    assert.equal(token,album);assert.ok(files[id]);events.push([cmd,id,size]);
    active++;peak=Math.max(peak,active);
    const hold=gate;gate=null;
    if(hold)await hold;
    active--;
    return [++serial,'QQ=='];
  }
  if(cmd==='activatePreload'){
    events.push([cmd,id,size]);
    if(id===deny){deny=-1;throw new Error('CHANGED');}
    selected=id;return true;
  }
  if(cmd==='settingsGet')return ['ru','dark','no','yes'];
  events.push([cmd,id,size]);
  if(cmd==='pending'||cmd==='ready'||cmd==='save'||cmd==='forget')return null;
  if(cmd==='folder'||cmd==='resume')return pack;
  assert.equal(token,album);
  assert.ok(files[id]);
  if(cmd==='read'){
    assert.ok([220,8192,0].includes(size));
    if(size!==220)selected=id;
    if(size!==220 && heldRead && heldRead.index===id){
      const gate=heldRead;heldRead=null;await gate.wait;
    }
    return 'QQ==';
  }
  calls.push([cmd,id]);
  if(cmd==='trash')assert.equal(id,selected,'background must not change trash target');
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
 await ids.open.click();await tick();await tick();
 check(files[3],'1 из 4');
 assert.equal(selected,3);
 assert.equal(peak,1);
 assert.equal(execute('preloadCache.size'),2);
 assert.deepEqual(events.filter(e=>e[0]==='preload').map(e=>e[1]),[2,0]);
 events.length=0;
 ids.next.click();await tick();await tick();
 check(files[2],'2 из 4');
 assert.equal(selected,2);
 assert.ok(events.some(e=>e[0]==='activatePreload'&&e[1]===2));
 assert.ok(!events.some(e=>e[0]==='read'&&e[1]===2&&e[2]!==220));
 deny=1;events.length=0;
 ids.next.click();await tick();await tick();
 check(files[1],'3 из 4');
 assert.ok(events.some(e=>e[0]==='activatePreload'&&e[1]===1));
 assert.ok(events.some(e=>e[0]==='read'&&e[1]===1&&e[2]!==220));
 assert.equal(selected,1);
 results.push('trashed');await ids.trash.click();await tick();
 assert.ok(calls.some(e=>e[0]==='trash'&&e[1]===1));
 ids.close.click();await tick();
 assert.equal(execute('preloadCache.size'),0);
 let release;gate=new Promise(r=>release=r);
 await ids.open.click();await tick();
 assert.equal(active,1);
 ids.close.click();await tick();release();await tick();
 assert.equal(execute('preloadCache.size'),0);
 assert.equal(active,0);assert.equal(peak,1);
 // Oversized decoded images must not remain cached, even if native data is small.
 execute('Image=class extends Image {constructor(){super();this.naturalWidth=16000;this.naturalHeight=16000;}}');
 await ids.open.click();await tick();await tick();
 assert.equal(execute('preloadCache.size'),0);
 ids.close.click();await tick();
 console.log('PASS preload ahead/behind, serial work, cache hit, invalidation fallback, safe Trash, close with worker pending, size budget');
})().catch(err=>{console.error(err);process.exitCode=1});
