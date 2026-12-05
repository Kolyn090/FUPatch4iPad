"""Cached-C operation extraction with evidence and conservative unknown propagation."""
import copy
import re
import ir

# Existing verified primitive ABI seeds, not packet schemas or codec implementations.
# Width/order contracts: LOBBY_TRANSLATION.md and LOBBY_MESSAGE_MATRIX.md.
PAIRS={
 'u8':(0x088affe8,0x10000e6d4), 'be16':(0x088b0010,0x10000e6fc),
 'be32':(0x088b0044,0x10000e72c), 'blob':(0x088b00dc,0x10000e76c),
 'I':(0x088b0240,0x10000e854), 'D':(0x088b0284,0x10000e8ac),
 'B':(0x088b02c8,0x10000e928), 'room':(0x088b63a4,0x100012b18),
 'I_reader':(0x088b0318,0x10000e9a0), 'D_reader':(0x088b0324,0x10000ea2c),
 'B_reader':(0x088b0370,0x10000ea9c), 'room_reader':(0x088b6458,0x1000128dc)}
ROLES={address:role for role,pair in PAIRS.items() for address in pair}
GET_BUILDERS={0x088afe78,0x10000e5ac}
RAW_APPEND={0x088b0084}
COPIES={0x0880c084}
SETS={0x0880c464}
ADDRESS=re.compile(r'(?:func_0x|FUN_)([\da-fA-F]+)$')


def call_address(name):
    match=ADDRESS.fullmatch(name or '')
    return int(match[1],16) if match else None


def constant_size(value):
    value=ir.strip(value)
    return ir.const(value) if ir.const(value) is not None else value


