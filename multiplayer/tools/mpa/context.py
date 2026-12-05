"""MPA.2 evidence-bound context recovery. No payload-derived identity enrollment."""
from pathlib import Path
import collections, hashlib, json, re, struct, functools
MAC=re.compile(r'^[0-9a-f]{12}$')

@functools.lru_cache(maxsize=256)
def _sha(path,stamp):return hashlib.sha256(Path(path).read_bytes()).hexdigest()
def sha(path):
    path=Path(path).resolve();s=path.stat()
    return _sha(str(path),(s.st_size,s.st_mtime_ns,s.st_ctime_ns))
def valid_mac(value):return isinstance(value,str) and bool(MAC.fullmatch(value)) and value!='000000000000' and not int(value[:2],16)&1

def validate_context(c):
    if not isinstance(c,dict):raise ValueError('context must be object')
    if not valid_mac(c.get('local')) or not valid_mac(c.get('source')):raise ValueError('invalid context identity')
    peers=c.get('peers');outer=c.get('outer')
    if not isinstance(peers,list) or len(peers)>3 or len(set(peers))!=len(peers) or c['local'] in peers or not all(valid_mac(x) for x in peers):raise ValueError('invalid membership')
    if c['source'] not in peers+[c['local']]:raise ValueError('source outside membership')
    if outer!='ffffffffffff' and not valid_mac(outer):raise ValueError('invalid outer destination')
    if outer!='ffffffffffff' and outer not in peers+[c['local']]:raise ValueError('outer outside membership')
    return c

def evidence(path):return {'path':str(Path(path).resolve()),'sha256':sha(path)}

def resolve(candidates):
    if not candidates:return {'state':'unavailable','reason':'no evidence-bound identity/membership context'}
    unique={json.dumps({'context':c['context'],'session':c['session']},sort_keys=True) for c in candidates}
    if len(unique)!=1:return {'state':'ambiguous','reason':'conflicting evidence-bound candidates','candidates':candidates}
    return {'state':'recovered',**candidates[0]}

def validate_manifest(obj):
    if not isinstance(obj,dict) or obj.get('format')!='mhnet-context-v1' or not isinstance(obj.get('records'),list):raise ValueError('invalid context manifest version')
    keys=set()
    for r in obj['records']:
        if not isinstance(r.get('corpus'),str) or not r['corpus'] or type(r.get('record')) is not int or r['record']<0:raise ValueError('invalid context selector')
        key=(r['corpus'],r['record'])
        if key in keys:raise ValueError('duplicate context selector')
        keys.add(key)
        if not re.fullmatch('[0-9a-f]{64}',r.get('packet_sha256','')):raise ValueError('missing packet hash')
        if r['state'] not in ['recovered','ambiguous','unavailable']:raise ValueError('invalid context state')
        if r['state']=='recovered':
            validate_context(r['context'])
            if not isinstance(r.get('evidence'),list) or not r['evidence'] or not isinstance(r.get('session'),dict) or not r['session']:raise ValueError('unproven context')
            for e in r['evidence']:
                if not isinstance(e.get('path'),str) or not re.fullmatch('[0-9a-f]{64}',e.get('sha256','')):raise ValueError('invalid evidence binding')
        elif r.get('context') is not None:raise ValueError('unresolved context cannot supply registry identities')
    return obj

def apply_manifest(obj, corpus, packets, inputs):
    validate_manifest(obj)
    selections={r['record']:r for r in obj['records'] if r['corpus']==corpus}
    for index,p in enumerate(packets):
        r=selections.get(index)
        if not r:continue
        if r['packet_sha256']!=hashlib.sha256(p['data']).hexdigest():raise ValueError('context packet hash mismatch')
        for e in r.get('evidence',[]):
            if inputs.hash(Path(e['path']))['sha256']!=e['sha256']:raise ValueError('context evidence hash mismatch')
        p['context_recovery']=r
        p['context']=r['context'] if r['state']=='recovered' else None


