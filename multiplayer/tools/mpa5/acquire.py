#!/usr/bin/env python3
"""MPA.5: bounded PSP acquisition using ModKit and the existing MPA PDP recorder."""
import argparse
import base64
import asyncio
import contextlib
import dataclasses
import hashlib
import importlib.metadata
import json
from pathlib import Path
import struct
import sys
import time
import uuid
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'mpa'))
import recorder as old
import context as contexts
import run as mpa
from recipes import RECIPES,TARGETS
import original_gate
from journal import Journal,JournalList,StorageFull
from mhfu.eboot import Eboot
from mhfu.overlay import Overlay
from ppsspp_debug import AsyncClient,Lane

ROOT,LOCAL=old.ROOT,old.ROOT/'multiplayer/local'
RAM=(0x08800000,0x0a000000)


def digest(data):return hashlib.sha256(data).hexdigest()
def dump(value):return json.dumps(value,sort_keys=True,indent=2)+'\n'
def file_ref(path):return {'path':str(path.resolve()),'sha256':digest(path.read_bytes())}


def plan(recipe,elf,game_version=None,overlay=None):
    profile=old.verify_profile(elf);image=Eboot.from_path(elf)
    comparisons=json.loads((LOCAL/'mpa4/comparisons.json').read_text())
    targets={name:dict(TARGETS[name]) for name in RECIPES[recipe]['targets']}
    for name,t in targets.items():
        t['evidence']={'contract':'existing MPA.4 primitive/room mapping; no new field semantics',
                       'comparisons':str(LOCAL/'mpa4/comparisons.json'),
                       'comparison_names':[p['name'] for p in comparisons['pairs'] if p.get('psp') and int(p['psp'],16)==t['address']]}
        if name=='X':t['evidence']['comparison_names']=['X:'+str(i) for i in t['subtypes']]
        t['code_hex']=image.read(t['address'],16).hex()
    if overlay:
        module_hash,address=overlay.split(':');address=int(address,0)
        inventory=json.loads((LOCAL/'mpa3/overlays.json').read_text())
        module=next((r for r in inventory['overlays'] if r['binary']['sha256']==module_hash),None)
        if not module:raise ValueError('overlay SHA not in MPA.3 inventory')
        index=json.loads((LOCAL/'mpa3/psp-index.json').read_text())
        index=next(r for r in index['modules'] if r['sha256']==module_hash)
        funcs=json.loads(Path(index['index']).read_text())['result']['functions']
        if not any(int(f['start'],16)==address for f in funcs):raise ValueError('overlay function is not an indexed ModKit candidate')
        targets['overlay']={'address':address,'kind':'registers','input_bytes':0,'module':module,
                            'evidence':{'index':index['index'],'confidence':'ModKit function candidate; ABI unresolved'}}
    refs=[file_ref(LOCAL/'mpa3'/name) for name in ['atlas.json','overlays.json','psp-index.json']]
    refs += [file_ref(LOCAL/'mpa4'/name) for name in ['comparisons.json','coverage.json']]
    return {'format':'mhnet-acquisition-plan-v1','recipe':recipe,'recipe_definition':RECIPES[recipe],
            'profile':profile,'expected_game_version':game_version,'elf':file_ref(elf),'targets':targets,
            'trace_addresses':RECIPES[recipe]['trace'],'references':refs,
            'dependencies':{n:importlib.metadata.version(n) for n in ['ppsspp-debug','mhfu']},
            'source':[file_ref(HERE/'acquire.py'),file_ref(HERE/'recipes.py'),file_ref(HERE/'original_gate.py'),file_ref(HERE/'journal.py'),file_ref(HERE/'record_quest.sh'),file_ref(HERE.parent/'mpa/recorder.py')],
            'limits':{'packets':128,'payload_bytes':65536,'seconds':30,'hits':256,'samples':64,'read_bytes':4*1024*1024},
            'navigation':{'mode':'operator-prepared; observer only','automatic_departure':False,
                          'reason':'ModKit hall/navigation data use ULES01213; US UI/movement mappings unverified'}}


