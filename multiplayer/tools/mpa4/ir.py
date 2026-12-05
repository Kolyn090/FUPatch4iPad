"""Conservative normalization of cached Ghidra C, not an instruction analyzer.

Only an explicit expression/statement subset is interpreted. Unknown syntax and
control flow remain evidence, and prevent a verified-equivalence conclusion.
"""
import ast
import re

WIDTHS={'char':1,'byte':1,'short':2,'ushort':2,'int':4,'uint':4,'long':8,'ulong':8,
        'float':4,'double':8,'bool':1,**{f'undefined{i}':i for i in range(1,17)},'uint3':3}
TOKEN=re.compile(r"\s*(0x[\da-fA-F]+[ULul]*|\d+[ULul]*|'(?:\\.|[^'\\])*'|[A-Za-z_]\w*|>>|<<|==|!=|<=|>=|&&|\|\||->|\S)")
PRECEDENCE={'||':1,'&&':2,'|':3,'^':4,'&':5,'==':6,'!=':6,'<':7,'>':7,'<=':7,'>=':7,'<<':8,'>>':8,'+':9,'-':9,'*':10,'/':10,'%':10}


class Unknown(ValueError):pass


def n(value):return ('const',value)


def const(x):return x[1] if isinstance(x,tuple) and x and x[0]=='const' else None


def add(*args):
    terms=[];total=0
    for x in args:
        if x[0]=='add':children=x[1:]
        else:children=[x]
        for t in children:
            if const(t) is not None:total+=const(t)
            else:terms.append(t)
    terms.sort(key=repr)
    if total or not terms:terms.append(n(total))
    return terms[0] if len(terms)==1 else ('add',*terms)


def binary(op,a,b):
    av,bv=const(a),const(b)
    if av is not None and bv is not None:
        try:
            operations={'+':lambda:av+bv,'-':lambda:av-bv,'*':lambda:av*bv,'/':lambda:av//bv,
                      '%':lambda:av%bv,'<<':lambda:av<<bv,'>>':lambda:av>>bv,'&':lambda:av&bv,
                      '|':lambda:av|bv,'^':lambda:av^bv,'<':lambda:int(av<bv),'>':lambda:int(av>bv),
                      '<=':lambda:int(av<=bv),'>=':lambda:int(av>=bv),'==':lambda:int(av==bv),
                      '!=':lambda:int(av!=bv),'&&':lambda:int(bool(av) and bool(bv)),
                      '||':lambda:int(bool(av) or bool(bv))}
            return n(operations[op]()) if op in operations else (op,a,b)
        except (ZeroDivisionError,ValueError):raise Unknown('invalid constant arithmetic')
    if op=='+':return add(a,b)
    if op=='-' and bv is not None:return add(a,n(-bv))
    if op=='*' and bv==1:return a
    if op=='*' and av==1:return b
    return (op,a,b)


def strip(x):
    while x and x[0] in ['cast','ptr']:x=x[-1]
    return x


def address(x):
    """Normalize pointer casts only in address position; retain casts in field values."""
    x=strip(x)
    if x[0]=='add':return add(*(address(t) for t in x[1:]))
    if x[0] in ['+','-','*']:return binary(x[0],address(x[1]),address(x[2]))
    return x


def load_address(x):
    x=strip(x)
    if x[0]!='load':raise Unknown('not a memory reference')
    return x[1],x[2]


