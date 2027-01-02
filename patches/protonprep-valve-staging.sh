#!/bin/bash

# patch functions
apply_patch() {
    local patch_path="$1"
    patch -Np1 < "$patch_path"
}

apply_all_in_dir() {
    local dir="$1"
    for patch in "$dir"/*.patch; do
        apply_patch "$patch"
    done
}

### (1) PREP SECTION ###

    # Wine-Mono is reset from its pinned release archive rather than a Git submodule.
    bash ./patches/wine-mono/prepare.sh || exit 1

    pushd dxvk
    git reset --hard HEAD
    git clean -xdf
    # Some patches touch the dxbc-spirv subproject, so reset it too.
    git submodule foreach --recursive 'git reset --hard HEAD && git clean -xdf'
    patch -Np1 < ../patches/dxvk/layered-overlay-dxvk.patch
    # Keep child-rendering backpressure from repeatedly recreating launcher swapchains.
    apply_patch "../patches/dxvk/dxvk-preserve-swapchain-on-acquire-backpressure.patch"
    apply_patch "../patches/dxvk/dxgi-defer-initial-fullscreen-for-probe-swapchains.patch"
    apply_patch "../patches/dxvk/dxgi-follow-d3d12-fullscreen-client-resizes.patch"
    # FFXIV: keep emulated fullscreen when focus moves to another window (#639).
    apply_patch "../patches/dxvk/dxgi-keep-fullscreen-on-focus-loss.patch"
    # Black Desert also needs the matching Wine activation compatibility patch below.
    apply_patch "../patches/dxvk/black-desert-keep-fullscreen-on-focus-loss.patch"
    # Assassin's Creed DX10: preserve fullscreen presentation across Alt+Tab.
    apply_patch "../patches/dxvk/assassins-creed-keep-fullscreen-on-focus-loss.patch"
    # Swapchain colorspace instance-extension support is upstream in DXVK 3c40ca1b.
    # Do not advertise HDR when Wine reports an SDR output, even with DXVK_HDR=1.
    apply_patch "../patches/dxvk/dxgi-respect-output-hdr-state.patch"
    # Query the active output by default instead of requiring an HDR opt-in.
    apply_patch "../patches/dxvk/dxgi-auto-detect-hdr.patch"
    # StarCraft II: avoid GPU hangs with D3D9 constant buffer streaming on Navi 10 (#790, #845).
    apply_patch "../patches/dxvk/starcraft2-disable-constant-buffer-streaming-on-navi10.patch"
    # Record the D3D11 texture mapping and UMA capabilities seen by the game.
    apply_patch "../patches/dxvk/d3d11-log-options2.patch"
    popd

    pushd d7vk
    git reset --hard HEAD
    git clean -xdf
    # Gabriel Knight 3: the software cursor leaves trails in the main menu (Flip didn't swap the buffers).
    apply_patch "../patches/d7vk/ddraw-swap-the-buffers-on-flip-with-an-emulated-front-buffer.patch"
    popd

    pushd cnc-ddraw
    git reset --hard HEAD
    git clean -xdf
    # Warcraft I and II: borderless instead of a mode change (picture shifted on Wayland), no window hooks in DOSBox.
    apply_patch "../patches/cnc-ddraw/config-add-warcraft-1-and-2-settings-for-wine.patch"
    # Diablo and Hellfire: their title screen and menus were white (never-drawn Storm dialogs), borderless as well.
    apply_patch "../patches/cnc-ddraw/ddraw-keep-storm-dialogs-drawn-on-wine.patch"
    apply_patch "../patches/cnc-ddraw/config-add-diablo-and-hellfire-settings-for-wine.patch"
    # Diablo and Hellfire: submenu items missing until hovered (Storm draws its controls only on an erase).
    apply_patch "../patches/cnc-ddraw/ddraw-ask-storm-dialogs-for-an-erase-on-wine.patch"
    # Diablo and Hellfire: small window and flickering menus after the intro, Battle.net screens included.
    apply_patch "../patches/cnc-ddraw/ddraw-show-storm-dialogs-through-the-game-window-on-wine.patch"
    # All cnc-ddraw games: renderer=auto uses Direct3D 9 (DXVK, Vulkan) instead of OpenGL.
    apply_patch "../patches/cnc-ddraw/renderer-prefer-direct3d9-on-proton.patch"
    popd

    pushd openvr
    git reset --hard HEAD
    git clean -xdf
    apply_patch "../patches/openvr/openvr-no-msvc-assumption.patch"
    popd

    pushd vkd3d-proton
    git reset --hard HEAD
    git clean -xdf
    # Some patches touch the nested dxbc-spirv subproject, so reset it too.
    git submodule foreach --recursive 'git reset --hard HEAD && git clean -xdf'
    echo "VKD3D-PROTON: prevent stalled present waits from deadlocking swapchain teardown"
    echo "VKD3D-PROTON: don't map the parent process image for engine detection (EAC untrusted file, Star Citizen/Hunt)"
    echo "VKD3D-PROTON: clamp wave size for Silent Hill: Townfall (GPU hang on wave64-only AMD GPUs, #1014)"
    echo "VKD3D-PROTON: dxbc-spirv: upstream boolean evaluation cache and fixes from 2026-11-28 (Black Desert shader compile hang, #1008)"
    echo "VKD3D-PROTON: dxbc-spirv: upstream fix for the cache above, 05f37887 (shader miscompiles in 11-15, #1032)"
    echo "VKD3D-PROTON: disable VK_EXT_descriptor_heap on NVIDIA's driver (black scene with only the HUD visible, vkd3d-proton#2872), PROTON_VKD3D_DESCRIPTOR_HEAP=1 keeps it"
    echo "VKD3D-PROTON: skip the present when Wine's managed swapchain has no free image (ARC Raiders crash on Wine-Wayland, #1141)"
    apply_all_in_dir "../patches/vkd3d-proton/"
    popd

    pushd dxvk-nvapi
    git reset --hard HEAD
    git clean -xdf
    popd

    pushd wineopenxr
    git checkout .
    git clean -xdf
    echo "WINEOPENXR: patch wineopenxr so it can be built as part of wine"
    apply_all_in_dir "../patches/wineopenxr/"
    popd

    pushd vklayers/low_latency_layer
    git reset --hard HEAD
    git clean -xdf
    echo "LOW_LATENCY_LAYER: use relative library path"
    # 0002/0003 are from an unmerged fork (oynqr/low_latency_layer); drop them once upstream has its own fix for its issue 39 (GPU hangs on RADV, #1118)
    echo "LOW_LATENCY_LAYER: -PENDING- only reuse timestamp command buffers once their submission completed"
    apply_all_in_dir "../../patches/low_latency_layer"
    popd

### END PREP SECTION ###

    git checkout steam_helper
    git checkout umu_helper

    echo "DISCORD: -DISCORD RPC BRIDGE- patch steam/umu helpers"
    apply_all_in_dir "patches/discordrpc/helpers"

    # Ubisoft games stayed "Running" in Steam after quitting: https://github.com/ValveSoftware/Proton/pull/10356
    echo "STEAM_HELPER: close Ubisoft Connect after the game exits"
    apply_all_in_dir "patches/steam_helper"

    git checkout -- \
        lsteamclient/Makefile.in \
        lsteamclient/gen_wrapper.py \
        lsteamclient/steam_input_manual.c \
        lsteamclient/steam_matchmaking_manual.c \
        lsteamclient/steamclient_main.c \
        lsteamclient/steamclient_private.h \
        lsteamclient/unix_private.h \
        lsteamclient/unixlib.cpp \
        lsteamclient/winISteamController.c \
        lsteamclient/winISteamInput.c

    echo "LSTEAMCLIENT: apply Steam Input and initialization fixes"
    apply_all_in_dir "patches/lsteamclient"

    git checkout -- \
        vrclient_x64/json_converter.cpp \
        vrclient_x64/unix_private.h \
        vrclient_x64/unixlib.cpp

    echo "VRCLIENT: apply build fixes"
    apply_all_in_dir "patches/vrclient"

### (2) WINE PATCHING ###

    pushd wine
    git reset --hard HEAD
    git clean -xdf

### (2-1) PROBLEMATIC COMMIT REVERT SECTION ###

# Bring back configure files. Staging uses them to regenerate fresh ones
# https://github.com/ValveSoftware/wine/commit/e813ca5771658b00875924ab88d525322e50d39f

    git revert --no-commit e813ca5771658b00875924ab88d525322e50d39f

### END PROBLEMATIC COMMIT REVERT SECTION ###

### (2-2) EM-11/WINE-WAYLAND PATCH SECTION ###

    # EM-11 5a1ae24b090b on Wine bleeding-edge 981e2f0b9007.
    # Import and exclusion details: wine-hotfixes/wine-wayland/README.md

    echo "WINE: -WINEOPENXR- copy files into wine"
    mkdir -p dlls/wineopenxr
    cp -R ../wineopenxr/* dlls/wineopenxr/

    echo "WINE: -CUSTOM- ETAASH WINE-WAYLAND+ PATCHES"
    apply_all_in_dir "../patches/wine-hotfixes/wine-wayland/"

    echo "WINE: -CUSTOM- ETAASH WINE-WAYLAND+ SNI SUPPORT"
    apply_patch "../patches/wine-hotfixes/em-fixups/0001-winewayland-add-SNI-tray-icons-and-native-context-me.patch"

    # Original work by Erhan Bilgili:
    # https://github.com/nanomatters/wine-wineland/tree/wineland_20260713-reorg
    echo "WINE: -CUSTOM- WINELAND CROSS-PROCESS CHILD RENDERING"
    apply_all_in_dir "../patches/wine-hotfixes/wineland-child-rendering/"

    echo "WINE: -CUSTOM- ETAASH WINE-WAYLAND+ FIXUPS"
    for patch in ../patches/wine-hotfixes/em-fixups/*.patch; do
        case "$patch" in
            */0001-winewayland-add-SNI-tray-icons-and-native-context-me.patch) ;;
            *) apply_patch "$patch" ;;
        esac
    done

### END EM-11/WINE-WAYLAND PATCH SECTION ###

