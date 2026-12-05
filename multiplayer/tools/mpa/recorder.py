#!/usr/bin/env python3
"""Optional bounded ULUS10391 PDP recorder. No emulator launch; mockable core."""
import collections
import argparse, asyncio, contextlib, hashlib, json, struct, sys, time
from pathlib import Path
sys.dont_write_bytecode=True
from context import valid_mac
ROOT=Path(__file__).resolve().parents[3]
ELF_HASH='106f796cb72e5c092a70c0a505839b5a55205c9ccb1cdd54db231f76e2a5b12e'
PROFILE={'product':'ULUS10391','elf_sha256':ELF_HASH,'send_stub':0x0890e550,'recv_stub':0x0890e560,'send_return':0x088aaffc,'recv_return':0x088aaf54,'local_mac':0x09a289bc,'lobby_pointer':0x09a0b684,'abi':'PSP EABI: arguments a0-a3,t0-t2; no stack argument assumption'}

def verify_profile(elf):
    b=elf.read_bytes()
    if hashlib.sha256(b).hexdigest()!=ELF_HASH:raise ValueError('ULUS10391 ELF hash mismatch')
    def read(a,n):return b[0x25b4+a-0x08804000:0x25b4+a-0x08804000+n]
    for call,stub,delay in [(0x088aaff4,PROFILE['send_stub'],0x00005021),(0x088aaf4c,PROFILE['recv_stub'],0x240a0001)]:
        if struct.unpack('<II',read(call,8))!=(0x0c000000|((stub>>2)&0x03ffffff),delay):raise ValueError('PDP call/delay slot mismatch')
    if read(0x0889c518,12)!=struct.pack('<III',0x3c0209a3,0x03e00008,0x244289bc):raise ValueError('own-MAC getter mismatch')
    # Validate the NID->stub mapping directly from the ELF import tables.
    def at(a):return 0x25b4+a-0x08804000
    found={}
    for a in range(0x0890e7f4,0x0890ea9c,20):
        off=at(a);name,version,attrs,words,variables,count,nids,stubs=struct.unpack_from('<IHHBBHII',b,off)
        if words!=5:raise ValueError('unexpected import table')
        for i in range(count):found[struct.unpack_from('<I',b,at(nids)+4*i)[0]]=stubs+8*i
    if found.get(0xabed3790)!=PROFILE['send_stub'] or found.get(0xdfe53e03)!=PROFILE['recv_stub']:raise ValueError('PDP import NID mismatch')
    return dict(PROFILE,verification='exact ELF SHA-256, NIDs, JAL+delay slots and local-MAC getter verified')

class Recorder:
    def __init__(self,profile,max_packets=128,max_bytes=65536,max_seconds=30,rolling=False,continuous=False,capture_roster=True):
        if not 1<=max_packets<=1024 or not 1<=max_bytes<=1048576 or not 0<max_seconds<=180:raise ValueError('invalid acquisition budgets')
        self.profile=profile;self.max_packets=max_packets;self.max_bytes=max_bytes;self.max_seconds=max_seconds
        self.continuous=continuous;self.capture_roster=capture_roster
        self.rolling=rolling;self.observed=0;self.evicted=0
        self.records=[];self.events=collections.deque(maxlen=512) if rolling else [];self.pending={};self.total=0;self.start=time.monotonic()
    def active(self):return (self.rolling or (len(self.events)<512 and len(self.records)<self.max_packets and self.total<self.max_bytes)) and (self.continuous or time.monotonic()-self.start<self.max_seconds)
    async def hit(self,pc,regs,thread,read):
        if not self.active():return
        if pc in [PROFILE['send_stub'],PROFILE['recv_stub']]:
            sending=pc==PROFILE['send_stub'];ret=PROFILE['send_return'] if sending else PROFILE['recv_return']
            if regs['ra']!=ret:self.events.append({'reason':'unprofiled caller','thread':thread});return
            if len(self.pending)>=16 or thread in self.pending:self.events.append({'reason':'pending call collision/budget','thread':thread});self.pending.pop(thread,None);return
            local=(await read(PROFILE['local_mac'],6)).hex()
            if not valid_mac(local):self.events.append({'reason':'local identity unavailable'});return
            size=regs['t0'] if sending else int.from_bytes(await read(regs['t0'],4),'little')
            if not 0<size<=8192:self.events.append({'reason':'payload capacity outside bound'});return
            p={'sending':sending,'return':ret,'thread':thread,'local':local,'args':{k:regs[k] for k in ['a0','a1','a2','a3','t0','t1','t2']},'capacity':size}
            if sending:p.update(data=(await read(regs['a3'],size)).hex(),peer=(await read(regs['a1'],6)).hex(),port=regs['a2']&65535)
            self.pending[thread]=p;return
        p=self.pending.pop(thread,None)
        if not p or pc!=p['return']:self.events.append({'reason':'unmatched API completion','thread':thread});return
        if regs['v0']!=0:self.events.append({'reason':'API failure','result':regs['v0'],'thread':thread});return
        a=p['args']
        if not p['sending']:
            size=int.from_bytes(await read(a['t0'],4),'little')
            if not 0<size<=p['capacity']:self.events.append({'reason':'invalid receive size'});return
            p.update(data=(await read(a['a3'],size)).hex(),peer=(await read(a['a1'],6)).hex(),port=int.from_bytes(await read(a['a2'],2),'little'))
        data=bytes.fromhex(p['data'])
        if p['port']!=10000:return
        if not valid_mac(p['peer']) and not (p['sending'] and p['peer']=='ffffffffffff'):self.events.append({'reason':'invalid API peer'});return
        if self.rolling:
            while self.records and (len(self.records)>=self.max_packets or self.total+len(data)>self.max_bytes):
                self.total-=len(bytes.fromhex(self.records.pop(0)['payload_hex']));self.evicted+=1
        if self.total+len(data)>self.max_bytes:self.events.append({'reason':'byte budget'});return
        roster=[];status=None
        lobby=int.from_bytes(await read(PROFILE['lobby_pointer'],4),'little') if self.capture_roster else 0
        if lobby:
            count=(await read(lobby+0xee3,1))[0]
            if count>4:raise ValueError('unreadable/invalid game roster')
            roster=[(await read(lobby+0x57c+i*200,6)).hex() for i in range(count)]
            status=(await read(lobby+0x12d5,1))[0]
        self.total+=len(data);self.observed+=1
        self.records.append({'ordinal':self.observed-1,'direction':'send' if p['sending'] else 'receive','encoding':'psp','payload_hex':data.hex(),'sha256':hashlib.sha256(data).hexdigest(),'local_mac':p['local'],'peer_mac':p['peer'],'port':p['port'],'api_result':0,'thread':thread,'socket':a['a0'],'api_args':a,'game_roster':roster,'game_status':status,'context_state':'unavailable','session':{'recording_epoch':0,'scope':'one bounded debugger attachment; game roster is not transport membership'}})
    def output(self):return {'format':'mhnet-acquisition-v1','profile':self.profile,'records':self.records,'events':list(self.events),'observed_packets':self.observed,'evicted_packets':self.evicted,'pending_calls':len(self.pending),'bytes':self.total,'limitations':['PDP success is not peer delivery','game-owned roster is recorded, not promoted to transport authority','pair with PRO/control context for faithful semantic replay']}