def probe_context(corpus, packets, root):
    """Exact original log + its roster stamps, with no cross-clock timestamp join."""
    obj=json.loads(corpus.read_text());log=root/'archive/host-logs/mhnet-pdp-capture.txt'
    expected=next((s['sha256'] for s in obj.get('sources',[]) if s['name']==log.name),None)
    if not log.exists() or sha(log)!=expected:return {}
    lines=log.read_text().splitlines();snapshots={};packet_lines={}
    for n,l in enumerate(lines,1):
        if ' peer mac=' in l:
            fields=dict(re.findall(r'(\w+)=([^ ]+)',l))
            key=tuple(fields.get(k) for k in ['generation','connection','incarnation'])
            if fields.get('membership')=='1':snapshots.setdefault(key,{}).setdefault(fields['mac'].replace(':',''),{'local':fields['local']=='true','line':n})
        m=re.search(r'pdp packet=(\d+) ',l)
        if m:packet_lines[int(m[1])]=(n,l,dict(re.findall(r'(\w+)=([^ ]+)',l)))
    out={}
    for i,p in enumerate(packets):
        r=obj['packets'][p['evidence']['packet_index']]
        found=packet_lines.get(r['packet'])
        if not found:continue
        n,line,f=found;stamp=tuple(f.get(k) for k in ['generation','connection','socket_incarnation'])
        roster=snapshots.get(stamp,{})
        # Use only observations at or before this packet; never backfill a later roster.
        roster={m:v for m,v in roster.items() if v['line']<=n}
        locals_=[m for m,v in roster.items() if v['local']]
        if len(locals_)!=1 or bytes.fromhex(f.get('raw_hex',''))!=p['data'] or f.get('membership_boundary')!='0' or f.get('accepted')!='1' or f.get('resolution')!='ok' or f.get('raw_complete')!='1' or f.get('os_truncated')!='0':continue
        if f.get('remote_mac') not in roster:continue
        c={'local':locals_[0],'source':f['remote_mac'],'peers':sorted(m for m in roster if m!=locals_[0]),'outer':locals_[0],'provenance':'original probe roster and exact packet log; receiver perspective'}
        validate_context(c);out[i]=[{'context':c,'evidence':[evidence(log)],'session':{'generation':stamp[0],'connection':stamp[1],'socket_incarnation':stamp[2],'source_line':n,'scope':'codec registry only'}}]
    return out


def pcap_frames(path):
    data=path.read_bytes()
    if data[:4]!=b'\xd4\xc3\xb2\xa1' or struct.unpack_from('<I',data,20)[0]!=1:raise ValueError('unsupported PCAP format')
    off=24;n=0
    while off<len(data):
        if len(data)-off<16:raise ValueError('partial PCAP record')
        _,_,size,original=struct.unpack_from('<IIII',data,off);off+=16;n+=1
        frame=data[off:off+size];off+=size
        if len(frame)!=size or size!=original:raise ValueError('truncated PCAP frame')
        if len(frame)<34 or frame[12:14]!=b'\x08\x00':continue
        ihl=(frame[14]&15)*4;total=int.from_bytes(frame[16:18],'big');ip=frame[14:14+total]
        if len(ip)!=total or int.from_bytes(ip[6:8],'big')&0x3fff:raise ValueError('fragmented/truncated IP not supported')
        src='.'.join(map(str,ip[12:16]));dst='.'.join(map(str,ip[16:20]));transport=ip[ihl:]
        if ip[9] not in [6,17] or len(transport)<8:continue
        sp,dp=struct.unpack_from('!HH',transport);yield n,ip[9],src,dst,sp,dp,transport