class BoundedRead:
    def __init__(self,read,limit,deadline,clock):self.read_impl=read;self.limit=limit;self.deadline=deadline;self.clock=clock;self.total=0;self.used=0
    async def __call__(self,address,size):
        if type(address) is not int or type(size) is not int or not 0<=size<=8192 or not RAM[0]<=address<=RAM[1]-size:
            raise ValueError('memory request outside bounded PSP RAM')
        if self.used+size>self.limit:raise ValueError('read-byte budget exhausted')
        self.total+=size;self.used+=size
        remaining=self.deadline-self.clock()
        if remaining<=0:raise TimeoutError('acquisition deadline')
        value=await asyncio.wait_for(self.read_impl(address,size),min(2,remaining))
        if len(value)!=size:raise ValueError('short debugger read')
        return value


class Resolver:
    def __init__(self,elf):
        self.resident=Eboot.from_path(elf);self.elf=elf
        self.inventory=json.loads((LOCAL/'mpa3/overlays.json').read_text())['overlays']
        self.disasm=None;self.original_read=None
    async def startup(self,read,disasm=None,original_read=None):
        # Preserve the pinned ELF, boundaries and strict raw target verification in resolve().
        old.verify_profile(self.elf)
        expected=self.resident.read(self.resident.text.start,len(self.resident.text))
        if disasm is None:
            async def disasm(address,count):
                raise ValueError('independent original-instruction reader unavailable')
        self.disasm=disasm;self.original_read=original_read
        result=await original_gate.verify(expected,self.resident.text.start,read,disasm,original_read)
        points=[0x088B0240,0x088B0284,0x088B02C8,0x0889A88C,0x0889A8F8,0x0889C144,0x0889C1AC,0x0889C214,0x0889A828,0x0889A908,0x088AAFF4,0x088AAF4C,0x0889C518]
        result['acquisition_site_checks']=[await self.check_resident(addr,read) for addr in points]
        result['exact_original_sites_verified']=points
        return result
    async def check_resident(self,address,read):
        expected=self.resident.read(address,16);raw=await read(address,16)
        evidence={'address':address,'raw_hex':raw.hex(),'expected_hex':expected.hex(),'raw_match':raw==expected}
        if raw!=expected:
            if self.disasm is None:raise ValueError('original instruction reader unavailable for resident site')
            async def snapshot_read(addr,size):
                if addr!=address or size!=16:raise ValueError('site read outside checked range')
                return raw
            evidence['original_verification']=await original_gate.verify(expected,address,snapshot_read,self.disasm,self.original_read)
        return evidence
    async def resolve(self,address,read):
        if address%4:raise ValueError('unaligned runtime function/return')
        if address in self.resident.text and address+16<=self.resident.text.stop:
            await self.check_resident(address,read)
            return {'kind':'resident','address':address,'elf_sha256':old.ELF_HASH}
        possibilities=[r for r in self.inventory if int(r['text_start'],16)<=address and address+16<=int(r['text_start'],16)+r['text_bytes']]
        heads={a:await read(a,64) for a in sorted({int(r['load'],16) for r in possibilities})}
        candidates=[]
        for r in possibilities:
            raw=Path(r['binary']['path']).read_bytes()
            if digest(raw)!=r['binary']['sha256']:raise ValueError('cached overlay hash mismatch')
            if heads[int(r['load'],16)]==raw[:64]:
                image=Overlay(raw,r['name'])
                if image.load!=int(r['load'],16) or len(image.text)!=r['text_bytes']:raise ValueError('overlay/index layout mismatch')
                candidates.append((r,image))
        if not candidates:raise ValueError('runtime address has no verified resident/overlay binding')
        matches=[]
        for r,image in candidates:
            start=int(r['text_start'],16)
            async def unavailable(address,count):raise ValueError('overlay original-instruction reader unavailable')
            await original_gate.verify(image.read(image.text.start,len(image.text)),start,read,self.disasm or unavailable,self.original_read)
            matches.append(r)
        if len(matches)!=1:raise ValueError('runtime overlay identity ambiguous or changed')
        return {'kind':'overlay','address':address,'module':matches[0]['binary'],'name':matches[0]['name']}


