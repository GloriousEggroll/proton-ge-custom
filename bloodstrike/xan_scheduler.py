"""One-shot hybrid CPU scheduling for Steam Blood Strike only."""
from pathlib import Path
import os
import time

def cpus(text):
    ids=set()
    for group in text.strip().split(','):
        lo,_,hi=group.partition('-')
        ids.update(range(int(lo),int(hi or lo)+1))
    return ids

def game():
    for p in Path('/proc').glob('[0-9]*'):
        try:
            if (p/'comm').read_text().strip().lower()!='bloodstrike.exe':continue
            if b'SteamAppId=3199170' in (p/'environ').read_bytes().split(b'\0'):
                return p
        except OSError:pass

def restricted(p,efficient):
    rows={}
    for task in (p/'task').glob('[0-9]*'):
        try:
            tid=int(task.name)
            mask=os.sched_getaffinity(tid)
            if len(mask)<2 or not mask<=efficient:continue
            if (task/'comm').read_text().strip().lower()!='bloodstrike.exe':continue
            stat=(task/'stat').read_text().rsplit(')',1)[1].split()
            rows[(tid,stat[19])]=(int(stat[11])+int(stat[12]),mask)
        except (OSError,ValueError,IndexError):continue
    return rows

def tune():
    pmu=Path('/sys/bus/event_source/devices')
    performance=cpus((pmu/'cpu_core/cpus').read_text()) & os.sched_getaffinity(0)
    efficient=cpus((pmu/'cpu_atom/cpus').read_text())
    if len(performance)<2 or not efficient or performance & efficient:return
    p=None
    for _ in range(90):
        p=game()
        if p:break
        time.sleep(2)
    if not p:return
    allowed=os.sched_getaffinity(int(p.name))
    target=allowed & os.sched_getaffinity(0)
    if len(target & performance)<2 or not target & efficient:return
    hz=os.sysconf('SC_CLK_TCK')
    previous={}
    streak={}
    last=time.monotonic()
    for _ in range(180):
        if not p.exists():return
        current=restricted(p,efficient)
        now=time.monotonic()
        for key,(ticks,mask) in current.items():
            prior=previous.get(key)
            busy=prior and prior[1]==mask and ticks-prior[0]>=0.50*hz*(now-last)
            streak[key]=streak.get(key,0)+1 if busy else 0
            if streak[key]>=3:
                tid=key[0]
                if key not in restricted(p,efficient) or os.sched_getaffinity(tid)!=mask:return
                if os.sched_getaffinity(int(p.name))!=allowed:return
                os.sched_setaffinity(tid,target)
                return tid,sorted(mask),sorted(os.sched_getaffinity(tid))
        previous=current
        last=now
        time.sleep(2)

def start():
    import threading
    def worker():
        try:
            result=tune()
            if result:print('xan!Proton Blood Strike affinity (tid, before, after)',result,flush=True)
        except (OSError,ValueError,IndexError) as e:
            print('xan!Proton scheduling unavailable',e,flush=True)
    threading.Thread(target=worker,daemon=True).start()
