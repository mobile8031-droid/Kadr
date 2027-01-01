# Lower the small typed C subset in this application to LLVM, with fixed Cocoa ABI shims.
from pycparser import c_parser,c_ast as A
import ast,subprocess,json
from llvmwrap import build
def ty(t):
    if isinstance(t,A.PtrDecl):return 'ptr'
    assert isinstance(t,A.TypeDecl),t
    return dict(O='ptr',Action='ptr',Text='ptr',W='i64',B='i8',int='i32',void='void')[t.type.names[0]]
def sig(t):
    args=[ty(a.type) for a in t.args.params]
    if args==['void']:args=[]
    return ty(t.type),args
code=subprocess.check_output(['gcc','-E','-P','-DCODEGEN','src/Kadr.c'],text=True)
tree=c_parser.CParser().parse(code)
globalvars={};fun={};imports=[];strings={};extdata=set()
for node in tree.ext:
    if isinstance(node,A.Typedef):continue
    decl=node.decl if isinstance(node,A.FuncDef) else node
    if 'extern' in decl.storage:
        imports.append(decl.name)
        if not isinstance(decl.type,A.FuncDecl):extdata.add(decl.name)
    if isinstance(decl.type,A.FuncDecl):
        fun[decl.name]=sig(decl.type)
    else:
        globalvars[decl.name]=ty(decl.type)
def literal(s):
    if s not in strings:strings[s]='@str'+str(len(strings))
    return strings[s]
def importPtr(name):
    return 'getelementptr (i8, ptr @imports, i64 %d)'%(8*imports.index(name))
