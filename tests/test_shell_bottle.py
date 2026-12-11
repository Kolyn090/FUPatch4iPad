"""Phase17 accepted inventory and strict rejection regressions."""
import json,struct,unittest
from pathlib import Path
from tools import build_ipad_patch as b
from tests.test_ipad_helpers import trace_layout
class ShellBottleTest(unittest.TestCase):
 @classmethod
 def setUpClass(cls):cls.code=b.assemble(b.ASM_DIR/'ui_layout_hook.s');cls.rows=json.loads(Path('tests/fixtures/ui_layout_inventory.json').read_text())
 def check(self,sig,kind=99,accept=False):
  c,g=bytearray(range(64)),bytearray(range(128));struct.pack_into('<5I',c,0,*sig);struct.pack_into('<I',g,0,kind)
  ec,eg=c.copy(),g.copy()
  if accept:
   for o,v in ((16,12.5),(20,247.5),(32,76.5),(36,121.5)):struct.pack_into('<f',eg,o,v)
   struct.pack_into('<2f',ec,32,76.5,121.5)
  for _ in range(3):
   self.assertEqual(trace_layout(self.code,c,g),kind);self.assertEqual(c,ec);self.assertEqual(g,eg)
 def test_all_nine_verified_records(self):
  rows=[r for r in self.rows if r['signature'][3]==2]
  self.assertEqual([(r['layout'],r['slot']) for r in rows],[(0,1),(3,1),(4,1),(15,1),(16,1),(17,1),(18,1),(19,1),(20,8)])
  for r in rows:
   with self.subTest(layout=r['layout']):self.assertEqual(r['touch'],[51,81,0,0]);self.check(r['signature'],r['geometry_type'],True)
 def test_signature_near_misses(self):
  for atlas in (529,530):
   s=[0x400,atlas,atlas,2,0x10000001]
   for i in range(5):
    for value in (0,0xffffffff,s[i]^1):
     if value==s[i]:continue
     bad=s.copy();bad[i]=value
     with self.subTest(atlas=atlas,field=i,value=value):self.check(bad)
   for kind in (97,98,100):self.check(s,kind)
  self.check([0x400,529,530,2,0x10000001]);self.check([0x400,530,529,2,0x10000001])
 def test_all_other_records(self):
  self.assertEqual(len(self.rows),339)
  for r in self.rows:
   s=r['signature'];k=r['geometry_type']
   prior=(s[:4]==[8,527,527,1] and k==99) or (s[:3]==[0x8000,556,556] and s[3] in (25,26,27,35) and k==105) or (s==[0x800,528,528,83,0x10001] and k==99)
   if s[3]==2 or prior:continue
   with self.subTest(layout=r['layout'],slot=r['slot']):self.check(s,k)
 def test_chat_accepted_path_unchanged(self):
  # Restore its first mismatch branch and pin the complete Phase16 extension.
  # The mutation itself is limited to that one branch; accepted chat stores stay fixed.
  self.assertEqual(self.code[512+8:632],bytes.fromhex('880640b91f41087161f2ff54880a40b91f41087101f2ff54880e40b91f4d0171a1f1ff54881240b9080500511f41407121f1ff54880040b91f8d0171c1f0ff540829a852881000b908009052e86ea872881400b92853a852882000b9882200b9685ea852882400b9882600b97affff17'))
