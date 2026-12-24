"""Set a private, unique capture location for Blood Strike's DXVK instance."""
from pathlib import Path
import os,time

def configure(env):
    if env.get('SteamAppId')!='3199170' or env.get('XAN_TRACE','1')!='1':return
    root=Path(env['STEAM_COMPAT_DATA_PATH'])/'xan-traces'
    root.mkdir(exist_ok=True,mode=0o700)
    if sum(p.stat().st_size for p in root.glob('*/frames-*.csv'))>=512*1024**2:
        print('xan!Proton trace storage limit reached',flush=True)
        return
    folder=root/str(time.time_ns())
    folder.mkdir(mode=0o700)
    env['XAN_TRACE_DIR']='Z:'+str(folder).replace('/',chr(92))
    print('xan!Proton trace',folder,flush=True)
    if env.get('XAN_WINE_TRACE') == '1':
        env.setdefault('XAN_WINE_TRACE_DIR',str(folder))
