#!/usr/bin/env bash
set -euo pipefail
audit_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$(realpath "$audit_dir/..")"
build_dir="$(realpath -m "$source_dir/../xan-proton-build")"
sdk_image="registry.gitlab.steamos.cloud/proton/steamrt4/sdk/x86_64:4.0.20260714.251823-0"
mkdir -p "$build_dir"
exec 9>"$build_dir/ge-slim-build.lock"
flock -n 9 || { echo "Slim build is already running."; exit 1; }
exec > >(tee -a "$build_dir/ge-slim-controller.log") 2>&1
finish_build() {
    status=$?
    echo "$status" > "$build_dir/controller-exit-code"
    echo "Slim controller finished with exit $status at $(date -Is)"
}
trap finish_build EXIT
echo "running" > "$build_dir/controller-exit-code"
echo "Preparing xan!Proton at $(date -Is)"
cd "$source_dir"
podman image exists "$sdk_image" || podman pull "$sdk_image"
prep_hash="$(sha256sum patches/protonprep-valve-staging.sh bloodstrike/*.patch bloodstrike/prune-dxvk-profiles.py | sha256sum | cut -d ' ' -f1)"
if [[ ! -f "$build_dir/prepared.sha256" ]] || [[ "$(cat "$build_dir/prepared.sha256")" != "$prep_hash" ]]; then
    podman run --rm -v "$source_dir:$source_dir" -w "$source_dir" "$sdk_image"         bash ./patches/protonprep-valve-staging.sh > "$build_dir/patches.log" 2>&1
    python3 bloodstrike/prune-dxvk-profiles.py
    echo "$prep_hash" > "$build_dir/prepared.sha256"
fi
git rev-parse HEAD > "$build_dir/source-commit.txt"
git submodule status --recursive > "$build_dir/submodules.txt"
git diff --binary > "$build_dir/local-changes.patch"
git -C dxvk diff --binary > "$build_dir/dxvk-changes.patch"
cd "$build_dir"
if ! python3 - "$build_dir/Makefile" "$source_dir" <<'CONFIG_CHECK'
import sys
from pathlib import Path
try:
    values={}
    for line in Path(sys.argv[1]).read_text().splitlines():
        key,sep,value=line.partition(':=')
        if sep:
            values[key.strip()]=value.strip()
except OSError:
    sys.exit(1)
expected={'SRCDIR':sys.argv[2],'BUILD_NAME':'xan-proton','TARGET_ARCH':'x86_64',
          'INTERNAL_TOOL_NAME':'xan-proton','CONTAINER_ENGINE':'podman'}
sys.exit(0 if all(values.get(k)==v for k,v in expected.items()) else 1)
CONFIG_CHECK
then
    "$source_dir/configure.sh" --build-name=xan-proton --container-engine=podman
else
    echo "Reusing the existing xan-proton configuration"
fi
xan_build_jobs="${XAN_BUILD_JOBS:-8}"
xan_make_target=redist
if [[ "${XAN_PACKAGE_ONLY:-0}" == 1 ]]; then
    xan_make_target=redist-only
fi
echo "Running $xan_make_target with $xan_build_jobs jobs at $(date -Is)"
if [[ -f "$build_dir/build.log" ]]; then
    mv "$build_dir/build.log" "$build_dir/build-$(date +%Y%m%d-%H%M%S).previous.log"
fi
nice -n 10 make -j"$xan_build_jobs" "$xan_make_target" > "$build_dir/build.log" 2>&1
echo "Build completed. Distribution artifacts are in $build_dir"

python3 "$source_dir/bloodstrike/verify-dist.py" "$build_dir/dist" > "$build_dir/package-check.json"
echo "Package checks passed."