class Expr:
    def __init__(self,text,state):
        self.t=[m[1] for m in TOKEN.finditer(text)];self.i=0;self.state=state
    def pop(self):
        if self.i>=len(self.t):raise Unknown('incomplete expression')
        t=self.t[self.i];self.i+=1;return t
    def peek(self):return self.t[self.i] if self.i<len(self.t) else None
    def expect(self,t):
        if self.pop()!=t:raise Unknown('unbalanced expression')
    def parse(self,minimum=0):
        t=self.pop()
        if t=='(':
            j=self.i
            while j<len(self.t) and self.t[j]!=')':j+=1
            ts=self.t[self.i:j]
            if ts and ts[0] in WIDTHS and all(z in WIDTHS or z=='*' for z in ts):
                if ts.count('*')>1:raise Unknown('multi-level pointer type unsupported')
                self.i=j+1;v=self.parse(11);width=self.state.word_width if ts[0] in ['long','ulong'] else WIDTHS[ts[0]]
                left=('ptr',width,strip(v)) if '*' in ts else ('cast',width,v)
            else:left=self.parse();self.expect(')')
        elif t in ['*','&','-','~','!','+']:
            v=self.parse(11)
            if t=='*':
                if v[0]!='ptr':raise Unknown('unknown dereference width')
                left=self.state.read(strip(v),v[1])
            elif t=='&':left=('ptr',load_address(v)[1],load_address(v)[0])
            elif t=='+':left=v
            elif t=='-' and const(v) is not None:left=n(-const(v))
            else:left=(t,v)
        elif re.fullmatch(r'(?:0x[\da-fA-F]+|\d+)[ULul]*',t):left=n(int(re.sub('[ULul]+$','',t),0) if not t.isdecimal() else int(t))
        elif t.startswith("'"):
            try:left=n(ord(ast.literal_eval(t)))
            except (ValueError,SyntaxError,TypeError):raise Unknown('character literal')
        else:left=self.state.variable(t)
        while True:
            t=self.peek()
            if t=='[':
                self.pop();index=self.parse();self.expect(']')
                if left[0]!='ptr':raise Unknown('unknown indexed element width')
                width=left[1]
                left=self.state.read(add(strip(left),binary('*',index,n(width))),width);continue
            if t=='.':
                self.pop();field=self.pop();m=re.fullmatch(r'_(\d+)_(\d+)_',field)
                if not m:raise Unknown('unsupported member access')
                left=('slice',left,int(m[1]),int(m[2]));continue
            if t=='(':
                self.pop();args=[]
                if self.peek()!=')':
                    while True:
                        args.append(self.parse())
                        if self.peek()!=',':break
                        self.pop()
                self.expect(')');name=left[1] if left[0]=='symbol' else None
                if name and re.fullmatch(r'CONCAT\d\d',name):left=('concat',int(name[-2]),int(name[-1]),*args)
                else:left=('call',name,*args)
                continue
            if t not in PRECEDENCE or PRECEDENCE[t]<minimum:break
            self.pop();right=self.parse(PRECEDENCE[t]+1)
            if t in ['+','-'] and left[0]=='ptr':
                left=('ptr',left[1],binary(t,strip(left),binary('*',right,n(left[1]))))
            else:left=binary(t,left,right)
        return left
    def result(self):
        x=self.parse()
        if self.i!=len(self.t):raise Unknown('unconsumed expression tokens: '+' '.join(self.t[self.i:]))
        return x


class State:
    def __init__(self,types=None,builder=False):
        self.types=types or {};self.env={};self.memory={};self.builder=builder;self.word_width=8
        if builder:
            self.env['param_1']=('ptr',2,('builder',));self.memory[(add(('builder',),n(2)),2)]=n(0)
    def variable(self,name):
        if name in self.env:return self.env[name]
        width,pointer=self.types.get(name,(None,False))
        m=re.fullmatch(r'\w*Stack_([\da-f]+)',name)
        if m:
            addr=add(('stack',),n(-int(m[1],16)))
            return ('ptr',width,addr) if pointer=='array' else self.read(addr,width)
        m=re.fullmatch(r'param_(\d+)',name)
        value=('arg',int(m[1])-1) if m else ('symbol',name)
        return ('ptr',width,value) if pointer else value
    def read(self,address,width):
        address=globals()['address'](address)
        return self.memory.get((address,width),('load',address,width,'little'))
    def expr(self,text):return Expr(text,self).result()
    def address(self,text):
        text=text.strip();m=re.fullmatch(r'\w*Stack_([\da-f]+)',text)
        if m:return add(('stack',),n(-int(m[1],16))),self.types.get(text,(None,False))[0]
        # Parse the lvalue without substituting a prior store's value.
        memory=self.memory;self.memory={}
        try:return load_address(self.expr(text))
        finally:self.memory=memory


def declarations(body,platform):
    widths=dict(WIDTHS,long=4 if platform=='psp' else 8,ulong=4 if platform=='psp' else 8)
    types={}
    for m in re.finditer(r'\b('+ '|'.join(sorted(widths,key=len,reverse=True))+r')\s*(\*+)?\s*(\w+)\s*(\[\s*\d+\s*\])?',body):
        types[m[3]]=(None if m[2] and len(m[2])>1 else widths[m[1]],'array' if m[4] else bool(m[2]))
    return types


