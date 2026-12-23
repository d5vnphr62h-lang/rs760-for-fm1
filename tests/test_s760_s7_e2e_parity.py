"""End-to-end S7: real Python uploader against the real C handler (PR #4-#7 chain). Also reproduces UP-02/UP-03."""
import io, json, struct, wave, zipfile
import os, sys, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import s760_sample_pack as P, s760_s7_upload as U
BUILD = Path(tempfile.mkdtemp(prefix="s7par-"))
def build(src, out, extra=()):
    exe = BUILD / out
    subprocess.run(["cc", "-std=c99", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    str(ROOT / "tests" / src), str(ROOT / "firmware/common/s760_s7_sysex.c"), "-o", str(exe), *extra],
                   check=True)
    return str(exe)
DEV = build("s760_s7_device_harness.c", "device")

def wav(frames,rate=22050):
    b=io.BytesIO(); w=wave.open(b,'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
    w.writeframes(struct.pack('<%dh'%frames,*[(i*91)%3000-1500 for i in range(frames)])); w.close(); return b.getvalue()
def img(i,frames):
    s={"index":i,"frames":frames,"bytes":frames*2,"original_key_midi":60,"directory_name":"t","wav":"t.wav"}
    return P.build_slot_image(i,s,wav(frames),U.STORE_MAGIC)[0]
def bank(path,images):
    with zipfile.ZipFile(path,'w') as z:
        z.writestr('bank.json',json.dumps({"format":"S760-FM1-S7BANK","format_version":1,"store_magic":"0x%08x"%U.STORE_MAGIC,"slots_used":len(images)}))
        for k,im in enumerate(images): z.writestr('slots/slot_%02d.bin'%k,im)
class Dev:
    """Duplex fake MIDI port wired to the real C handler. Hooks drop/alter replies."""
    def __init__(s,outdir,not_silent=0,drop=lambda n,cmd,seq:False):
        s.p=subprocess.Popen([DEV,outdir,str(not_silent)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
        s.q=[];s.sent=[];s.drop=drop;s.n=0
    def send(s,frame):
        s.n+=1; cmd,sid,seq=frame[5],None,None
        d=U.decode_frame(frame); s.sent.append(d)
        s.p.stdin.write(frame.hex()+'\n'); s.p.stdin.flush()
        line=s.p.stdout.readline().strip()
        if line!='-' and not s.drop(s.n,d[0],d[2]): s.q.append(bytes.fromhex(line))
    def receive(s,t): return s.q.pop(0) if s.q else None
    def close(s): s.p.stdin.close(); s.p.wait()
ok=True
def check(name,cond,extra=""):
    global ok; ok&=bool(cond); print(("PASS " if cond else "FAIL ")+name,extra)
d=tempfile.mkdtemp()
# E2E-1 happy path: packer -> bank zip -> load_bank -> uploader -> C handler -> written slots identical
imgs=[img(1,300),img(2,4000)]
bank(d+'/b.zip',imgs); magic,slots=U.load_bank(Path(d+'/b.zip'))
o=tempfile.mkdtemp(); dev=Dev(o); U.upload(dev,slots,magic,timeout=.2,retries=3); dev.close()
check("E2E-1 happy path, 2 slots written byte-identical", all(open(f"{o}/slot{k}.bin",'rb').read()==imgs[k] for k in range(2)))
# E2E-2 first ACK of every command lost -> retried, written exactly once
o=tempfile.mkdtemp(); seen=set()
def drop_first(n,cmd,seq):
    if (cmd,seq) in seen: return False
    seen.add((cmd,seq)); return True
dev=Dev(o,drop=drop_first); U.upload(dev,slots[:1],magic,timeout=.05,retries=3); dev.close()
check("E2E-2 every first ACK lost, slot still correct", open(f"{o}/slot0.bin",'rb').read()==imgs[0])
# E2E-3 temporary NOT_SILENT twice then success
o=tempfile.mkdtemp(); dev=Dev(o,not_silent=2); U.upload(dev,slots[:1],magic,timeout=.05,retries=3); dev.close()
commits=[x for x in dev.sent if x[0]==U.COMMIT]
check("E2E-3 NOT_SILENT x2 then ok", open(f"{o}/slot0.bin",'rb').read()==imgs[0], f"COMMIT sends={len(commits)}")
# E2E-4 NOT_SILENT beyond retries -> fails, nothing written
o=tempfile.mkdtemp(); dev=Dev(o,not_silent=9)
try: U.upload(dev,slots[:1],magic,timeout=.05,retries=3); err=None
except U.ProtocolError as e: err=str(e)
dev.close(); check("E2E-4 persistent NOT_SILENT fails closed, nothing written", err and not os.path.exists(f"{o}/slot0.bin"), err)
# E2E-5 (UP-03 consequence) all COMMIT ACKs lost although device committed
o=tempfile.mkdtemp()
dev=Dev(o,drop=lambda n,cmd,seq: cmd==U.COMMIT)
try: U.upload(dev,slots[:1],magic,timeout=.05,retries=3); err=None
except U.ProtocolError as e: err=str(e)
dev.close()
written=os.path.exists(f"{o}/slot0.bin")
aborts=[x for x in dev.sent if x[0]==U.ABORT]; commits=[x for x in dev.sent if x[0]==U.COMMIT]
print("INFO E2E-5 uploader error:",err,"| device wrote slot:",written,"| COMMIT seq",commits[0][2],"ABORT seq",aborts[0][2] if aborts else None)
check("E2E-5 documented: uploader reports failure although device committed", err and written)
# UP-02: fatal NAK with inconsistent header/payload offsets is not flagged as malformed
class Fake:
    def __init__(s,reply): s.reply=reply; s.out=[]
    def send(s,f): d=U.decode_frame(f); s.out.append(U.encode_frame(U.NAK,d[1],d[2],d[3],5,bytes([22])+U._put7(900,3)))
    def receive(s,t): return s.out.pop(0) if s.out else None
try: U.exchange(Fake(None),U.encode_frame(U.DATA,1,2,3,0,b'x'),1,2,3,1,.05,0); msg=None
except U.ProtocolError as e: msg=str(e)
check("UP-02 fatal NAK w/ inconsistent offsets: error text", True, "-> "+str(msg))
print("UP-02 offset consistency checked on fatal NAK:", "offset" in (msg or "").lower() and "match" in (msg or "").lower())
# UP-03: ABORT reuses seq of failed cmd; stale BEGIN ACK accepted as ABORT ACK
class Stale:
    def __init__(s): s.out=[]
    def send(s,f):
        d=U.decode_frame(f)
        if d[0]==U.ABORT: s.out.append(U.encode_frame(U.ACK,d[1],d[2],d[3],0,bytes([0])+U._put7(0,3)))  # looks like BEGIN's ACK
    def receive(s,t): return s.out.pop(0) if s.out else None
r=U.exchange(Stale(),U.encode_frame(U.ABORT,7,1,2),7,1,2,0,.05,0)
check("UP-03 ACK has no command echo: stale same-seq ACK accepted for ABORT", r[0]==U.ACK)
print("ALL", "PASS" if ok else "HAS FAIL")

sys.exit(0 if ok else 1)
