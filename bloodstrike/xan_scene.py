"""Blood Strike launch profile for Intel hybrid laptops."""
import os,stat,threading,time
from pathlib import Path
from xan_scheduler import game,cpus

MB=1024*1024
def note(*args):
    print('xan!Proton-Scene',*args,flush=True)

def configure(env):
    if env.get('SteamAppId')!='3199170' or env.get('XAN_SCENE')=='0':return False
    options=[]
    existing=env.get('DXVK_CONFIG','')
    if len(os.sched_getaffinity(0))>8 and env.get('XAN_WORKERS')!='0':
        options.append(('dxvk.numCompilerThreads',8))
    if env.get('XAN_QUEUE')!='0':
        options.append(('dxgi.maxFrameLatency',2))
    if env.get('XAN_FAST_LINK')=='1':
        options.append(('dxvk.enableGraphicsPipelineLibrary','True'))
    # Explicit DXVK overrides take priority.
    if not env.get('DXVK_CONFIG_FILE'):
        additions=[f'{k} = {v}' for k,v in options if k not in existing]
        if additions:env['DXVK_CONFIG']=';'.join([*additions,existing] if existing else additions)
    return True

def warm(env):
    available=int(Path('/proc/meminfo').read_text().split('MemAvailable:')[1].split()[0])
    if available<3*1024*1024:return 0
    dx=Path(env['STEAM_COMPAT_DATA_PATH'])/'pfx/drive_c/users/steamuser/AppData/Local/dxvk'
    local=Path(env['STEAM_COMPAT_INSTALL_PATH'])/'LocalData/Cache/LocalShaders'
    mesa=Path(env['STEAM_COMPAT_SHADER_PATH'])/'mesa_shader_cache_sf'
    files=[*dx.glob('*.dxvk.lut'),*dx.glob('*.dxvk.bin'),local/'compiled.dx11',
           *mesa.glob('*/anv_*/foz_cache_idx.foz'),*sorted(local.glob('dx11/*.cache'))]
    used=0
    for path in files:
        if used>=96*MB:break
        try:
            if not stat.S_ISREG(path.lstat().st_mode):continue
            fd=os.open(path,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK)
            try:
                size=min(os.fstat(fd).st_size,96*MB-used)
                for offset in range(0,size,128*1024):
                    count=min(128*1024,size-offset)
                    os.posix_fadvise(fd,offset,count,os.POSIX_FADV_WILLNEED)
                    used+=count
            finally:os.close(fd)
        except OSError:continue
    note('cache read-ahead requested bytes',used)
    return used

def sample(p):
    result={}
    for task in (p/'task').glob('[0-9]*'):
        try:
            raw=(task/'stat').read_text()
            name=raw.split('(',1)[1].rsplit(')',1)[0]
            if name not in ('BloodStrike.exe','dxvk-submit','dxvk-cs'):continue
            fields=raw.rsplit(')',1)[1].split()
            tid=int(task.name)
            result[(tid,fields[19])]=(name,int(fields[11])+int(fields[12]),os.sched_getaffinity(tid))
        except (OSError,ValueError,IndexError):pass
    return result

def eligible_mask(name,mask,allowed,slow):
    # Never consume the game-thread slot on an unrestricted startup worker.
    if name=='BloodStrike.exe':
        return len(mask)>1 and mask<=slow and mask<=allowed
    return mask==allowed

def schedule(env):
    pmu=Path('/sys/bus/event_source/devices')
    fast=cpus((pmu/'cpu_core/cpus').read_text())
    slow=cpus((pmu/'cpu_atom/cpus').read_text())
    if fast & slow or not slow:return
    for _ in range(90):
        p=game()
        if p:break
        time.sleep(2)
    else:return
    leader=int(p.name)
    allowed=os.sched_getaffinity(leader)&os.sched_getaffinity(0)
    fast &= allowed
    if len(fast)<4 or not slow & allowed:return
    hz=os.sysconf('SC_CLK_TCK')
    prev=sample(p)
    last=time.monotonic()
    streak={}
    done=set()
    goals={'BloodStrike.exe':0.55}
    if env.get('XAN_SUBMIT')=='1':goals['dxvk-submit']=0.05
    if env.get('XAN_CS')=='1':goals['dxvk-cs']=0.15
    for _ in range(180):
        time.sleep(2)
        if not p.exists():return
        current=sample(p)
        now=time.monotonic()
        for key,(name,ticks,mask) in current.items():
            if name in done or name not in goals:continue
            old=prev.get(key)
            eligible=eligible_mask(name,mask,allowed,slow)
            busy=eligible and old and old[2]==mask and ticks-old[1]>=goals[name]*hz*(now-last)
            streak[key]=streak.get(key,0)+1 if busy else 0
            if streak[key]<3:continue
            tid=key[0]
            if key not in sample(p) or os.sched_getaffinity(tid)!=mask:continue
            if not fast<=os.sched_getaffinity(leader):return
            os.sched_setaffinity(tid,fast)
            note(name,tid,sorted(mask),'->',sorted(os.sched_getaffinity(tid)))
            done.add(name)
        if done==set(goals):return
        prev,last=current,now

def start(env):
    if not configure(env):return
    def run(fn):
        try:fn(env)
        except (OSError,KeyError,ValueError,AttributeError,IndexError) as e:note(fn.__name__,e)
    for flag,fn in [('XAN_PREFETCH',warm),('XAN_PCORES',schedule)]:
        if env.get(flag)!='0':
            threading.Thread(target=run,args=(fn,),daemon=True).start()
