#!/usr/bin/env python3
"""Exact-target static observation hooks. No runtime executable-memory writes.
Only accepts the accepted state-exchange executable; preserves its sections/load commands.
The RX cave is verified zero header padding, the callback cell is verified __DATA alignment
padding between __bss and __common. No game-owned storage is repurposed.
"""
import argparse, hashlib, json, pathlib, struct, subprocess
BASE=0x100000000
CAVE=BASE+0x1800
CELL=0x10074C990
TARGET_SHA='a42486b238836f14de2d449268b2c75cee66ef93a916c3d83a768288d9b5d9d9'
# id, address, exact displaced instruction (no PC-relative instruction may be displaced).
SITES=[(1,0x100220640,'stp x22, x21, [sp, #-48]!'),
       (2,0x1002207C8,'ldp x29, x30, [sp, #32]'),
       (3,0x1002A9480,'ldp x29, x30, [sp, #64]'),
       (4,0x1002A96F0,'sub sp, x29, #32'),
       (5,0x1002A9110,'mov x21, x0'),
       (6,0x1002A91DC,'ldrb w10, [x10, #8]'),
       (7,0x1002A91F4,'str x8, [x21, #576]'),
       (8,0x1002A923C,'mov x0, x21'),
       (9,0x100228ED8,'strh wzr, [x25, #300]'),
       (10,0x100457120,'stp x20, x19, [sp, #-32]!'),
       (11,0x10022B320,'strh wzr, [x19, #300]'),
       (12,0x100457164,'stp x29, x30, [sp, #-16]!'),
       (13,0x10022B168,'mov w8, #5239'),
       (14,0x10022D7F0,'stp x28, x27, [sp, #-96]!'),
       (15,0x10038598C,'mov x8, #0')]

def commands(b):
 n=struct.unpack_from('<I',b,16)[0];o=32
 for _ in range(n):
  c,s=struct.unpack_from('<II',b,o);yield c,o,s;o+=s

def text_section(b):
 for c,o,_ in commands(b):
  if c==0x19:
   for i in range(struct.unpack_from('<I',b,o+64)[0]):
    a=o+72+80*i
    if b[a:a+16].rstrip(b'\0')==b'__text':
     sz,off=struct.unpack_from('<QI',b,a+40)
     assert struct.unpack_from('<I',b,a+60)[0]==0,'unexpected assembly relocations'
     return b[off:off+sz]
 raise ValueError('missing text')