### (2-3) WINE STAGING APPLY SECTION ###

    echo "WINE: -STAGING- applying staging patches"

    ../wine-staging/staging/patchinstall.py DESTDIR="." --all --no-autoconf\
    -W server-Signal_Thread \
    -W server-Stored_ACLs \
    -W server-File_Permissions \
    -W kernel32-CopyFileEx \
    -W dbghelp-Debug_Symbols \
    -W version-VerQueryValue \
    -W mf_http_support \
    -W ntdll-Serial_Port_Detection \
    -W server-PeekMessage \
    -W msxml3-FreeThreadedXMLHTTP60 \
    -W ntdll-ForceBottomUpAlloc \
    -W ntdll-NtDevicePath \
    -W user32-rawinput-mouse \
    -W user32-recursive-activation \
    -W d3dx9_36-D3DXStubs \
    -W wined3d-zero-inf-shaders \
    -W ntdll-RtlQueryPackageIdentity \
    -W vkd3d-latest \
    -W loader-KeyboardLayouts \
    -W ntdll-Syscall_Emulation \
    -W ntdll_reg_flush \
    -W ntdll-Hide_Wine_Exports \
    -W kernel32-Debugger \
    -W ntdll-ext4-case-folder \
    -W winex11-Window_Style \
    -W wininet-Cleanup \
    -W wintrust-WTHelperGetProvCertFromChain \
    -W winex11-ime-check-thread-data \
    -W winex11-Fixed-scancodes \
    -W winedevice-Default_Drivers \
    -W Staging

    # Manual sets use GE-rebased copies where their context overlaps our earlier patches.
    # A detailed list of why the above patches are disabled is listed below:

    # server-Signal_Thread - breaks steamclient for some games -- notably DBFZ
    # server-Stored_ACLs - requires ntdll-Junction_Points
    # server-File_Permissions - requires ntdll-Junction_Pointsv
    # kernel32-CopyFileEx - breaks various installers
    # dbghelp-Debug_Symbols - Ubisoft Connect games (3/3 I had installed and could test) will crash inside pe_load_debug_info function with this enabled
    # version-VerQueryValue - just a test and doesn't apply cleanly. not relevant for gaming
    # mf_http_support - disabled in favor of custom ffmpeg backend video playback solution
    # ntdll-Serial_Port_Detection - its mountmgr probe opens every /dev/ttyS*, ttyUSB*, ttyACM* without O_NOCTTY
    #   from winedevice.exe (a session leader without a terminal): the first one becomes its controlling tty and
    #   is hung up when the prefix shuts down, breaking the program that had it open (e.g. a Sinden lightgun's
    #   serial link to its driver: the gun stops working after each game)

    # server-PeekMessage - already applied
    # msxml3-FreeThreadedXMLHTTP60 - already applied
    # ntdll-ForceBottomUpAlloc - already applied
    # ntdll-NtDevicePath - already applied
    # user32-rawinput-mouse - already applied
    # user32-recursive-activation - already applied
    # d3dx9_36-D3DXStubs - already applied
    # wined3d-zero-inf-shaders - already applied
    # ntdll-RtlQueryPackageIdentity - already applied
    # vkd3d-latest - already applied
    # loader-KeyboardLayouts - already applied
    # ntdll-Syscall_Emulation - already applied
    # ntdll_reg_flush - already applied
    # wintrust-WTHelperGetProvCertFromChain - already applied by Wine upstream

    # ntdll-Hide_Wine_Exports - applied manually
    # kernel32-Debugger - applied manually
    # ntdll-ext4-case-folder - applied manually
    # winex11-Window_Style - applied manually
    # wininet-Cleanup - applied manually
    # Staging - applied manually
    # winex11-ime-check-thread-data - applied manually, needed rebase
    # winex11-Fixed-scancodes - applied manually, needed rebase
    # winedevice-Default_Drivers - applied manually, tests rebased onto upstream ntoskrnl changes

    # winex11-WM_WINDOWPOSCHANGING - Causes origin to freeze -- currently also disabled in upstream staging
    # ntdll-Junction_Points - breaks CEG drm -- currently also disabled in upstream staging
    # shell32-Progress_Dialog - relies on kernel32-CopyFileEx -- currently also disabled in upstream staging
    # shell32-ACE_Viewer - adds a UI tab, not needed, relies on kernel32-CopyFileEx -- currently also disabled in upstream staging
    # dinput-joy-mappings - disabled in favor of proton's gamepad patches -- currently also disabled in upstream staging
    # mfplat-streaming-support -- interferes with proton's mfplat -- currently also disabled in upstream staging
    # wined3d-SWVP-shaders -- interferes with proton's wined3d -- currently also disabled in upstream staging
    # wined3d-Indexed_Vertex_Blending -- interferes with proton's wined3d -- currently also disabled in upstream staging

    echo "WINE: -STAGING- winedevice-Default_Drivers manually applied"
    apply_all_in_dir "../patches/wine-hotfixes/wine-staging/winedevice-Default_Drivers/"

    echo "WINE: -STAGING- ntdll-Hide_Wine_Exports manually applied"
    apply_all_in_dir "../patches/wine-hotfixes/wine-staging/ntdll-Hide_Wine_Exports/"

    echo "WINE: -STAGING- kernel32-Debugger manually applied"
    apply_all_in_dir "../patches/wine-hotfixes/wine-staging/kernel32-Debugger/"

    echo "WINE: -STAGING- ntdll-ext4-case-folder manually applied"
    apply_all_in_dir "../patches/wine-hotfixes/wine-staging/ntdll-ext4-case-folder/"

    echo "WINE: -STAGING- winex11-Window_Style manually applied"
    apply_all_in_dir "../patches/wine-hotfixes/wine-staging/winex11-Window_Style/"

    echo "WINE: -STAGING- wininet-Cleanup manually applied"
    # Skip 0005: it makes HTTP_ADDREQ_FLAG_REPLACE fail for headers not yet
    # present, while Windows 10 adds them. TLOU Part II adds Content-Type and
    # Authorization that way, so its leaderboard requests were sent without
    # them and rejected (403).
    # https://github.com/GloriousEggroll/proton-ge-custom/issues/463
    apply_patch "../wine-staging/patches/wininet-Cleanup/0001-wininet-tests-Add-more-tests-for-cookies.patch"
    apply_patch "../wine-staging/patches/wininet-Cleanup/0002-wininet-tests-Test-auth-credential-reusage-with-host.patch"
    apply_patch "../wine-staging/patches/wininet-Cleanup/0003-wininet-tests-Check-cookie-behaviour-when-overriding.patch"
    apply_patch "../wine-staging/patches/wininet-Cleanup/0004-wininet-Strip-filename-if-no-path-is-set-in-cookie.patch"

    echo "WINE: -STAGING- Staging manually applied"
    apply_all_in_dir "../wine-staging/patches/Staging/"

    echo "WINE: -STAGING- winex11-ime-check-thread-data manually applied"
    apply_all_in_dir "../patches/wine-hotfixes/wine-staging/winex11-ime-check-thread-data/"

    echo "WINE: -STAGING- winex11-Fixed-scancodes manually applied"
    apply_all_in_dir "../patches/wine-hotfixes/wine-staging/winex11-Fixed-scancodes/"

    echo "WINE: -STAGING- comctl32_animate_avi cleanup -Werror"
    apply_all_in_dir "../patches/wine-hotfixes/wine-staging/comctl32_animate_avi/"

    echo "WINE: -STAGING- d3drm-starwars cleanup -Werror"
    apply_all_in_dir "../patches/wine-hotfixes/wine-staging/d3drm-starwars/"

    echo "WINE: -STAGING- windowscodecs-TIFF_Support cleanup -Werror"
    apply_all_in_dir "../patches/wine-hotfixes/wine-staging/windowscodecs-TIFF_Support/"

    echo "WINE: -STAGING- mmsystem.dll16-MIDIHDR_Refcount cleanup -Werror"
    apply_all_in_dir "../patches/wine-hotfixes/wine-staging/mmsystem.dll16-MIDIHDR_Refcount/"


### END WINE STAGING APPLY SECTION ###

### (2-4) GAME PATCH SECTION ###

    echo "WINE: -GAME FIXES- assetto corsa hud fix"
    apply_patch "../patches/game-patches/assettocorsa-hud.patch"

    echo "WINE: -GAME FIXES- add file search workaround hack for Phantasy Star Online 2 (WINE_NO_OPEN_FILE_SEARCH)"
    apply_patch "../patches/game-patches/pso2_hack.patch"

    echo "WINE: -GAME FIXES- add set current directory workaround for Vanguard Saga of Heroes"
    apply_patch "../patches/game-patches/vgsoh.patch"

    echo "WINE: -GAME FIXES- add fixes for star citizen"
    apply_patch "../patches/game-patches/silence-starcitizen-unsupported-os.patch"
    apply_patch "../patches/game-patches/eac_60101_timeout.patch"

    echo "WINE: -GAME FIXES- add TBH: Task Bar Hero fixes"
    apply_patch "../patches/game-patches/layered-overlay-wine.patch"
    apply_patch "../patches/game-patches/layered-overlay-direct-present.patch"

    # multi-process-launcher-x11-fallback.patch is intentionally disabled.
    # Wine-Wayland now renders cross-process launcher windows directly.

    echo "WINE: -GAME FIXES- add fixes Guilty Gear Accent Core Plus R intro video (win32u related)"
    apply_patch "../patches/game-patches/0001-win32u-Avoid-zero-WM_ACTIVATEAPP-lparam-on-first-for.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/721
    echo "WINE: -GAME FIXES- keep Black Desert fullscreen on focus loss"
    apply_patch "../patches/game-patches/black-desert-keep-fullscreen-on-focus-loss.patch"

    echo "WINE: -GAME FIXES- make MapleStory launch: avoid NULL deref in CharPrevA/CharPrevExA"
    apply_patch "../patches/game-patches/maplestory-kernelbase-charprev-null.patch"

    echo "WINE: -GAME FIXES- make MapleStory launch: accept SPI_SETSTICKYKEYS/SPI_SETFILTERKEYS"
    apply_patch "../patches/game-patches/maplestory-spi-stickykeys-filterkeys.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/736
    echo "WINE: -GAME FIXES- allow AI LIMIT DX12 to reuse its packaged compute shaders"
    apply_patch "../patches/game-patches/ai-limit-dx12-compute-shader-fallback.patch"

    # Original CPU detection diagnosis and fix by LuigoAlma:
    # https://www.reddit.com/r/Amd/comments/dr5f0b/comment/f6q2krp/
    echo "WINE: -GAME FIXES- fix Max Payne JPEG loading on modern CPUs"
    apply_patch "../patches/game-patches/max-payne-cpu-detection.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/587
    # https://bugs.winehq.org/show_bug.cgi?id=60296
    echo "WINE: -GAME FIXES- restore Return to Krondor text bitmap readback"
    apply_patch "../patches/game-patches/return-to-krondor-text-bitmap-readback.patch"

    echo "WINE: -GAME FIXES- repair NASCAR 25 protected loader state"
    apply_patch "../patches/game-patches/nascar25-protector.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/847
    # Original fix by mkrsym1 in dawn-winery/wine-dwproton (ecedc3e2d6d2)
    echo "WINE: -GAME FIXES- call DriverEntry with a kernel-mode return address for ACE anti-cheat"
    apply_patch "../patches/game-patches/ace-driverentry-kernel-return-address.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/847
    # ACE-CORE driver fixes by NelloKudo in dawn-winery/wine-dwproton
    # (4ef68081d5, 6a06ad015f, e7942574f6, 532d18e79a)
    echo "WINE: -GAME FIXES- add ntoskrnl MmCopyMemory, ServiceKeyName, MDL view and PsGetContextThread fixes for ACE anti-cheat"
    apply_patch "../patches/game-patches/ace-ntoskrnl-mmcopymemory-stub.patch"
    apply_patch "../patches/game-patches/ace-ntoskrnl-service-key-name.patch"
    apply_patch "../patches/game-patches/ace-ntoskrnl-keep-mdl-section-views-mapped.patch"
    apply_patch "../patches/game-patches/ace-ntoskrnl-psgetcontextthread-thunk.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/847
    # ACE-CORE fails DriverEntry unless lsass.exe is running. Backported in
    # CachyOS/wine-cachyos (3b0c6a64ba, b1fbd12dd0); drop with the Wine 12 rebase.
    echo "WINE: -GAME FIXES- add and start an lsass.exe SamSs service stub for ACE anti-cheat"
    apply_patch "../patches/game-patches/ace-lsass-samss-service-stub.patch"
    apply_patch "../patches/game-patches/ace-wineboot-start-samss-service.patch"

    # World of Warcraft speaks "<bookmark mark='Start'/>text<bookmark mark='End'/>" through SAPI
    # and needs the bookmark events (with winePlatformTTS=1). Only what WoW uses is implemented.
    echo "WINE: -GAME FIXES- add SAPI voice events and SAPI XML bookmarks for World of Warcraft text to speech"
    apply_patch "../patches/game-patches/wow-sapi-voice-events.patch"
    apply_patch "../patches/game-patches/wow-sapi-xml-bookmarks.patch"
    apply_patch "../patches/game-patches/wow-protontts-bookmarks-and-silence.patch"
    apply_patch "../patches/game-patches/wow-protontts-reused-voice-hang.patch"

### END GAME PATCH SECTION ###

