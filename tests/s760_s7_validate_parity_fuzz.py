"""Differential fuzz: C record_valid() vs Python validate_slot() (PAR-01..05). Seeded, host only."""
import random, struct, zlib, io, wave, collections
import os, sys, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import s760_sample_pack as P, s760_s7_upload as U
BUILD = Path(tempfile.mkdtemp(prefix="s7par-"))
def build(src, out, extra=(), link_core=True):
    exe = BUILD / out
    subprocess.run(["cc", "-std=c99", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    str(ROOT / "tests" / src), *([str(ROOT / "firmware/common/s760_s7_sysex.c")] if link_core else []), "-o", str(exe), *extra],
                   check=True)
    return str(exe)
random.seed(760)
HARNESS = build("s760_s7_validate_harness.c", "validate", link_core=False)

def wav(frames):
    b=io.BytesIO(); w=wave.open(b,'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(22050)
    w.writeframes(struct.pack('<%dh'%frames,*[(i*37)%2000-1000 for i in range(frames)])); w.close(); return b.getvalue()
frames=500
s={"index":1,"frames":frames,"bytes":frames*2,"original_key_midi":60,"loop_mode_raw":0,"start_point_24_8":0,
 "sustain_loop_start_24_8":0,"sustain_loop_end_24_8":0,"release_loop_start_24_8":0,"release_loop_end_24_8":0,"directory_name":"t","wav":"t.wav"}
base,_=P.build_slot_image(1,s,wav(frames),U.STORE_MAGIC)
def refix(img):
    img=bytearray(img); size=struct.unpack_from('<I',img,4)[0]
    if 12+size<=len(img): struct.pack_into('<I',img,8,zlib.crc32(bytes(img[12:12+size]))&0xFFFFFFFF)
    return bytes(img)
INTS=[0,1,2,127,128,255,256,0x7FFFFFFF,0x80000000,0xFFFFFFFF,frames,frames*2,frames<<8,(frames<<8)+1,(frames<<8)-1,0x1000000,0x00FFFFFF]
cases=[base]
fields=[(12,4),(16,1),(17,1),(18,2),(20,4),(24,4),(28,1),(29,1),(30,2),(32,4),(36,4),(40,4),(44,4),(48,4),(52,4),(4,4),(0,4)]
for _ in range(6000):
    img=bytearray(base)
    for _ in range(random.choice([1,1,2,3])):
        off,n=random.choice(fields); v=random.choice(INTS)&((1<<(8*n))-1)
        if random.random()<.25: v=random.getrandbits(8*n)
        img[off:off+n]=v.to_bytes(n,'little')
    cases.append(refix(bytes(img)))
for _ in range(500):  # padding / payload corruption
    img=bytearray(base); i=random.randrange(12,16384); img[i]^=1<<random.randrange(8); cases.append(bytes(img))
cases.append(bytes(range(256))*64)
data=b''.join(cases)
out=subprocess.run([HARNESS],input=data,capture_output=True).stdout.decode().strip()
assert len(out)==len(cases),(len(out),len(cases))
mism=[]
for i,(c,v) in enumerate(zip(cases,out)):
    try: U.validate_slot(c,U.STORE_MAGIC); py='1'
    except U.ProtocolError: py='0'
    except Exception as e: py='E'
    if py!=v: mism.append((i,v,py,c))
print("cases",len(cases),"C accept",out.count('1'),"mismatches",len(mism))
import collections
kinds=collections.Counter((m[1],m[2]) for m in mism); print(kinds)
for i,v,py,c in mism[:8]:
    d=[(o,hex(a),hex(b)) for o,(a,b) in enumerate(zip(base,c)) if a!=b and o<64]
    print("case",i,"C=",v,"PY=",py,"diff",d[:6])

sys.exit(1 if mism else 0)
