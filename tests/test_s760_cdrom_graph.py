import struct, sys, unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import s760_cdrom_graph as m

class GraphDecoderTests(unittest.TestCase):
    def fixture(self):
        b=bytearray(4780*512+48); b[4:14]=b"S770 MR25A"
        for k,o in m.COUNTS.items(): struct.pack_into("<H",b,o,1)
        names={"volumes":"TEST:Volume","performances":"TEST:Performance","patches":"TEST:Patch","partials":"TEST:Partial","samples":"TEST:Sample"}
        for k,sector in m.DIRS.items():
            o=sector*512; b[o:o+16]=names[k].encode().ljust(16,b" ")
            b[o+16]=m.TAGS[k]; struct.pack_into("<H",b,o+18,0xffff); struct.pack_into("<H",b,o+20,0xffff)
            struct.pack_into("<H",b,o+22,1)
            if k=="samples": struct.pack_into("<HH",b,o+28,2,1)
        o=2156*512; b[o:o+16]=names["volumes"].encode().ljust(16,b" "); struct.pack_into("<HH",b,o+32,0,0xffff)
        o=2220*512; b[o:o+16]=names["performances"].encode().ljust(16,b" ")
        for i in range(32): struct.pack_into("<H",b,o+0x100+i*2,0 if i==0 else 0xffff)
        o=2732*512; b[o:o+16]=names["patches"].encode().ljust(16,b" ")
        for i in range(88): struct.pack_into("<H",b,o+0x100+i*2,0 if i==39 else 0xffff)
        o=3756*512; b[o:o+16]=names["partials"].encode().ljust(16,b" ")
        for off in m.SLOT_OFFSETS: struct.pack_into("<H",b,o+off,0xffff)
        struct.pack_into("<H",b,o+16,0)
        o=4780*512; b[o:o+16]=names["samples"].encode().ljust(16,b" ")
        return b
    def test_complete_path_and_key_zone(self):
        g=m.decode_image(self.fixture())
        self.assertEqual(g["volumes"][0]["performances"],[0])
        self.assertEqual(g["performances"][0]["parts"],[[1,0]])
        self.assertEqual(g["patches"][0]["key_zones"],[[60,60,0]])
        self.assertEqual(g["partials"][0]["sample_slots"],[0,None,None,None])
        self.assertEqual(g["summary"]["orphan_counts"],{"performances":0,"patches":0,"partials":0,"samples":0})
    def test_rejects_bad_volume_performance_reference(self):
        b=self.fixture(); struct.pack_into("<H",b,2156*512+32,1)
        with self.assertRaisesRegex(m.DiskFormatError,"missing Performance"): m.decode_image(b)
    def test_rejects_bad_performance_patch_reference(self):
        b=self.fixture(); struct.pack_into("<H",b,2220*512+0x100,1)
        with self.assertRaisesRegex(m.DiskFormatError,"missing Patch"): m.decode_image(b)
    def test_rejects_bad_patch_partial_reference(self):
        b=self.fixture(); struct.pack_into("<H",b,2732*512+0x100+78,1)
        with self.assertRaisesRegex(m.DiskFormatError,"missing Partial"): m.decode_image(b)
    def test_rejects_bad_partial_sample_reference(self):
        b=self.fixture(); struct.pack_into("<H",b,3756*512+16,1)
        with self.assertRaisesRegex(m.DiskFormatError,"missing Sample"): m.decode_image(b)
    def test_rejects_parameter_name_mismatch(self):
        b=self.fixture(); o=2732*512; b[o:o+16]=b"WRONG".ljust(16,b" ")
        with self.assertRaisesRegex(m.DiskFormatError,"name mismatch"): m.decode_image(b)
    def test_rejects_wrong_directory_tag(self):
        b=self.fixture(); b[1284*512+16]=0x41
        with self.assertRaisesRegex(m.DiskFormatError,"invalid class"): m.decode_image(b)
if __name__=="__main__": unittest.main()
