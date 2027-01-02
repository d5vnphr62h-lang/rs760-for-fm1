#!/usr/bin/env python3
"""Metadata-only decoder for Roland S7xx MR25A CD-ROM object relationships."""
from __future__ import annotations
import argparse, hashlib, json, mmap, struct
from pathlib import Path

SECTOR = 512
MAGIC = b"S770 MR25A"
COUNTS = {"volumes":0x114,"performances":0x116,"patches":0x118,"partials":0x11a,"samples":0x11c}
DIRS = {"volumes":1284,"performances":1292,"patches":1324,"partials":1388,"samples":1644}
TAGS = {"volumes":0x40,"performances":0x41,"patches":0x42,"partials":0x43,"samples":0x44}
PARAMS = {"volumes":(2156,256),"performances":(2220,512),"patches":(2732,512),"partials":(3756,128),"samples":(4780,48)}
SLOT_OFFSETS = (16,32,48,64)
COMPONENT_STRIDE = 16
COMPONENT_PARAMETER_BYTES = 11

class DiskFormatError(ValueError): pass

def u16(buf, off):
    if off < 0 or off+2 > len(buf): raise DiskFormatError(f"u16 outside image at {off}")
    return struct.unpack_from("<H",buf,off)[0]

def s8(buf, off):
    if off < 0 or off >= len(buf): raise DiskFormatError(f"s8 outside record at {off}")
    return struct.unpack_from("<b",buf,off)[0]

def decode_sample_component(partial_record, off):
    """Decode the 11 defined bytes in one 16-byte Partial SMT component."""
    if off < 0 or off+COMPONENT_PARAMETER_BYTES > len(partial_record):
        raise DiskFormatError(f"Partial SMT component outside record at {off}")
    sample_index = u16(partial_record, off)
    return {
        "sample_index": None if sample_index == 0xffff else sample_index,
        "pitch_key_follow": s8(partial_record, off+2),
        "level": partial_record[off+3],
        "pan": s8(partial_record, off+4),
        "coarse_tune": s8(partial_record, off+5),
        "fine_tune": s8(partial_record, off+6),
        "velocity_low": partial_record[off+7],
        "fade_low": partial_record[off+8],
        "velocity_high": partial_record[off+9],
        "fade_high": partial_record[off+10],
    }

def decode_partial_sections(partial_record):
    """Decode global Partial controls plus TVF, TVA and LFO metadata."""
    if len(partial_record) != 128:
        raise DiskFormatError(f"Partial record must be 128 bytes, got {len(partial_record)}")
    s = lambda off: s8(partial_record, off)
    u = lambda off: partial_record[off]
    return {
        "output_assign_8": u(28),
        "stereo_mix_level": u(29),
        "partial_level": u(30),
        "output_assign_6": u(31),
        "pan": s(44),
        "coarse_tune": s(45),
        "fine_tune": s(46),
        "breath_control": u(47),
        "tvf": {
            "filter_mode": u(75), "cutoff": u(76), "resonance": u(77),
            "velocity_curve_type": u(78), "cutoff_velocity_sensitivity": s(79),
            "time_velocity_sensitivity": s(80), "envelope_velocity_sensitivity": s(81),
            "levels": list(partial_record[82:86]), "times": list(partial_record[86:90]),
            "envelope_tvf_depth": s(90), "envelope_pitch_depth": s(91),
            "key_follow_point": u(92), "envelope_time_key_follow": s(93),
            "envelope_depth_key_follow": u(94), "cutoff_key_follow": s(95),
        },
        "tva": {
            "velocity_curve_type": u(96), "velocity_curve_ratio": s(97),
            "time_velocity_sensitivity": s(98), "levels": list(partial_record[99:103]),
            "times": list(partial_record[103:107]), "key_follow_point": u(108),
            "envelope_time_key_follow": s(109), "level_key_follow": s(111),
        },
        "lfo": {
            "waveform": u(112), "rate": u(113), "key_sync": u(114),
            "delay": u(115), "delay_key_follow": u(116), "detune": u(117),
            "pitch_depth": s(118), "tvf_depth": s(119), "tva_depth": s(120),
        },
    }

def name(raw):
    return bytes(raw).split(b"\0",1)[0].decode("ascii").rstrip(" ")

