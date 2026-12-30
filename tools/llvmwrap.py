import ctypes as C
lib=C.CDLL('libLLVM-19.so')
P=C.c_void_p
S=C.c_char_p
I=C.c_int
def f(n,rt,*types):
    g=getattr(lib,'LLVM'+n)
    g.restype,g.argtypes=rt,types
    return g
def build(ir,triple,file):
    arch='AArch64' if triple.startswith('arm64') else 'X86'
    for name in ['TargetInfo','Target','TargetMC','AsmPrinter','AsmParser']:f('Initialize'+arch+name,None)()
    triple=triple.encode()
    t=P();e=S()
    def attempt(error):
        if error:raise Exception(e.value)
    attempt(f('GetTargetFromTriple',I,S,P,P)(triple,C.byref(t),C.byref(e)))
    m=f('CreateTargetMachine',P,P,S,S,S,I,I,I)(t,triple,b'generic',b'',2,2,0)
    layout=f('CreateTargetDataLayout',P,P)(m)
    ctx=f('ContextCreate',P)()
    ir=ir.encode()
    buf=f('CreateMemoryBufferWithMemoryRangeCopy',P,S,C.c_size_t,S)(ir,len(ir),b'Kadr')
    mod=P()
    attempt(f('ParseIRInContext',I,P,P,P,P)(ctx,buf,C.byref(mod),C.byref(e)))
    f('SetTarget',None,P,S)(mod,triple)
    f('SetModuleDataLayout',None,P,P)(mod,layout)
    attempt(f('VerifyModule',I,P,I,P)(mod,2,C.byref(e)))
    opts=f('CreatePassBuilderOptions',P)()
    err=f('RunPasses',P,P,S,P,P)(mod,b'default<O2>',m,opts)
    if err:raise Exception(f('GetErrorMessage',S,P)(err))
    attempt(f('VerifyModule',I,P,I,P)(mod,2,C.byref(e)))
    attempt(f('PrintModuleToFile',I,P,S,P)(mod,file.encode()+b'.ll',C.byref(e)))
    for suffix,k in [(b'.s',0),(b'.o',1)]:
        attempt(f('TargetMachineEmitToFile',I,P,P,S,I,P)(m,mod,file.encode()+suffix,k,C.byref(e)))
