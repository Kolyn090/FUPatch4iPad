"""Bounded append-only disk evidence for the existing MPA.5 capture loop."""
import json
import hashlib
from pathlib import Path

class StorageFull(ValueError):
    pass

class Journal:
    # Reserve space for the existing bounded-tail export and cleanup manifest.
    RESERVE = 8 * 1024 * 1024
    def __init__(self, directory, limit):
        self.directory=Path(directory);self.limit=limit;self.written=0;self.sequence=0
        self.files={name:(self.directory/name).open('xb') for name in ['observations.jsonl','events.jsonl']}
        self.counts={};self.closed=False;self.hashes={name:hashlib.sha256() for name in self.files}
    def emit(self,kind,value):
        record={'format':'mhnet-runtime-journal-v1','sequence':self.sequence,'kind':kind,'value':value}
        raw=(json.dumps(record,sort_keys=True,separators=(',',':'))+'\n').encode()
        # Include existing plan/metadata, and keep the finalization reserve untouched.
        other=sum(p.stat().st_size for p in self.directory.iterdir() if p.is_file() and p.name not in self.files)
        if self.written+other+len(raw)>self.limit-self.RESERVE:raise StorageFull('storage limit reached; evidence retained')
        name='events.jsonl' if kind in ['event','lifecycle','pdp_diagnostic'] else 'observations.jsonl'
        f=self.files[name]
        if f.write(raw)!=len(raw):raise OSError('short evidence write')
        f.flush()
        self.hashes[name].update(raw)  # Incremental OS-visible output on every record.
        self.written+=len(raw);self.sequence+=1;self.counts[kind]=self.counts.get(kind,0)+1
    def close(self):
        if not self.closed:
            for f in self.files.values():f.close()
            self.closed=True
    def summary(self):
        return {'format':'mhnet-runtime-journal-v1','bytes':self.written,'storage_limit':self.limit,
                'records':self.sequence,'counts':dict(self.counts),'files':{name:{'sha256':h.hexdigest()} for name,h in self.hashes.items()},
                'scope':'complete flushed records until stop; a disk error may leave an incomplete final line',
                'durability':'flushed per record; not fsynced per hit; not a power-loss guarantee'}

class JournalList(list):
    """A bounded in-memory tail; every appended observation is already on disk."""
    def __init__(self,sink,kind,maximum):
        super().__init__();self.sink=sink;self.kind=kind;self.maximum=maximum;self.evicted=0
    def append(self,value):
        if len(self)>=self.maximum:self.pop(0);self.evicted+=1
        super().append(value)
        self.sink.emit(self.kind,value)
