from pathlib import Path
import struct as st,hashlib,plistlib,json,sys
def h(b):return hashlib.sha256(b).digest()
def check(app):
    info=(app/'Info.plist').read_bytes()
    pl=plistlib.loads(info);assert pl['CFBundleShortVersionString']=='2.5'
    res=(app/'_CodeSignature/CodeResources').read_bytes()
    seal=plistlib.loads(res)
    for n,v in seal['files2'].items():
        assert h((app/n).read_bytes())==v['hash2']
        assert hashlib.sha1((app/n).read_bytes()).digest()==v['hash']==seal['files'][n]
    exe=app/'MacOS'/pl['CFBundleExecutable']
    assert exe.stat().st_mode&0o111
    raw=exe.read_bytes()
    assert st.unpack_from('>2I',raw)==(0xcafebabe,2)
    for i,arch in enumerate(['x86_64','arm64']):
        cpu,sub,ptr,l,a=st.unpack_from('>5I',raw,8+20*i)
        assert ptr%(1<<a)==0 and cpu==[0x1000007,0x100000c][i]
        buf=raw[ptr:ptr+l]
        def u(fmt,o):return st.unpack_from('<'+fmt,buf,o)
        magic,c,s,t,num,size,flags,r=u('8I',0)
        assert (magic,c,s,t)==(0xfeedfacf,cpu,sub,2)
        segs=[];libs=[];p=32;load={}
        for k in range(num):
            typ,length=u('2I',p);load[typ]=p+8
            if typ==25:
                name,addr,vsize,off,sz,mp,ip,n,_=u('16s4Q4I',p+8)
                assert off+sz<=l and (ip&6)!=6
                segs.append((off,sz))
                for j in range(n):
                    name,seg,ad,ss,pos,al,rel,rn,fl,*_=u('16s16s2Q8I',p+72+j*80)
                    assert off<=pos and pos+ss<=off+sz and ad-addr==pos-off and pos%(1<<al)==0 and not rn
                    if name.rstrip(b"\0")==b'__text':code=(pos,pos+ss)
            if typ==12:libs.append(buf[p+24:p+length].rstrip(b'\0').split(b'/')[-1])
            p+=length
        assert p==32+size and p<=code[0] and len(libs)==10
        entry=u('Q',load[0x80000028])[0]
        assert code[0]<=entry<code[1]
        assert u('II',load[50])==(1,12<<16)
        so,ns,stp,ss=u('4I',load[2])
        syms={}
        for idx in range(ns):
            oi,k,section,desc,addr=u('IBBHQ',so+16*idx)
            name=buf[stp+oi:].split(b'\0')[0]
            if k==1:syms[name]=desc>>8
            elif name==b'_main':assert addr-0x100000000==entry
        _,_,bind,n,_,_,_,_,ep,el=u('10I',load[0x80000022])
        q=bind;bound={};slots=set()
        while buf[q]:
            idx=buf[q]-16;assert 1<=idx<=len(libs) and buf[q+1]==64
            q+=2;name=buf[q:].split(b'\0')[0];q+=len(name)+1
            assert buf[q:q+2]==b'Qr';q+=2
            off=0;k=0
            while True:
                byte=buf[q];q+=1;off+=(byte&127)<<k;k+=7
                if byte<128:break
            assert off%8==0 and off+8<=segs[2][1] and off not in slots
            slots.add(off)
            assert buf[q]==144;q+=1
            bound[name]=idx
        assert q<bind+n and syms==bound
        assert b'_trash' not in syms and b'_objc_msgSend' in syms
        assert b'trashItemAtURL:resultingItemURL:error:\x00' in buf and b'copyItemAtURL:toURL:error:\x00' in buf
        assert b'removeItemAt' not in buf
        assert 'Переместить файл в Корзину?'.encode() in buf
        assert b'Move file to Trash?' in buf and b'settingsGet\x00' in buf and b'settingsSet\x00' in buf
        assert b'ALREADY_TRASHED' in buf
        for key in (b'movePhoto:',b'finishMove:',b'performSelectorInBackground:withObject:',b'performSelectorOnMainThread:withObject:waitUntilDone:',b'replyToApplicationShouldTerminate:'):
            assert key+b'\x00' in buf
        assert 'Файл с таким именем уже есть'.encode() in buf
        cs,ln=u('2I',load[29]);assert cs+ln==l and cs%16==0
        sig=buf[cs:];magic,total,cnt,k,d,k2,r=st.unpack_from('>7I',sig)
        assert (magic,cnt,k,k2)==(0xfade0cc0,2,0,2)
        cd=sig[d:r];req=sig[r:total]
        m,length,vers,fl,ix,identifier,special,pages,limit,hs,kind,platform,pg=st.unpack_from('>9I4B',cd)
        assert length==len(cd) and limit==cs and fl==2 and special==3 and hs==32 and kind==2 and pg==12
        assert cd[identifier:].split(b'\0')[0].decode()==pl['CFBundleIdentifier']
        assert cd[ix-96:ix]==h(res)+h(req)+h(info)
        assert pages==(cs+4095)//4096
        assert cd[ix:]==b''.join(h(buf[n:min(n+4096,cs)]) for n in range(0,cs,4096))
        assert st.unpack_from('>3Q',cd,64)==(0,segs[1][1],1)
        print(arch,'PASS',len(syms),'bindings,',pages,'signed pages, resources, headers and entry point')
if __name__=='__main__':check(next(Path('dist').glob('*.app/Contents')))
