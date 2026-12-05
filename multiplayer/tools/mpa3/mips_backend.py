"""ModKit-only MIPS indexing adapter; no independent instruction analysis."""
HEX = lambda n: f'0x{n:x}'
def mips_index(path, resident, seeds):
    from mhfu.eboot import Eboot
    from mhfu.overlay import Overlay
    from mhfu.memory import Space
    from mhfu.mips import Code, Gpr
    from rabbitizer import InstrId
    raw=path.read_bytes()
    image=Eboot(raw) if raw.startswith(b'\x7fELF') else Overlay(raw,path.name)
    mem=image if raw.startswith(b'\x7fELF') else Space([resident,image])
    code=Code(mem,image.text)
    funcs=[{'start':HEX(f.start),'end':HEX(f.stop)} for f in code.functions]
    direct=[]
    for ins in code:
        if ins.uniqueId not in (InstrId.cpu_jal,InstrId.cpu_j):continue
        target=ins.getInstrIndexAsVram()
        fn=code.function(ins.vram)
        if ins.uniqueId==InstrId.cpu_j and target in fn:continue
        direct.append({'site':HEX(ins.vram),'target':HEX(target),'function':HEX(fn.start),'link':ins.uniqueId==InstrId.cpu_jal})
    # Analyze constants/switches in all seed-referencing functions and their local callers,
    # rather than tracking unrelated monster/resource code across every overlay.
    selected={int(c['function'],16) for c in direct if int(c['target'],16) in seeds}
    selected.update(f.start for f in code.functions if f.start in seeds)
    selected.update(int(c['function'],16) for c in direct if int(c['target'],16) in selected)
    detailed=[]
    for entry in sorted(selected):
        f=code.function(entry); local=Code(mem,f)
        record={'entry':HEX(entry),'end':HEX(f.stop),'calls':[],'switches':[],'pairs':[]}
        try:
            for call in local.calls:
                target=call.target
                c={'site':HEX(call.site),'target':HEX(target) if target is not None else None,'slot':call.slot,'link':call.link}
                if target in seeds:
                    c['constant_arguments']=[local.constant(call.site,r) for r in (Gpr.a0,Gpr.a1,Gpr.a2,Gpr.a3)]
                record['calls'].append(c)
            for sw in local.switches.values():
                record['switches'].append({'site':HEX(sw.jump_address),'table':HEX(sw.table),'first':sw.first,
                    'targets':[HEX(n) for n in sw.targets], 'labels_are':'table slots, including default/hole aliases; not proven subtypes'})
            record['pairs']=[{'high':HEX(p.lui_address),'low':HEX(p.low_address),'value':HEX(p.value)} for p in local.pairs]
        except (LookupError,ValueError,IndexError,RecursionError) as error:
            record['error']=type(error).__name__+': '+str(error)
        detailed.append(record)
    return {'path':str(path),'text':[HEX(image.text.start),HEX(image.text.stop)],
            'functions':funcs,'direct_calls':direct,'seed_neighborhood':detailed,
            'scope':'ModKit heuristic function discovery over all code; constants/indirect calls/switches in seed neighborhood + one caller hop'}