def decoded_context(corpus, packets, root):
    provpath=corpus.parent/'PROVENANCE.json'
    if not provpath.exists():return {},[]
    prov=json.loads(provpath.read_text());pcap=root/'archive/packet-captures/mhfu-two-player.pcap'
    expected=next((v['sha256'] for k,v in prov['inputs'].items() if k.endswith(pcap.name)),None)
    if not pcap.exists() or sha(pcap)!=expected:return {},['original PCAP missing or hash mismatch']
    obj=json.loads(corpus.read_text());decoded={r['n']:r for r in obj['packets'] if r.get('kind')=='udp' and r.get('sport')==10000 and r.get('dport')==10000}
    indices={r['n']:i for i,r in enumerate(decoded.values())};streams={};sessions={};out={};issues=[]
    client_sizes={0:1,1:144,2:9,3:1,4:1,7:65};server_sizes={2:139,3:5,4:15,5:1,6:7,7:193}
    for n,proto,src,dst,sp,dp,t in pcap_frames(pcap):
        if proto==6 and (sp==27312 or dp==27312):
            sending=dp==27312;client=(src,sp,dst,dp) if sending else (dst,dp,src,sp)
            session=sessions.setdefault(client,{'local':None,'peers':{},'ready':False,'epoch':0,'invalid':False,'ambiguous':False})
            h=(t[12]>>4)*4;payload=t[h:];seq=int.from_bytes(t[4:8],'big');flags=t[13]
            if flags&2:session.update(local=None,peers={},ready=False,invalid=False,ambiguous=False);streams.pop((src,dst,sp,dp),None)
            if flags&5:session['ready']=False
            if not payload:continue
            key=(src,dst,sp,dp);stream=streams.setdefault(key,{'next':seq,'base':seq,'history':b'','buffer':b'','bad':False})
            if stream['bad']:continue
            overlap=stream['next']-seq
            if overlap<0:stream['bad']=True;session['ready']=False;session['invalid']=True;issues.append({'frame':n,'reason':'TCP gap; context suspended'});continue
            if overlap and (seq<stream['base'] or stream['history'][seq-stream['base']:seq-stream['base']+min(overlap,len(payload))]!=payload[:min(overlap,len(payload))]):
                stream['bad']=True;session['invalid']=True;session['ready']=False;issues.append({'frame':n,'reason':'conflicting TCP overlap'});continue
            payload=payload[overlap:]
            stream['history']+=payload
            stream['next']+=len(payload);stream['buffer']+=payload
            while stream['buffer']:
                op=stream['buffer'][0];size=(client_sizes if sending else server_sizes).get(op)
                if size is None:stream['bad']=True;session['ready']=False;session['invalid']=True;issues.append({'frame':n,'reason':'unknown control opcode'});break
                if len(stream['buffer'])<size:break
                raw=stream['buffer'][:size];stream['buffer']=stream['buffer'][size:]
                if sending and op==1:
                    if raw[135:144]!=b'ULUS10391':session['ready']=False;continue
                    session['local']=raw[1:7].hex()
                if sending and op==2:session.update(ready=False,peers={},group=raw[1:9].hex())
                if sending and op==3:session.update(ready=False,peers={})
                if not sending and op==2:
                    ip='.'.join(map(str,raw[135:139]));mac=raw[129:135].hex()
                    if ip in session['peers'] and session['peers'][ip]!=mac:session.update(ambiguous=True,ready=False)
                    if ip==client[0] and session['local']!=mac:session.update(ambiguous=True,ready=False)
                    session['peers'][ip]=mac
                if not sending and op==3:session['peers'].pop('.'.join(map(str,raw[1:5])),None)
                if not sending and op==6:
                    session['ready']=bool(session['local'] and session.get('group') and not session['invalid'] and not session['ambiguous']);session['epoch']+=1
        if proto==17 and n in decoded:
            r=decoded[n];i=indices[n];raw=t[8:int.from_bytes(t[4:6],'big')]
            if raw.hex()!=r['hex'] or src!=r['src'] or dst!=r['dst']:raise ValueError('decoded packet differs from original PCAP')
            candidates=[];ambiguous=False
            for client,s in sessions.items():
                if s['ambiguous'] and src in [client[0],*s['peers']] and dst in [client[0],*s['peers']]:ambiguous=True
                if not s['ready'] or s['invalid']:continue
                mapping={client[0]:s['local'],**s['peers']}
                if src not in mapping or dst not in mapping:continue
                if len(set(mapping.values()))!=len(mapping):continue
                c={'local':mapping[dst],'source':mapping[src],'peers':sorted(v for ip,v in mapping.items() if ip!=dst),'outer':mapping[dst],'provenance':'PRO LOGIN/CONNECT roster and CONNECT_BSSID completion in the original PCAP; receiver perspective'}
                try:validate_context(c)
                except ValueError:continue
                candidates.append({'context':c,'evidence':[evidence(pcap),evidence(provpath)],'session':{'tcp_client':list(client),'epoch':s['epoch'],'group':s['group'],'pcap_frame':n,'scope':'observed PRO group view, not native receive lifetime'}})
            out[i]={'state':'ambiguous','reason':'conflicting control identity/IP mapping; no registry generated','evidence':[evidence(pcap)]} if ambiguous else candidates
    return out,issues


def recover(corpus,packets,root):
    candidates={};issues=[]
    if corpus.name=='corpus.json':candidates=probe_context(corpus,packets,root)
    elif corpus.name=='decoded.json':candidates,issues=decoded_context(corpus,packets,root)
    return [dict(corpus=str(corpus),record=i,packet_sha256=hashlib.sha256(p['data']).hexdigest(),**(candidates[i] if isinstance(candidates.get(i),dict) else resolve(candidates.get(i,[])))) for i,p in enumerate(packets)],issues