def statements(body):
    """Balanced C statement fragments, with original line numbers and control markers."""
    # Comments/strings retain newline count so evidence remains exact.
    text=re.sub(r'/\*.*?\*/',lambda m:'\n'*m[0].count('\n'),body,flags=re.S)
    start=text.find('{')+1
    if not start:return
    depth=0;begin=start
    for i in range(start,len(text)):
        c=text[i]
        if c in '([':depth+=1
        elif c in ')]':depth-=1
        if depth==0 and c in ';{}':
            segment=text[begin:i];raw=segment.strip()
            first=begin+len(segment)-len(segment.lstrip())
            line=text[:first].count('\n')+1
            if raw:yield raw,c,line
            elif c in '{}':yield '',c,line
            begin=i+1


def refs(expr):
    if not isinstance(expr,(tuple,list)):return []
    out=[expr] if expr and expr[0]=='load' else []
    children=expr[1:] if expr and isinstance(expr[0],str) else expr
    return out+[r for c in children if isinstance(c,(tuple,list)) for r in refs(c)]


def symbols(expr):
    if not isinstance(expr,(tuple,list)):return []
    children=expr[1:] if expr and isinstance(expr[0],str) else expr
    return ([expr[1]] if expr and expr[0]=='symbol' else [])+[s for c in children if isinstance(c,(tuple,list)) for s in symbols(c)]


def position(address,base):
    address=globals()['address'](address)
    terms=list(address[1:]) if address[0]=='add' else [address]
    try:terms.remove(base)
    except ValueError:return None
    return add(*terms) if terms else n(0)


def bare(value):
    value=strip(value)
    if value[0]=='&' and const(value[2]) in [0xff,0xffff,0xffffffff]:return bare(value[1])
    return value


def coalesce(ops):
    """Only merge contiguous, proven byte fragments; never equate total sizes alone."""
    result=[];pending=[]
    def flush():
        nonlocal pending
        if not pending:return
        pending.sort(key=lambda x:x['offset'])
        while pending:
            first=pending.pop(0)
            # Adjacent bytes encoding the same value, most-significant byte first.
            if first['kind']=='scalar_write' and first['width']==1 and pending:
                second=pending[0];hi,lo=bare(first['value']),bare(second.get('value',('unknown',)))
                if second['kind']=='scalar_write' and second['width']==1 and second['offset']==first['offset']+1:
                    v=None
                    if const(hi) is not None and const(lo) is not None:v=n((const(hi)<<8)|const(lo))
                    elif hi[0]=='>>' and const(hi[2])==8 and bare(hi[1])==lo:v=lo
                    if v is not None:
                        pending.pop(0);first=dict(first,width=2,byte_order='big',value=v,
                                                evidence=first['evidence']+second['evidence'])
            if first['kind']=='copy' and pending:
                while pending and pending[0]['kind']=='copy':
                    second=pending[0]
                    if not isinstance(first['length'],int) or not isinstance(second['length'],int):break
                    if second['offset']!=first['offset']+first['length']:break
                    if second['source']!=add(first['source'],n(first['length'])):break
                    pending.pop(0);first=dict(first,length=first['length']+second['length'],evidence=first['evidence']+second['evidence'])
            result.append(first)
        pending=[]
    for op in ops:
        if op.get('space') in ['wire','stack'] and isinstance(op.get('offset'),int) and op['kind'] in ['scalar_write','copy']:
            # Reordering is valid only for nonoverlapping destination fragments in this run.
            width=op.get('width',op.get('length'))
            if not isinstance(width,int) or any(op.get('conditions')!=p.get('conditions') or op['space']!=p['space'] or not (op['offset']+width<=p['offset'] or p['offset']+p.get('width',p.get('length',0))<=op['offset']) for p in pending):flush()
            pending.append(op)
        else:flush();result.append(op)
    flush()
    for i,op in enumerate(result[:-1]):
        nxt=result[i+1]
        if op['kind']=='scalar_write' and op['byte_order']=='big' and op['width']==2 and nxt['kind']=='copy':
            length=n(nxt['length']) if isinstance(nxt['length'],int) else nxt['length']
            if bare(op['value'])==bare(length):op['semantic']='length_prefix'
    return result
