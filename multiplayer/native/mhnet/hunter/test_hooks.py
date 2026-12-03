#!/usr/bin/env python3
"""Offline A64 instruction model for the generated trampolines (not a game emulator).
Checks exact machine code with null and adversarial callbacks, including the red zone.
No dependency on the hook generator's assembler/branch encoding helpers.
"""
import copy,json,pathlib,struct,sys
MASK=(1<<64)-1

def signed(v,n):return v-(1<<n) if v>>(n-1) else v
class CPU:
 def __init__(self):
  self.x=[0x111100000000+i*0x101 for i in range(31)];self.sp=0x80000000
  self.x[29]=self.sp+0x60;self.x[21]=0x50000000;self.x[25]=0x51000000;self.x[10]=0x52000000
  self.q=[i*0x123456789abcdef0123456789+0xdeadbeef for i in range(32)]
  self.sys={0xd53b4200:0xa0000000,0xd53b4400:0x400000,0xd53b4420:0x80}
  self.mem={};self.calls=0;self.loads=0
  for i in range(-128,256):self.mem[self.sp+i]=(i*37)&255
 def reg(self,n,sp=False):return self.x[n] if n<31 else self.sp if sp else 0
 def setreg(self,n,v,sp=False):
  if n<31:self.x[n]=v&MASK
  elif sp:self.sp=v&MASK
 def read(self,a,n):return sum(self.mem.get(a+i,0)<<(8*i) for i in range(n))
 def write(self,a,n,v):
  for i in range(n):self.mem[a+i]=(v>>(8*i))&255
 def step(self,w,pc,event):
  rt=w&31;rn=(w>>5)&31;op=w&0xffc00000
  # A64 pair loads/stores; offset/pre-index/post-index, X and Q.
  pairs={0xa9000000:(False,8,0),0xa9800000:(False,8,1),0xa8800000:(False,8,2),
         0xa9400000:(True,8,0),0xa9c00000:(True,8,1),0xa8c00000:(True,8,2),
         0xad000000:(False,16,0),0xad800000:(False,16,1),0xac800000:(False,16,2),
         0xad400000:(True,16,0),0xadc00000:(True,16,1),0xacc00000:(True,16,2)}
  if op in pairs:
   load,size,mode=pairs[op];delta=signed((w>>15)&127,7)*size;base=self.reg(rn,True);addr=base+(0 if mode==2 else delta);rt2=(w>>10)&31
   for reg,at in [(rt,addr),(rt2,addr+size)]:
    if load:
     value=self.read(at,size)
     if size==16:self.q[reg]=value
     else:self.setreg(reg,value)
    else:self.write(at,size,self.q[reg] if size==16 else self.reg(reg))
   if mode:self.setreg(rn,base+delta,True)
  elif op in (0xf9000000,0xf9400000,0x79000000,0x39400000):
   size=8 if op in (0xf9000000,0xf9400000) else 2 if op==0x79000000 else 1
   a=self.reg(rn,True)+((w>>10)&4095)*size
   if op in (0xf9400000,0x39400000):self.setreg(rt,self.read(a,size))
   else:self.write(a,size,self.reg(rt))
  elif w&0xfffffc00==0xc8dffc00:
   self.setreg(rt,self.read(self.reg(rn),8));self.loads+=1
  elif w&0x9f000000==0x90000000:
   imm=((w>>29)&3)|(((w>>5)&0x7ffff)<<2);self.setreg(rt,(pc&~4095)+(signed(imm,21)<<12))
  elif w&0xff000000 in (0x91000000,0xd1000000):
   imm=((w>>10)&4095)<<(12 if (w>>22)&1 else 0)
   self.setreg(rt,self.reg(rn,True)+(-imm if w&0x40000000 else imm),True)
  elif w&0x7f800000==0x52800000:self.setreg(rt,((w>>5)&65535)<<(((w>>21)&3)*16))
  elif w&0xffe0ffe0==0xaa0003e0:self.setreg(rt,self.reg((w>>16)&31))
  elif w&0xffffffe0 in self.sys:self.setreg(rt,self.sys[w&0xffffffe0])
  elif (w&0xffffffe0)+0x200000 in self.sys:self.sys[(w&0xffffffe0)+0x200000]=self.reg(rt)
  elif w&0xfc000000==0x14000000:return pc+signed(w&0x3ffffff,26)*4
  elif w&0xff000000==0xb4000000:
   if not self.reg(rt):return pc+signed((w>>5)&0x7ffff,19)*4
  elif w&0xfffffc1f==0xd63f0000:
   assert self.reg(rn)==0x12345678,'wrong callback cell/ADRP'
   assert self.x[0]==event and self.x[1]==self.sp,'wrong callback ABI'
   assert self.sp%16==0
   # Check every saved register/vector/system value against pre-hook state.
   original=self.original
   for i in range(31):assert self.read(self.sp+i*8,8)==original.x[i]
   assert self.read(self.sp+248,8)==original.sp
   for i in range(32):assert self.read(self.sp+256+i*16,16)==original.q[i]
   for off,key in [(768,0xd53b4200),(776,0xd53b4400),(784,0xd53b4420)]:assert self.read(self.sp+off,8)==original.sys[key]
   self.x=[MASK-i for i in range(31)];self.q=[(1<<128)-1-i for i in range(32)]
   self.sys={k:0 for k in self.sys};self.calls+=1
  else:raise AssertionError(f'unmodeled instruction {w:08x} at {pc:x}')
  return pc+4

def main(directory):
 m=json.loads((directory/'hook-manifest.json').read_text());blob=(directory/'hooked-executable').read_bytes();base=0x100000000;checks=0
 for r in m['sites']:
  for scenario in ['disabled','enabled','revoke_between_loads','revoke_before_invocation']:
   enabled=scenario!='disabled'
   c=CPU();c.write(m['cell'],8,0x12345678 if enabled else 0);c.original=copy.deepcopy(c)
   revoked=False
   expected=copy.deepcopy(c);expected.step(int.from_bytes(bytes.fromhex(r['original']),'little'),r['site'],r['event'])
   pc=r['site'];steps=0
   while pc!=r['site']+4:
    assert pc==r['site'] or r['trampoline']<=pc<r['trampoline']+r['size']
    w=struct.unpack_from('<I',blob,pc-base)[0]
    if not revoked and ((scenario=='revoke_between_loads' and c.loads==1) or
                        (scenario=='revoke_before_invocation' and w&0xfffffc1f==0xd63f0000)):
     c.write(m['cell'],8,0);revoked=True
    pc=c.step(w,pc,r['event']);steps+=1;assert steps<256
   assert c.x==expected.x and c.sp==expected.sp and c.q==expected.q and c.sys==expected.sys
   assert c.calls==int(scenario in ['enabled','revoke_before_invocation'])
   assert c.loads==(1 if scenario=='disabled' else 2)
   if scenario.startswith('revoke_'):assert revoked and c.read(m['cell'],8)==0
   # All original live stack bytes, including the Apple 128-byte red zone, survive;
   # only the ORIGINAL displaced instruction may change them.
   for a in range(c.original.sp-128,c.original.sp+256):assert c.mem.get(a,0)==expected.mem.get(a,0)
   for a in [0x50000240,0x5100012c]:assert c.read(a,8)==expected.read(a,8)
   checks+=1
 print(f'hunter A64 hooks: {checks} disabled/enabled/revoked machine-state cases passed')
if __name__=='__main__':main(pathlib.Path(sys.argv[1]))
