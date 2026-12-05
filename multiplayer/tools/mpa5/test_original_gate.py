import asyncio,unittest
import original_gate as g

class GateTests(unittest.TestCase):
 def run_gate(self,raw,word=0x27bdfff0,original=None,macro=False):
  expected=(0x27bdfff0).to_bytes(4,'little')
  async def read(a,n):return raw
  async def disasm(a,n):return {'lines':[{'type':'macro' if macro else 'opcode','address':a,'addressSize':4,'encoding':word,'macroEncoding':[word] if macro else None}]}
  return asyncio.run(g.verify(expected,0x08804000,read,disasm,original))
 def test_exact(self):self.assertEqual(self.run_gate(bytes.fromhex('f0ffbd27'))['substitution_words'],0)
 def test_changing_jit_marker_is_not_identity(self):
  a=self.run_gate(bytes.fromhex('01000068'));b=self.run_gate(bytes.fromhex('feffff68'))
  self.assertEqual(a['text_sha256'],b['text_sha256']);self.assertNotEqual(a['raw_sha256'],b['raw_sha256'])
 def test_macro(self):self.assertEqual(self.run_gate(bytes.fromhex('01000068'),macro=True)['substitution_words'],1)
 def test_replacement_requires_independent_evidence(self):
  with self.assertRaises(g.OriginalEvidenceRequired):self.run_gate(bytes.fromhex('01000068'),word=0x6a000008)
 def test_verified_replacement(self):
  async def read(a,n):return bytes.fromhex('f0ffbd27')
  self.assertEqual(self.run_gate(bytes.fromhex('01000068'),word=0x6a000008,original=read)['replacement_originals_verified'],[0x08804000])
 def test_patch_and_stale_original_rejected(self):
  for raw,word in [(bytes.fromhex('00000000'),0x27bdfff0),(bytes.fromhex('01000068'),0x27bdffe0)]:
   with self.assertRaises(ValueError):self.run_gate(raw,word)
 def test_wrong_replacement_rejected(self):
  async def read(a,n):return bytes(4)
  with self.assertRaises(ValueError):self.run_gate(bytes.fromhex('01000068'),word=0x6a000008,original=read)
if __name__=='__main__':unittest.main()