async def live(args,profile):
    # Selective reuse of the MIT typed debugger package; no copied implementation or game launch.
    from ppsspp_debug import AsyncClient
    recorder=Recorder(profile,args.packets,args.bytes,args.seconds)
    async with AsyncClient.connect(port=args.port) as client:
        game=await client.game()
        if not game or game.id!='ULUS10391':raise ValueError('running game is not ULUS10391')
        # Compare runtime call/getter code too, because HLE import stub words are patched by PPSSPP.
        b=args.elf.read_bytes()
        async with client.paused():
            for address,size in [(0x088aaff4,8),(0x088aaf4c,8),(0x0889c518,12)]:
                if await client.read(address,size)!=b[0x25b4+address-0x08804000:0x25b4+address-0x08804000+size]:raise ValueError('runtime code/profile mismatch')
        queue=asyncio.Queue(maxsize=64);tasks=[]
        async def forward(stream):
            async for event in stream:await queue.put(event)
        try:
            async with contextlib.AsyncExitStack() as stack:
                for address in [profile[k] for k in ['send_stub','recv_stub','send_return','recv_return']]:
                    stream=await stack.enter_async_context(client.breakpoint(address,stop=True));tasks.append(asyncio.create_task(forward(stream)))
                while recorder.active():
                    try:event=await asyncio.wait_for(queue.get(),max(0.001,args.seconds-(time.monotonic()-recorder.start)))
                    except asyncio.TimeoutError:break
                    try:
                        threads=[t.id for t in await client.threads() if t.current]
                        if len(threads)!=1:raise ValueError('ambiguous current thread')
                        regs=await client.registers(threads[0])
                        await asyncio.wait_for(recorder.hit(event.pc,regs,threads[0],client.read),max(0.001,args.seconds-(time.monotonic()-recorder.start)))
                    except Exception as error:
                        recorder.events.append({'reason':'acquisition incomplete','error':str(error)});break
                    finally:await client.resume()
        finally:
            for t in tasks:t.cancel()
            await asyncio.gather(*tasks,return_exceptions=True)
    return recorder.output()

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--elf',type=Path,default=ROOT/'multiplayer/local/psp/EBOOT.ELF');p.add_argument('--output',type=Path,required=True);p.add_argument('--port',type=int,default=12345);p.add_argument('--packets',type=int,default=128);p.add_argument('--bytes',type=int,default=65536);p.add_argument('--seconds',type=float,default=30);p.add_argument('--live',action='store_true');a=p.parse_args()
    out=a.output.resolve();local=ROOT/'multiplayer/local'
    if not out.is_relative_to(local.resolve()) or out.exists():raise ValueError('output must be a NEW file under multiplayer/local/')
    profile=verify_profile(a.elf)
    if not a.live:raise ValueError('recording requires explicit --live; profile validated, no connection made')
    result=asyncio.run(live(a,profile));out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('x') as f:json.dump(result,f,sort_keys=True,indent=2)
if __name__=='__main__':main()