def record(buf, kind, index):
    block,size = PARAMS[kind]
    off = block*SECTOR + index*size
    if off+size > len(buf): raise DiskFormatError(f"{kind}[{index}] parameter record outside image")
    return bytes(buf[off:off+size])

def decode_image(buf, source_name="CDROM2.iso"):
    if len(buf)<0x120 or bytes(buf[4:14])!=MAGIC: raise DiskFormatError("not an S770 MR25A image")
    dirs={}
    for kind,count_off in COUNTS.items():
        count=u16(buf,count_off); base=DIRS[kind]*SECTOR; entries=[]
        if base+count*32>len(buf): raise DiskFormatError(f"{kind} directory outside image")
        for i in range(count):
            raw=bytes(buf[base+i*32:base+(i+1)*32])
            if raw[16]!=TAGS[kind] or raw[17]!=0: raise DiskFormatError(f"{kind}[{i}] invalid class/reserved byte")
            entry={"index":i,"directory_id":u16(raw,22),"name":name(raw[:16]),
                   "next":u16(raw,18),"prev":u16(raw,20)}
            if kind=="samples":
                entry["first_cluster"]=u16(raw,28); entry["cluster_count"]=u16(raw,30)
            entries.append(entry)
        dirs[kind]=entries
    link_orders={}
    for kind,entries in dirs.items():
        if not entries: link_orders[kind]=[]; continue
        heads=[e["index"] for e in entries if e["prev"]==0xffff]
        tails=[e["index"] for e in entries if e["next"]==0xffff]
        if len(heads)!=1 or len(tails)!=1: raise DiskFormatError(f"{kind} list must have one head and tail")
        order=[]; seen=set(); cur=heads[0]
        while True:
            if cur in seen or cur>=len(entries): raise DiskFormatError(f"{kind} link cycle/out of range")
            seen.add(cur); order.append(cur); nxt=entries[cur]["next"]
            if nxt==0xffff: break
            if not (nxt&0x8000): raise DiskFormatError(f"{kind}[{cur}] next link missing flag")
            target=nxt&0x7fff
            if target>=len(entries) or entries[target]["prev"]!=(0x8000|cur):
                raise DiskFormatError(f"{kind}[{cur}] non-reciprocal link")
            cur=target
        if len(seen)!=len(entries) or order[-1]!=tails[0]: raise DiskFormatError(f"{kind} list incomplete")
        link_orders[kind]=order
    for kind,entries in dirs.items():
        for e in entries:
            if name(record(buf,kind,e["index"])[:16])!=e["name"]:
                raise DiskFormatError(f"{kind}[{e['index']}] parameter/directory name mismatch")
    vols,perfs,patches,partials,samples=(dirs[k] for k in ("volumes","performances","patches","partials","samples"))
    volume_out=[]; perf_out=[]; patch_out=[]; partial_out=[]
    vedges=[]; pedges=[]; kedges=[]; sedges=[]
    for v in vols:
        r=record(buf,"volumes",v["index"]); refs=[]; terminated=False
        for off in range(32,256,2):
            x=u16(r,off)
            if x==0xffff: terminated=True; break
            if x>=len(perfs): raise DiskFormatError(f"Volume {v['index']} references missing Performance {x}")
            refs.append(x); vedges.append((v["index"],x))
        if not terminated: raise DiskFormatError(f"Volume {v['index']} list lacks FFFF terminator")
        volume_out.append({"name":v["name"],"performances":refs})
    for p in perfs:
        r=record(buf,"performances",p["index"]); parts=[]
        for n in range(32):
            x=u16(r,0x100+n*2)
            if x==0xffff: continue
            if x>=len(patches): raise DiskFormatError(f"Performance {p['index']} Part {n+1} references missing Patch {x}")
            parts.append([n+1,x]); pedges.append((p["index"],n+1,x))
        perf_out.append({"name":p["name"],"parts":parts})
    for p in patches:
        r=record(buf,"patches",p["index"]); vals=[u16(r,0x100+n*2) for n in range(88)]
        zones=[]; start=0
        while start<len(vals):
            x=vals[start]
            if x==0xffff: start+=1; continue
            end=start
            while end+1<len(vals) and vals[end+1]==x: end+=1
            if x>=len(partials): raise DiskFormatError(f"Patch {p['index']} references missing Partial {x}")
            zones.append([21+start,21+end,x])
            for key in range(21+start,21+end+1): kedges.append((p["index"],key,x))
            start=end+1
        patch_out.append({"name":p["name"],"key_zones":zones})
    for p in partials:
        r=record(buf,"partials",p["index"])
        components=[decode_sample_component(r,off) for off in SLOT_OFFSETS]
        slots=[component["sample_index"] for component in components]
        for slot,x in enumerate(slots):
            if x is None: continue
            if x>=len(samples): raise DiskFormatError(f"Partial {p['index']} slot {slot} references missing Sample {x}")
            sedges.append((p["index"],slot,x))
        partial_out.append({"name":p["name"],"sample_slots":slots,"sample_components":components,**decode_partial_sections(r)})
    sample_out=[{"name":s["name"],"first_cluster":s["first_cluster"],"cluster_count":s["cluster_count"]} for s in samples]
    used={"performances":{x[1] for x in vedges},"patches":{x[2] for x in pedges},
          "partials":{x[2] for x in kedges},"samples":{x[2] for x in sedges}}
    orphan={k:[i for i in range(len(dirs[k])) if i not in used[k]] for k in used}
    digest=hashlib.sha256(buf).hexdigest()
    return {
      "format":"Roland S7xx MR25A CD-ROM object graph","schema_version":1,
      "source":{"file":source_name,"size_bytes":len(buf),"sha256":digest},
      "counts":{k:len(v) for k,v in dirs.items()},
      "layout":{"volume_base_block":2156,"volume_stride":256,"volume_list_offset":32,
        "performance_base_block":2220,"performance_stride":512,"performance_patch_offset":256,"performance_parts":32,
        "patch_base_block":2732,"patch_stride":512,"patch_partial_offset":256,"patch_key_first":21,"patch_key_count":88,
        "partial_base_block":3756,"partial_stride":128,"partial_sample_offsets":list(SLOT_OFFSETS),
        "partial_component_stride_bytes":COMPONENT_STRIDE,"partial_component_parameter_bytes":COMPONENT_PARAMETER_BYTES,
        "sample_base_block":4780,"sample_stride":48},
      "volumes":volume_out,"performances":perf_out,"patches":patch_out,"partials":partial_out,"samples":sample_out,
      "summary":{"volume_performance_edges":len(vedges),"performance_patch_edges":len(pedges),
        "patch_key_partial_assignments":len(kedges),"distinct_partials_assigned":len(used["partials"]),
        "partial_sample_edges":len(sedges),"distinct_samples_referenced":len(used["samples"]),
        "orphan_counts":{k:len(v) for k,v in orphan.items()}},
      "validation":{"directory_link_order":link_orders,"parameter_names_match_directory":True,
        "invalid_references":0,"orphan_objects":orphan,"partial_component_slots_decoded":len(partials)*4,"hardware_validated":False}
    }

