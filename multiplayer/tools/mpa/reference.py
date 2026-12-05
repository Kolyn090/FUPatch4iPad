"""Explicit executable-reference fixtures; never discovered as captured traffic."""
import hashlib
import json
from pathlib import Path


def load(path):
    path=Path(path).resolve(); obj=json.loads(path.read_text())
    if obj.get('format')!='mhnet-executable-reference-v1':raise ValueError('invalid reference format')
    if obj.get('origin')!='controlled_guest_execution':raise ValueError('invalid reference origin')
    for p in obj['provenance']:
        if hashlib.sha256(Path(p['path']).read_bytes()).hexdigest()!=p['sha256']:
            raise ValueError('reference provenance mismatch: '+p['path'])
    packets=[]
    for i,r in enumerate(obj['records']):
        wire=bytes.fromhex(r['output_hex'])
        if hashlib.sha256(wire).hexdigest()!=r['output_sha256']:raise ValueError('reference output hash mismatch')
        evidence=path.parent/r['execution_evidence']; raw=evidence.read_bytes()
        if hashlib.sha256(raw).hexdigest()!=r['execution_sha256']:raise ValueError('execution evidence hash mismatch')
        executed=json.loads(raw)
        if executed['output_hex']!=r['output_hex'] or executed['input_hex']!=r['input_hex']:raise ValueError('reference execution mismatch')
        env=r.get('replay_envelope')
        if env is None:continue  # A primitive is not a datagram.
        data=bytes.fromhex(env['hex']); at=env['primitive_offset']
        if data[at:at+len(wire)]!=wire:raise ValueError('reference envelope mismatch')
        context=env['context']
        if context.get('provenance')!='controlled synthetic fixture registry':raise ValueError('reference context must be synthetic')
        packets.append({'data':data,'expected':None,'direction':'psp_to_native','context':context,
            'context_recovery':{'state':'executable_reference_fixture'},
            'evidence':{'path':str(path),'reference_index':i,'reference_case':r['name'],'execution':str(evidence)},
            'reference_origin':'controlled_guest_execution'})
    return packets,obj