class Normalizer:
    def __init__(self,catalog):self.catalog=catalog;self.cache={}
    def function(self,key,depth=0,active=()):
        if key in self.cache:return copy.deepcopy(self.cache[key])
        if key not in self.catalog:return {'operations':[],'reads':[],'unresolved':[{'reason':'missing cached function export','function':key}],'complete':False}
        record=self.catalog[key];role=ROLES.get(int(record['entry'],16));builder=role in ['u8','be16','be32','blob','I','D','B']
        result=self.fragment(record,record['body'],role,builder=builder,depth=depth,active=active+(key,))
        result.update(function=record['entry'],platform=record['platform'],role=role,evidence=record['evidence'],
                      module_provenance=record['module_provenance'],warnings=record.get('warnings',[]))
        if record.get('boundary_conflict'):
            result['unresolved'].append({'reason':'cached function conflicts with prepared native bounds','evidence':record['evidence']})
            result['complete']=False
        if 'unbound' in record['module_provenance']:
            result['unresolved'].append({'reason':'overlay module identity unavailable for legacy C export','evidence':record['evidence']})
            result['complete']=False
        self.cache[key]=result
        return copy.deepcopy(result)

    def fragment(self,record,body,role=None,builder=False,depth=0,active=(),types=None,stack_origin=None,line_delta=0,initial=None):
        platform=record['platform'];types=types or ir.declarations(body,platform)
        state=ir.State(types,builder);ops=[];unknown=[];reads=[];cursor=ir.n(0);contexts=[]
        state.word_width=4 if platform=='psp' else 8
        noninteger_names=set(re.findall(r'\b(?:float|double|bool)\s*\**\s*(\w+)',body))
        if initial:state.env.update(initial)
        data_start=24 if platform=='psp' else 34
        def ev(line,text):
            if record['evidence'].get('format')=='jsonl':
                return dict(record['evidence'],c_line=line+line_delta,function=record['entry'],text=text)
            base=record['evidence'].get('body_line',record['evidence']['line'])
            return dict(record['evidence'],line=base+line+line_delta-1,function=record['entry'],text=text)
        def unresolved(reason,evidence):unknown.append({'reason':reason,'evidence':evidence})
        def emit(op):
            # Assignment-form calls must retain unknown argument/value provenance too.
            for field in ['value','source','length','arguments']:
                value=op.get(field)
                if ir.symbols(value):unresolved('unbound operation value: '+', '.join(sorted(set(ir.symbols(value)))),op['evidence'][0])
                if any(r[2] is None for r in ir.refs(value)):unresolved('unknown read width',op['evidence'][0])
                def uncertain(node):
                    if not isinstance(node,(tuple,list)) or not node:return False
                    tagged=isinstance(node[0],str)
                    return tagged and node[0].startswith('unknown') or any(uncertain(x) for x in (node[1:] if tagged else node))
                if uncertain(value):unresolved('unknown expression in serialization operation',op['evidence'][0])
            op.setdefault('conditions',list(contexts));ops.append(op)
        def stored(address,width,value,evidence):
            nonlocal cursor
            address=ir.strip(address)
            at=ir.position(address,('builder',)) if builder else None
            space='memory';offset=address
            if at is not None:
                at=ir.const(at)
                if at is not None and at<data_start:
                    state.memory[(address,width)]=value;return # builder bookkeeping, not wire bytes
                if at is not None:space='wire';offset=at-data_start
            if stack_origin is not None:
                at=ir.position(address,('stack',))
                if at is not None and ir.const(at) is not None:space='stack';offset=ir.const(at)-stack_origin
            value0=ir.strip(value)
            if value0[0]=='concat' and len(value0)==5 and width==value0[1]+value0[2]:
                hi,lo=value0[3:];lw=value0[2]
                # A preserved Ghidra subpiece is not a newly written field.
                def preserved(value,offset):
                    v=ir.strip(value)
                    return v[0]=='slice' and v[2]==offset and ir.strip(v[1])==('load',address,width,'little')
                if not preserved(lo,0):stored(address,lw,lo,evidence)
                if not preserved(hi,lw):stored(ir.add(address,ir.n(lw)),value0[1],hi,evidence)
                return
            if value0[0]=='load' and width is not None and value0[2] is not None and (value0[2]==width or space=='stack' and value0[2]>width):
                op={'kind':'copy','source':value0[1],'length':width,'space':space,'offset':offset,'byte_order':'raw','evidence':[evidence]}
            else:op={'kind':'scalar_write','width':width,'space':space,'offset':offset,'value':value,'byte_order':'little' if width!=1 else 'byte','evidence':[evidence]}
            if width is None:unresolved('unknown store width',evidence)
            emit(op)

        def copy_op(dest,source,length,evidence):
            space='memory';offset=ir.strip(dest)
            at=ir.position(dest,('builder',)) if builder else None
            if at is not None and ir.const(at) is not None:space='wire';offset=ir.const(at)-data_start
            if stack_origin is not None:
                at=ir.position(dest,('stack',))
                if at is not None and ir.const(at) is not None:space='stack';offset=ir.const(at)-stack_origin
            emit({'kind':'copy','source':ir.strip(source),'length':constant_size(length),'space':space,'offset':offset,'byte_order':'raw','evidence':[evidence]})

        def call(value,evidence):
            nonlocal cursor
            name=value[1];args=value[2:];address=call_address(name);target=ROLES.get(address)
            if address in GET_BUILDERS:return ('builder',)
            if target in ['u8','be16','be32']:
                if len(args)<2:unresolved('missing scalar ABI argument',evidence);return ('unknown_call',name)
                width={'u8':1,'be16':2,'be32':4}[target]
                emit({'kind':'scalar_write','space':'wire','offset':constant_size(cursor),'width':width,
                      'byte_order':'byte' if width==1 else 'big','value':args[1],
                      'contract_origin':'verified primitive ABI seed','evidence':[evidence]})
                cursor=ir.add(cursor,ir.n(width));return ('unknown_return',target)
            if address in RAW_APPEND or target=='blob':
                if len(args)<3:unresolved('missing copy/length ABI argument',evidence);return ('unknown_call',name)
                if target=='blob':
                    emit({'kind':'scalar_write','space':'wire','offset':constant_size(cursor),'width':2,'byte_order':'big',
                          'value':args[2],'semantic':'length_prefix','evidence':[evidence]});cursor=ir.add(cursor,ir.n(2))
                emit({'kind':'copy','space':'wire','offset':constant_size(cursor),'source':ir.strip(args[1]),
                      'length':constant_size(args[2]),'byte_order':'raw','evidence':[evidence]})
                cursor=ir.add(cursor,ir.strip(args[2]));return ('unknown_return',target or 'raw_append')
            if address in COPIES or name in ['_memcpy','memcpy']:
                if len(args)!=3:unresolved('missing memcpy length (never guessed)',evidence)
                else:copy_op(args[0],args[1],args[2],evidence)
                return args[0] if args else ('unknown_call',name)
            if address in SETS or name in ['_memset','memset','_bzero']:
                count=args[-1] if len(args) in [2,3] else ('unknown_length',)
                dest=args[0] if args else ('unknown_dest',);at=ir.position(dest,('stack',)) if stack_origin is not None else None
                space='stack' if at is not None and ir.const(at) is not None else 'memory'
                offset=ir.const(at)-stack_origin if space=='stack' else ir.strip(dest)
                emit({'kind':'memory_fill','arguments':args,'space':space,'offset':offset,'length':constant_size(count),'evidence':[evidence]})
                unresolved('memory-fill alias/serialization role requires validation',evidence)
                return ('unknown_return','fill')
            if target in ['I','D','B','room']:
                key=(platform,hex(address));sub=None
                if depth<3 and key not in active:sub=self.function(key,depth+1,active)
                if sub is None:unresolved('recursive/depth-limited serializer',evidence)
                emit({'kind':'nested_serializer_call','role':target,'function':hex(address),'arguments':args,
                      'operations':sub['operations'] if sub else [],'unresolved':sub['unresolved'] if sub else [{'reason':'depth limit'}],
                      'evidence':[evidence]})
                if sub and sub['complete']:
                    # Keep child fields scoped to the nested call; do not guess symbolic aggregate size.
                    cursor=('after_nested',target,cursor)
                else:unresolved('incomplete nested serializer '+target,evidence)
                return ('unknown_return',target)
            emit({'kind':'unresolved_call','function':hex(address) if address else name,'arguments':args,'evidence':[evidence]})
            unresolved('unmapped call contract',evidence)
            return ('unknown_call',hex(address) if address else name)

        for text,terminator,line in ir.statements(body):
            evidence=ev(line,text)
            if re.fullmatch(r'(?:'+ '|'.join(ir.WIDTHS)+r')\s*\**\s*\w+(?:\s*\[\d+\])?',text):continue
            if not text:
                if terminator=='}' and contexts:contexts.pop()
                continue
            if re.match(r'^(if|else|while|do|for|switch)\b',text):
                emit({'kind':'conditional' if text.startswith(('if','else','switch')) else 'repeat','predicate':text,
                      'count':None,'evidence':[evidence]})
                unresolved('control/data-flow not fully resolved',evidence)
                if terminator=='{':contexts.append(text)
                # Values set inside a branch must not silently flow into subsequent branches.
                state.env={k:v for k,v in state.env.items() if k.startswith('param_')}
                cursor=('unknown_control_cursor',len(ops))
                if builder:state.memory[(ir.add(('builder',),ir.n(2)),2)]=('unknown_control_cursor',len(ops))
                continue
            text=re.sub(r'^\w+:\s*','',text)
            if not text:continue
            if text in ['break','continue'] or text.startswith(('goto ','return')):
                if text.startswith('goto '):unresolved('unresolved goto/control transfer',evidence)
                continue
            try:
                if re.search(r'\b(?:float|double|bool)\b',text) or any(re.search(r'\b'+re.escape(v)+r'\b',text) for v in noninteger_names):
                    unresolved('numeric/boolean conversion is outside the integer-bit-copy subset',evidence)
                assign=re.search(r'(?<![<>=!])=(?!=)',text)
                if assign:
                    lhs,rhs=text[:assign.start()].strip(),text[assign.end():].strip()
                    value=state.expr(rhs)
                    reads.extend({'kind':'scalar_read','address':r[1],'width':r[2],'byte_order':r[3],'evidence':[evidence]} for r in ir.refs(value))
                    if value[0]=='call':value=call(value,evidence)
                    if ir.symbols(value):unresolved('unbound C value: '+', '.join(sorted(set(ir.symbols(value)))),evidence)
                    if re.fullmatch(r'\w+',lhs) and 'Stack_' not in lhs:state.env[lhs]=value
                    else:
                        address,width=state.address(lhs);stored(address,width,value,evidence)
                else:
                    value=state.expr(text)
                    reads.extend({'kind':'scalar_read','address':r[1],'width':r[2],'byte_order':r[3],'evidence':[evidence]} for r in ir.refs(value))
                    if value[0]=='call':
                        if ir.symbols(value):unresolved('unbound call argument: '+', '.join(sorted(set(ir.symbols(value)))),evidence)
                        call(value,evidence)
                    else:unresolved('uninterpreted expression statement',evidence)
            except (ir.Unknown,IndexError,TypeError,ValueError) as error:unresolved(str(error),evidence)
        operations=ir.coalesce(ops)
        return {'format':'mhnet-serialization-ir-v1','operations':operations,'reads':reads,'unresolved':unknown,
                'complete':not unknown,'scope':'observed cached-C operations; no claim about game semantics',
                'final_bindings':state.env}


