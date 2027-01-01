from obj import read
from pathlib import Path
import struct as st,hashlib,uuid,plistlib,json,shutil
def pack(fmt,*args):return st.pack('<'+fmt,*args)
def be(fmt,*args):return st.pack('>'+fmt,*args)
def align(x,n=8):return (x+n-1)//n*n
def pad(b,n=8):return b.ljust(align(len(b),n),b'\0')
def uleb(i):
    assert i>=0
    return bytes([i]) if i<128 else bytes([128|(i&127)])+uleb(i>>7)
def h(b):return hashlib.sha256(b).digest()
def cdir(exe,textsize,info,resources):
    ident=b'local.kadr.viewer.sun\x00'
    req=be('3I',0xfade0c01,12,0)
    hashes=h(resources)+h(req)+h(info)
    ix=88+len(ident)+len(hashes)
    size=len(exe)
    for i in range(0,size,4096):hashes+=h(exe[i:i+4096])
    directory=be('9I4B4I4Q',0xfade0c02,88+len(ident)+len(hashes),0x20400,2,ix,88,3,align(size,4096)//4096,size,32,2,0,12,0,0,0,0,0,0,textsize,1)+ident+hashes
    return pad(be('7I',0xfade0cc0,28+len(directory)+len(req),2,0,28,2,28+len(directory))+directory+req,16)
base=0x100000000
dylibs=['/usr/lib/libSystem.B.dylib','/usr/lib/libobjc.A.dylib']+['/System/Library/Frameworks/'+n+'.framework/Versions/'+('C' if n in ('Foundation','AppKit') else 'A')+'/'+n for n in ('CoreFoundation','Foundation','CoreGraphics','ImageIO','AppKit','WebKit','AVFoundation','AVKit')]
def ordinal(sym):
    if sym.startswith('AV'):return 9
    if sym.startswith('NS'):return 4
    if sym=='CFRelease':return 3
    if sym=='CGImageRelease':return 5
    if 'CGImageSource' in sym or 'CGImageProperty' in sym:return 6
    if sym.startswith(('objc_','class_','sel_')):return 2
    raise Exception(sym)
def link(arch,info,res):
    b=Path('build/'+arch+'.o').read_bytes()
    cpu,sub=st.unpack_from('<II',b,4)
    arm=arch=='arm64'
    ss,syms=read(b)
    offsets={};groups={};p=4096
    for seg in [b'__TEXT',b'__DATA']:
        start=0 if seg==b'__TEXT' else p
        sections=[]
        for i,s in enumerate(ss[1:],1):
            n,sg,adr,d,a,flags,r=s
            if sg!=seg:continue
            p=align(p,1<<a)
            offsets[i]=p
            sections.append(pack('16s16s2Q8I',n,seg,base+p,len(d),p,a,0,0,flags,0,0,0))
            p+=len(d)
        p=align(p,16384)
        groups[seg]=(start,p-start,sections)
    def address(i):
        name,kind,idx,x=syms[i]
        assert idx
        return offsets[idx]+x-ss[idx][2]
    ns={s[0]:address(i) for i,s in enumerate(syms)}
    textsize=groups[b'__TEXT'][1]
    pool=ns['_imports']-textsize
    entry=ns['_main']
    image=bytearray(p)
    for i,sec in enumerate(ss[1:],1):
        n,seg,x,d,al,flags,relocs=sec
        add=0
        for off,rt,ext,width,pc,ix in relocs:
            assert width==2
            at=off+offsets[i]
            w=st.unpack_from('<I',d,off)[0]
            if arm:
                if rt==10:
                    add=ix if ix<0x800000 else ix-(1<<24)
                    continue
                assert ext
                target=address(ix)+add;add=0
                if rt==2:
                    assert pc and (w&0x3ffffff)==0 and (target-at)%4==0
                    w|=((target-at)>>2)&0x3ffffff
                elif rt==3:
                    assert pc and (w&0xffffffe0)==0x90000000
                    diff=(target>>12)-(at>>12)
                    w|=(diff&3)<<29|((diff>>2)&0x7ffff)<<5
                elif rt==4:
                    assert not pc and not w&0x3ffc00
                    if w>>22==0x244:scale=1
                    else:
                        assert w>>22 in (0x3e4,0x3e5,0xe4,0xe5)
                        scale=1<<(w>>30)
                    assert target%scale==0
                    w|=((target&4095)//scale)<<10
                else:raise ValueError(rt)
            else:
                assert pc and rt in (1,2,6,7,8)
                if ext:w=(w+address(ix)-at-4)&0xffffffff
                else:
                    # Internal relocation: displacement already relative to the old section.
                    w=(w+offsets[ix]-ss[ix][2]-offsets[i]+x)&0xffffffff
            st.pack_into('<I',d,off,w)
        assert not add
        image[offsets[i]:offsets[i]+len(d)]=d
    imports=json.loads(Path('build/imports.json').read_text())
    binds=b''
    strings=b' \0'
    stab=b''
    for sym,desc,val in [('__mh_execute_header',16,base),('_main',0,base+entry)]:
        stab+=pack('IBBHQ',len(strings),15,1,desc,val);strings+=sym.encode()+b'\0'
    for name in sorted(imports):
        nm=b'_'+name.encode()+b'\0'
        pos=pool+imports.index(name)*8
        assert image[textsize+pos:textsize+pos+8]==bytes(8)
        binds+=bytes([16+ordinal(name),64])+nm+b'\x51\x72'+uleb(pos)+b'\x90'
        stab+=pack('IBBHQ',len(strings),1,0,ordinal(name)<<8,0)
        strings+=nm
    binds=pad(binds+b'\0')
    strings=pad(strings)
    node=b'\0\x02__mh_execute_header\0\x1e_main\0\x22'
    assert len(node)==30
    payload=b'\0'+uleb(entry)
    trie=pad(node+b'\x02\0\0\0'+uleb(len(payload))+payload+b'\0')
    ex=p+len(binds);sym=ex+len(trie);sto=sym+len(stab)
    image.extend(binds+trie+stab+strings)
    image=bytearray(pad(image,16))
    cs=len(image);length=len(cdir(image,textsize,info,res))
    cmds=[]
    def command(key,body):cmds.append(pack('II',key,8+len(body))+body)
    def segment(name,vm,vs,off,sz,prot,sections=[]):
        command(25,pack('16s4Q4I',name,vm,vs,off,sz,prot,prot,len(sections),0)+b''.join(sections))
    segment(b'__PAGEZERO',0,base,0,0,0)
    for (name,(start,size,sections)),prot in zip(groups.items(),[5,3]):
        segment(name,base+start,size,start,size,prot,sections)
    linksz=cs+length-p
    segment(b'__LINKEDIT',base+p,align(linksz,16384),p,linksz,1)
    command(0x80000022,pack('10I',0,0,p,len(binds),0,0,0,0,ex,len(trie)))
    command(2,pack('4I',sym,len(imports)+2,sto,len(strings)))
    command(11,pack('18I',0,0,0,2,2,len(imports),*([0]*12)))
    command(14,pad(pack('I',12)+b'/usr/lib/dyld\0'))
    command(27,uuid.UUID(bytes=h(image+info+res)[:16],version=4).bytes)
    command(50,pack('4I',1,12<<16,14<<16,0))
    command(0x80000028,pack('QQ',entry,0))
    for dylib in dylibs:command(12,pad(pack('4I',24,2,0x10000,0x10000)+dylib.encode()+b'\0'))
    command(29,pack('II',cs,length))
    header=pack('8I',0xfeedfacf,cpu,sub,2,len(cmds),sum(map(len,cmds)),0x200085,0)+b''.join(cmds)
    assert len(header)<4096
    image[:len(header)]=header
    image.extend(cdir(image,textsize,info,res))
    assert len(image)==cs+length
    Path('build/'+arch+'.macho').write_bytes(image)
    Path('build/'+arch+'.json').write_text(json.dumps(ns))
    return cpu,sub,image
def bundle():
    root=Path('dist/Kadr-2.5-Sun.app/Contents')
    for sub in ('MacOS','_CodeSignature','Resources'):(root/sub).mkdir(parents=True,exist_ok=True)
    plist=plistlib.loads(Path('src/Info.plist').read_bytes())
    info=plistlib.dumps(plist)
    (root/'Info.plist').write_bytes(info)
    record=plistlib.loads(Path('tools/ResourceRules.plist').read_bytes())
    for item in ('Kadr.html','Kadr.icns'):
        name='Resources/'+item
        b=Path('src/'+item).read_bytes()
        (root/name).write_bytes(b)
        legacy=hashlib.sha1(b).digest()
        record['files'][name]=legacy
        record['files2'][name]={'hash':legacy,'hash2':h(b)}
    res=plistlib.dumps(record)
    (root/'_CodeSignature/CodeResources').write_bytes(res)
    head=be('II',0xcafebabe,2)
    data=b''
    for arch in ['x86_64','arm64']:
        cpu,sub,image=link(arch,info,res)
        pos=align(16384+len(data),16384)
        head+=be('5I',cpu,sub,pos,len(image),14)
        data=pad(data,16384)+image
    exe=root/'MacOS/Kadr'
    exe.write_bytes(head.ljust(16384,b'\0')+data)
    exe.chmod(0o755)
if __name__=='__main__':bundle()
