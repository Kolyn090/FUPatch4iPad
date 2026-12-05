"""Fail-closed original-instruction validation; no code mutation or expected-byte substitution."""
import hashlib
import struct

class OriginalEvidenceRequired(ValueError):
    pass

async def verify(expected, base, read, disasm, original_read=None):
    if len(expected)%4 or base%4:raise ValueError('unaligned executable extent')
    raw=bytearray()
    for offset in range(0,len(expected),4096):
        b=await read(base+offset,min(4096,len(expected)-offset))
        if len(b)!=min(4096,len(expected)-offset):raise ValueError('short executable read')
        raw.extend(b)
    normalized=bytearray(raw);changed=[];replacements=[]
    for offset in range(0,len(raw),4):
        want=expected[offset:offset+4];got=raw[offset:offset+4]
        if got==want:continue
        word=int.from_bytes(got,'little')
        # A marker is only a reason to request independent original evidence, never acceptance.
        if word>>24 not in (0x68,0x6a):raise ValueError(f'unexplained code difference at {base+offset:#x}')
        changed.append(offset)
    # Bounded groups reduce round trips; macro entries carry their own original word arrays.
    groups=[]
    for offset in changed:
        if groups and offset-groups[-1][1]<=256 and offset-groups[-1][0]<1024:groups[-1][1]=offset
        else:groups.append([offset,offset])
    evidence={}
    for lo,hi in groups:
        reply=await disasm(base+lo,(hi-lo)//4+1)
        for row in reply['lines']:
            addr=row.get('address');width=row.get('addressSize');enc=row.get('encoding')
            if row.get('type') not in ('opcode','macro') or not isinstance(addr,int):continue
            if row['type']=='macro':
                words=row.get('macroEncoding')
                if not isinstance(words,list) or width!=len(words)*4:raise ValueError('invalid macro instruction evidence')
            else:words=[enc]
            for i,w in enumerate(words):
                if type(w) is not int or not 0<=w<=0xffffffff:raise ValueError('invalid original encoding')
                evidence[addr+i*4]=w
    for offset in changed:
        addr=base+offset;word=evidence.get(addr)
        if word is None:raise ValueError(f'missing original instruction at {addr:#x}')
        if word>>24==0x6a:
            if original_read is None:raise OriginalEvidenceRequired(f'original replacement encoding required at {addr:#x}; disassembly text is insufficient')
            b=await original_read(addr,4)
            if len(b)!=4:raise ValueError('short original replacement read')
            word=int.from_bytes(b,'little');replacements.append(addr)
        if word.to_bytes(4,'little')!=expected[offset:offset+4]:raise ValueError(f'original instruction mismatch at {addr:#x}')
        # Use only independently returned words, never expected bytes.
        normalized[offset:offset+4]=word.to_bytes(4,'little')
    actual=hashlib.sha256(normalized).hexdigest();want=hashlib.sha256(expected).hexdigest()
    if actual!=want:raise ValueError('original executable hash mismatch')
    return {'raw_sha256':hashlib.sha256(raw).hexdigest(),'text_sha256':actual,
            'substitution_words':len(changed),'replacement_originals_verified':replacements,
            'scope':'non-atomic original instruction evidence; exact pinned ELF extent and hash'}
