#!/usr/bin/env python3
"""Remove bundled application profiles after upstream GE patches are applied."""
import re
from pathlib import Path

path=Path(__file__).resolve().parents[1]/'dxvk/src/util/config/config.cpp'
source=path.read_text()
# There is no Blood Strike profile at the pinned DXVK revision.
if re.search(r'BloodStrike|3199170',source,re.I):
    raise SystemExit('Review the Blood Strike profile before pruning this revision.')
for name in ('g_profiles','g_deckProfiles','g_hashedProfiles'):
    pattern=r'  const static ProfileList '+name+r' = \{.*?\n  \};'
    source,count=re.subn(pattern,'  const static ProfileList '+name+' = {};',source,flags=re.S)
    # Also permit a repeat run.
    if not count and '  const static ProfileList '+name+' = {};' not in source:
        raise SystemExit('Unexpected DXVK profile declaration '+name)
path.write_text(source)