### (2-5) WINE HOTFIX/BACKPORT SECTION ###
    echo "WINE: -HOTFIX- Fix Smart Tee negotiation and V4L WoW64 media type marshaling"
    apply_all_in_dir "../patches/wine-hotfixes/qcap-dshow-fixes/"

    echo "WINE: -HOTFIX- Pump thread user messages during synchronous URLMon binds"
    apply_patch "../patches/wine-hotfixes/pending/urlmon-pump-thread-user-messages-during-synchronous-bind.patch"

    echo "WINE: -HOTFIX- Initialize the SQM client machine identifier"
    apply_patch "../patches/wine-hotfixes/pending/wineboot-create-sqm-machine-id.patch"

    echo "WINE: -HOTFIX- Preserve PFX machine-keyset provider metadata"
    apply_patch "../patches/wine-hotfixes/pending/crypt32-pfx-record-machine-keyset-in-prov-info.patch"

    echo "WINE: -HOTFIX- Record the PFX container's actual key spec"
    apply_patch "../patches/wine-hotfixes/pending/crypt32-pfx-use-the-container-key-spec.patch"

    echo "WINE: -HOTFIX- Reject unsupported NCrypt-only private-key requests"
    apply_patch "../patches/wine-hotfixes/pending/crypt32-reject-ncrypt-only-private-keys.patch"

    # The CA certificate file was closed twice, which could close another thread's descriptor: two ntsync events shared one then, and World of Warcraft stayed open after its window was closed
    echo "WINE: -PENDING- crypt32: don't close the certificate file twice"
    apply_patch "../patches/wine-hotfixes/pending/crypt32-dont-close-the-certificate-file-twice.patch"

    # Call of Duty: Black Ops III black screen on HPET clocksource systems (ValveSoftware/Proton#864)
    echo "WINE: -HOTFIX- Use a coarse monotonic clock for Black Ops III"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-use-coarse-monotonic-clock-for-bo3.patch"

    # Call of Duty: broken audio (Modern Warfare remasters) and speed-ups (also Infinite Warfare) when one CPU's TSC is out of sync
    echo "WINE: -HOTFIX- Keep some Call of Duty games off CPUs with an unsynced TSC"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-avoid-cpus-with-an-unsynced-tsc-for-call-of-duty.patch"

    echo "WINE: -HOTFIX- Support SHA-256 certificate hash properties for MTA"
    apply_patch "../patches/wine-hotfixes/mta-certificate/0001-crypt32-support-sha256-certificate-properties.patch"

    echo "WINE: -HOTFIX- Register Direct2D Tint effect properties for Le Mans Ultimate"
    apply_patch "../patches/wine-hotfixes/pending/d2d1-register-tint-effect.patch"

    echo "WINE: -HOTFIX- Render Direct2D sprites, Tint output and layers for Le Mans Ultimate"
    apply_patch "../patches/wine-hotfixes/pending/d2d1-render-bitmap-sprites-tint-and-layers.patch"

    echo "WINE: -HOTFIX- Isolate Direct2D target clips for Le Mans Ultimate text rendering"
    apply_patch "../patches/wine-hotfixes/pending/d2d1-isolate-target-clip-stacks.patch"

    echo "WINE: -HOTFIX- Add GetFileVersionInfoByHandle version export stub"
    apply_patch "../patches/wine-hotfixes/pending/version-GetFileVersionInfoByHandle-stub.patch"

    echo "WINE: -HOTFIX- Read version info from the native file when a builtin is mapped in its place (Atomfall AGS/HDR)"
    apply_patch "../patches/wine-hotfixes/pending/kernelbase-version-info-read-native-file-for-builtin.patch"

    echo "WINE: -HOTFIX- Validate Winsock connect address arguments"
    apply_patch "../patches/wine-hotfixes/pending/ws2_32-validate-connect-address.patch"

    echo "WINE: -HOTFIX- Refresh system power status without blocking game threads on ACPI"
    apply_patch "../patches/wine-hotfixes/pending/kernel32-refresh-power-status-asynchronously.patch"

    echo "WINE: -HOTFIX- Fall back when GnuTLS lacks NO_SHUFFLE_EXTENSIONS"
    apply_patch "../patches/wine-hotfixes/pending/secur32-fallback-without-no-shuffle-extensions.patch"

    echo "WINE: -HOTFIX- Backport schannel SECBUFFER_MISSING size fix for incomplete TLS records (upstream 9aee0e71, 35b1e7eb)"
    apply_patch "../patches/wine-hotfixes/pending/secur32-schannel-fix-incomplete-message-missing-size.patch"

    echo "WINE: -HOTFIX- Preserve driver-reported OpenGL GPU identity"
    apply_patch "../patches/wine-hotfixes/pending/wined3d-preserve-runtime-opengl-gpu-description.patch"

    echo "WINE: -HOTFIX- Keep Steam's OpenGL overlay on visual-compatible X11 drawables"
    apply_patch "../patches/wine-hotfixes/pending/winex11-use-x11-drawables-for-steam-opengl-overlay.patch"

    echo "WINE: -HOTFIX- Keep Forza background windows unmapped on wlroots"
    apply_patch "../patches/wine-hotfixes/pending/winex11-keep-forza-background-windows-unmapped-on-wlroots.patch"

    echo "WINE: -HOTFIX- Reconcile unsupported minimization on xwayland-satellite"
    apply_patch "../patches/wine-hotfixes/pending/winex11-handle-unsupported-minimization-on-satellite.patch"

    echo "WINE: -HOTFIX- winex11: don't wait for the pointer grab with a sent message pending (Arknights: Endfield web view freezes the desktop)"
    apply_patch "../patches/wine-hotfixes/pending/winex11-bound-pointer-grab-wait.patch"

    echo "WINE: -HOTFIX- Do not paint off-desktop minimized frames into retained host windows"
    apply_patch "../patches/wine-hotfixes/pending/server-clip-off-desktop-minimized-window-paint.patch"

    echo "WINE: -HOTFIX- Share selected cursor images across processes"
    apply_patch "../patches/wine-hotfixes/pending/win32u-share-selected-cursors-across-processes.patch"

    echo "WINE: -HOTFIX- Share resource cursors when they are created (Rockstar overlay cursor)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-share-resource-cursors-at-creation.patch"

    echo "WINE: -HOTFIX- Limit the extra Vulkan swapchain image workaround to DOOM"
    apply_patch "../patches/wine-hotfixes/pending/win32u-limit-extra-swapchain-image-to-doom.patch"

    echo "WINE: -HOTFIX- Use three-image presentation modes for Hades on Wayland"
    apply_patch "../patches/wine-hotfixes/pending/win32u-use-three-image-present-modes-for-hades-wayland.patch"

    echo "WINE: -HOTFIX- Use three-image presentation modes for Path of Exile on Wayland"
    apply_patch "../patches/wine-hotfixes/pending/win32u-use-three-image-present-modes-for-path-of-exile.patch"

    echo "WINE: -HOTFIX- Retry virtual allocations with effective bounds after clearing native mappings"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-retry-native-view-allocation-with-effective-range.patch"

    # https://gitlab.winehq.org/wine/wine/-/commit/f4c5b04148db5fc4e5265beec461d3b7d9f4a789
    echo "WINE: -HOTFIX- Reserve top-down space for large-address-aware WoW64 applications"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-reserve-top-down-space-for-large-address-aware-wow64.patch"

    # The NVIDIA driver maps 4G + 2M at the first free address from 0x200000000 for the Vulkan extensions DLSS needs;
    # bottom-up allocation (ntdll-ForceBottomUpAlloc) can fill that range (DLSS in Star Citizen, #460).
    echo "WINE: -HOTFIX- Keep the address range the NVIDIA driver reserves for DLSS free"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-keep-nvidia-dlss-address-range-free.patch"

    echo "WINE: -HOTFIX- Remove redundant packed-code split locks"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-remove-redundant-packed-split-lock.patch"

    # Publish process-exit state before pending I/O APCs can take orphaned locks.
    apply_patch "../patches/wine-hotfixes/pending/ntdll-block-apcs-until-process-exit-state-is-set.patch"

    # Richard Burns Rally (RSF) closes a kill-on-close job it's in when quitting,
    # which frees its handle table while wineserver is still using it.
    echo "WINE: -HOTFIX- Don't touch a freed handle table in close_handle() (Richard Burns Rally exit)"
    apply_patch "../patches/wine-hotfixes/pending/server-dont-touch-freed-handle-table-in-close-handle.patch"

    # https://gitlab.winehq.org/wine/wine/-/commit/a31ec8da9572672e04ae46792a398da942649875
    echo "WINE: -HOTFIX- Prefer native non-Microsoft DLLs using version resources"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-prefer-native-version-resource-heuristics.patch"

    echo "WINE: -HOTFIX- Keep builtin AMD AGS ahead of the native-version heuristic"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-keep-builtin-amd-ags-ahead-of-version-heuristic.patch"

### END WINE HOTFIX/BACKPORT SECTION ###

### (2-6) WINE PENDING UPSTREAM SECTION ###

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/531
    # https://gitlab.winehq.org/wine/wine/-/merge_requests/10889 (Aaron Yourk)
    echo "WINE: -BACKPORT- Recreate stale OLE clipboard windows after STA thread exit"
    apply_patch "../patches/wine-hotfixes/pending/ole32-clipboard-stale-handle-1-tests.patch"
    apply_patch "../patches/wine-hotfixes/pending/ole32-clipboard-stale-handle-2-fix.patch"

    # https://github.com/Frogging-Family/wine-tkg-git/commit/ca0daac62037be72ae5dd7bf87c705c989eba2cb
    echo "WINE: -PENDING- unity crash hotfix"
    apply_patch "../patches/wine-hotfixes/pending/unity_crash_hotfix.patch"

    # llvm-libc: kernel thread ID and no _r_debug warning, neither changes glibc builds
    echo "WINE: llvm-libc support"
    apply_all_in_dir "../patches/wine-hotfixes/llvm-libc"

    # https://bugs.winehq.org/show_bug.cgi?id=58476
    echo "WINE: -PENDING- RegGetValueW dwFlags hotfix (R.E.A.L VR mod)"
    apply_patch "../patches/wine-hotfixes/pending/registry_RRF_RT_REG_SZ-RRF_RT_REG_EXPAND_SZ.patch"

    echo "WINE: -PENDING- ncrypt: NCryptDecrypt implementation (PSN Login for Ghost of Tsushima)"
    apply_patch "../patches/wine-hotfixes/pending/NCryptDecrypt_implementation.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/433
    echo "WINE: -PENDING- add Duet Knight Abyss fixes"
    apply_patch "../patches/wine-hotfixes/pending/0009-HACK-kernel32-Spoof-GetProcAddress-of-KiUserApcDispa.patch"

    # Import upstream icuu forwarders patches to fix broken GoW2Hollow_Setup.exe for Gears of War 2 Hollow
    echo "WINE: -PENDING-  Import upstream icuu forwarders patches to fix broken GoW2Hollow_Setup.exe for Gears of War 2 Hollow"
    apply_patch "../patches/wine-hotfixes/pending/icuuc-icuin-forwarder-dlls.patch"


    # Separate OpenXR steam reliance
    # https://github.com/GloriousEggroll/proton-ge-custom/issues/214
    echo "WINE: -PENDING- add OpenXR patches"
    apply_patch "../patches/wine-hotfixes/pending/0001-decouple-wineopenxr-from-steamvr-and-integrate-it-in.patch"

    echo "WINE: -CUSTOM- Dynamically relocate .exes, improving compatibility with modding / hooking tools"
    apply_patch "../patches/wine-hotfixes/pending/0001-server-Dynamically-relocate-.exes-by-default-too.patch"
    apply_patch "../patches/wine-hotfixes/pending/0002-ntdll-allow-disabling-executable-ASLR.patch"

    # 0001 above also stopped relocating DLLs that have code but no relocation table: winepulse.drv, winealsa.drv and 13 more 64-bit
    # modules were loaded at 0x180000000 since, where Atelier Yumia's heap would go; it lands out of the game's reach instead (#1127)
    echo "WINE: -CUSTOM- Dynamically relocate DLLs without a relocation table again, as upstream does"
    apply_patch "../patches/wine-hotfixes/pending/server-relocate-dlls-without-relocation-table.patch"

### END WINE PENDING UPSTREAM SECTION ###