def zero(t):return 'null' if t=='ptr' else '0'
def show(x):return ' '.join(x)
class Generate:
    def __init__(self,node):
        self.stack={};self.out=[];self.n=0;self.block='entry'
        name=node.decl.name
        self.ret,types=fun[name]
        inputs=[]
        for a,t in zip(node.decl.type.args.params,types):
            self.stack[a.name]=t
            inputs.append(t+' %arg_'+a.name)
            self.line('store '+t+' %arg_'+a.name+', ptr %addr_'+a.name)
        self.stmt(node.body)
        self.finish('ret void' if self.ret=='void' else 'unreachable')
        prefix='internal ' if name!='main' else ''
        attr='signext ' if self.ret=='i8' else ''
        decl=f'define {prefix}{attr}{self.ret} @{name}('+', '.join(inputs)+') nounwind {\nentry:'
        self.ir='\n'.join([decl]+[f'  %addr_{key} = alloca {t}' for key,t in self.stack.items()]+self.out+['}'])
    def unique(self):self.n+=1;return 'v'+str(self.n)
    def line(self,x):
        assert self.block
        self.out.append('  '+x)
    def val(self,t,x):
        v='%'+self.unique()
        self.line(v+' = '+x);return t,v
    def finish(self,op):
        if self.block:self.line(op)
        self.block=None
    def label(self,k):
        self.finish('br label %'+k)
        self.block=k
        self.out.append(k+':')
    def conv(self,z,t):
        old,x=z
        if old==t:return z
        if x==zero(old):return t,zero(t)
        if t=='i1':return self.val(t,f'icmp ne {old} {x}, {zero(old)}')
        if t=='ptr' or old=='ptr':raise Exception((z,t))
        op='trunc' if int(old[1:])>int(t[1:]) else 'zext'
        return self.val(t,f'{op} {old} {x} to {t}')
    def addr(self,a):
        if isinstance(a,A.UnaryOp):
            assert a.op=='*'
            return 'ptr',self.expr(a.expr)[1]
        name=a.name
        if name in self.stack:return self.stack[name],'%addr_'+name
        if name in extdata:return 'ptr',self.val('ptr','load volatile ptr, ptr '+importPtr(name))[1]
        return globalvars[name],'@'+name
    def expr(self,a):
        if isinstance(a,A.ID) or isinstance(a,A.UnaryOp) and a.op=='*':
            if isinstance(a,A.ID) and a.name in fun and a.name not in self.stack:return 'ptr','@'+a.name
            t,loc=self.addr(a)
            return self.val(t,f'load {t}, ptr {loc}')
        if isinstance(a,A.Constant):
            if a.type=='string':return 'ptr',literal(ast.literal_eval(a.value))
            assert a.type=='int'
            return 'i64',a.value
        if isinstance(a,A.Cast):
            assert ty(a.to_type.type)=='ptr'
            return self.conv(self.expr(a.expr),'ptr')
        if isinstance(a,A.UnaryOp):
            if a.op=='&':return 'ptr',self.addr(a.expr)[1]
            assert a.op=='!'
            return self.val('i1','xor '+show(self.conv(self.expr(a.expr),'i1'))+', true')
        if isinstance(a,A.BinaryOp):
            op=a.op
            left=self.expr(a.left)
            if op in ['&&','||']:
                cond=self.conv(left,'i1')[1]
                before=self.block;rhs=self.unique();done=self.unique()
                t,f=(rhs,done) if op=='&&' else (done,rhs)
                self.finish(f'br i1 {cond}, label %{t}, label %{f}')
                self.label(rhs)
                v=self.conv(self.expr(a.right),'i1')[1];last=self.block
                self.label(done)
                return self.val('i1',f'phi i1 [ {cond}, %{before} ], [ {v}, %{last} ]')
            right=self.expr(a.right)
            t='ptr' if 'ptr' in (left[0],right[0]) else 'i64'
            x=self.conv(left,t)[1];y=self.conv(right,t)[1]
            code={'+':'add','-':'sub','*':'mul','==':'icmp eq','!=':'icmp ne','>=':'icmp uge','<':'icmp ult','>':'icmp ugt'}[op]
            return self.val('i1' if code.startswith('icmp') else t, f'{code} {t} {x}, {y}')
        if isinstance(a,A.FuncCall):
            if isinstance(a.name,A.Cast):
                assert a.name.expr.expr.name=='objc_msgSend'
                name='objc_msgSend'
                ret,types=sig(a.name.to_type.type.type)
            else:
                name=a.name.name
                ret,types=fun[name]
            args=a.args.exprs if a.args else []
            assert len(args)==len(types),(name,len(args),types)
            values=[]
            for param,t in zip(args,types):
                q=self.conv(self.expr(param),t)
                values.append(('i8 signext '+q[1]) if t=='i8' else show(q))
            dest='@'+name
            if name in imports:dest=self.val('ptr','load volatile ptr, ptr '+importPtr(name))[1]
            attr='signext ' if ret=='i8' else ''
            call=f'call {attr}{ret} {dest}('+', '.join(values)+')'
            if ret=='void':self.line(call);return 'void',''
            return self.val(ret,call)
        raise Exception(a)
    def stmt(self,s):
        if isinstance(s,A.Compound):
            for i in s.block_items or []:self.stmt(i)
        elif isinstance(s,A.Decl):
            assert s.name not in self.stack
            t=ty(s.type);self.stack[s.name]=t
            if s.init:self.line('store '+show(self.conv(self.expr(s.init),t))+', ptr %addr_'+s.name)
        elif isinstance(s,A.Assignment):
            assert s.op=='='
            t,loc=self.addr(s.lvalue)
            self.line('store '+show(self.conv(self.expr(s.rvalue),t))+', ptr '+loc)
        elif isinstance(s,A.FuncCall):self.expr(s)
        elif isinstance(s,A.Return):
            self.finish('ret '+(show(self.conv(self.expr(s.expr),self.ret)) if s.expr else 'void'))
        elif isinstance(s,A.If):
            cond=self.conv(self.expr(s.cond),'i1')[1]
            t,f,end=self.unique(),self.unique(),self.unique()
            self.finish(f'br i1 {cond}, label %{t}, label %{f}')
            self.label(t);self.stmt(s.iftrue);self.finish('br label %'+end)
            self.label(f)
            if s.iffalse:self.stmt(s.iffalse)
            self.label(end)
        elif isinstance(s,A.While):
            h,t,end=self.unique(),self.unique(),self.unique()
            self.label(h)
            cond=self.conv(self.expr(s.cond),'i1')[1]
            self.finish(f'br i1 {cond}, label %{t}, label %{end}')
            self.label(t);self.stmt(s.stmt);self.finish('br label %'+h);self.label(end)
        else:raise Exception(s)