def x_cases(record):
    body=record['body'];match=re.search(r'switch\s*\(param_3\)\s*\{',body)
    if not match:return {}
    depth=1;labels=[];groups=[];start=match.end();begin=start
    for token in re.finditer(r'\{|\}|\bcase\s+(0x[\da-fA-F]+|\d+)\s*:|\bdefault\s*:',body[start:]):
        pos=start+token.start()
        if token[0]=='{':depth+=1
        elif token[0]=='}':
            depth-=1
            if depth==0:
                if labels:groups.append((labels,body[begin:pos],begin))
                break
        elif depth==1:
            if labels and body[begin:pos].strip():groups.append((labels,body[begin:pos],begin));labels=[]
            labels.append(int(token[1],0) if token[1] else 'default');begin=start+token.end()
    return {label:{'text':text,'offset':offset} for labels,text,offset in groups for label in labels}


def x_fragment(normalizer,record,subtype,header_bytes):
    cases=x_cases(record);case=cases.get(subtype,cases.get('default'))
    if case is None:
        # Native default length is assigned before the switch, but no synthetic case/body is invented.
        return {'operations':[],'reads':[],'unresolved':[{'reason':'no explicit cached switch case for subtype'}],'complete':False,'subtype':subtype}
    body=record['body'];types=ir.declarations(body,record['platform'])
    roots=[]
    for m in re.finditer(r'(\w*Stack_[\da-f]+)(?:\[0\])?\s*=\s*param_3\s*;',body):
        roots.append(-int(m[1].split('_')[-1],16))
    if len(set(roots))!=1:return {'operations':[],'reads':[],'unresolved':[{'reason':'X buffer root ambiguous or unavailable'}],'complete':False,'subtype':subtype}
    root=roots[0];fragment=case['text'];extra=[]
    # Resolve a single shared straight-line goto suffix, retaining its own evidence lines.
    for label in re.findall(r'goto\s+(\w+)\s*;',fragment):
        m=re.search(r'\b'+re.escape(label)+r':\s*([^{}]*?\bbreak\s*;)',body)
        if m:extra.append((m[1],body[:m.start(1)].count('\n')));fragment=re.sub(r'goto\s+'+re.escape(label)+r'\s*;','',fragment)
    result=normalizer.fragment(record,'{'+fragment+'}',types=types,stack_origin=root+header_bytes,
                               line_delta=body[:case['offset']].count('\n'))
    for text,line in extra:
        more=normalizer.fragment(record,'{'+text+'}',types=types,stack_origin=root+header_bytes,line_delta=line)
        result['operations'].extend(more['operations']);result['unresolved'].extend(more['unresolved']);result['final_bindings'].update(more['final_bindings'])
    length_offset=root+0x300
    length_name=next((name for name in types if re.fullmatch(r'\w*Stack_[\da-f]+',name) and -int(name.split('_')[-1],16)==length_offset),None)
    length=None
    if length_name:
        # Some PSP exports assign the final size field from a scalar temporary after the switch.
        alias=re.search(r'\b'+re.escape(length_name)+r'\s*=\s*([A-Za-z_]\w*)\s*;',body)
        name=alias[1] if alias else length_name
        value=result['final_bindings'].get(name)
        # Stack locals are memory stores; use explicit constant assignments within this case/suffix.
        matches=re.findall(r'\b'+re.escape(name)+r'\s*=\s*(0x[\da-fA-F]+|\d+)\s*;',fragment+'\n'+'\n'.join(t for t,_ in extra))
        if len(set(matches))==1:length=int(matches[0],0)
        elif value is not None:length=ir.const(ir.strip(value))
    result.update(subtype=subtype,buffer_stack_origin=root,payload_header_bytes=header_bytes,
                  declared_slot_bytes=length-header_bytes if length is not None else None,
                  evidence=record['evidence'],scope='selected X case payload fragment; gates/header/route excluded')
    result['operations']=[op for op in result['operations'] if op.get('space')!='stack' or isinstance(op.get('offset'),int) and op['offset']>=0 and (result['declared_slot_bytes'] is None or op['offset']<result['declared_slot_bytes'])]
    result['complete']=not result['unresolved']
    result.pop('final_bindings',None)
    return result