async def snapshot(read,compact=False):
    local=(await read(old.PROFILE['local_mac'],6)).hex()
    pointer=int.from_bytes(await read(old.PROFILE['lobby_pointer'],4),'little')
    result={'local_mac':local,'local_identity_valid':contexts.valid_mac(local),'lobby_pointer':pointer,
            'authority':'game-owned observation; transport membership/epoch unavailable'}
    if compact and pointer:
        low=0x57c;size=0x12d6-low
        if not RAM[0]<=pointer+low<=RAM[1]-size:
            result['context_unavailable']='game lobby pointer outside profiled RAM';return result
        block=await read(pointer+low,size);count=block[0xee3-low]
        if count>4:
            result['context_unavailable']='game lobby is inactive or roster count unverified';return result
        result.update(count=count,status=block[0x12d5-low],roster=[{'slot':i,'address':pointer+low+i*200,'raw_hex':block[i*200:(i+1)*200].hex()} for i in range(count)])
        return result
    if pointer:
        count=(await read(pointer+0xee3,1))[0]
        if count>4:raise ValueError('invalid game roster count')
        result.update(count=count,status=(await read(pointer+0x12d5,1))[0],
                      roster=[{'slot':i,'address':pointer+0x57c+i*200,'raw_hex':(await read(pointer+0x57c+i*200,200)).hex()} for i in range(count)])
    return result


