import struct,sys,collections
from pathlib import Path
def read(b):
 def u(f,o):return struct.unpack_from('<'+f,b,o)
 c=32;sections=[None];symbols=[]
 for i in range(u('I',16)[0]):
  cmd,size=u('II',c)
  if cmd==0x19:
   for j in range(u('I',c+64)[0]):
    n,s,x,l,p,al,r,rn,flags,*_=u('16s16s2Q8I',c+72+j*80)
    relocs=[]
    for h in range(r,r+rn*8,8):
     loc,v=u('II',h);relocs.append((loc,v>>28,v>>27&1,v>>25&3,v>>24&1,v&0xffffff))
    sections.append((n.rstrip(b'\0'),s.rstrip(b'\0'),x,bytearray(b[p:p+l]),al,flags,relocs))
  if cmd==2:
   so,ns,st,ss=u('4I',c+8)
   for j in range(ns):
    ix,k,sec,desc,addr=u('IBBHQ',so+j*16)
    symbols.append((b[st+ix:].split(b'\0')[0].decode(),k,sec,addr))
  c+=size
 return sections,symbols
if __name__=='__main__':
 for f in ('arm64','x86_64'):
  ss,syms=read(Path('build/'+f+'.o').read_bytes())
  print(f,[x for x in syms if 'import' in x[0] or x[0]=='_main' or x[2]==0]);print(syms[:12])
  print(collections.Counter(tuple(x[1:-1]) for x in ss[1][-1]))
  for r in ss[1][-1][-12:]:
   print(hex(r[0]),r[1:],syms[r[-1]] if r[2] else '',ss[1][3][r[0]:r[0]+4].hex())
