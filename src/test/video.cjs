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
  if(cmd==='videoStatus'||cmd==='videoOpen')return 1;
  if(cmd.startsWith('video'))return null;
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
  files.splice(0,files.length,'1.png','2.MOV','3.mp4','4.png','5.mkv','6.txt');
  pack=['Папка',files,'',album,true];
  await ids.open.click();await tick();
  check('1.png','1 из 4');
  assert.equal(ids.strip.children.length,4);
  ids.next.click();await tick();
  assert.equal(ids.fileName.textContent,'2.MOV');
  assert.equal(ids.photo.hidden,true);
  assert.equal(ids.videoSurface.hidden,false);
  assert.equal(ids.trash.disabled,false);
  assert.equal(ids.download.disabled,false);
  assert.ok(events.some(e=>e[0]==='videoOpen'&&e[1]===1));
  assert.ok(events.some(e=>e[0]==='videoLayout'&&e[1]===1));
  assert.ok(!events.some(e=>e[0]==='read'&&[1,2].includes(e[1])));
  ids.videoPlay.click();await tick();
  assert.ok(events.some(e=>e[0]==='videoToggle'));
  key('Space',{target:{closest(){return null}}});await tick();
  assert.equal(events.filter(e=>e[0]==='videoToggle').length,2);
  ids.helpBtn.click();await tick();
  assert.ok(events.some(e=>e[0]==='videoHide'));
  ids.helpClose.click();ids.help.listeners.close();await tick();
  assert.equal(events.filter(e=>e[0]==='videoLayout').length>=2,true);
  key('ArrowRight');await tick();
  assert.equal(ids.fileName.textContent,'3.mp4');
  assert.ok(events.some(e=>e[0]==='videoClose'&&e[1]===1));
  ids.playShow.click();await tick();
  execute('window.kadrVideoEnded(22,1)');await tick();
  assert.equal(ids.fileName.textContent,'3.mp4','old native event ignored');
  execute('window.kadrVideoEnded(22,2)');await tick();
  check('4.png','4 из 4');
  ids.playShow.click();
  key('ArrowLeft');await tick();
  assert.equal(ids.fileName.textContent,'3.mp4');
  results.push('copied');await ids.download.click();await tick();
  results.push(new Error('TRASH'));await ids.trash.click();await tick();
  assert.equal(ids.fileName.textContent,'3.mp4');
  assert.equal(ids.videoSurface.hidden,false);
  results.push('trashed');await ids.trash.click();await tick();
  check('4.png','3 из 3');
  key('ArrowLeft');await tick();
  assert.equal(ids.fileName.textContent,'2.MOV');
  await ids.close.click();await tick();
  assert.equal(ids.videoSurface.hidden,true);
  assert.equal(ids.viewer.hidden,true);
  console.log('PASS: mixed order, video player routing/layout, no video base64 reads, play/pause, help, stale end, slideshow end, copy, failed and successful Trash, close.');
})().catch(err=>{console.error(err);process.exitCode=1});
