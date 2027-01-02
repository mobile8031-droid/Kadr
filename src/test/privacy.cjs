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
  if(cmd==='ready')return 'Old private folder';
  if(cmd==='pending'||cmd==='save'||cmd==='forget')return null;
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
  assert.equal(ids.resume.hidden,true);
  assert.equal(ids.againName.textContent,'');
  await ids.open.click();await tick();check(files[3],'1 из 4');
  assert.equal(ids.againName.textContent,'Папка');
  ids.close.click();await tick();
  assert.equal(ids.resume.hidden,false);
  await ids.again.click();await tick();check(files[3],'1 из 4');
  ids.close.click();await tick();
  await ids.forget.click();await tick();
  assert.equal(ids.resume.hidden,true);
  await ids.open.click();await tick();ids.close.click();await tick();
  assert.equal(ids.resume.hidden,false);
  await execute('initDesktop()');await tick();
  assert.equal(ids.resume.hidden,true);assert.equal(ids.againName.textContent,'');
  assert.match(html,/<svg class="logo"[^>]*>[\s\S]*?id="logo-sun"[\s\S]*?#fb2025/);
  assert.match(html,/<svg class="landscape"[^>]*>[\s\S]*?id="landscape-sun"/);
  assert.match(html,/#again\{[^}]*color:var\(--ink\)/);
  assert.match(html,/\.primary\{[^}]*box-shadow:inset 0 0 0 1px var\(--outline\)/);
  console.log('PASS session-only resume, legacy history ignored, forget, clean restart, theme and brand tokens');
})().catch(err=>{console.error(err);process.exitCode=1});
