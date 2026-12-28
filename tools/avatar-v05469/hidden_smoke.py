"""Isolated optional hidden-window Windows integration test. Requires permission to run local game.
Never run while the owner is playing. Actual locally installed data stays in place. No captures or audio output.
"""
import argparse, os, sys, re, secrets, socket, subprocess, time, pathlib, hashlib, json
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument("--exe",type=Path,required=True)
p.add_argument("--bin",type=Path,required=True,help="User's installed SafeHouse bin, DLLs only")
p.add_argument("--data",type=Path,required=True,help="User's extracted Sly 2 dataset")
p.add_argument("--root",type=Path,required=True,help="Fresh private output dir under experimental candidate workspace")
a=p.parse_args()
exe=a.exe.resolve(strict=True); root=a.root.resolve(); bin_=a.bin.resolve(strict=True); data=a.data.resolve(strict=True)
if not (data/"Worlds").is_dir() or not (bin_/"Sly2-Release.exe").is_file(): raise RuntimeError("Missing version-matched installation")
if root.exists() or root.is_relative_to(bin_.parent) or root.is_relative_to(data): raise RuntimeError("Output directory must be new and outside installed data and program")
if not root.is_relative_to(exe.parent): raise RuntimeError("Keep profiles inside the separate candidate workspace")
def hash_file(path):
    with path.open("rb") as f: return hashlib.file_digest(f,"sha256").hexdigest()
candidate_hash=hash_file(exe)
if candidate_hash==hash_file(bin_/"Sly2-Release.exe"): raise RuntimeError("Refusing installed original executable")
existing=subprocess.run(["tasklist","/FI","IMAGENAME eq Sly2-Release.exe","/FO","CSV","/NH"],text=True,capture_output=True,check=True,creationflags=subprocess.CREATE_NO_WINDOW)
if '"Sly2-Release.exe"' in existing.stdout: raise RuntimeError("Sly 2 already playing; not launching another test")
root.mkdir()
with socket.socket() as reserve:
    reserve.bind(("127.0.0.1",0)); port=reserve.getsockname()[1]
room="avatar-"+secrets.token_hex(6)
common={**os.environ,"PATH":str(bin_)+os.pathsep+os.environ.get("PATH",""),
        "S2COOP_ROOM":room,"S2COOP_ADDRESS":"127.0.0.1","S2COOP_PORT":str(port),
        "S2COOP_AVATAR":"1","SLY2N_HIDDENWINDOW":"1","SDL_AUDIODRIVER":"dummy"}
procs={}; handles=[]
def read(role,ext="err"):
    return (root/f"{role}.{ext}").read_text(encoding="utf-8",errors="replace")
def launch(role,frames,press=""):
    prof=root/f"{role}-profile";prof.mkdir()
    args=[str(exe),"--data-dir",str(data),"--user-dir",str(prof),"--world","2","--map-state","start",
          "--renderer","opengl","--size","960x540","--fixed-dt","--frames",str(frames)]
    if press: args+=["--press",press]
    out=open(root/f"{role}.out","wb");err=open(root/f"{role}.err","wb")
    handles.extend((out,err))
    procs[role]=subprocess.Popen(args,env={**common,"S2COOP_ROLE":role},stdout=out,stderr=err,
                                  cwd=str(root),creationflags=subprocess.CREATE_NO_WINDOW)
try:
    launch("host",1200)
    deadline=time.monotonic()+120
    while "Listening on 127.0.0.1" not in read("host"):
        if procs["host"].poll() is not None: raise RuntimeError("Host exited before listen")
        if time.monotonic()>deadline: raise RuntimeError("Host listen timeout")
        time.sleep(.08)
    launch("guest",900,"LX=255@180+100,CROSS@320+6,LY=255@450+100")
    while any(proc.poll() is None for proc in procs.values()):
        if time.monotonic()>deadline: raise RuntimeError("Pair timeout")
        time.sleep(.2)
finally:
    for proc in procs.values():
        if proc.poll() is None: proc.kill();proc.wait()
    for f in handles:f.close()
results={}
for role in ("host","guest"):
    out=read(role,"out");err=read(role)
    records=re.findall(r"\[Avatar stage\] peer=(\d+) world=(\d+) parts=(\d+) palettes=(\d+) target=\(([^)]+)\) yaw=([^ ]+) action=(\d+) observed_frames=(\d+)",err)
    draws=re.findall(r"\[Avatar renderer\] accepted groups=(\d+) skinned=(\d+)",err)
    frames=1200 if role=="host" else 900
    results[role]={"exit":procs[role].returncode,"ready":"[Open presence] Ready" in err,
                   "opengl":"OpenGL:" in out,"complete":bool(re.search(rf"(?m)^{frames} frames:",out)),
                   "poses":[{"parts":int(x[2]),"palettes":int(x[3]),"position":[float(v) for v in x[4].split(",")],"motion":int(x[6]),"frames":int(x[7])} for x in records],
                   "draws":[[int(v) for v in x] for x in draws]}
results["sha256"]=candidate_hash
results["passed"]=all(results[r]["exit"]==0 and results[r]["ready"] and results[r]["opengl"] and results[r]["complete"] and
                      any(x["palettes"]>0 for x in results[r]["poses"]) and any(x[1]>0 for x in results[r]["draws"]) for r in ("host","guest"))
(root/"result.json").write_text(json.dumps(results,indent=2),encoding="utf-8")
print(json.dumps(results))
sys.exit(0 if results["passed"] else 1)