class Capture:
    def __init__(self,p,limits,clock=time.monotonic,run_id=None,sink=None):
        self.sink=sink;self.continuous=limits.get("continuous",False)
        self.plan=p;self.clock=clock;self.started=clock();self.deadline=float('inf') if self.continuous else self.started+limits['seconds'];self.limits=limits
        self.run_id=run_id or uuid.uuid4().hex;self.recorder=old.Recorder(p['profile'],limits['packets'],limits['payload_bytes'],limits['seconds'] or 180,rolling=limits.get('rolling',False),continuous=self.continuous,capture_roster=not self.continuous)
        self.samples=[];self.pending={};self.events=[];self.traces=[];self.hits=0;self.failure=None;self.stop='deadline';self.triggered=False;self.samples_evicted=0;self.traces_evicted=0
        if sink:
            self.events=JournalList(sink,'event',32);self.traces=JournalList(sink,'trace',64);self.samples=JournalList(sink,'serializer',limits['samples'])
            self.recorder.events=JournalList(sink,'pdp_diagnostic',128)
    def cleanup_note(self,value):
        # Logging failure must never prevent removing instrumentation or restoring owned stops.
        if len(self.events)>=32:self.events.pop(0)
        list.append(self.events,value)
        print('CLEANUP NOTICE: '+str(value),flush=True)
    async def context(self,read):return await snapshot(read,compact=self.continuous)
    def active(self):return not self.triggered and self.clock()<self.deadline and (self.continuous or self.hits<self.limits['hits']) and (self.limits.get('rolling') or len(self.samples)<self.limits['samples']) and self.recorder.active() and (self.continuous or len(self.events)<128)
    def tick(self):return round(self.clock()-self.started,6)
    async def hit(self,pc,regs,thread,read,arm_return,resolver):
        self.hits+=1
        stack=self.pending.setdefault(thread,[])
        if stack and stack[-1]['return']==pc:
            call=stack[-1]
            if regs['sp']!=call['sp']:raise ValueError('serializer return stack mismatch')
            module=await resolver.resolve(call['address'],read)
            if module!=call['module']:raise ValueError('serializer overlay/code incarnation changed')
            sample=dict(call,phase='completed',exit_time=self.tick(),exit_registers=regs,exit_context=await self.context(read))
            if call['kind']=='append':
                before=call['cursor'];after=int.from_bytes((await read(call['builder'],4))[2:4],'little')
                if not before<=after<=768:raise ValueError('serializer output cursor outside bounds')
                sample['output']={'scope':'exact appended body bytes, not a full datagram','cursor_before':before,'cursor_after':after,
                                  'hex':(await read(call['builder']+24+before,after-before)).hex()}
            elif call.get('input_address'):
                sample['output']={'scope':'post-call input-object snapshot; wire output is separately captured PDP',
                                  'hex':(await read(call['input_address'],call['input_bytes'])).hex()}
            else:sample['output']={'scope':'registers only; ABI or buffer layout unresolved'}
            if self.limits.get('rolling') and len(self.samples)>=self.limits['samples']:
                self.samples.pop(0);self.samples_evicted+=1
            self.samples.append(sample)
            stack.pop()
        target=next(((name,t) for name,t in self.plan['targets'].items() if t['address']==pc),None)
        if target and target[1]['kind']=='event':
            name,t=target;module=await resolver.resolve(pc,read)
            event={'event':name,'thread':thread,'pc':pc,'time':self.tick(),'registers':dict(regs),'module':module,'ra_scope':'observed RA; an interior continuation may not retain its original caller'}
            if self.sink:self.sink.emit('event',dict(event,phase='entry'))
            event['context']=await self.context(read)
            stack_bytes=await read(regs['sp'],64);event['stack_hex']=stack_bytes.hex()
            if name in ['room_result','room_error_branch']:
                base=regs['s0'];event['state_base']=base
                event['saved_return_pc']=int.from_bytes(stack_bytes[12:16],'little')
                event['saved_return_evidence']='cached epilogue lw ra,0xc(sp); return site, not a proven notification caller'
                event['result_state_hex']=(await read(base+0x1af4,12)).hex()
                event['branch_operands']={k:regs[k] for k in ['a0','v1','s0']}
            # Cached low-level roster producer 088B5AC8 enumerates four 200-byte entries.
            event['quest_membership']={'address':0x09a294a4,'raw_hex':(await read(0x09a294a4,800)).hex(),'evidence':'stage3d/lobby-psp.txt:1407; producer-owned state, not transport membership'}
            lobby=event['context']['lobby_pointer']
            if lobby and (not self.continuous or 'count' in event['context']):
                event['game_room_members_hex']=(await read(lobby+0x25c,800)).hex()
                event['room_cache_hex']=(await read(lobby+0x12d8,404)).hex()
            self.events.append(event)
            if pc==self.limits.get('stop_pc'):self.triggered=True;self.stop='explicit_event_trigger'
            return
        if target:
            name,t=target
            if t['kind']=='x_input' and regs['a2'] not in t['subtypes']:return
            if len(stack)>=4 or sum(len(s) for s in self.pending.values())>=16:raise ValueError('pending serializer budget')
            if not self.limits.get('rolling') and len(self.samples)+sum(len(s) for s in self.pending.values())>=self.limits['samples']:return
            module=await resolver.resolve(pc,read)
            if t.get('module') and module.get('module',{}).get('sha256')!=t['module']['binary']['sha256']:raise ValueError('wrong overlay at target')
            ret=regs['ra'];await resolver.resolve(ret,read);await arm_return(ret)
            call={'id':f'{self.run_id}:{self.hits}','target':name,'address':pc,'kind':t['kind'],'return':ret,'sp':regs['sp'],
                  'thread':thread,'module':module,'entry_time':self.tick(),'entry_registers':regs,'entry_context':await self.context(read),
                  'input_bytes':t['input_bytes'],'evidence':t['evidence']}
            if t.get('input_bytes') and not (t['kind']=='x_input' and regs['a2']==14):
                call['input_address']=regs[t['source_reg']]
                call['input_hex']=(await read(call['input_address'],t['input_bytes'])).hex()
            if t['kind']=='append':
                call['builder']=regs['a0'];call['cursor']=int.from_bytes((await read(regs['a0'],4))[2:4],'little')
                if call['cursor']>768:raise ValueError('serializer input cursor outside bounds')
            stack.append(call)
        api_points=[self.plan['profile'][k] for k in ['send_stub','recv_stub','send_return','recv_return']]
        if pc in api_points:
            n=self.recorder.observed
            await self.recorder.hit(pc,regs,thread,read)
            if self.recorder.observed>n:
                rec=self.recorder.records[-1];rec.update(time=self.tick(),runtime_context=await self.context(read),
                    serializer_stack=[p['id'] for p in stack],session={'attachment_id':self.run_id,'recording_epoch':0,'transport_epoch':None},
                    context_state='unavailable')
                if self.continuous:
                    ctx=rec['runtime_context'];rec['game_roster']=[r['raw_hex'][:12] for r in ctx.get('roster',[])];rec['game_status']=ctx.get('status')
                rows,error=mpa.structure(bytes.fromhex(rec['payload_hex']),'psp_to_native')
                rec['structure']={'records':rows,'boundary':error,'scope':'existing MPA boundary census, not codec validation'}
                if self.sink:self.sink.emit('packet',rec)
    def output(self):
        acquired=self.recorder.output();acquired['extension']='mhnet-runtime-evidence-v1'
        observed=sorted({h['id'] for r in acquired['records'] for h in r.get('structure',{}).get('records',[])})
        return {'status':'incomplete' if self.failure or any(self.pending.values()) or self.recorder.pending else 'bounded_capture',
                'stop_reason':self.failure or self.stop,'run_id':self.run_id,'plan':self.plan,
                'acquisition':acquired,'serializers':self.samples,'pending_serializers':[c for s in self.pending.values() for c in s],
                'trace':self.traces,'events':self.events,'hits':self.hits,'samples_evicted':self.samples_evicted,'traces_evicted':self.traces_evicted,'retention':'rolling high-frequency observations; separate nonrolling event list' if self.limits.get('rolling') else 'original stop-on-capacity',
                'recipe_evidence':{'requested_ids':self.plan['recipe_definition']['packet_ids'],'observed_ids':observed,
                                   'missing_ids':sorted(set(self.plan['recipe_definition']['packet_ids'])-set(observed)),
                                   'scope':'packet observations only; steps/game acceptance not inferred'},
                'acceptance':'evidence only; no game-level PASS or transport authority inferred'}