def compact(graph):
    return {"schema_version":graph["schema_version"],"source_sha256":graph["source"]["sha256"],"counts":graph["counts"],
      "volumes":[{"name":x["name"],"performances":x["performances"]} for x in graph["volumes"]],
      "performances":[{"name":x["name"],"parts":x["parts"]} for x in graph["performances"]],
      "patches":[{"name":x["name"],"key_zones":x["key_zones"]} for x in graph["patches"]],
      "partials":[{"name":x["name"],"sample_slots":x["sample_slots"]} for x in graph["partials"]],
      "samples":graph["samples"],"summary":graph["summary"]}

def main():
    ap=argparse.ArgumentParser(description=__doc__); ap.add_argument("iso",type=Path)
    ap.add_argument("-o","--output",type=Path); ap.add_argument("--compact",action="store_true")
    args=ap.parse_args()
    with args.iso.open("rb") as f:
        with mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as image:
            graph=decode_image(image,args.iso.name)
    if args.compact: graph=compact(graph)
    rendered=json.dumps(graph,indent=None if args.compact else 2,separators=(",",":") if args.compact else None)+"\n"
    if args.output: args.output.parent.mkdir(parents=True,exist_ok=True); args.output.write_text(rendered,encoding="utf-8")
    else: print(rendered,end="")
if __name__=="__main__": main()