def branch(a,b):
 d=b-a
 assert d%4==0 and -(1<<27)<=d<(1<<27)
 return 0x14000000|((d//4)&0x3ffffff)

def adrp(reg,pc,target):
 d=((target&~4095)-(pc&~4095))//4096
 assert -(1<<20)<=d<(1<<20)
 return 0x90000000|((d&3)<<29)|(((d>>2)&0x7ffff)<<5)|reg

def fnv(b):
 h=14695981039346656037
 for v in b:h=((h^v)*1099511628211)&0xffffffffffffffff
 return h

def build(original,out):
 if hashlib.sha256(original).hexdigest()!=TARGET_SHA:raise ValueError('wrong target executable SHA-256')
 # The cave is outside every section and load command; the cell is outside every data section.
 end=32+struct.unpack_from('<I',original,20)[0]
 assert end<CAVE-BASE and not any(original[CAVE-BASE:0x7000])
 sections=[]
 for c,o,_ in commands(original):
  if c==0x19:
   for i in range(struct.unpack_from('<I',original,o+64)[0]):
    a=o+72+i*80;name=original[a:a+16].rstrip(b'\0');va,sz=struct.unpack_from('<QQ',original,a+32)
    sections.append((name,va,sz));assert not (va<=CELL<va+sz)
 assert (b'__bss',0x100734B20,0x17E68) in sections
 assert (b'__common',0x10074C9C0,0x5B33AF8) in sections
 assert 0x10074C988<=CELL and CELL+8<=0x10074C9C0
 out.mkdir(parents=True,exist_ok=True)
 # Each fixed-size stub is assembled independently so branches have exact known PCs.
 code=bytearray(b'MHNHUNT1'+struct.pack('<QQ',CELL,len(SITES))+bytes(40))
 records=[]
 for event,site,insn in SITES:
  while len(code)%16:code.append(0)
  start=CAVE+len(code)
  lines=['.text','.p2align 2','stp x16, x17, [sp, #-144]!']
  lines+= [f'.long {adrp(16,start+4,CELL)}',f'add x16, x16, #{CELL&4095}','ldar x16, [x16]','cbz x16, 1f',
           'ldp x16, x17, [sp], #144','sub sp, sp, #960']
  for i in range(0,30,2):lines.append(f'stp x{i}, x{i+1}, [sp, #{i*8}]')
  lines+=['str x30, [sp, #240]','add x9, sp, #960','str x9, [sp, #248]']
  for i in range(0,32,2):lines.append(f'stp q{i}, q{i+1}, [sp, #{256+i*16}]')
  for reg,off in [('nzcv',768),('fpcr',776),('fpsr',784)]:lines += [f'mrs x9, {reg}',f'str x9, [sp, #{off}]']
  # No relocations: generate the absolute ADRP at this exact instruction index.
  lines += [f'mov w0, #{event}','mov x1, sp']
  pc=start+4*len(lines[2:])
  lines += [f'.long {adrp(16,pc,CELL)}',f'add x16, x16, #{CELL&4095}','ldar x16, [x16]','cbz x16, 3f','blr x16','3:']
  # Revocation may occur after the fast-path load. A null reload skips only the callback;
  # all saved machine state and the displaced instruction still follow the normal path.
  for reg,off in [('fpcr',776),('fpsr',784),('nzcv',768)]:lines += [f'ldr x9, [sp, #{off}]',f'msr {reg}, x9']
  for i in range(0,32,2):lines.append(f'ldp q{i}, q{i+1}, [sp, #{256+i*16}]')
  for i in range(0,30,2):lines.append(f'ldp x{i}, x{i+1}, [sp, #{i*8}]')
  lines+=['ldr x30, [sp, #240]','add sp, sp, #960','b 2f','1:','ldp x16, x17, [sp], #144','2:',insn]
  # Assemble first with a sentinel return branch; replace that last word by the checked B.
  lines+=['.long 0']
  asm=out/f'hook-{event}.s';obj=out/f'hook-{event}.o';asm.write_text('\n'.join(lines)+'\n')
  subprocess.run(['xcrun','-sdk','iphoneos','clang','-target','arm64-apple-ios12.0','-c',str(asm),'-o',str(obj)],check=True)
  blob=bytearray(text_section(obj.read_bytes()))
  assert blob[-8:-4]==original[site-BASE:site-BASE+4],f'instruction mismatch at {site:x}: {insn}'
  struct.pack_into('<I',blob,len(blob)-4,branch(start+len(blob)-4,site+4))
  replacement=struct.pack('<I',branch(site,start))
  records.append(dict(event=event,site=site,trampoline=start,size=len(blob),original=blob[-8:-4].hex(),replacement=replacement.hex(),instruction=insn))
  code+=blob
 assert CAVE-BASE+len(code)<0x7000
 b=bytearray(original);b[CAVE-BASE:CAVE-BASE+len(code)]=code
 for r in records:b[r['site']-BASE:r['site']-BASE+4]=bytes.fromhex(r['replacement'])
 (out/'hook-code.bin').write_bytes(code);(out/'hooked-executable').write_bytes(b)
 m=dict(target_sha256=TARGET_SHA,patched_sha256=hashlib.sha256(b).hexdigest(),cave=CAVE,size=len(code),cell=CELL,fnv=fnv(code),sites=records)
 (out/'hook-manifest.json').write_text(json.dumps(m,indent=2)+'\n')
 return m

def header(m):
 return '''// Generated by hunter/prepare_hooks.py; exact-target read-only validation metadata.
#pragma once
#include <cstdint>
namespace mhnet_hunter {
inline constexpr std::uintptr_t kCave = 0x%xULL, kCell = 0x%xULL;
inline constexpr unsigned kCodeSize = %d;
inline constexpr std::uint64_t kCodeHash = 0x%xULL;
struct Site { unsigned event; std::uintptr_t address; std::uint32_t instruction; };
inline constexpr Site kSites[] = {
%s
};
}
'''%(m['cave'],m['cell'],m['size'],m['fnv'],'\n'.join('    {%d, 0x%xULL, 0x%x},'%(r['event'],r['site'],int.from_bytes(bytes.fromhex(r['replacement']),'little')) for r in m['sites']))

if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('executable',type=pathlib.Path);p.add_argument('output',type=pathlib.Path);p.add_argument('--header',type=pathlib.Path);a=p.parse_args()
 m=build(a.executable.read_bytes(),a.output)
 if a.header:a.header.write_text(header(m))
 print(json.dumps({'hooks':len(m['sites']),'cave_size':m['size'],'patched_sha256':m['patched_sha256']}))
