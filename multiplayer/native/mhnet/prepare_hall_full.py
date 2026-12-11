#!/usr/bin/env python3
"""Scoped static hall-admission presentation patch; no runtime memory writes or result remap."""
import hashlib, struct
TARGET='25b49af0a1d88a699763e9ae3d7edb7eb0378454feaadd698957d36039b88f4d'
BASE=0x100000000
CAVE=0x100003000
SITES=(0x1002324AC,0x100232F24)
def word(value): return struct.pack('<I',value)
def branch(pc,target,conditional=False):
    delta=target-pc
    if delta%4: raise ValueError('unaligned branch')
    bits=19 if conditional else 26
    if not -(1<<(bits-1)) <= delta//4 < (1<<(bits-1)):raise ValueError('branch out of range')
    imm=(delta//4)&((1<<bits)-1)
    return word(0x54000000|(imm<<5) if conditional else 0x14000000|imm)
def patch(data):
    if hashlib.sha256(data).hexdigest()!=TARGET:raise ValueError('unexpected executable; preserve exact target gate')
    b=bytearray(data);segments=[];sections=[];at=32
    for _ in range(struct.unpack_from('<I',b,16)[0]):
        cmd,size=struct.unpack_from('<II',b,at)
        if cmd==0x19:
            va,mem,off,filesize=struct.unpack_from('<QQQQ',b,at+24)
            prot=struct.unpack_from('<I',b,at+60)[0];segments.append((va,mem,off,filesize,prot))
            for i in range(struct.unpack_from('<I',b,at+64)[0]):
                addr,length=struct.unpack_from('<QQ',b,at+72+i*80+32);sections.append((addr,length))
        at+=size
    def offset(va,n):
        for addr,mem,off,length,prot in segments:
            if addr<=va and va+n<=addr+length and prot&4:return off+va-addr
        raise ValueError('patch is outside file-backed executable memory')
    caveoff=offset(CAVE,160)
    if caveoff<at or any(a<CAVE+160 and CAVE<a+n for a,n in sections):raise ValueError('cave overlaps load commands/sections')
    if any(b[caveoff:caveoff+160]):raise ValueError('cave is occupied')
    cmp=word(0x6B09011F);mov8052=word(0x52800000|(0x8052<<5)|9);mov8072=word(0x52800000|(0x8072<<5)|9)
    records=[]
    for i,site in enumerate(SITES):
        off=offset(site,8);stub=CAVE+32*i;ret=site+4
        if b[off-4:off]!=mov8052 or b[off:off+4]!=cmp or struct.unpack_from('<I',b,off+4)[0]&0xFF00001F!=0x54000001:raise ValueError('unexpected admission selector')
        # 8052 keeps its original flags. 8072 uses equality; all other values restore the
        # original comparison flags and w9 before returning to the untouched B.NE.
        code=cmp+branch(stub+4,stub+28,True)+mov8072+cmp+mov8052+branch(stub+20,stub+28,True)+cmp+branch(stub+28,ret)
        b[caveoff+32*i:caveoff+32*i+32]=code;b[off:off+4]=branch(site,stub)
        records.append({'site':hex(site),'stub':hex(stub),'original':cmp.hex(),'replacement':bytes(b[off:off+4]).hex(),'stub_bytes':code.hex()})
    # Arcade general-error presentation: use only w10 (the original selector scratch).
    # 8072 selects full text without changing the failure/room flags. Other results
    # execute the original mov w10,#4f and bit15 selection unchanged.
    site=0x10042B89C;stub=CAVE+64;off=offset(site,4)
    original=word(0x528009EA)
    if b[off:off+4]!=original:raise ValueError('unexpected Arcade selector')
    code=(word(0xB961050A)+word(0x5140214A)+word(0x7101C95F)+
          word(0x54000061)+word(0x5280098A)+branch(stub+20,0x10042B8B0)+
          original+branch(stub+28,site+4))
    b[caveoff+64:caveoff+96]=code;b[off:off+4]=branch(site,stub)
    records.append({'site':hex(site),'stub':hex(stub),'original':original.hex(),
                    'replacement':bytes(b[off:off+4]).hex(),'stub_bytes':code.hex()})
    # LobbyTask common-error selector. Preserve scratch registers and NZCV;
    # 8072 bypasses the bit15-clearing path and changes only the chosen text.
    site=0x10023108C;stub=CAVE+96;off=offset(site,4)
    original=word(0xB9585909)
    if b[off:off+4]!=original:raise ValueError('unexpected LobbyTask selector')
    code=(word(0xA9BF2FEA)+word(0xD53B420B)+word(0xB961050A)+
          word(0x5140214A)+word(0x7101C95F)+word(0x540000A1)+
          word(0xD51B420B)+word(0xA8C12FEA)+original+branch(stub+36,0x10023109C)+
          word(0xD51B420B)+word(0xA8C12FEA)+original+branch(stub+52,site+4))
    b[caveoff+96:caveoff+96+len(code)]=code;b[off:off+4]=branch(site,stub)
    records.append({'site':hex(site),'stub':hex(stub),'original':original.hex(),
                    'replacement':bytes(b[off:off+4]).hex(),'stub_bytes':code.hex()})
    result=bytes(b)
    return result,{'source_sha256':TARGET,'result_sha256':hashlib.sha256(result).hexdigest(),'cave':hex(CAVE),'sites':records,'scope':'8072 presentation only: retained EnterHall/Arcade selectors plus LobbyTask common-error localized25E; no result/admission/cleanup modification'}