async def drive(client,p,elf,limits,clock=time.monotonic,run_id=None,sink=None):
    cap=Capture(p,limits,clock,run_id,sink);read=BoundedRead(client.read,limits['read_bytes'],cap.deadline,clock)
    resolver=Resolver(elf);tasks=[];queue=asyncio.Queue(maxsize=64);overflow=False;owned_pause=False;cleanup_ok=False
    points={p['profile'][k] for k in ['send_stub','recv_stub','send_return','recv_return']}
    points.update(t['address'] for t in p['targets'].values());trace_points=set(p['trace_addresses']);armed=set()
    if points & trace_points:raise ValueError('trace/stop address collision')
    async def forward(kind,stream):
        nonlocal overflow
        async for event in stream:
            try:queue.put_nowait((kind,event))
            except asyncio.QueueFull:overflow=True;return
    @contextlib.asynccontextmanager
    async def cleanup_scope():
        nonlocal owned_pause,cleanup_ok
        stack=contextlib.AsyncExitStack()
        try:yield stack
        finally:
            # Stop draining ModKit streams before removing scoped instrumentation.
            for task in tasks:task.cancel()
            await asyncio.gather(*tasks,return_exceptions=True)
            queued_stop=False
            while not queue.empty():
                kind,event=queue.get_nowait()
                queued_stop|=kind=='stop' and event.stopped and event.pc in armed
            try:
                await asyncio.wait_for(stack.aclose(),3)
                status=await asyncio.wait_for(client.status(),2)
                # Continuous mode owns an exclusive set of addresses; a hit may still be in the
                # debugger stream when Ctrl+C cancels the forwarding task. Emulator menu pause
                # is not stepping and is not resumed by this condition.
                if (queued_stop or cap.continuous) and status.stepping and getattr(status,'pc',None) in armed:owned_pause=True
                cleanup_ok=True
            except Exception as error:
                cap.failure='debugger cleanup incomplete: '+str(error)
                cap.cleanup_note({'reason':'operator must stop/check the dedicated lane before reuse'})
    try:
        async with asyncio.timeout(None if cap.continuous else limits['seconds']):
            game=await client.game()
            if not p['expected_game_version'] or not game or game.id!='ULUS10391' or game.version!=p['expected_game_version']:
                raise ValueError('game identity/version mismatch or expected version unspecified')
            cap.events.append({'game':dataclasses.asdict(game)})
            initial=await client.status()
            if initial.stepping or getattr(initial,'paused',False):raise ValueError('CPU already stopped; leave it unchanged')
            if await client.breakpoints() or await client.watchpoints():raise ValueError('existing debugger instrumentation; use an exclusive lane')
            async with cleanup_scope() as stack:
                async def arm(address):
                    if address in trace_points:raise ValueError('return/trace collision')
                    if address in armed:return
                    if len(armed)>=64:raise ValueError('breakpoint budget')
                    stream=await stack.enter_async_context(client.breakpoint(address,stop=True));armed.add(address)
                    tasks.append(asyncio.create_task(forward('stop',stream)))
                async def arm_return(address):
                    if address in points:raise ValueError('return aliases an entry/API target')
                    await arm(address)
                async with asyncio.timeout(30),client.paused():
                    async def disasm_original(address,count):
                        return await client.request('memory.disasm',address=address,count=count,displaySymbols=False)
                    allowed_originals={0x0880c084,0x0880c1a8,0x0880c464};original_reads=[]
                    async def read_original(address,size):
                        if size!=4 or address not in allowed_originals:raise ValueError('original read outside approved three-site bound')
                        allowed_originals.remove(address)
                        reply=await client.request('memory.read',address=address,size=size,replacements=False)
                        data=base64.b64decode(reply['base64'],validate=True)
                        if len(data)!=4:raise ValueError('short original instruction read')
                        original_reads.append({'address':address,'hex':data.hex()})
                        return data
                    original_reader=read_original if p.get('allow_original_restoration') else None
                    cap.events.append({'runtime_version':await resolver.startup(read,disasm_original,original_reader),'original_replacement_reads':original_reads})
                    for address in sorted(points):
                        if address not in [p['profile']['send_stub'],p['profile']['recv_stub']]:await resolver.resolve(address,read)
                        await arm(address)
                    if trace_points:
                        for address in sorted(trace_points):await resolver.resolve(address,read)
                        stream=await stack.enter_async_context(client.trace(sorted(trace_points),log_format='{pc}'))
                        tasks.append(asyncio.create_task(forward('trace',stream)))
                print('RECORDING READY — play normally; Ctrl+C once to stop and clean up.' if cap.continuous else 'CAPTURE ARMED: verified profile and scoped instrumentation active; operator may join now.',flush=True)
                while cap.active():
                    if overflow:raise ValueError('debugger event queue overflow')
                    if any(t.done() for t in tasks):raise ValueError('debugger event stream closed/failed')
                    try:kind,event=await asyncio.wait_for(queue.get(),max(0.001,cap.deadline-clock()))
                    except asyncio.TimeoutError:break
                    if kind=='trace':
                        if len(cap.traces)>=64:
                            if not limits.get('rolling'):raise ValueError('trace budget')
                            cap.traces.pop(0);cap.traces_evicted+=1
                        cap.traces.append({'pc':event.pc,'address':event.address,'message':getattr(event,'message',None),'time':cap.tick(),'atomic_snapshot':False});continue
                    if not event.stopped or event.pc not in armed:raise ValueError('unexpected breakpoint event')
                    owned_pause=True
                    if cap.continuous:read.used=0  # Per-hit read bound; session totals remain monotonic.
                    try:
                        threads=[t.id for t in await client.threads() if t.current]
                        if len(threads)!=1:raise ValueError('ambiguous current thread')
                        regs=await client.registers(threads[0])
                        await cap.hit(event.pc,regs,threads[0],read,arm_return,resolver)
                    except BaseException:raise  # remove all breakpoints before resuming on failure
                    else:
                        if cap.active() and not overflow:
                            await asyncio.wait_for(client.resume(),2);owned_pause=False
                if not cap.triggered:
                    cap.stop=('hit_budget' if cap.hits>=limits['hits'] else 'event_budget' if len(cap.events)>=128 else 'deadline_or_retention_budget') if limits.get('rolling') else 'budget_or_deadline'
    except asyncio.CancelledError:
        if cap.continuous:cap.stop='operator Ctrl+C/cancellation';print('STOPPING — removing recorder-owned instrumentation...',flush=True)
        else:cap.failure=cap.failure or 'acquisition cancelled; partial evidence retained'
    except Exception as error:cap.failure=cap.failure or f'{type(error).__name__}: {error}'
    finally:
        for task in tasks:task.cancel()
        await asyncio.gather(*tasks,return_exceptions=True)
        if owned_pause and cleanup_ok:
            try:await asyncio.wait_for(client.resume(),2)
            except Exception:
                cleanup_ok=False
                cap.cleanup_note({'reason':'cleanup resume failed; operator must check CPU'})
        elif owned_pause:cap.cleanup_note({'reason':'cleanup uncertain; CPU not automatically resumed; stop/check dedicated lane'})
    result=cap.output();result['read_bytes']=read.total
    if sink:
        result['journal']=sink.summary();result['cleanup_confirmed']=cleanup_ok;result['recording_mode']='operator-controlled continuous'
        print('RECORDING STOPPED: '+str(result['stop_reason'])+'; cleanup '+('confirmed' if cleanup_ok else 'NOT CONFIRMED — inspect debugger before continuing'),flush=True)
    return result


