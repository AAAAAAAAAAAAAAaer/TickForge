"""Run paired, same-machine performance checks against TickForge 1.9.1."""
from pathlib import Path
from statistics import median
import csv, json, os, subprocess, sys, tempfile
if len(sys.argv) < 3:
    sys.exit("Usage: python3 tools/compare.py /path/to/1.9.1/TickForge results.csv [pairs]")
baseline, destination = map(Path, sys.argv[1:3])
pairs = int(sys.argv[3]) if len(sys.argv) > 3 else 9
here = Path(__file__).resolve().parent
compiler = os.environ.get("CXX","clang++")
cases = ("short", "dense", "dual", "long", "events", "repair")
rows = []
with tempfile.TemporaryDirectory() as tmp:
    exe = {}
    for version, includes, opts in (("1.9.1",baseline/"core",["-DTF_COMPACT","-DTF_EVENT_VIEW"]), ("2.0.0-beta.6",here.parent/"core",["-DTF_COMPACT","-DTF_EVENT_VIEW"])):
        exe[version] = Path(tmp)/version
        subprocess.run([compiler, "-std=c++23", "-O3", "-DNDEBUG", *opts, "-I", includes,
                        here/"benchmark.cpp", "-o", exe[version]], check=True)
    for i in range(pairs+1):
        for case in cases:
            pair=[]
            for version in (list(exe) if i%2 else list(exe)[::-1]):
                values=json.loads(subprocess.check_output([exe[version],case]))
                pair.append(values)
                if i:
                    rows.append(dict(case=case, version=version, pair=i, **values))
            fixed = ("signature",) if case=="events" else ("distance",) if case=="repair" else ("steps","rate","dual","clear")
            for key in fixed:
                if pair[0].get(key)!=pair[1].get(key):
                    raise ValueError((case,key,pair))
with destination.open("w",newline="") as f:
    writer=csv.DictWriter(f,fieldnames=list(dict.fromkeys(k for r in rows for k in r)))
    writer.writeheader()
    writer.writerows(rows)
for case in cases:
    subset=[r for r in rows if r["case"]==case]
    metric={"events":"prepare_ms","repair":"repair_ms"}.get(case,"total_ms")
    for key in (metric,"rss_bytes"):
        old,new=[median(r[key] for r in subset if r["version"]==version) for version in exe]
        print(case,key,old,new,round((1-new/old)*100,2))
    if case=="repair":
        print("Repair path lengths", {r["version"]:r["distance"] for r in subset})
