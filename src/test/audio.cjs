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
let playingAudio=false, audioCurrent=0, audioEnd=0;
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
  if(cmd==='compactOn'||cmd==='compactOff')return null;
  if(cmd==='audioOpen'){playingAudio=false;audioCurrent=0;audioEnd=0;return [180000,0,false,0];}
  if(cmd==='audioClose'){playingAudio=false;return null;}
  if(cmd==='audioArtwork')return null;
  if(cmd==='audioToggle'){playingAudio=!playingAudio;audioEnd=0;}
  if(cmd==='audioSeek'){audioCurrent=size;audioEnd=0;}
  if(cmd==='audioVolume'||cmd==='audioToggle'||cmd==='audioSeek'||cmd==='audioStatus')return [180000,audioCurrent,playingAudio,audioEnd];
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
 files.splice(0,files.length,'1.png','2.mp3','3.wav','4.FLAC','5.m4a','6.mov');
 pack=['Папка',files,'',album,true];
 await ids.open.click();await tick();
 check('1.png','1 из 2');
 ids.filterAudio.click();await tick();
 await new Promise(r=>setTimeout(r,140));await tick();
 assert.equal(ids.audioSurface.hidden,false);
 assert.equal(ids.audioTitle.textContent,'2');
 assert.equal(ids.audioList.children.length,4);
 assert.equal(ids.audioDuration.textContent,'3:00');
 assert.ok(playingAudio);
 assert.equal(ids.download.disabled,false);
 ids.audioListToggle.click();assert.equal(ids.audioListPanel.hidden,true);
 ids.audioListToggle.click();assert.equal(ids.audioListPanel.hidden,false);
 ids.audioSearch.value='flac';ids.audioSearch.listeners.input();assert.equal(ids.audioList.children.length,1);
 ids.audioSearch.value='';ids.audioSearch.listeners.input();
 ids.audioCompact.click();await tick();assert.ok(events.some(e=>e[0]==='compactOn'));assert.ok(doc.body.classList.contains('audioCompact'));
 ids.audioPause.click();await tick();assert.equal(playingAudio,false);
 ids.audioSeek.value='52000';ids.audioSeek.listeners.change();await tick();assert.equal(audioCurrent,52000);
 ids.audioVolume.value='38';ids.audioVolume.listeners.input();await tick();assert.ok(events.some(e=>e[0]==='audioVolume'&&e[2]===38));
 ids.audioPause.click();await tick();assert.ok(playingAudio);
 ids.audioNext.click();await tick();assert.equal(ids.audioTitle.textContent,'3');
 assert.equal(ids.audioDuration.textContent,'3:00');
 ids.audioRepeat.click();assert.equal(ids.audioRepeat.attributes['aria-pressed'],'true');
 audioEnd=1;playingAudio=false;await execute("audioAction('audioStatus')");await tick();assert.equal(ids.audioTitle.textContent,'3');assert.equal(audioCurrent,0);assert.ok(playingAudio);
 ids.audioRepeat.click();
 audioEnd=1;playingAudio=false;await execute("audioAction('audioStatus')");await tick();assert.equal(ids.audioTitle.textContent,'4');
 ids.audioCompact.click();await tick();assert.ok(events.some(e=>e[0]==='compactOff'));
 ids.filterPhoto.click();await tick();check('1.png','1 из 1');assert.equal(ids.audioSurface.hidden,true);
 assert.ok(events.some(e=>e[0]==='audioClose'));
 pack=['Музыка',['2.mp3'],'',album,true];
 await ids.openMore.click();await tick();assert.equal(ids.audioTitle.textContent,'2');
 assert.equal(ids.filterAudio.attributes['aria-pressed'],'true');
 assert.equal(ids.audioNext.disabled,true);
 ids.close.click();await tick();assert.equal(ids.audioSurface.hidden,true);
 console.log('PASS audio filter, playlist/search, compact mode, playback, seek, volume, repeat, advance, photo transition, audio-only folder and close');
})().catch(err=>{console.error(err);process.exitCode=1});
