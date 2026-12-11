"""Passive error-flow hooks, reusing prepare_hooks assembler/branch/state layout helpers."""
import hashlib,json,struct,pathlib,subprocess
from .prepare_hooks import text_section,branch,adrp,fnv,commands
BASE=0x100000000;CAVE=BASE+0x30A0;CELL=0x10074C998
TARGET='6da2e7259b692ccfed0af7a83b5ffe8b5384d03dcb10b033fee8a345b575ff54'
WRITES=[0x10022a2f0,0x10022a4b4,0x10022a5f0,0x10022b934,0x10022b984,0x10022ba78,0x10022bb98,0x10022bd88,0x10022bfe0,0x10022c310,0x10022c360,0x10022c49c,0x10022c530,0x10022c7dc,0x10022c98c,0x10022cb18,0x10022cde0,0x10022cee8]
EXTRA_R7=[(101,0x100440050),(102,0x1003667dc),(110,0x10021f8a4),(111,0x10021f8e4),(112,0x1001fcc50),(113,0x1001fcc90),(114,0x100435230),(115,0x100435270)]
def patch(original,out,header,*,lifetime=False):
 if hashlib.sha256(original).hexdigest()!=TARGET:raise ValueError('unexpected executable')
 out.mkdir(parents=True,exist_ok=True)
 # Reuse only verified header padding and a separate cell in the existing bss/common gap.
 end=32+struct.unpack_from('<I',original,20)[0];assert end<CAVE-BASE
 for cmd,o,_ in commands(original):
  if cmd==25:
   for i in range(struct.unpack_from('<I',original,o+64)[0]):
    a=o+72+i*80;va,n=struct.unpack_from('<QQ',original,a+32)
    assert not (va<CAVE+0xE00 and CAVE<va+n)
    assert not (va<CELL+8 and CELL<va+n)
 assert not any(original[CAVE-BASE:0x3EA0])
 lines=['.text','.p2align 2','sub sp,sp,#960']
 for i in range(0,30,2):lines.append(f'stp x{i},x{i+1},[sp,#{i*8}]')
 lines+=['str x30,[sp,#240]','add x9,sp,#992','str x9,[sp,#248]']
 for i in range(0,32,2):lines.append(f'stp q{i},q{i+1},[sp,#{256+i*16}]')
 for reg,off in [('nzcv',768),('fpcr',776),('fpsr',784)]:lines +=[f'mrs x9,{reg}',f'str x9,[sp,#{off}]']
 lines+=['mov w0,w16','mov x1,sp']
 pc=CAVE+4*len(lines[2:]);lines +=[f'.long {adrp(16,pc,CELL)}',f'add x16,x16,#{CELL&4095}','ldar x16,[x16]','cbz x16,1f','blr x16','1:']
 for reg,off in [('fpcr',776),('fpsr',784),('nzcv',768)]:lines +=[f'ldr x9,[sp,#{off}]',f'msr {reg},x9']
 for i in range(0,32,2):lines.append(f'ldp q{i},q{i+1},[sp,#{256+i*16}]')
 for i in range(0,30,2):lines.append(f'ldp x{i},x{i+1},[sp,#{i*8}]')
 lines+=['ldr x30,[sp,#240]','add sp,sp,#960','ret']
 asm=out/'error-common.s';obj=out/'error-common.o';asm.write_text('\n'.join(lines)+'\n')
 subprocess.run(['xcrun','-sdk','iphoneos','clang','-target','arm64-apple-ios12.0','-c',str(asm),'-o',str(obj)],check=True)
 code=bytearray(text_section(obj.read_bytes()));records=[];b=bytearray(original)
 for event,site in list(enumerate(WRITES,1))+([(103,0x1004400B8),(120,0x10022A8AC)]+EXTRA_R7 if lifetime else EXTRA_R7):
  while len(code)%16:code.append(0)
  stub=CAVE+len(code);ins=struct.unpack_from('<I',original,site-BASE)[0]
  # Only known STR, prologue, or RET instructions; no PC-relative displacement.
  if event<100:assert ins&0xFFC00000==0xB9000000 and ((ins>>10)&4095)*4==0x2104
  else:assert ins in [0x6DB923E9,0xA9BA6FFC,0xA9BE4FF4,0xD65F03C0,0x39003A63,0xAA1303E1]
  words=[0xA9BE47F0,0xA9017FFE,0x52800010|(event<<5),0x94000000|((branch(stub+12,CAVE))&0x3ffffff),0xA9417FFE,0xA8C247F0,ins,branch(stub+28,site+4)]
  code.extend(struct.pack('<8I',*words));replacement=branch(site,stub);struct.pack_into('<I',b,site-BASE,replacement)
  records.append({'event':event,'site':site,'original':ins,'replacement':replacement,'stub':stub})
 assert len(code)<=0xE00
 b[CAVE-BASE:CAVE-BASE+len(code)]=code
 result=bytes(b)
 header.write_text('#pragma once\nnamespace mhnet_hunter {\ninline constexpr unsigned kErrorCodeSize=%d;\ninline constexpr unsigned long long kErrorCodeHash=0x%xULL;\ninline constexpr Site kErrorSites[]={\n%s\n};\n}\n'%(len(code),fnv(code),'\n'.join('{%d,0x%xULL,0x%x},'%(r['event'],r['site'],r['replacement']) for r in records)))
 report={'source_sha256':TARGET,'result_sha256':hashlib.sha256(result).hexdigest(),'cave':CAVE,'cell':CELL,'size':len(code),'sites':records}
 (out/'error-observer.json').write_text(json.dumps(report,indent=2)+'\n');return result,report
