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

    def test_decodes_partial_smt_component_parameters(self):
        b=self.fixture(); o=3756*512
        struct.pack_into("<H",b,o+16,0)
        b[o+18]=0xF8  # pitch key-follow: signed -8
        b[o+19]=96    # sample level
        b[o+20]=0xE0  # pan: signed -32
        b[o+21]=0xFE  # coarse tune: signed -2
        b[o+22]=5     # fine tune: +5 cents
        b[o+23]=12    # velocity lower point
        b[o+24]=3     # lower fade width
        b[o+25]=110   # velocity upper point
        b[o+26]=7     # upper fade width
        g=m.decode_image(b)
        partial=g["partials"][0]
        self.assertEqual(partial["sample_slots"],[0,None,None,None])
        self.assertEqual(partial["sample_components"][0],{
            "sample_index":0,"pitch_key_follow":-8,"level":96,"pan":-32,
            "coarse_tune":-2,"fine_tune":5,"velocity_low":12,"fade_low":3,
            "velocity_high":110,"fade_high":7})
        self.assertIsNone(partial["sample_components"][1]["sample_index"])
        self.assertEqual(g["layout"]["partial_component_stride_bytes"],16)
        self.assertEqual(g["layout"]["partial_component_parameter_bytes"],11)
        self.assertEqual(g["validation"]["partial_component_slots_decoded"],4)
        # Keep the existing compact browser graph stable until runtime adoption is reviewed.
        self.assertNotIn("sample_components",m.compact(g)["partials"][0])


    def test_decodes_global_partial_tvf_tva_and_lfo_sections(self):
        b=self.fixture(); o=3756*512
        # Global output/mix/level and pan/tuning/breath fields.
        b[o+28:o+32]=bytes([2,91,103,4])
        b[o+44:o+48]=bytes([0xE0,0xFE,3,1])  # pan -32, coarse -2, fine +3, breath 1
        # TVF starts at 0x4B (75), length 21.
        b[o+75:o+96]=bytes([
            1,88,12,2,0xF8,4,0xFE, 10,20,30,40, 1,2,3,4,
            0xF0,0x08,60,0xFD,7,0xF9
        ])
        # TVA starts at 0x60 (96), length 16; byte 11 and 14 are skipped.
        b[o+96:o+112]=bytes([
            3,0xFC,5, 11,22,33,44, 2,4,6,8, 0,64,0xFE,0,0xF7
        ])
        # LFO starts at 0x70 (112), length 9.
        b[o+112:o+121]=bytes([2,77,1,9,10,11,0xF8,0xF9,0xFA])
        p=m.decode_image(b)["partials"][0]
        self.assertEqual((p["output_assign_8"],p["stereo_mix_level"],p["partial_level"],p["output_assign_6"]),(2,91,103,4))
        self.assertEqual((p["pan"],p["coarse_tune"],p["fine_tune"],p["breath_control"]),(-32,-2,3,1))
        self.assertEqual(p["tvf"],{
            "filter_mode":1,"cutoff":88,"resonance":12,"velocity_curve_type":2,
            "cutoff_velocity_sensitivity":-8,"time_velocity_sensitivity":4,
            "envelope_velocity_sensitivity":-2,"levels":[10,20,30,40],"times":[1,2,3,4],
            "envelope_tvf_depth":-16,"envelope_pitch_depth":8,"key_follow_point":60,
            "envelope_time_key_follow":-3,"envelope_depth_key_follow":7,"cutoff_key_follow":-7})
        self.assertEqual(p["tva"],{
            "velocity_curve_type":3,"velocity_curve_ratio":-4,"time_velocity_sensitivity":5,
            "levels":[11,22,33,44],"times":[2,4,6,8],"key_follow_point":64,
            "envelope_time_key_follow":-2,"level_key_follow":-9})
        self.assertEqual(p["lfo"],{
            "waveform":2,"rate":77,"key_sync":1,"delay":9,"delay_key_follow":10,
            "detune":11,"pitch_depth":-8,"tvf_depth":-7,"tva_depth":-6})

    def test_partial_component_decoder_rejects_truncated_record(self):
        with self.assertRaisesRegex(m.DiskFormatError,"outside record"):
            m.decode_sample_component(bytes(10),0)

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
    def test_preserves_unresolved_raw_pan_and_filter_mode_values(self):
        b=self.fixture(); o=3756*512
        struct.pack_into("<H",b,o+16,0)
        struct.pack_into("<H",b,o+32,0)  # Reuse the fixture Sample in component 2.
        b[o+36]=37  # Observed in CDROM2 Partial CRY:Oyster Shell, component 2.
        b[o+75]=255  # Preserve raw filter-mode byte; do not normalize to -1/Off.
        p=m.decode_image(b)["partials"][0]
        self.assertEqual(p["sample_components"][0]["pan"],0)  # Component 1 fixture remains centered.
        self.assertEqual(p["sample_components"][1]["pan"],37)
        self.assertEqual(p["tvf"]["filter_mode"],255)


if __name__=="__main__": unittest.main()