### (2-7) PROTON-GE ADDITIONAL CUSTOM PATCHES ###

    echo "WINE: Add an env variable to override channel count in winealsa"
    apply_patch "../patches/proton/winealsa-override-channel-count.patch"

    echo "WINE: -FSR- fullscreen hack fsr patch"
    apply_patch "../patches/proton/0001-fshack-Implement-AMD-FSR-upscaler-for-fullscreen-hac.patch"

    echo "WINE: Implement NtGdiDdDDIQueryAdapterInfo cases required for some games"
    apply_patch "../patches/proton/0001-win32u-Implement-NtGdiDdDDIQueryAdapterInfo-cases.patch"

    echo "WINE: -Nvidia Reflex- Support VK_NV_low_latency2"
    apply_patch "../patches/proton/83-nv_low_latency_wine.patch"

    echo "WINE: -CUSTOM- Add nls to tools"
    apply_patch "../patches/proton/build_failure_prevention-add-nls.patch"

    # WineHQ #52719: preserve seconds and hundredths in cmd batch files.
    apply_patch "../patches/proton/wine-cmd-time.patch"

    echo "WINE: -CUSTOM- Add WINE_NO_WM_DECORATION option to disable window decorations so that borders behave properly"
    apply_patch "../patches/proton/0001-win32u-add-env-switch-to-disable-wm-decorations.patch"

    # https://steamcommunity.com/app/2074920/discussions/0/604168604057160448/
    echo "WINE: --CUSTOM-- add WINE_HOSTBLOCK envvar to allow working around some problematic anticheats (notably eac)"
    apply_patch "../patches/proton/wine_host_block_envvar.patch"

    echo "WINE: add optiscaler patch"
    apply_patch "../patches/proton/0001-HACK-kernelbase-allow-overriding-dlls-for-DLSS-XeSS-.patch"
    apply_patch "../patches/proton/0002-HACK-ntdll-add-optiscaler-inection-hack.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/875
    echo "WINE: redirect NVIDIA Streamline dlls for PROTON_STREAMLINE_UPGRADE"
    apply_patch "../patches/proton/0003-HACK-ntdll-redirect-streamline-dlls-for-upgrade.patch"

    # https://github.com/CachyOS/proton-cachyos/commit/e4c615b7393761b62914425933a25a6a600bb7ae
    # by Noel Knubel, file unchanged. FSR4_MODEL (or PROTON_FSR4_MODEL) = fp8, int8, int8_lite or int8_rdna2;
    # int8_lite needs an FSR 4.1.2+ amdxcffx64.dll. Requested in #874.
    echo "WINE: -FSR4- select the FSR4 model with FSR4_MODEL"
    apply_patch "../patches/proton/fsr4-model-select.patch"

    # FSR4_MODEL=int8 with DXIL_SPIRV_CONFIG=wmma_rdna3_workaround still gave the FP8 model on RDNA3 (#1074)
    echo "WINE: -FSR4- don't report the emulated FP8 where FSR4_MODEL asks for an INT8 model"
    apply_patch "../patches/proton/fsr4-model-int8-without-emulated-fp8.patch"

    # AMD's FSR 4 frame generation provider only sets up ML frame generation on Windows 11 (#1103)
    echo "WINE: -FSR4- report Windows 11 to the FSR 4 frame generation provider"
    apply_patch "../patches/proton/fsr4-report-windows-11-to-the-frame-generation-provider.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/pull/759
    echo "WINE: -PERF- read QueryPerformanceCounter from the TSC in user mode (DCS World: 39 -> 62 FPS)"
    apply_patch "../patches/proton/0001-ntdll-Read-QueryPerformanceCounter-from-the-TSC-in-us.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/873
    echo "WINE: only check the kernel clocksource for QPC at start-up (P5R Reloaded-II mods crash)"
    apply_patch "../patches/proton/0002-ntdll-Only-read-the-kernel-clocksource-for-QPC-at-start-up.patch"

    echo "WINE: implement IOCTL_SERIAL_GET_DTRRTS (Qt serial device tools, e.g. MOZA Cockpit)"
    apply_patch "../patches/proton/0001-ntdll-Implement-IOCTL_SERIAL_GET_DTRRTS-for-serial-dev.patch"

    echo "WINE: -HOTFIX- Implement GE-Proton ffmpeg + winedmo only video playback rework patches"
    apply_all_in_dir "../patches/ge-video-rework/"

    # https://github.com/xzn/proton-ds5-haptic
    # Includes default VitaPad-to-DS4 translation (issue #691).
    echo "WINE: -HOTFIX- Add proton DS5 patches"
    for patch in ../patches/proton-ds5-haptic/*.patch; do
        apply_patch "$patch"
    done

    echo "WINE: expose mapped Switch Pro controllers as Xbox when Steam Input is disabled"
    apply_patch "../patches/wine-hotfixes/pending/winebus-switch-pro-xinput-identity.patch"

    echo "WINE: expose native DualSense Edge as DualSense for Diablo IV"
    apply_patch "../patches/wine-hotfixes/pending/winebus-diablo-iv-dualsense-edge-identity.patch"

    echo "WINE: expose Bluetooth DualSense controllers as USB when Steam Input is disabled"
    apply_patch "../patches/wine-hotfixes/pending/winebus-expose-bluetooth-dualsense-as-usb.patch"

    echo "WINE: send DualSense haptics and speaker audio to Bluetooth controllers"
    apply_patch "../patches/wine-hotfixes/pending/winepulse-bluetooth-dualsense-haptics.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/1003
    echo "WINE: count Bluetooth DualSense input reports for the DS4 and USB spoofs (held buttons released in God of War)"
    apply_patch "../patches/wine-hotfixes/pending/winebus-count-bluetooth-dualsense-input-reports.patch"
    apply_patch "../patches/wine-hotfixes/pending/winebus-repeat-late-bluetooth-sony-reports.patch"

    echo "WINE: -HOTFIX- ntdll: skip needless wake in RtlReleaseSRWLockShared (ValveSoftware/wine#367)"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-srwlock-skip-needless-shared-release-wake.patch"

    # https://bugs.winehq.org/show_bug.cgi?id=60589
    # https://gitlab.winehq.org/wine/wine/-/merge_requests/12472
    echo "WINE: -HOTFIX- ntdll: reuse free blocks of partially used LFH groups (EVE Online heap growth)"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-heap-reuse-free-blocks-of-partially-used-lfh-groups.patch"

    # https://github.com/ValveSoftware/Proton/issues/8072
    # https://bugs.winehq.org/show_bug.cgi?id=60523
    echo "WINE: -GAME FIXES- ntdll: don't leave a stale alert after a raced RtlWaitOnAddress() timeout (Space Marine 2 mid-mission crash)"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-take-in-flight-alert-when-wait-on-address-times-out.patch"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-tests-wait-on-address-wake-racing-timeout.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/870
    echo "WINE: -GAME FIXES- ntdll: run NCSOFT PURPLE's VMProtect-packed purple-agent.exe in new WoW64 mode (Initialization Error 1)"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-run-purple-agent-in-new-wow64-mode.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/870
    echo "WINE: -GAME FIXES- cmd: make CHOICE /T time out on console input (NCSOFT PURPLE post-update restart hang)"
    apply_patch "../patches/wine-hotfixes/pending/cmd-make-choice-timeout-work-on-console-input.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/837
    echo "WINE: -GAME FIXES- win32u: release swapchain images presented to hidden windows instead of blocking the host present (RuneScape Vulkan on winewayland)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-release-images-presented-to-hidden-windows.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/837
    echo "WINE: -GAME FIXES- win32u: report B8G8R8A8_UNORM as the first surface format like Windows drivers (RuneScape washed-out colors)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-report-b8g8r8a8-unorm-surface-format-first.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/898
    # https://github.com/GloriousEggroll/proton-ge-custom/issues/916
    echo "WINE: -HDR- win32u: prefer the native HDR10/scRGB colorspace when the host supports it (oversaturated MangoHud/Steam overlay in HDR on KWin 6.8)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-prefer-native-hdr-colorspace-for-host-layers.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/798
    echo "WINE: -WAYLAND- winewayland: fix win_data locking in the IME text input paths (freeze when using Fcitx5 with WAYLANDDRV_IME=1)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-fix-win-data-locking-in-ime-text-input.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/908
    echo "WINE: -WAYLAND- winewayland: don't take the USER lock under win_data from client surface callbacks, post WM_CANCELMODE on keyboard leave (Galaxy Idle Clicker freeze and exit hang)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-avoid-user-lock-under-win-data-in-client-surface-callbacks.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/852
    echo "WINE: -GAME FIXES- winewayland: advertise the OpenVR/OpenXR Vulkan device pseudo-extensions like winex11 (DXVK/vkd3d device creation fails on Wayland with an OpenXR runtime installed)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-advertise-openvr-openxr-device-extensions.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/919
    echo "WINE: -WAYLAND- winewayland: animate animated cursors (game cursors static on Wine-Wayland, The Sims 3)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-animate-animated-cursors.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/899
    echo "WINE: -GAME FIXES- rtworkq: don't hold queues_section while shutting down the system queues (MFShutdown deadlock, Kingdom Hearts 358/2 Days port hangs after the first cutscene)"
    apply_patch "../patches/wine-hotfixes/pending/rtworkq-dont-hold-queues-section-during-system-queue-shutdown.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/521
    echo "WINE: -GAME FIXES- dsound: keep the high quality resampler for any number of buffers (BGM crackles after voice lines in Liarsoft codeX RScript games)"
    apply_patch "../patches/wine-hotfixes/pending/dsound-keep-hq-resampler-for-any-buffer-count.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/881
    echo "WINE: -HOTFIX- win32u: defer destroying NVIDIA Wayland host Vulkan instances while another is alive (NVIDIA driver clears its global libwayland table, EA app crash on winewayland)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-defer-nvidia-wayland-host-instance-destroy.patch"

    # https://bugs.winehq.org/show_bug.cgi?id=60417
    # https://bugs.winehq.org/show_bug.cgi?id=60524
    echo "WINE: -PENDING- server: abandon an ntsync mutex whose handle was closed while it was owned or in use"
    apply_patch "../patches/wine-hotfixes/pending/server-keep-owned-ntsync-mutex-until-owner-releases-or-dies.patch"
    apply_patch "../patches/wine-hotfixes/pending/server-keep-in-process-mutex-closed-while-in-use.patch"
    apply_patch "../patches/wine-hotfixes/pending/kernel32-tests-abandon-mutex-acquired-after-close.patch"

    # Bluetooth LE GATT and WinRT BLE (Zwift, Rouvy trainers). winebth.sys stays disabled
    # unless PROTON_ENABLE_WINEBTH=1. https://github.com/GloriousEggroll/proton-ge-custom/issues/814
    # https://github.com/evanjt/wine
    echo "WINE: -HOTFIX- Add Bluetooth LE GATT and WinRT BLE support"
    apply_all_in_dir "../patches/wine-hotfixes/bluetooth-le/"

    # https://github.com/jegglest/proton-je/blob/je-11.0/docs-je/killed-thread-stacks.md
    echo "WINE: -PENDING- ntdll: free the TEB and stacks of a thread killed by another thread (Helldivers 2 memory growth)"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-free-teb-and-stacks-of-killed-threads.patch"
    apply_patch "../patches/wine-hotfixes/pending/kernel32-tests-killed-thread-stack-freed.patch"

    # NtCreateThreadEx() fails with STATUS_INVALID_CID when the server drains a stale fd
    echo "WINE: -PENDING- server: keep the request's status when receive_fd() drops a stale fd (spurious thread creation failures)"
    apply_patch "../patches/wine-hotfixes/pending/server-keep-request-status-when-dropping-stale-fd.patch"

    # The killed-thread freeing (#917 follow-up) can put a TEB on its list twice
    echo "WINE: -PENDING- ntdll: don't queue a killed thread twice for freeing (double free under thread churn)"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-dont-queue-a-killed-thread-twice.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/937
    apply_patch "../patches/wine-hotfixes/pending/winewayland-use-steam-app-id-as-app-id.patch"

    # https://github.com/ValveSoftware/Proton/issues/9994
    echo "WINE: -HOTFIX- Use the exe name as WM_CLASS/app ID when SteamAppId is 0 or default (umu)"
    apply_patch "../patches/wine-hotfixes/pending/winex11-winewayland-use-exe-name-for-non-steam-app-ids.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/877
    apply_patch "../patches/wine-hotfixes/pending/win32u-winewayland-add-focus-debug-channel.patch"
    # AION 2 (#877): deactivate when the host focus loss cannot set the desktop foreground
    apply_patch "../patches/wine-hotfixes/pending/win32u-deactivate-window-when-host-focus-loss-fails.patch"
    # niri/Smithay offer xdg-decoration version 1, which got no server-side decorations (#955)
    apply_patch "../patches/wine-hotfixes/pending/winewayland-bind-xdg-decoration-manager-version-1.patch"
    # Balatro (#957): the pointer jumped to the top left corner when an early cursor lock ended
    apply_patch "../patches/wine-hotfixes/pending/winewayland-dont-hint-an-unknown-cursor-position-to-a-locked-pointer.patch"

    # PROTON_PREFER_SDL / Steam Deck: Sony pads were dropped by both hidraw and SDL
    apply_patch "../patches/wine-hotfixes/pending/winebus-sdl-keep-sony-pads-when-hidraw-is-disabled.patch"
    # Bluetooth DualShock 4 presented as a wired one, like the DualSense
    apply_patch "../patches/wine-hotfixes/pending/winebus-expose-bluetooth-dualshock4-as-usb.patch"
    apply_patch "../patches/wine-hotfixes/pending/winepulse-bluetooth-dualshock4-audio.patch"
    apply_patch "../patches/wine-hotfixes/pending/winedmo-disable-d3d11-aware-for-phantom-blade-zero.patch"
    # FlatOut 2 (#939): XInput deadlocked when first called with the loader lock held
    apply_patch "../patches/wine-hotfixes/pending/xinput-dont-wait-for-update-thread-under-loader-lock.patch"
    # XInput hotplug: never wait on an unfinished HID read while holding xinput_cs.
    apply_patch "../patches/wine-hotfixes/pending/xinput-avoid-blocking-on-stale-read-event.patch"
    # Optional asynchronous state polling for games sensitive to hotplug stalls.
    apply_patch "../patches/wine-hotfixes/pending/xinput-opt-in-async-state-poll.patch"
    # Le Mans Ultimate VR loads a .cur cursor through D3DX (#944)
    apply_patch "../patches/wine-hotfixes/pending/d3dx-cur-ico-loading-for-le-mans-ultimate.patch"
    apply_patch "../patches/wine-hotfixes/pending/d3dx-cur-ico-bounds-and-cursor-alpha-for-le-mans-ultimate.patch"
    # Le Mans Ultimate: online key derivation and wheel reconnection (#777, #944)
    apply_patch "../patches/wine-hotfixes/pending/bcrypt-kdf-secret-append-for-le-mans-ultimate.patch"
    apply_patch "../patches/wine-hotfixes/pending/dinput-find-hotplugged-devices-for-le-mans-ultimate.patch"
    # RPG Maker games and others: MIDI music was silent without a user-run synth (#949)
    apply_patch "../patches/wine-hotfixes/pending/winemidisynth-add-software-synth-for-midi-output.patch"
    # PROTON_NO_XIM=1: games get every key press, dead keys included, and dead keys combine like Windows
    apply_patch "../patches/wine-hotfixes/pending/winex11-no-xim-windows-dead-keys.patch"
    # ETQW: no WM_INPUTLANGCHANGE at startup when the layout is unchanged (#629)
    apply_patch "../patches/wine-hotfixes/pending/win32u-dont-send-wm-inputlangchange-for-an-unchanged-layout.patch"
    # Arc Raiders: no null host swapchain in vkSetLatencySleepModeNV for managed swapchains (#891)
    apply_patch "../patches/wine-hotfixes/pending/win32u-skip-vksetlatencysleepmodenv-for-managed-swapchains.patch"
    # HDR: Steam overlay and MangoHud see the real colorspace of pass-through HDR swapchains
    apply_patch "../patches/wine-hotfixes/pending/win32u-let-host-layers-see-the-hdr-colorspace-of-pass-through-swapchains.patch"
    # PROTON_STREAMLINE_UPGRADE: list newer Streamline plugins the game does not ship (#964)
    apply_patch "../patches/wine-hotfixes/pending/kernelbase-ntdll-list-upgraded-streamline-plugins-the-game-does-not-ship.patch"
    # Stronghold Crusader HD: cursor and scrolling too fast on high refresh rate displays (enabled via protonfixes 40970)
    # Applied after the video playback rework, which changes the same ddraw files.
    apply_patch "../patches/game-patches/ddraw-max-game-ticks.patch"
    # Stronghold Crusader HD: tiny cursor on high-resolution displays (enabled via protonfixes 40970)
    apply_patch "../patches/game-patches/winex11-cursor-scale.patch"
    # Warhammer Survivors: the picture froze after Alt+Tab in exclusive fullscreen, the presentation owner went idle
    echo "WINE: -WAYLAND- win32u, winewayland: promote a retired presenter once the owner stops presenting (frozen picture after Alt+Tab)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-promote-retired-presenter-when-owner-stops-presenting.patch"
    # Assetto Corsa + Custom Shaders Patch: CSP checks its signed dwrite.dll with CryptSIPVerifyIndirectData;
    # the stub made online servers (No Hesi scores, Setup Exchange) reject Linux clients
    apply_patch "../patches/wine-hotfixes/pending/wintrust-implement-cryptsipverifyindirectdata.patch"
    # Assetto Corsa: the No Hesi Launcher updater requires a timestamped Authenticode signature; Wine did not
    # record RFC 3161 timestamps as counter signers, so every update failed "publisher verification"
    apply_patch "../patches/wine-hotfixes/pending/wintrust-record-rfc3161-timestamps.patch"
    # WritePrivateProfileStringA: values over 32766 characters failed and freed an uninitialized buffer
    apply_patch "../patches/wine-hotfixes/pending/kernel32-write-profile-string-a-allow-values-over-32k.patch"
    # Layered overlay DIRECT mode: input shape never updated for windows reaching past the screen (#752)
    apply_patch "../patches/wine-hotfixes/pending/winex11-read-the-direct-layered-overlay-shape-from-the-toplevel-pixmap.patch"
    # TriggerHeart EXELICA ENHANCED: LoadAccelerators in the message loop used up the user handles (abort in win32u)
    apply_patch "../patches/wine-hotfixes/pending/user32-cache-accelerator-tables.patch"
    # GTA III/VC/SA (Wine-Wayland): DirectShow intro videos drawn with GDI into a child window with a pixel format were cut out, window looked minimized (#958)
    apply_patch "../patches/wine-hotfixes/pending/win32u-keep-gdi-drawn-into-child-windows-that-have-a-pixel-format.patch"
    # RuneScape (Wine-Wayland): GDI drawn into its Vulkan child window once stayed over the game after #958, fullscreen was black (#995)
    apply_patch "../patches/wine-hotfixes/pending/win32u-clear-a-child-windows-gdi-over-self-region-when-it-presents.patch"
    # Battlefield 4: PunkBuster's module scans through a real handle to its own process stalled the game every few seconds (#984)
    apply_patch "../patches/wine-hotfixes/pending/kernelbase-read-own-loader-list-directly-through-real-process-handles.patch"
    # Battlefield 4 (Wine-Wayland): alt-tab and applying settings added a decoration to a mapped toplevel, a protocol error that killed the game
    apply_patch "../patches/wine-hotfixes/pending/winewayland-recreate-the-toplevel-role-when-adding-server-side-decorations.patch"
    # Chromium/NW.js/WebView2 games lost Tahoma in DirectWrite (browser stack overflow, black window): backport of upstream wine 5ba6d469
    apply_patch "../patches/wine-hotfixes/pending/win32u-dont-count-not-external-fonts-as-external-font-duplicates.patch"
    # HORGIHUGH: GetPrivateProfileString("", ...) must read the "[]" section, not the keys before the first header
    apply_patch "../patches/wine-hotfixes/pending/kernel32-profile-empty-section-name.patch"
    # Battle.net/Chromium (Wine-Wayland): a restarted GPU process kept showing the dead one's last frame until a resize (#952)
    apply_patch "../patches/wine-hotfixes/pending/win32u-winewayland-wined3d-make-hwnd-dmabuf-producer-ids-unique-across-processes.patch"
    # WINE_VK_MANAGED_LINEAR=1: diagnostic, export cross-process Vulkan producers as linear dmabufs (#952 NVIDIA Xid faults)
    apply_patch "../patches/wine-hotfixes/pending/win32u-add-wine-vk-managed-linear-to-export-cross-process-producers-as-linear.patch"
    # Battle.net/Chromium (Wine-Wayland): DXVK renders through sRGB views, managed producer images lacked MUTABLE_FORMAT (#952 NVIDIA Xid faults)
    apply_patch "../patches/wine-hotfixes/pending/win32u-create-managed-swapchain-images-with-the-requested-mutable-format-flags.patch"
    # Battle.net/Chromium (Wine-Wayland): managed acquire submitted to the app queue while DXVK submitted on another thread (#952 NVIDIA Xid faults, validation THREADING ERROR)
    apply_patch "../patches/wine-hotfixes/pending/win32u-serialize-application-queue-submits-with-managed-swapchain-acquires.patch"
    # The Witcher 3: InternetGetConnectedState enumerated all network adapters about 10 times a second while signed in to a CDPR account (periodic stutter)
    # https://bugs.winehq.org/show_bug.cgi?id=60465
    # By Erhan Bilgili, from nanomatters/wine-salkim (Wineland), LGPL-2.1+. The wininet cache needs the nsiproxy link/route notifications.
    # https://github.com/nanomatters/wine-salkim/commit/cca95f22ea5b2ab546a84a72626781467f4b677c
    echo "WINE: -GAME FIXES- nsiproxy.sys: notify interface and route changes (needed by the wininet connectivity cache)"
    apply_patch "../patches/wine-hotfixes/pending/nsiproxy-notify-link-and-route-changes.patch"
    # https://github.com/nanomatters/wine-salkim/commit/fd5c36a6aa68d785e5c0aaabd210053760c61a9d
    echo "WINE: -GAME FIXES- wininet: cache InternetGetConnectedState until the network changes (Witcher 3 stutter, wine bug 60465)"
    apply_patch "../patches/wine-hotfixes/pending/wininet-cache-connectivity-until-network-state-changes.patch"
    # AngelWish (disc): WMA decoder creation fails without the reader's undocumented secure channel interface; stub returning success (#982)
    apply_patch "../patches/wine-hotfixes/pending/wmvcore-add-a-stub-for-the-undocumented-reader-secure-channel-interface.patch"
    # GTA III (Wine-Wayland): in a 4:3 emulated display mode the GDI-drawn intro videos were shifted left with the desktop showing on the right
    apply_patch "../patches/wine-hotfixes/pending/win32u-cover-the-raw-visible-rect-with-the-window-surface-in-emulated-display-modes.patch"
    # 32-bit Vulkan games (Wine-Wayland): instance creation failed when the 64-bit only HDR colorspace layer was requested (#997)
    apply_patch "../patches/wine-hotfixes/pending/win32u-retry-vulkan-instance-creation-without-the-hdr-colorspace-layer-if-it-cannot-be-loaded.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/692
    # winepipewire.drv by M0n7y5 from CachyOS/wine-cachyos, adapted to this mmdevapi. Opt-in with PROTON_USE_PIPEWIRE=1.
    echo "WINE: -PIPEWIRE- add winepipewire.drv"
    apply_all_in_dir "../patches/wine-hotfixes/winepipewire/"

    # Microsoft's GameInput redistributable (Gears of War: E-Day): HID controller identity, axes and haptic info
    echo "WINE: -GAMEINPUT- HID, cfgmgr32 and kernelbase fixes for the GameInput redistributable"
    apply_patch "../patches/wine-hotfixes/pending/kernelbase-implement-checktokenmembershipex.patch"
    # opt-in with WINE_GAMEINPUT_HIDE_WINE=1; not enabled by default, GameInput then no longer sees Xbox controllers (no XUSB/GIP in Wine)
    apply_patch "../patches/wine-hotfixes/pending/kernelbase-optionally-hide-wine-exports-from-the-gameinput-redistributable.patch"
    apply_patch "../patches/wine-hotfixes/pending/hidclass-set-the-hid-device-interface-properties.patch"
    apply_patch "../patches/wine-hotfixes/pending/hid-fill-the-reserved-notrange-fields-of-button-and-value-caps.patch"
    apply_patch "../patches/wine-hotfixes/pending/cfgmgr32-return-the-full-device-instance-id-for-devnodes.patch"
    apply_patch "../patches/wine-hotfixes/pending/cfgmgr32-implement-devpkey-name-for-devnodes.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/975
    echo "WINE: -WAYLAND- winewayland: start toplevels at the scale of their output (borderless window clipped at fractional scaling)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-start-toplevels-at-the-output-scale.patch"

    # Star Wars Galactic Battlegrounds quit after its intro on Wine-Wayland: the window kept the
    # 3840x2160 present rect of the desktop after switching to 800x600
    echo "WINE: -DDRAW- update the window present rect on display mode changes"
    apply_patch "../patches/wine-hotfixes/pending/ddraw-update-the-present-rect-on-display-mode-changes.patch"

    echo "WINE: -WAYLAND- winewayland: keep the pillarbox of scaled fullscreen windows (stretched emulated display modes)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-keep-the-pillarbox-of-scaled-fullscreen-windows.patch"

    echo "WINE: -WAYLAND- win32u: keep window surface padding out of the scaled surface border (garbage in a pillarbox bar)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-keep-window-surface-padding-out-of-the-scaled-border.patch"

    echo "WINE: -WAYLAND- win32u: place the Steam overlay of OpenGL games on its Xwayland output (fractional scaling)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-place-the-steam-overlay-on-its-xwayland-output.patch"

    echo "WINE: -WAYLAND- win32u: cover the whole monitor with the Steam overlay of pillarboxed fullscreen windows"
    apply_patch "../patches/wine-hotfixes/pending/win32u-cover-the-whole-monitor-with-the-steam-overlay-of-fullscreen-windows.patch"

    # Star Wars Galactic Battlegrounds (no Steam API): Steam overlay input, size, hover, redraw and restore on X11
    echo "WINE: -X11- winex11: handle the Steam overlay in games without the Steam API"
    apply_patch "../patches/wine-hotfixes/pending/winex11-handle-the-steam-overlay-in-games-without-the-steam-api.patch"

    echo "WINE: -X11- win32u, winex11: cover pillarboxed fullscreen windows with their GL drawable (Steam overlay over the black bars)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-winex11-cover-pillarboxed-fullscreen-windows-with-their-gl-drawable.patch"

    echo "WINE: -X11- wined3d: present the front buffer again while the X11 Steam overlay is open (overlay lag)"
    apply_patch "../patches/wine-hotfixes/pending/wined3d-present-the-front-buffer-again-while-the-x11-steam-overlay-is-open.patch"

    echo "WINE: -WINED3D- activate the device again after a minimized window is restored (wrong size after restore)"
    apply_patch "../patches/wine-hotfixes/pending/wined3d-activate-the-device-again-after-a-minimized-window-is-restored.patch"

    echo "WINE: -X11- win32u, winex11: draw the child windows of exclusive fullscreen GL windows scaled (Star Wars Galactic Battlegrounds name prompt)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-winex11-draw-the-child-windows-of-exclusive-fullscreen-gl-windows-scaled.patch"

    echo "WINE: -DINPUT- report input lost for devices unacquired by a foreground change (Ducati World Championship crash after restore)"
    apply_patch "../patches/wine-hotfixes/pending/dinput-report-input-lost-for-devices-unacquired-by-focus-loss.patch"

    echo "WINE: -DDRAW- clip the cursor to the display mode again when an exclusive window is activated (Age of Wonders edge scrolling after restore)"
    apply_patch "../patches/wine-hotfixes/pending/ddraw-clip-the-cursor-again-when-an-exclusive-window-is-activated.patch"

    echo "WINE: -WIN32U- defer ClipCursor while the desktop is foreground (Age of Wonders edge scrolling after restore)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-defer-clipcursor-while-the-desktop-is-foreground.patch"

    echo "WINE: -X11- winex11: keep the clipping window inside a toplevel and grab again when it moves (Age of Wonders edge scrolling after restore)"
    apply_patch "../patches/wine-hotfixes/pending/winex11-keep-the-clipping-window-inside-a-toplevel.patch"

    echo "WINE: -WIN32U- keep cursor positions inside their monitor when mapping them to the display mode (Lords of Magic edge scrolling)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-keep-cursor-positions-inside-their-monitor.patch"

    echo "WINE: -SERVER- don't send WM_MOUSEMOVE for moves that the cursor clip cancels out (Lords of Magic edge scrolling)"
    apply_patch "../patches/wine-hotfixes/pending/server-dont-send-wm-mousemove-for-relative-moves-against-the-clip.patch"

    echo "WINE: -WAYLAND- don't wait for the compositor on every front buffer flush (Lords of Magic slow on Wayland)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-dont-wait-for-the-compositor-on-every-front-buffer-flush.patch"

    echo "WINE: -WAYLAND- win32u, winewayland: allocate window buffers from the top of the address space (Age of Wonders crash loading a save on Wayland)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-winewayland-allocate-window-buffers-from-the-top-of-the-address-space.patch"

    echo "WINE: -WAYLAND- winewayland: restore compositor-maximized windows that can't be maximized (Guild Wars 2 launcher blank on Umbriel, #1007)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-restore-compositor-maximized-windows-that-cant-be-maximized.patch"

    echo "WINE: -NTDLL- continue after the thread name exception for Skyrim Together (exits with code 136, #981)"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-optionally-continue-after-the-thread-name-exception.patch"

    # https://bugs.winehq.org/show_bug.cgi?id=60864 https://bugs.winehq.org/show_bug.cgi?id=60863
    echo "WINE: -MCIAVI32- don't resize the window if the width and height are zero"
    apply_patch "../patches/wine-hotfixes/pending/mciavi32-dont-resize-window-if-width-height-are-zero.patch"

    echo "WINE: -VIDEO- iyuv_32, winedmo: decode YVU9 video (Close Combat videos without icodecs)"
    apply_patch "../patches/wine-hotfixes/pending/iyuv_32-winedmo-decode-yvu9-video.patch"

    echo "WINE: -NTDLL- load extra DLLs listed in PROTON_PRELOAD_DLLS (mod injection, #1021)"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-load-dlls-from-proton-preload-dlls.patch"

    echo "WINE: -VULKAN- use linear images for cross-process producers on NVK (Battle.net black login area, #1020)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-use-linear-images-for-cross-process-producers-on-nvk.patch"

    # DXVK enables VK_KHR_swapchain_maintenance1 and not the EXT extension, so the release for #837 never ran for it
    echo "WINE: -WIN32U- release the images of presents to hidden windows with VK_KHR_swapchain_maintenance1 too (D3D11 through DXVK hangs with vsync without wp_fifo_v1)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-release-images-of-hidden-presents-with-khr-swapchain-maintenance1.patch"

    echo "WINE: -WAYLAND- withdraw the dispatcher's read when ExitProcess kills its thread (Skyrim SE never exits on Wine-Wayland, #1023)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-withdraw-the-dispatcher-read-when-its-thread-is-killed.patch"

    echo "WINE: -WINEBUS- keep DualSense haptics over Bluetooth when games request compatible vibration (Death Stranding DC classic rumble, #1025)"
    apply_patch "../patches/wine-hotfixes/pending/winebus-keep-dualsense-haptics-over-bluetooth-when-games-request-compatible-vibration.patch"

    echo "WINE: -WINEBUS- send DualShock 4 rumble and lightbar together over Bluetooth (Diablo IV lightbar turned off when the game rumbled, #1106)"
    apply_patch "../patches/wine-hotfixes/pending/winebus-send-dualshock4-rumble-and-lightbar-together-over-bluetooth.patch"

    echo "WINE: -WAYLAND- don't name character keys in the layout's key names (lowercase hotkey labels in StarCraft II / CoH2, #1027)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-dont-name-character-keys-in-the-layout-key-names.patch"

    echo "WINE: -NTDLL- don't report Wine's installed files as read-only (MapleStory crash with symlinked system32 DLLs)"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-dont-report-wine-install-files-as-read-only.patch"

    echo "WINE: -KERNEL32- keep GlobalMemoryStatus()'s 2 GB RAM limit with forced large address awareness (VtM Bloodlines memory check)"
    apply_patch "../patches/wine-hotfixes/pending/kernel32-keep-the-2gb-ram-limit-of-globalmemorystatus-with-forced-large-address-awareness.patch"

    # after winewayland-dont-wait-for-the-compositor-on-every-front-buffer-flush.patch, which changes the same function
    echo "WINE: -WAYLAND- winewayland: present the frame drawn before a stale EGL surface is renewed (first OpenGL frame of a window black)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-present-the-frame-drawn-before-a-stale-egl-surface-is-renewed.patch"

    # after every other win32u/winex11 patch: follow-up to the child windows patch above
    echo "WINE: -X11- win32u, winex11: don't keep the surface of an exclusive fullscreen window for children with client surfaces (Return to Krondor black intro videos, #1028)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-winex11-dont-keep-the-surface-of-exclusive-fullscreen-windows-for-children-with-client-surfaces.patch"

    # follow-up to the two child windows patches above
    echo "WINE: -X11- win32u: don't keep the surface of an exclusive fullscreen window covered by a child (Global VR frontends white window)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-dont-keep-the-surface-of-exclusive-fullscreen-windows-covered-by-a-child.patch"

    echo "WINE: -WAYLAND- stack the client surface of pillarboxed fullscreen windows above the parent (Return to Krondor black title screen and menu on Wine-Wayland, #1028)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-stack-the-client-surface-of-pillarboxed-fullscreen-windows-above-the-parent.patch"

    echo "WINE: -WIN32U- keep window surface padding out of the scaled surface source (Return to Krondor light strip below its intro videos on Wine-Wayland, #1028)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-keep-window-surface-padding-out-of-the-scaled-surface-source.patch"

    echo "WINE: -WAYLAND- honour WAYLANDDRV_FOCUS_LOSS=0 in window state updates (Age of Wonders hid its window on Alt+Tab on Wine-Wayland)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-honour-disabled-focus-loss-in-window-state-updates.patch"

    # after the patch above and winewayland-restore-compositor-maximized-windows-that-cant-be-maximized.patch, which change the same file
    echo "WINE: -WAYLAND- winewayland: give a window that the compositor maximizes the size of its configure (cut off on GNOME and Hyprland, not shown on cage)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-limit-a-maximized-window-to-its-configure-when-it-is-tiled-as-well.patch"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-set-the-size-directly-where-maximizing-leaves-a-window-too-small.patch"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-give-a-window-the-non-client-area-of-the-configure-being-applied.patch"

    # games with an exclusive-fullscreen and a windowed swapchain on one window (Warhammer Survivors, Unity 6 with D3D11):
    # after winewayland-promote-retired-presenter-when-owner-stops-presenting.patch, the hidden-present patches and the ones above
    echo "WINE: -WAYLAND- win32u, winewayland: let the presenter that presents take the window (old frame and delay after Alt+Tab from exclusive fullscreen)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-dont-let-a-retired-presenters-stale-frame-take-the-window.patch"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-let-a-host-wsi-presenter-take-the-window-by-presenting.patch"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-keep-the-presentation-owners-surface-on-top-when-the-window-changes-hands.patch"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-keep-the-presentation-owners-sub-surface-the-newest.patch"
    apply_patch "../patches/wine-hotfixes/pending/win32u-winewayland-take-the-window-before-the-frame-reaches-the-host.patch"

    # made against the tree with every win32u vulkan.c patch above, among them the fshack FSR patch
    echo "WINE: -FSHACK- leave the application's mutable format out of the host swapchain (black screen with WINE_FULLSCREEN_FSR=1 at a lower resolution since DXVK 14ac1eb1, #1081)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-fshack-leave-the-applications-mutable-format-out-of-the-host-swapchain.patch"

    # https://gitlab.winehq.org/wine/wine/-/merge_requests/12499
    echo "WINE: -PENDING- dinput: map user offsets for effect parameters (WRC 8 force feedback with Fanatec wheel bases, PR #928)"
    apply_patch "../patches/wine-hotfixes/pending/dinput-map-user-offsets-for-effect-parameters.patch"
    # File dialogs: typing in the File name box suggested nothing, and a partial name only gave "File does not exist"
    echo "WINE: -PENDING- shell32, comdlg32: suggest file names while typing in the file dialogs"
    apply_patch "../patches/wine-hotfixes/pending/shell32-autocomplete-take-return-and-escape-in-dialogs.patch"
    apply_patch "../patches/wine-hotfixes/pending/comdlg32-suggest-file-names-from-the-current-folder.patch"

    # https://github.com/ValveSoftware/Proton/issues/10244#issuecomment-7231198599
    echo "WINE: -NTDLL- recognize int3 traps the kernel sends without a trap number (breakpoints reported one byte too high in processes with uprobes; AION 2 exits after its splash screen, #1052)"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-recognize-int3-traps-the-kernel-sends-without-a-trap-number.patch"

    # after the proton-ds5-haptic series, which adds the Sony fallback
    echo "WINE: -HID- don't open the client process for the Sony fallback (winedevice crash and no controller in FFXIV since 11-15, #1053)"
    apply_patch "../patches/wine-hotfixes/pending/hidclass-xinput-ntoskrnl-dont-open-the-client-process-for-the-sony-fallback.patch"

    echo "WINE: -SERVER- keep the session of a process that is granted an admin token (services that need a window were killed at start: EA app stuck on Connecting to the EA app, #1031)"
    apply_patch "../patches/wine-hotfixes/pending/server-keep-the-session-of-a-process-that-is-granted-an-admin-token.patch"

    echo "WINE: -PLUGPLAY- tell the windows of the console session that devices changed (games did not notice a replugged controller since 11-15)"
    apply_patch "../patches/wine-hotfixes/pending/plugplay-tell-the-console-session-that-devices-changed.patch"

    echo "WINE: -NTOSKRNL- handle device relation updates in the order they were requested (a reconnected controller's XInput interface came after its game controller interface, SP Football Life 2026 lost the controller, #1089)"
    apply_patch "../patches/wine-hotfixes/pending/ntoskrnl-handle-device-relation-updates-in-the-order-they-were-requested.patch"

    echo "WINE: -WBEMPROX- leave removed devices out of Win32_PNPEntity (FFXIV: DualSense listed but no input in a prefix that ran with PROTON_PREFER_SDL=1 before, #1055)"
    apply_patch "../patches/wine-hotfixes/pending/wbemprox-leave-removed-devices-out-of-win32-pnpentity.patch"

    echo "WINE: -WINEBUS- ignore the joystick of a keyboard (it took XInput slot 0 and games switched to it when the controller was unplugged); PROTON_ENABLE_KEYBOARD_GAMEPADS=1 keeps it"
    apply_patch "../patches/wine-hotfixes/pending/winebus-ignore-the-joystick-of-a-keyboard.patch"

    echo "WINE: -WININET- keep cookies that only have Max-Age (the FFXIV launcher forgot the saved Square Enix ID at every start)"
    apply_patch "../patches/wine-hotfixes/pending/wininet-keep-cookies-that-only-have-max-age.patch"

    echo "WINE: -WINEX11- minimize and restore windows on wlroots (labwc, Sway...) the way its window manager does (Assassin's Creed Odyssey not fullscreen)"
    # after every other winex11 patch that touches window_set_wm_state
    apply_patch "../patches/wine-hotfixes/pending/winex11-minimize-and-restore-windows-on-wlroots-the-way-its-window-manager-does.patch"

    echo "WINE: -WIN32U- crop window surfaces to the screen in raw coordinates (Assassin's Creed Odyssey: 300 MB surface in an emulated mode, wlroots Vulkan compositors fail on it)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-crop-window-surfaces-to-the-screen-in-raw-coordinates.patch"

    echo "WINE: -WINEWAYLAND- leave a fullscreen state the compositor chose alone (#1059: Battle.net drops out of fullscreen on the first Hyprland toggle)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-leave-a-fullscreen-state-the-compositor-chose-alone.patch"

    # after every other winewayland patch
    # NieR:Automata minimized itself in fullscreen mode on KDE since 11-13 (#1035): its window has a caption for some milliseconds
    echo "WINE: -WINEWAYLAND- change the decoration mode of a toplevel instead of replacing its role (#1063: a fullscreen game that minimizes itself on focus loss had no window left after Alt+Tab)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-change-the-decoration-mode-of-a-toplevel-instead-of-replacing-its-role.patch"

    # after the patch above, which changes the same functions
    echo "WINE: -WINEWAYLAND- give a window that is minimized before it was shown its toplevel (#1063: a program that starts minimized had no window in the compositor)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-give-a-window-that-is-minimized-before-it-was-shown-its-toplevel.patch"

    # after the two patches above, which change the same functions
    echo "WINE: -WINEWAYLAND- don't apply a configure from before a fullscreen change (#1063: a fullscreen window that takes a caption stayed as large as the screen on KWin 5.27)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-dont-apply-a-configure-from-before-a-fullscreen-change.patch"

    # after the patch above, which it changes
    echo "WINE: -WINEWAYLAND- tell an older fullscreen configure by a sync, not by time (#1063: a window that KWin keeps fullscreen by a window rule drew in a corner)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-tell-a-fullscreen-configure-from-before-leaving-by-a-sync.patch"

    # after every patch above that changes the client surface stacking
    echo "WINE: -WINEWAYLAND- stack the client surfaces of a toplevel's windows in the Win32 Z order (#1091: Autodesk Fusion's 3D view went black under its UI child's surface)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-stack-the-client-surfaces-of-a-toplevels-windows-in-the-win32-z-order.patch"

    echo "WINE: -SERVER- collect punch-through holes under WS_EX_TRANSPARENT windows (an embedded browser in another process got no hole and the toplevel painted over it)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-punch-through-holes-under-transparent-windows.patch"

    # after the patch above, which it changes
    echo "WINE: -WINEWAYLAND- ask for a minimize once the window thread is done with its calls (#975: Warframe's 2 ms minimize and restore before fullscreen made GNOME take its focus, the game minimized itself)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-ask-for-a-minimize-once-the-window-thread-is-done-with-its-calls.patch"

    echo "WINE: -WINEWAYLAND- don't recreate a popup the compositor dismissed again at the same place (#1092: Autodesk Fusion's window thread froze recreating a notification popup mutter kept dismissing)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-dont-recreate-a-popup-dismissed-again-at-the-same-place.patch"

    echo "WINE: -WINEWAYLAND- attach an owned window without WS_POPUP to its owner instead of making it a popup (#1098: Vermintide 2's launcher Play button stayed above other windows on KWin)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-attach-an-owned-window-without-ws-popup-to-its-owner.patch"
    echo "WINE: -WINEWAYLAND- keep a window attached to its owner above the owner's surface (#1098: Vermintide 2's launcher Play button was hidden behind the launcher)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-keep-a-window-attached-to-its-owner-above-the-owners-surface.patch"
    echo "WINE: -WINEWAYLAND- reattach windows to a new surface of their owner (#1098: Vermintide 2's launcher Play button stayed hidden until hovered)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-reattach-windows-to-a-new-surface-of-their-owner.patch"
    echo "WINE: -WINEWAYLAND- keep the rectangles of a minimized window (#1098: Vermintide 2's launcher came back at the top left after a minimize on KWin)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-keep-the-rectangles-of-a-minimized-window.patch"
    echo "WINE: -WINEWAYLAND- ask for a minimize that the window thread doesn't get to (#1098: Vermintide 2's launcher and Play button stayed on screen while the game ran)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-ask-for-a-minimize-that-the-window-thread-doesnt-get-to.patch"

    echo "WINE: -WINEWAYLAND- don't map a minimized window with a hidden owner (#1098: KWin brought Vermintide 2's launcher and Play button back over the game)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-dont-map-a-minimized-window-with-a-hidden-owner.patch"

    # Hybrid GPUs (Wine-Wayland): cross-process windows handed the iGPU compositor dma-bufs in the dGPU's VRAM, which it cannot map; gnome-shell aborted
    echo "WINE: -WINEWAYLAND- keep cross-GPU hwnd dma-bufs out of VRAM (hybrid laptops: GNOME crashed when Autodesk Fusion opened a drawing)"
    apply_patch "../patches/wine-hotfixes/pending/win32u-winewayland-keep-cross-gpu-hwnd-dmabufs-out-of-vram.patch"

    # stands in for upstream Wine 87997d30 ("opengl32: Unset current context on thread detach", Wine 11.12), drop once Valve's tree has it
    echo "WINE: -OPENGL32- release the current context of an exiting thread (#1093: Autodesk Fusion's 3D views froze after a worker thread exited with the shared context current)"
    apply_patch "../patches/wine-hotfixes/pending/opengl32-release-the-current-context-of-an-exiting-thread.patch"

    # after winewayland-dont-name-character-keys-in-the-layout-key-names.patch
    echo "WINE: -WINEWAYLAND- name the keys without a character like the Windows US layout (#1076: \"Control_L+KEY\" hotkey labels in Company of Heroes 3)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-name-keys-like-the-windows-us-layout.patch"

    # File dialogs: ExplorerBrowser lost the user's view mode on folder navigation, and classic dialog toolbar messages went to IDOK (IDC_TOOLBAR == 1)
    echo "WINE: -PENDING- shell32, comdlg32: keep ExplorerBrowser view mode and send toolbar control messages to the toolbar"
    apply_patch "../patches/wine-hotfixes/pending/shell32-keep-view-mode-on-explorerbrowser-navigate.patch"
    apply_patch "../patches/wine-hotfixes/pending/comdlg32-send-toolbar-control-messages-to-toolbar.patch"

    # File dialogs: shell view background context menu submenus were dropped on merge, commands missed FCIDM_BASE, and folder sort order was not remembered
    echo "WINE: -PENDING- shell32: fix background context menu and remember per-folder sort order"
    apply_patch "../patches/wine-hotfixes/pending/shell32-fix-background-menu-and-remember-folder-sort.patch"

    # Proton's wineserver exits as soon as its last process does (master_socket_timeout 0); a client queued on its socket was reset
    echo "WINE: -NTDLL- connect again when an exiting wineserver resets the connection (umu-protonfixes#640: winetricks corefonts failed with \"recvmsg: Connection reset by peer\")"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-connect-again-when-an-exiting-server-resets-the-connection.patch"

    # NumLock on at launch: the first key event sent a fake NumLock press and release to the game (wine bug 59055)
    echo "WINE: -X11- winex11: sync lock key toggles when a window gains focus (StarCraft II ignored control group double-taps when NumLock was on at launch)"
    apply_patch "../patches/wine-hotfixes/pending/winex11-sync-lock-toggles-on-keymapnotify.patch"

    # Negative lookups in large directories on case-sensitive FS scanned readdir() twice (once for <name>, once for reparse point <name>?)
    echo "WINE: -NTDLL- check reparse point suffix in a single find_file_in_dir pass (halves readdir scans on missing lookups in large directories)"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-single-pass-reparse-lookup.patch"

    # File dialogs: add address box, New folder / View buttons, and remembered dialog size to IFileDialog (plus fix DoNewFolder error handling)
    echo "WINE: -PENDING- shell32, comdlg32: add address box, toolbar buttons, and remembered size to item dialog"
    apply_patch "../patches/wine-hotfixes/pending/shell32-fix-do-new-folder-error-handling.patch"
    apply_patch "../patches/wine-hotfixes/pending/comdlg32-itemdlg-address-box-and-toolbar.patch"

    # File dialogs: fix defensive helper bugs in comdlg32 and add opt-in PROTON_USE_VISTA_FILE_DIALOG=1 routing from GetOpenFileName/GetSaveFileName to IFileDialog
    echo "WINE: -PENDING- comdlg32: fix file dialog helper crashes/leaks and add opt-in Vista file dialog routing"
    apply_patch "../patches/wine-hotfixes/pending/comdlg32-fix-file-dialog-helper-crashes-and-leaks.patch"
    apply_patch "../patches/wine-hotfixes/pending/comdlg32-opt-in-vista-file-dialog.patch"

    # File dialogs: remember the user's last selected view mode across openings (ItemDialogViewMode / ClassicViewMode)
    echo "WINE: -PENDING- comdlg32: remember the file dialog view mode"
    apply_patch "../patches/wine-hotfixes/pending/comdlg32-remember-file-dialog-view-mode.patch"

    # Folder selection dialogs (IFileDialog + FOS_PICKFOLDERS, Battle.net "Change"/"Locate the game"): Open did nothing since 11-18 (#1130)
    echo "WINE: -PENDING- comdlg32: return the folder chosen in a pick-folders item dialog"
    apply_patch "../patches/wine-hotfixes/pending/comdlg32-return-the-folder-chosen-in-a-pick-folders-dialog.patch"

    # Gabriel Knight 3 with D7VK: window updates swapped the shown client window with the Wine ddraw's unused GL surface, black/flickering videos and menu
    echo "WINE: -PENDING- winex11: don't take the window from another client window on updates"
    apply_patch "../patches/wine-hotfixes/pending/winex11-keep-the-attached-client-window-on-updates.patch"

    # Wine-Wayland: the Steam overlay was scaled along with games in lower resolutions (Gabriel Knight 3 at 640x480)
    echo "WINE: -PENDING- win32u: use the Vulkan fullscreen hack on Wayland"
    apply_patch "../patches/wine-hotfixes/pending/win32u-fshack-scale-vulkan-swapchains-on-wayland.patch"

    # Wine-Wayland: vsynced Vulkan games stopped while their window was on another workspace, The Finals crashed after a minute (#1120)
    echo "WINE: -PENDING- win32u, winewayland: discard FIFO frames the compositor does not show"
    apply_patch "../patches/wine-hotfixes/pending/win32u-winewayland-discard-fifo-frames-the-compositor-does-not-show.patch"

    # Follow-ups to the above: with AMD Anti-Lag on RADV the frames stopped for seconds after the window came back (The Finals, #1120), and a test program could stay frozen
    echo "WINE: -PENDING- win32u: return from present waits for released frames, restart the host's Anti-Lag when presents resume"
    apply_patch "../patches/wine-hotfixes/pending/win32u-return-from-present-waits-for-released-frames.patch"
    apply_patch "../patches/wine-hotfixes/pending/win32u-restart-anti-lag-when-host-presents-resume.patch"

    # A Vulkan layer that doesn't hand pResults on (lsfg-vk 1.0.0) left the game with uninitialized present results, vkd3d-proton recreates its swapchain for every frame when they are negative (The Finals, #1133, not confirmed by the reporter)
    echo "WINE: -PENDING- win32u: set the present results that the host leaves unset"
    apply_patch "../patches/wine-hotfixes/pending/win32u-set-the-present-results-that-the-host-leaves-unset.patch"

    # ShowWindow on a message-only window made it the foreground window (staging user32-message-order), and it counted as visible (wine-wayland 0176); The Finals loses the foreground that way before its menu ignores clicks (#1126, confirmed by the reporter)
    echo "WINE: -PENDING- win32u: keep message-only windows out of activation and visibility"
    apply_patch "../patches/wine-hotfixes/pending/win32u-keep-message-only-windows-out-of-activation.patch"

    # The constant alpha of a layered window (LWA_ALPHA) was dropped when its surface got a role: such windows were opaque on compositors with wp_alpha_modifier_v1 (#1129)
    echo "WINE: -PENDING- winewayland: keep the constant alpha of a window when its surface gets a role"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-keep-the-constant-alpha-of-a-window-when-its-surface-gets-a-role.patch"

    # From ulrieg (#1129): Autodesk Fusion's New Design dialog opened behind a black window. Qt's dimming overlay was an xdg_popup above the dialog, and mutter has no wp_alpha_modifier_v1
    echo "WINE: -PENDING- winewayland: keep a popup covering its owner below the owner's dialogs"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-keep-a-popup-covering-its-owner-below-the-owners-dialogs.patch"

    # Steam overlay of OpenGL games on Wine-Wayland: drawn into the game's own frame by Steam's swap hook
    # (overlay bridge + liblsteamclient_overlay_glx.so), so Steam's screenshots see the game and windowed
    # games have it in the right place. PROTON_WAYLAND_GL_OVERLAY_WINDOW=1 keeps the bridge's own window.
    echo "WINE: -WAYLAND- win32u: let Steam draw its overlay into the frame of OpenGL games"
    apply_patch "../patches/wine-hotfixes/pending/win32u-let-steam-draw-its-overlay-into-the-frame-of-opengl-games-on-wayland.patch"

    # Wine-Wayland: the overlay in the frame of an OpenGL game was scaled along with the game in lower display
    # modes. The OpenGL fullscreen hack now works on the Wayland driver; the proton script turns it on where
    # Steam draws into the frame (WINE_DISABLE_OPENGL_FULLSCREEN_HACK=1 turns it off again)
    echo "WINE: -WAYLAND- win32u, winewayland: support the OpenGL fullscreen hack"
    apply_patch "../patches/wine-hotfixes/pending/win32u-winewayland-support-the-opengl-fullscreen-hack-on-wayland.patch"

    # Wine-Wayland: MangoHud was not shown in OpenGL games where Steam draws its overlay into the frame
    # (Steam's library hides MangoHud's dlsym hook, and the overlay window it used to draw on is gone)
    echo "WINE: -WAYLAND- win32u: take the EGL functions of preloaded libraries where Steam draws into the frame"
    apply_patch "../patches/wine-hotfixes/pending/win32u-take-the-egl-functions-of-preloaded-libraries-where-steam-draws-into-the-frame.patch"

    # Wine-Wayland: no mouse cursor in the Steam overlay of OpenGL games where Steam draws into the frame
    # (the overlay bridge put its cursor on the toplevel surface, below the surface with the game's frames)
    echo "WINE: -WAYLAND- winewayland: tell the Steam overlay bridge which surface shows the OpenGL frames"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-tell-the-steam-overlay-bridge-which-surface-shows-the-opengl-frames.patch"

    # From ulrieg (#1137): AutoCAD's Dynamic Input box in Autodesk Fusion drawings (AcCoreConsole.exe) became a stray, centred toplevel that took the pointer
    echo "WINE: -WINEWAYLAND- composite owned windows of another process in the owner (Autodesk Fusion drawings Dynamic Input)"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-composite-owned-windows-of-another-process.patch"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-let-owners-of-another-process-composite-their-popups.patch"

    # Wine-Wayland: WAYLANDDRV_COMPOSITE_OWNED_WINDOWS=0 gives an owned window of another process its own surface again (#1137)
    echo "WINE: -WAYLAND- winewayland: add a switch for compositing owned windows of another process"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-add-a-switch-for-compositing-owned-windows-of-another-process.patch"

    # X11 on labwc/Wayfire: wlroots' X window manager can leave the X focus on a Wine window after a focus offer to a destroyed window, and keys then keep going to the previous app (Battle.net login). Take the focus away and set it again in that case
    echo "WINE: -PENDING- winex11: take the X focus again when wlroots left it on the window"
    apply_patch "../patches/wine-hotfixes/pending/winex11-take-the-x-focus-again-when-wlroots-left-it-on-the-window.patch"

    # Wine-Wayland: endless maximize/restore loop of fixed-size windows on Hyprland, the screen flickered with several EVE Online clients (#1142, partly based on #1145 by Jeremy Attali)
    echo "WINE: -WAYLAND- winewayland: don't ask again and again to restore a window that can't be maximized"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-dont-ask-again-and-again-to-restore-a-window-that-cant-be-maximized.patch"

    # Random freezes of programs with several window threads: icons were drawn with the user lock held, and a window surface flush in another thread can need that lock (#1146, reported and analyzed by SysOp-410)
    echo "WINE: -PENDING- win32u: don't hold the user lock while drawing an icon"
    apply_patch "../patches/wine-hotfixes/pending/win32u-dont-hold-the-user-lock-while-drawing-an-icon.patch"

    # Wine-Wayland: hang when a program switches the input context of a window while another thread moves one, found with #1146
    echo "WINE: -WAYLAND- win32u: don't call the IME driver with the user lock held"
    apply_patch "../patches/wine-hotfixes/pending/win32u-dont-call-the-ime-driver-with-the-user-lock-held.patch"

    # Wine-Wayland: hang when a program changes the display mode while another thread creates or moves a window, found with #1146
    echo "WINE: -WAYLAND- winewayland: don't look up monitors with the output mutex held"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-dont-look-up-monitors-with-the-output-mutex-held.patch"

    # Crash (looks like a freeze) when a program changes an emulated display mode while another thread presents a window, found with #1146
    echo "WINE: -PENDING- win32u: lock a scaled surface while its target is replaced"
    apply_patch "../patches/wine-hotfixes/pending/win32u-lock-a-scaled-surface-while-its-target-is-replaced.patch"

    # The wineserver looped forever and froze the whole prefix when a program used a window that was being destroyed in FindWindowEx() or SetWindowPos(), or listed windows at that moment, found with #1146
    echo "WINE: -PENDING- server: don't walk the window list from a window that isn't in it"
    apply_patch "../patches/wine-hotfixes/pending/server-dont-walk-the-window-list-from-a-window-that-isnt-in-it.patch"

    # DualSense: PROTON_DUALSENSE_SPEAKER=0 mutes the controller's speaker over USB and Bluetooth, haptics and plugged-in headphones keep playing (#1148)
    echo "WINE: -PENDING- winepulse, winepipewire: add an option to mute the DualSense speaker"
    apply_patch "../patches/wine-hotfixes/pending/winepulse-winepipewire-add-an-option-to-mute-the-dualsense-speaker.patch"

    # Wine-Wayland: programs with vsync could hang when they hid or destroyed their window, on compositors without fifo-v1 like labwc (Peggle Deluxe when it switches to a window), found with #1056
    echo "WINE: -WAYLAND- win32u, winewayland: discard a FIFO frame that lost its window"
    apply_patch "../patches/wine-hotfixes/pending/win32u-winewayland-discard-a-fifo-frame-that-lost-its-window.patch"

    # Wine-Wayland: a key that was released while a program replaced its window stayed down and repeated (Alt+Enter in Peggle Deluxe switched twice), found with #1056
    echo "WINE: -WAYLAND- winewayland: release keys that aren't held any more when a window gets the focus"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-release-keys-that-arent-held-any-more-when-a-window-gets-the-focus.patch"

    # wine-staging's ws2_32-af_unix patchset (v11.0) resolves the path of every opened file twice and loses the first string (#1152)
    # drop this when wine-staging is updated, its later versions don't do that
    echo "WINE: -SERVER- don't leak the unix name of opened files"
    apply_patch "../patches/wine-hotfixes/pending/server-dont-leak-the-unix-name-of-opened-files.patch"

    # Layered windows (ULW_ALPHA / ULW_COLORKEY / LWA_COLORKEY, including SetParent child overlays such as Qt5/QCefView in Foundation: Galactic Frontier):
    # hit-test against surface->shape_bitmap so transparent alpha=0 pixels pass clicks through to underlying game windows.
    echo "WINE: -PENDING- win32u: hit-test layered windows against their surface alpha/color-key shape"
    apply_patch "../patches/wine-hotfixes/pending/win32u-hit-test-layered-window-surface-shape.patch"

    # https://github.com/fitudao3788/wine-patches (softdenchi-fixes, split per DLL)
    echo "WINE: -CUSTOM- SoftDenchi fixes (crypt32, imagehlp, msi)"
    apply_all_in_dir "../patches/wine-hotfixes/softdenchi-fixes/"

    # +microsecs time stamps in logs were wrong once the PC had been up for more than 10.67 days (64-bit overflow)
    echo "WINE: ntdll: avoid an overflow in the +microsecs time stamps"
    apply_patch "../patches/wine-hotfixes/pending/ntdll-avoid-an-overflow-in-the-microsecs-time-stamps.patch"

    # Corporate Clash's Discord RPC client queries file information on its pipe handle right after opening
    # it and closes the pipe before sending the handshake when those queries fail
    echo "WINE: -PENDING- server, ntdll: implement named pipe metadata queries"
    apply_patch "../patches/wine-hotfixes/pending/server-ntdll-implement-named-pipe-metadata-queries.patch"

    # Windows Spatial Audio (ISpatialAudioClient), used by GTA V Enhanced: objects played on the wrong channels when a stream
    # has both side and back objects, back centre or bottom objects, and the final frames of an ended object were dropped
    echo "WINE: -SPATIAL AUDIO- mmdevapi: play static spatial audio objects on the right channels"
    apply_all_in_dir "../patches/wine-hotfixes/spatial-audio/"

    # Tray icons: a property that Wine doesn't have was answered with an empty string, budgie-panel aborted on it
    echo "WINE: -PENDING- win32u: return an error for SNI properties that don't exist"
    apply_patch "../patches/wine-hotfixes/pending/win32u-return-an-error-for-sni-properties-that-do-not-exist.patch"

    # Layered windows without attributes (helper windows of Tauri applications) were shown since the layered hit test patch
    echo "WINE: -PENDING- win32u: don't treat the dummy surface as a layered surface"
    apply_patch "../patches/wine-hotfixes/pending/win32u-do-not-treat-the-dummy-surface-as-a-layered-surface.patch"

    # London Racer: Police Madness: white window for seconds before the intro video and the title screen, every display mode
    # change waited for the wined3d backup window
    echo "WINE: -PENDING- wined3d: use a message-only window as the backup window"
    apply_patch "../patches/wine-hotfixes/pending/wined3d-use-a-message-only-window-as-the-backup-window.patch"

    # Crash when a wined3d device is created, since the front buffer refresh patches above
    echo "WINE: -PENDING- wined3d: don't access the swapchains of the device on the idle command stream thread"
    apply_patch "../patches/wine-hotfixes/pending/wined3d-dont-access-the-swapchains-of-the-device-on-the-idle-command-stream-thread.patch"

    # GTA V Enhanced froze while loading on NVIDIA: it calls ClipCursor in a loop, every call sent requests and commits
    echo "WINE: -PENDING- winewayland: don't repeat unchanged pointer constraint requests"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-dont-repeat-unchanged-pointer-constraint-requests.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/1191
    echo "WINE: -PENDING- winewayland: show videos and 3D content in child windows of a window that renders itself"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-dont-cover-the-client-surfaces-of-child-windows.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/1193
    echo "WINE: -PENDING- win32u: wait for discarded frames on the presenting queue only"
    apply_patch "../patches/wine-hotfixes/pending/win32u-wait-for-discarded-frames-on-the-presenting-queue-only.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/1198
    echo "WINE: -PENDING- winewayland: open new windows on the requested monitor on GNOME"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-open-new-windows-on-the-requested-monitor.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/1194
    echo "WINE: -PENDING- server: keep the period of manual-reset timers"
    apply_patch "../patches/wine-hotfixes/pending/server-keep-the-period-of-manual-reset-timers.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/1204
    echo "WINE: -PENDING- winewayland: capture the whole window on GNOME"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-capture-the-whole-window-on-gnome.patch"

    # https://github.com/GloriousEggroll/proton-ge-custom/issues/1199
    echo "WINE: -PENDING- win32u: let the helper window of Hunt: Showdown take the focus"
    apply_patch "../patches/wine-hotfixes/pending/win32u-let-hunt-showdowns-helper-window-take-the-focus.patch"

    # Steam Flatpak on KDE with Wine-Wayland: games showed up as Steam in the taskbar, current KWin only accepts app IDs that start with the Flatpak's ID
    # https://github.com/GloriousEggroll/proton-ge-custom/issues/1208
    echo "WINE: -PENDING- Prefix the Wayland app ID with the Flatpak ID on KDE"
    apply_patch "../patches/wine-hotfixes/pending/winewayland-prefix-the-app-id-with-the-flatpak-id-on-kde.patch"

    echo "WINE: RUN AUTOCONF TOOLS/MAKE_REQUESTS"
    autoreconf -f
    ./tools/make_requests

    popd



### END PROTON-GE ADDITIONAL CUSTOM PATCHES ###
### END WINE PATCHING ###