def audit():
    modkit=ROOT.parent/'modkit'
    return {'format':'mhnet-runtime-profile-audit-v1','profiles':{
        'ULUS10391':{'status':'exact local ELF profile supported; runtime text hash and expected disc version required',
                     'elf_sha256':old.ELF_HASH,'navigation':'operator-prepared; US hall/camera/UI data not verified'},
        'ULES01213':{'status':'ModKit gameplay address/navigation baseline; not supported by this acquisition profile'},
        'other':{'status':'unsupported; no blind regional address delta'}},
        'reused':{'debugger':'ppsspp_debug.AsyncClient: read, registers, scoped breakpoint, trace, paused',
                  'isolation':'ppsspp_debug.Lane: private game/stick/HOME and debugger port; caller starts/stops explicitly',
                  'memory':'mhfu.eboot.Eboot and mhfu.overlay.Overlay formats; no replacement analyzer',
                  'packet_capture':'multiplayer/tools/mpa/recorder.py and run.py corpus adapter',
                  'navigation':'mhfu_live.hall/navigation/dialog audited; EU-dependent helpers not imported or executed'},
        'evidence':[file_ref(modkit/p) for p in ['packages/mhfu/src/mhfu/addresses.py','packages/mhfu/src/mhfu/addresses.toml',
                    'packages/mhfu-live/src/mhfu_live/navigation.py','packages/mhfu-live/src/mhfu_live/hall.py',
                    'packages/ppsspp-debug/src/ppsspp_debug/_lane.py','packages/ppsspp-debug/src/ppsspp_debug/_client.py']],
        'licenses':'MIT modules reused by import; no third-party source copied or external repository modified'}


