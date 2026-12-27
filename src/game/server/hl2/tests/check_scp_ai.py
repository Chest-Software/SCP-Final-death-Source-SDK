# <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
"""Check the actual Source console log from infected_ai_matrix.lua."""
import re, sys
from pathlib import Path

log=Path(sys.argv[1]).read_text(encoding="utf-8", errors="replace")
assert not re.search(r"\.lua:\d+|stack traceback",log), "Lua error in log"
assert "[MATRIX] done" in log, "Test has not finished"
if "[SCPQA]" in log:
    assert "[SCPQA] passed" in log and "speed=248.0" in log
    assert "melee disabled ok" in log
stages={}
for line in log.splitlines():
    if line.startswith("[MATRIX_STAGE]"):
        stage=int(line.split()[1])
        stages[stage]=[]
    elif line.startswith("[SCP_STATE]") and stages:
        stages[stage].append(dict(re.findall(r"(\w+)=([-\d.]+)",line)))
assert set(stages)==set(range(12))
def check(stage,**props):
    matches=[r for r in stages[stage] if all(r.get(k)==str(v) for k,v in props.items())]
    assert matches,(stage,props)
    print("OK",stage,props)
    return matches
check(0,doctor=1,followers=3,mode=4)
first=check(0,guard=1,order=1)
check(0,guard=0,order=2)
check(1,guard=1,defending=1,order=5)
replacement=check(2,guard=1)
assert first[-1]["id"]!=replacement[-1]["id"],"guard not replaced"
check(3,doctor=1,followers=1)
check(3,doctor=0,guard=0,order=2)
check(4,doctor=1,followers=0,mode=5)
check(5,doctor=1,followers=3,mode=4)
check(6,doctor=0,mode=3)
check(7,doctor=1,mode=6)
check(8,doctor=1,seen=1,mode=4)
check(9,doctor=0,order=0,guard=0)
check(10,doctor=0,seen=0)
check(11,doctor=0,seen=1)
# ---> Chest-Software