def abi(arm):
    result=['''define internal void @reply(ptr %block,ptr %result,ptr %error) nounwind {
  %off = getelementptr i8,ptr %block,i64 16
  %fn = load ptr,ptr %off
  call void %fn(ptr %block,ptr %result,ptr %error)
  ret void
}''']
    for name,selector in [('makeWindow','initWithContentRect:styleMask:backing:defer:'),('makeView','initWithFrame:configuration:'),('minSize','setContentMinSize:')]:
        size=name=='minSize'
        ret,types=fun[name]
        p=f'define internal {ret} @{name}(ptr %obj'+(',ptr %config' if name=='makeView' else '')+') nounwind {\n'
        p+='  %selreg = load volatile ptr, ptr '+importPtr('sel_registerName')+'\n'
        p+='  %sel = call ptr %selreg(ptr '+literal(selector)+')\n'
        p+='  %msg = load volatile ptr, ptr '+importPtr('objc_msgSend')+'\n'
        if size:args='double 640.0, double 420.0'
        else:
            ty='{ double, double, double, double }'
            rect=ty+' { double 0.0, double 0.0, double 1120.0, double 750.0 }'
            if arm:args=rect
            else:
                p+='  %rect = alloca '+ty+', align 8\n  store '+rect+', ptr %rect\n'
                args='ptr byval('+ty+') align 8 %rect'
            args+=', ptr %config' if name=='makeView' else ', i64 15, i64 2, i8 signext 0'
        p+=('  ' if size else '  %v = ')+f'call {ret} %msg(ptr %obj, ptr %sel, '+args+')\n  ret '+('void' if size else 'ptr %v')+'\n}'
        result.append(p)
    p='define internal void @layoutVideoView(ptr %obj,i64 %x,i64 %y,i64 %w,i64 %h) nounwind {\n'
    p+='  %selreg = load volatile ptr, ptr '+importPtr('sel_registerName')+'\n'
    p+='  %sel = call ptr %selreg(ptr '+literal('setFrame:')+')\n'
    p+='  %msg = load volatile ptr, ptr '+importPtr('objc_msgSend')+'\n'
    ty='{ double, double, double, double }'
    for i,k in enumerate('xywh'):
        p+=f'  %d{i} = uitofp i64 %{k} to double\n'
        p+=f'  %r{i} = insertvalue {ty} '+('undef' if i==0 else f'%r{i-1}')+f', double %d{i}, {i}\n'
    if arm:args=ty+' %r3'
    else:
        p+='  %rect = alloca '+ty+', align 8\n  store '+ty+' %r3, ptr %rect\n'
        args='ptr byval('+ty+') align 8 %rect'
    p+='  call void %msg(ptr %obj, ptr %sel, '+args+')\n  ret void\n}'
    result.append(p)
    def audio_helper(name,params,selector,body):
        head=f'define internal {fun[name][0]} @{name}(ptr %obj{params}) nounwind {{\n'
        head+='  %selreg = load volatile ptr, ptr '+importPtr('sel_registerName')+'\n'
        head+='  %msg = load volatile ptr, ptr '+importPtr('objc_msgSend')+'\n'
        if selector:head+='  %sel = call ptr %selreg(ptr '+literal(selector)+')\n'
        result.append(head+body+'\n}')
    audio_helper('audioMilliseconds',',ptr %name',None,
        '  %strSel = call ptr %selreg(ptr '+literal('UTF8String')+')\n'
        '  %namep = call ptr %msg(ptr %name, ptr %strSel)\n'
        '  %sel = call ptr %selreg(ptr %namep)\n'
        '  %seconds = call double %msg(ptr %obj, ptr %sel)\n'
        '  %lo = fcmp oge double %seconds, 0.0\n'
        '  %hi = fcmp olt double %seconds, 1.0e8\n'
        '  %valid = and i1 %lo, %hi\n'
        '  %safe = select i1 %valid, double %seconds, double 0.0\n'
        '  %ms = fmul double %safe, 1000.0\n'
        '  %value = fptoui double %ms to i64\n  ret i64 %value')
    audio_helper('audioSetTime',',i64 %n','setCurrentTime:',
        '  %d = uitofp i64 %n to double\n  %v = fdiv double %d, 1000.0\n'
        '  call void %msg(ptr %obj, ptr %sel, double %v)\n  ret void')
    audio_helper('audioSetVolume',',i64 %n','setVolume:',
        '  %d = uitofp i64 %n to float\n  %v = fdiv float %d, 100.0\n'
        '  call void %msg(ptr %obj, ptr %sel, float %v)\n  ret void')
    audio_helper('audioWindow',',i8 %compact','setContentMinSize:',
        '  %c = icmp ne i8 %compact, 0\n'
        '  %minw = select i1 %c, double 360.0, double 640.0\n'
        '  %minh = select i1 %c, double 400.0, double 420.0\n'
        '  call void %msg(ptr %obj, ptr %sel, double %minw, double %minh)\n'
        '  %size = call ptr %selreg(ptr '+literal('setContentSize:')+')\n'
        '  %w = select i1 %c, double 460.0, double 1120.0\n'
        '  %h = select i1 %c, double 440.0, double 750.0\n'
        '  call void %msg(ptr %obj, ptr %size, double %w, double %h)\n  ret void')
    return '\n'.join(result)
body='\n'.join(Generate(n).ir for n in tree.ext if isinstance(n,A.FuncDef))
for arch in ['x86_64','arm64']:
    helpers=abi(arch=='arm64')
    parts=[f'@imports = internal global [{len(imports)} x ptr] zeroinitializer, section "__DATA,__data", align 8']
    for v,t in globalvars.items():
        if v not in extdata:parts.append(f'@{v} = internal global {t} {zero(t)}, section "__DATA,__data", align 8')
    for s,k in strings.items():
        b=s.encode()+b'\0'
        parts.append(f'{k} = private constant [{len(b)} x i8] c"'+''.join('\\%02X'%x for x in b)+'", section "__TEXT,__const", align 1')
    ir='\n'.join(parts+[helpers,body])
    open('build/'+arch+'.ll','w').write(ir)
    build(ir,arch+'-apple-macosx12.0.0','build/'+arch)
open('build/imports.json','w').write(json.dumps(imports))