def save(out,result,storage_limit=None):
    def documents(value):
        docs={'acquisition.json':value['acquisition'],
              'serializers.json':{'format':'mhnet-serializer-capture-v1','records':value['serializers'],'pending':value['pending_serializers']},
              'trace.json':value['trace'],'plan.json':value['plan']}
        context={'format':'mhnet-context-v1','records':[{'corpus':str((out/'acquisition.json').resolve()),'record':i,'packet_sha256':r['sha256'],
                 'state':'unavailable','context':None,'reason':'game snapshots are not verified PRO transport membership/incarnation'} for i,r in enumerate(value['acquisition']['records'])]}
        contexts.validate_manifest(context);docs['contexts.json']=context
        encoded={name:dump(v).encode() for name,v in docs.items()}
        meta={k:v for k,v in value.items() if k not in ['acquisition','serializers','pending_serializers','trace','plan']}
        meta.update(format='mhnet-runtime-acquisition-v1',artifacts={name:{'path':str((out/name).resolve()),'sha256':digest(b)} for name,b in encoded.items()},stage4d12_physical_acceptance='PENDING')
        encoded['manifest.json']=dump(meta).encode();return encoded
    data=documents(result)
    reuse_plan=storage_limit is not None and (out/'plan.json').exists()
    if reuse_plan and (out/'plan.json').read_bytes()!=data['plan.json']:raise ValueError('existing plan differs from captured plan')
    if reuse_plan:data.pop('plan.json')
    existing=sum(p.stat().st_size for p in out.iterdir() if p.is_file())
    if storage_limit is not None and existing+sum(map(len,data.values()))>storage_limit:
        result=dict(result,acquisition=dict(result['acquisition'],records=[]),serializers=[],trace=[],tail_export_omitted='storage reserve; full history is in the JSONL journal')
        data=documents(result)
        if reuse_plan:data.pop('plan.json')
        if existing+sum(map(len,data.values()))>storage_limit:raise OSError('insufficient finalization reserve; JSONL evidence retained')
    for name,b in data.items():
        with (out/name).open('xb') as f:f.write(b)


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--recipe',choices=sorted(RECIPES),default='hall-entry-presence');ap.add_argument('--output',type=Path,required=True)
    ap.add_argument('--elf',type=Path,default=LOCAL/'psp/EBOOT.ELF');ap.add_argument('--game-version')
    ap.add_argument('--continuous',action='store_true',help='operator-controlled, no time/hit deadline; stop at disk limit or Ctrl+C')
    ap.add_argument('--storage-mib',type=int,default=256,help='total continuous output limit, 32..8192 MiB')
    ap.add_argument('--live',action='store_true');ap.add_argument('--overlay',help='MPA.3 module SHA256:0xFUNCTION; register-only probe')
    ap.add_argument('--port',type=int,help='explicit existing local debugger port; no launch')
    ap.add_argument('--allow-original-restoration',action='store_true',help='approve bounded original reads at the three verified PPSSPP replacement sites')
    ap.add_argument('--allow-owned-resume',action='store_true',help='approve brief pauses/resumes and cleanup resumption of recorder-owned stops')
    ap.add_argument('--hits',type=int,default=256);ap.add_argument('--samples',type=int,default=64)
    ap.add_argument('--read-bytes',type=int,default=4*1024*1024);ap.add_argument('--rolling',action='store_true')
    ap.add_argument('--stop-pc',type=lambda x:int(x,0),help='stop at an explicit recipe event; not inferred to be dissolution')
    ap.add_argument('--lane',type=int,default=0);ap.add_argument('--seconds',type=float,default=30)
    ap.add_argument('--packets',type=int,default=128);ap.add_argument('--bytes',type=int,default=65536)
    a=ap.parse_args();out=a.output.resolve()
    if not out.is_relative_to(LOCAL.resolve()) or out.exists():ap.error('output must be a NEW directory under multiplayer/local/')
    if not 0<=a.lane<=99 or not 0<a.seconds<=180 or not 1<=a.packets<=1024 or not 1<=a.bytes<=1048576:ap.error('budgets outside hard bounds')
    if not 1<=a.hits<=16384 or not 1<=a.samples<=2048 or not 4*1024*1024<=a.read_bytes<=64*1024*1024:ap.error('observation budgets outside hard bounds')
    if a.port is not None and not 1<=a.port<=65535:ap.error('invalid explicit port')
    if not 32<=a.storage_mib<=8192:ap.error('storage limit outside 32..8192 MiB')
    if a.continuous and not out.is_relative_to((LOCAL/'stage4d1').resolve()):ap.error('continuous evidence must be under multiplayer/local/stage4d1/')
    p=plan(a.recipe,a.elf,a.game_version,a.overlay);p['limits'].update(seconds=a.seconds,packets=a.packets,payload_bytes=a.bytes,hits=a.hits,samples=a.samples,read_bytes=a.read_bytes,rolling=a.rolling,stop_pc=a.stop_pc)
    if a.continuous:
        p['limits'].update(continuous=True,rolling=True,seconds=None)
        # PDP and rare state events suffice; omit high-frequency nested serializer breakpoints.
        p['targets']={n:t for n,t in p['targets'].items() if t['kind']=='event'}
        p['recording_scope']='continuous PDP + room events; no I/D/B entry/return stops'
    if a.stop_pc is not None and a.stop_pc not in [t['address'] for t in p['targets'].values() if t['kind']=='event']:ap.error('stop PC must be a declared recipe event')
    lane=Lane(a.lane,LOCAL/'mpa5/lanes');p['lane']={'number':lane.number,'port':lane.port,'home':str(lane.home),'game':str(lane.game)}
    p['allow_original_restoration']=a.allow_original_restoration
    port=a.port if a.port is not None else lane.port
    p['endpoint']={'host':'127.0.0.1','port':port,'explicit':a.port is not None}
    if not a.live:
        out.mkdir(parents=True);(out/'plan.json').write_text(dump(p));(out/'profile-audit.json').write_text(dump(audit()))
        (out/'recipes.json').write_text(dump(RECIPES));print('Offline plan only; no debugger connection. '+str(out/'plan.json'));return
    if not a.game_version:ap.error('--live requires an explicitly expected disc game version; do not guess from the module version')
    if not a.allow_owned_resume:ap.error('--live requires --allow-owned-resume; existing prepaused CPUs remain untouched')
    if a.port is None and lane.port not in lane.debuggers():ap.error('dedicated ModKit lane debugger not running; no automatic game launch')
    out.mkdir(parents=True)
    (out/'plan.json').write_text(dump(p)) if a.continuous else None
    sink=Journal(out,a.storage_mib*1024*1024) if a.continuous else None
    print(f'Validating executable; output: {out}. No recording readiness yet.',flush=True)
    drive_started=False
    async def capture():
        nonlocal drive_started
        async with AsyncClient.connect(port=port,timeout=3,request_timeout=2) as client:
            drive_started=True
            return await drive(client,p,a.elf,p['limits'],sink=sink)
    try:result=asyncio.run(capture())
    except KeyboardInterrupt:
        failed=Capture(p,p['limits']);failed.stop='operator Ctrl+C before recording';result=failed.output();result['cleanup_confirmed']=not drive_started
        print('STOPPED before recording; no recorder instrumentation was armed.' if not drive_started else 'Interrupted cleanup; inspect debugger before continuing.',flush=True)
    except Exception as error:
        print('STOPPED: '+str(error),flush=True)
        failed=Capture(p,p['limits']);failed.failure=f'{type(error).__name__}: {error}';result=failed.output()
    if sink:
        sink.close();result['journal']=sink.summary()
        # Preserve the incrementally written plan throughout finalization.
    save(out,result,storage_limit=sink.limit if sink else None);print('FINALIZED '+str(out/'manifest.json'),flush=True)
    if result.get('status')=='incomplete':print('CHECK STOP REASON AND CLEANUP in manifest before reusing debugger.',flush=True)


if __name__=='__main__':main()
