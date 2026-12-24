#!/usr/bin/env python3
"""Check required runtime files and requested package exclusions."""
import argparse
import json
import re
import runpy
import sys
from pathlib import Path

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('dist',type=Path)
args=parser.parse_args()
dist=args.dist.resolve()
required=[
    'xan_scene.py','xan_trace.py','xan_scheduler.py',
    'proton','utilities.py','filelock.py','toolmanifest.vdf','compatibilitytool.vdf',
    'files/bin/wine','files/bin/wineserver',
    'files/lib/wine/x86_64-windows/winepulse.drv',
    'files/lib/wine/x86_64-windows/winealsa.drv',
    'files/lib/wine/x86_64-windows/kernel32.dll',
    'files/lib/wine/i386-windows/kernel32.dll',
    'files/lib/wine/dxvk/x86_64-windows/d3d11.dll',
    'files/lib/wine/dxvk/x86_64-windows/dxgi.dll',
    'files/lib/wine/igdext/x86_64-windows/igdext64.dll',
]
for name in required:
    if not (dist/name).is_file():
        raise SystemExit('Required file missing: '+name)
for name in [
    'protonfixes','files/lib/wine/discord-rpc-bridge','files/lib/wine/nvapi',
    'files/lib/wine/nvidia-libs','files/lib/wine/d7vk','files/lib/wine/cnc-ddraw',
    'files/share/fex-emu','files/share/openxr','files/share/xalia',
    'files/share/wine/mono','files/share/wine/gecko','files/share/pyroveil',
    'files/share/vkbasalt','files/share/hdr-colorspace',
]:
    if (dist/name).exists():
        raise SystemExit('Excluded package component found: '+name)
for pattern in [
    'files/lib/**/nvcuda.dll','files/lib/**/winepipewire.drv','files/lib/**/libavcodec.so*',
    'files/lib/**/libavformat.so*','files/lib/**/libavutil.so*',
    'files/lib/**/libpiper.so*','files/lib/**/libvosk.so*',
    'files/lib/**/libsoup*.so*','files/lib/**/libsbc.so*',
]:
    matches=list(dist.glob(pattern))
    if matches:
        raise SystemExit('Excluded library found: '+str(matches[0]))
manifest=(dist/'compatibilitytool.vdf').read_text()
assert re.search(r'"display_name"\s+"xan!Proton"',manifest)
assert re.search(r'"xan-proton"\s*(?://[^\n]*)?\s*\{',manifest)
assert (dist/'version').read_text().split()[1]=='xan!Proton'
sys.path.insert(0,str(dist))
launcher=runpy.run_path(str(dist/'proton'),run_name='bloodstrike_package_check')
# Exercise the startup path without touching a real prefix.
from unittest.mock import Mock
compat = object.__new__(launcher['CompatData'])
compat.set_known_dll = Mock()
compat.setup_known_dlls()
compat.set_known_dll.assert_called_once_with('ddraw', False)
assert launcher['default_cpu_limit']=={}
assert launcher['fex_application_profiles']=={}
assert 'protonfixes' not in launcher
assert 'disablenvapi' in launcher['default_compat_config']()
print(json.dumps({'package_checks':'passed','required_files':len(required),
                  'directory':str(dist)},indent=2))
