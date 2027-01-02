> [!Caution]
>  **Myself (GloriousEggroll) and this project (GE-Proton) are not affiliated with any other websites related to GE-Proton. There is no existing website for GE-Proton other than this GitHub repository.**

> [!Important]
> **If you have an issue that happens with my GE-Proton build, provided from this repository, that does not happen on Valve's Proton, please do not open a bug report on Valve's bug tracker.**
>
> Instead, open an issue on this repository's issue tracker: https://github.com/GloriousEggroll/proton-ge-custom/issues
>
> or contact me on Discord about the issue: https://discord.gg/6y3BdzC

# GE-Proton

> [!Warning]
> **Running non-Steam games with GE-Proton outside of Steam is only supported using [umu](https://github.com/Open-Wine-Components/umu-launcher):**
> 
> Proton runs in a container, which uses a runtime environment and libraries specifically built for use within that container. Not running it as intended results in the container and therefore its runtime not being used, which severely breaks library compatibility. It causes Wine to attempt to search for libraries on your system instead of those it was built with or intended for use with Proton. It may work if enough libraries match, but it is not the expected environment and not supported due to library differences across Linux distributions.
> 
> If you want Proton functionality outside of Steam, umu-launcher is a command-line tool that was designed to be able to mimic Steam in running the entire containerized runtime environment it needs in order to run Proton exactly as Steam does without needing Steam. Any other method is not supported.
>
>[Heroic](https://heroicgameslauncher.com/) has also enabled umu by default when using `GE-Proton`.
>
>[Lutris](https://lutris.net/) has integrated umu as the default backend used when `GE-Proton (Latest)` is selected as a Wine runner either globally or for any specific game.

> [!Note]
> (1) Please note, this is a custom build of Proton, and is not affiliated with Valve's Proton.
> 
> (2) Please also note I will not assist with unofficial builds of GE-Proton. The only version of GE-Proton that I provide and will assist with builds of is the one provided within this repository, using the build system documented here.
> 
> (3) I cannot validate the accuracy or functionality of other builds that have not been built using the build system included here.

## Table of contents

- [Overview](#overview)
	- [Notes](#notes)
- [Installation](#installation)
	- [Native](#native)
	- [Flatpak](#flatpak)
		- [Flathub](#flathub)
		- [Manual](#manual)
- [Building](#building)
- [Enabling](#enabling)
- [Options](#options)
- [Known Issues](#known-issues)
	- [Hearthstone stuck at the opening box](#hearthstone-stuck-at-the-opening-box)
- [Credits](#credits)
	- [TKG (Etienne Juvigny)](#tkg-etienne-juvigny)
	- [Guy1524 (Derek Lesho)](#guy1524-derek-lesho)
	- [Joshie (Joshua Ashton)](#joshie-joshua-ashton)
	- [doitsujin/ドイツ人 (Philip Rebohle)](#doitsujinドイツ人-philip-rebohle)
	- [HansKristian/themaister (Hans-Kristian Arntzen)](#hanskristianthemaister-hans-kristian-arntzen)
	- [flibitijibibo (Ethan Lee)](#flibitijibibo-ethan-lee)
	- [simmons-public (Chris Simmons)](#simmons-public-chris-simmons)
	- [wine-staging maintainers](#wine-staging-maintainers)
	- [S. Christian Collins](#s-christian-collins)
	- [Reporters](#reporters)
	- [Patrons](#patrons)
- [Donations](#donations)
- [Tested Games](#tested-games)

## Overview

This is my build of Proton with the most recent bleeding-edge Proton Experimental Wine.

Things it contains that Valve's Proton currently does not:

- Additional media foundation patches for better video playback support
- AMD FSR patches added directly to fullscreen hack that can be toggled with WINE_FULLSCREEN_FSR=1
- FSR fake resolution patch details [here](https://github.com/GloriousEggroll/proton-ge-custom/pull/52)
- NVIDIA CUDA support for PhysX and NVAPI
- 'protonfixes' system -- this is an automated system that applies per-game fixes (such as winetricks changes, environment variables, Easy Anti-Cheat workarounds, overrides, etc)
- Various upstream Wine patches backported
- Various wine-staging patches applied as they become needed
- NTSync enablement if the kernel supports it.

## Notes

- Warframe is problematic with VSync. Turn it off or on in game, do not set to `Auto`
- Warframe should have a frame limit set in the game. An unlimited framerate may cause slowdowns
- Warframe on NVIDIA: you may need to disable GPU particles in game otherwise the game can freeze randomly. On AMD they should work fine.

Full patches can be viewed in [protonprep-valve-staging.sh](patches/protonprep-valve-staging.sh).

## Installation

You must have the proper Vulkan drivers and packages installed on your system. VKD3D on AMD requires Mesa 22.0.0 or higher for the VK_KHR_dynamic_rendering extension. Check [here](https://github.com/lutris/docs/blob/master/InstallingDrivers.md) for general driver installation guidance.

### Manual

#### Via [`asdf`, the version manager](https://asdf-vm.com/)

There is an unofficial [plugin for installing and managing GE-Proton versions](https://github.com/augustobmoura/asdf-protonge)
with [`asdf` (the universal version manager)](https://asdf-vm.com/), it follows
the same process as the manual installation but makes it a lot easier. Managing
versions by removing and updating to newer versions also becomes easier.

To install by it first [install `asdf`](https://asdf-vm.com/guide/getting-started.html),
and then proceed to add the 'asdf-protonge' plugin and install the version you want.
``` bash
asdf plugin add protonge

# Or install a version from a tag
asdf install protonge latest
```

It's also possible to use the asdf plugin in Flatpak installations, by customizing the target `compatibilitytools.d` path. For more settings check the [plugin's official documentation](https://github.com/augustobmoura/asdf-protonge).

#### Via [`ProtonPlus`, a proton version manager](https://protonplus.vysp3r.com/)

ProtonPlus is a GUI Frontend for managing proton versions, including GE-Proton. 
It is a great tool for those who want a more user-friendly way to manage their proton versions.

To install Proton-GE, Select the `Proton-GE` dropdown, and select the version you want to install, or `Proton-GE Latest` to install the latest version and automatically update it when new versions are released.

After every install you need to restart Steam, and [enable proton-ge-custom](#enabling).

#### Native

This section is for those that use the native version of Steam.

1. Download a release from the [Releases](https://github.com/GloriousEggroll/proton-ge-custom/releases) page.
2. Create a `~/.steam/steam/compatibilitytools.d` directory if it does not exist.
3. Extract the release tarball into `~/.steam/steam/compatibilitytools.d/`.
   * `tar -xf GE-Proton*.tar.gz -C ~/.steam/steam/compatibilitytools.d/`.
4. Restart Steam.
5. [Enable proton-ge-custom in Steam](#enabling).

*Get the latest GE-Proton release through your terminal. It is assumed that you have coreutils and curl installed:*
```bash
# Make a temporary working directory
echo "Making sure temporary directory exists..."
mkdir -p /tmp/proton-ge-custom
cd /tmp/proton-ge-custom

steam_dir=~/.steam/steam

# Verify Steam data directory exists
if [[ ! -d "$steam_dir" ]]; then
    echo "Error: Steam (native) data directory not found." >&2
    echo "Please launch Steam at least once to populate it." >&2
    exit 1
fi

# Make a Steam compatibility tools folder if it does not exist
mkdir -p "$steam_dir/compatibilitytools.d"

# Fetch release info
echo "Fetching release info..."
release_json=$(curl -s --max-time 10 \
    https://api.github.com/repos/GloriousEggroll/proton-ge-custom/releases/latest)

if [[ -z "$release_json" || "$release_json" != *'"tag_name"'* ]]; then
    echo "Error: Failed to fetch release info from GitHub." >&2
    exit 1
fi

# Resolve release URL for current architecture
echo "Fetching release for your arch..."

case "$(uname -m)" in
    aarch64|arm64) tarball_pattern='\-aarch64\.tar\.gz$' ;;
    x86_64)        tarball_pattern='\-x86_64\.tar\.gz$' ;;
    *)
        echo "Error: Unsupported architecture: $(uname -m)." >&2
        echo "GE-Proton is only available for x86_64 and aarch64." >&2
        exit 1
        ;;
esac

tarball_url=$(echo "$release_json" |
    grep -o '"browser_download_url": *"[^"]*"' |
    cut -d\" -f4 |
    grep -E "$tarball_pattern" |
    head -n1 || true)

tarball_name=$(basename "$tarball_url")
release_name=${tarball_name%.tar.gz}

if [[ -z "$tarball_url" ]]; then
    echo "Error: Could not find a matching release for your arch ($(uname -m))." >&2
    exit 1
fi

# Skip if already installed
if [[ -d "$steam_dir/compatibilitytools.d/$release_name" ]]; then
    echo "Latest release $release_name is already installed."
    exit 0
fi

# Resolve checksum URL
checksum_url=$(echo "$release_json" |
    grep -o '"browser_download_url": *"[^"]*"' |
    cut -d\" -f4 |
    grep "$release_name.sha512sum$" || true)

if [[ -z "$checksum_url" ]]; then
    echo "Error: Could not find a checksum for $tarball_name in the release." >&2
    exit 1
fi

# Use cached tarball from tmp if valid, resume if incomplete
if [[ -f "$tarball_name" ]]; then
    echo "Found cached release: $release_name"
    echo "Verifying download..."

    if curl -sL "$checksum_url" | sha512sum -c - &>/dev/null; then
        echo "Cached release OK, skipping download."
    else
        echo "Cached release is incomplete, resuming download..."
        curl -C - -L "$tarball_url" -o "$tarball_name" --progress-bar
        echo "Verifying download..."

        if ! curl -sL "$checksum_url" | sha512sum -c - &>/dev/null; then
            echo "Resumed download corrupt, falling back to fresh download..."
            rm -f "$tarball_name"
            curl -L "$tarball_url" -o "$tarball_name" --progress-bar
            echo "Verifying download..."

            if ! curl -sL "$checksum_url" | sha512sum -c -; then
                echo "Error: Verification failed! The downloaded release may be corrupt." >&2
                exit 1
            fi
        fi
    fi

# Nuke the temporary working directory and download the tarball
else
    echo "Cleaning temporary directory..."
    rm -rf /tmp/proton-ge-custom
    mkdir /tmp/proton-ge-custom
    cd /tmp/proton-ge-custom
    echo "Downloading release: $release_name..."
    curl -L "$tarball_url" -o "$tarball_name" --progress-bar
    echo "Verifying download..."

    if ! curl -sL "$checksum_url" | sha512sum -c -; then
        echo "Error: Verification failed! The downloaded release may be corrupt." >&2
        exit 1
    fi
fi

# Extract the GE-Proton tarball to the Steam compatibility tools folder
echo "Extracting $tarball_name to the Steam compatibility tools folder..."
tar -xf "$tarball_name" -C "$steam_dir/compatibilitytools.d/" \
    || { echo "Error: Extraction failed!" >&2; exit 1; }

echo "Done :)"
```

The shell commands above can be run as a script by pasting the commands in a file and adding the following to the top of the file assuming you have 'bash' installed:
```bash
#!/bin/bash
set -euo pipefail
trap 'echo "Error" >&2' ERR
```

Save the file and make the script executable by adding the executable bit:
```bash
chmod +x file.sh
```

#### Flatpak

This section is for those that use the Steam Flatpak.

##### Flathub

The Steam Flatpak and [the unofficial build of GE-Proton provided by Flathub](https://github.com/flathub/com.valvesoftware.Steam.CompatibilityTool.Proton-GE) are not supported by GloriousEggroll nor Valve and were not tested with all possible games and cases. They can behave differently from the upstream builds. Use at your own risk.

1. [Add the Flathub repository](https://flatpak.org/setup/).
2. Run:
	```bash
	flatpak install com.valvesoftware.Steam.CompatibilityTool.Proton-GE
	```
3. [Enable proton-ge-custom in Steam](#enabling).

##### Manual

1. Download a release from the [Releases](https://github.com/GloriousEggroll/proton-ge-custom/releases) page.
2. Create a Steam compatibility tools directory at `~/.var/app/com.valvesoftware.Steam/data/Steam/compatibilitytools.d/` if it does not exist.
3. Extract the release tarball into `~/.var/app/com.valvesoftware.Steam/data/Steam/compatibilitytools.d/`.
   * `tar -xf GE-ProtonVERSION.tar.gz -C ~/.var/app/com.valvesoftware.Steam/data/Steam/compatibilitytools.d/`
4. Restart Steam.
5. [Enable proton-ge-custom in Steam](#enabling).   

*Get the latest GE-Proton release through your terminal. It is assumed that you have coreutils and curl installed:*
```bash
# Make a temporary working directory
echo "Making sure temporary directory exists..."
mkdir -p /tmp/proton-ge-custom
cd /tmp/proton-ge-custom

steam_dir=~/.var/app/com.valvesoftware.Steam/data/Steam

# Verify Steam data directory exists
if [[ ! -d "$steam_dir" ]]; then
    echo "Error: Steam (flatpak) data directory not found." >&2
    echo "Please launch Steam at least once to populate it." >&2
    exit 1
fi

# Make a Steam compatibility tools folder if it does not exist
mkdir -p "$steam_dir/compatibilitytools.d"

# Fetch release info
echo "Fetching release info..."
release_json=$(curl -s --max-time 10 \
    https://api.github.com/repos/GloriousEggroll/proton-ge-custom/releases/latest)

if [[ -z "$release_json" || "$release_json" != *'"tag_name"'* ]]; then
    echo "Error: Failed to fetch release info from GitHub." >&2
    exit 1
fi

# Resolve release URL for current architecture
echo "Fetching release for your arch..."

case "$(uname -m)" in
    aarch64|arm64) tarball_pattern='-aarch64\.tar\.gz$' ;;
    x86_64)        tarball_pattern='\-x86_64\.tar\.gz$' ;;
    *)
        echo "Error: Unsupported architecture: $(uname -m)." >&2
        echo "GE-Proton is only available for x86_64 and aarch64." >&2
        exit 1
        ;;
esac

tarball_url=$(echo "$release_json" |
    grep -o '"browser_download_url": *"[^"]*"' |
    cut -d\" -f4 |
    grep -E "$tarball_pattern" |
    head -n1 || true)

tarball_name=$(basename "$tarball_url")
release_name=${tarball_name%.tar.gz}

if [[ -z "$tarball_url" ]]; then
    echo "Error: Could not find a matching release for your arch ($(uname -m))." >&2
    exit 1
fi

# Skip if already installed
if [[ -d "$steam_dir/compatibilitytools.d/$release_name" ]]; then
    echo "Latest release $release_name is already installed."
    exit 0
fi

# Resolve checksum URL
checksum_url=$(echo "$release_json" |
    grep -o '"browser_download_url": *"[^"]*"' |
    cut -d\" -f4 |
    grep "$release_name.sha512sum$" || true)

if [[ -z "$checksum_url" ]]; then
    echo "Error: Could not find a checksum for $tarball_name in the release." >&2
    exit 1
fi

# Use cached tarball from tmp if valid, resume if incomplete
if [[ -f "$tarball_name" ]]; then
    echo "Found cached release: $release_name"
    echo "Verifying download..."

    if curl -sL "$checksum_url" | sha512sum -c - &>/dev/null; then
        echo "Cached release OK, skipping download."
    else
        echo "Cached release is incomplete, resuming download..."
        curl -C - -L "$tarball_url" -o "$tarball_name" --progress-bar
        echo "Verifying download..."

        if ! curl -sL "$checksum_url" | sha512sum -c - &>/dev/null; then
            echo "Resumed download corrupt, falling back to fresh download..."
            rm -f "$tarball_name"
            curl -L "$tarball_url" -o "$tarball_name" --progress-bar
            echo "Verifying download..."

            if ! curl -sL "$checksum_url" | sha512sum -c -; then
                echo "Error: Verification failed! The downloaded release may be corrupt." >&2
                exit 1
            fi
        fi
    fi

# Nuke the temporary working directory and download the tarball
else
    echo "Cleaning temporary directory..."
    rm -rf /tmp/proton-ge-custom
    mkdir /tmp/proton-ge-custom
    cd /tmp/proton-ge-custom
    echo "Downloading release: $release_name..."
    curl -L "$tarball_url" -o "$tarball_name" --progress-bar
    echo "Verifying download..."

    if ! curl -sL "$checksum_url" | sha512sum -c -; then
        echo "Error: Verification failed! The downloaded release may be corrupt." >&2
        exit 1
    fi
fi

# Extract the GE-Proton tarball to the Steam compatibility tools folder
echo "Extracting $tarball_name to the Steam compatibility tools folder..."
tar -xf "$tarball_name" -C "$steam_dir/compatibilitytools.d/" \
    || { echo "Error: Extraction failed!" >&2; exit 1; }

echo "Done :)"
```

The shell commands above can be run as a script by pasting the commands in a file and adding the following to the top of the file assuming you have 'bash' installed:
```bash
#!/bin/bash
set -euo pipefail
trap 'echo "Error" >&2' ERR
```

Save the file and make the script executable by adding the executable bit:
```bash
chmod +x file.sh
```

#### Snap

This section is for those that use the Steam [Snap](https://snapcraft.io/steam).

This unofficial build isn't supported by GloriousEggroll nor Valve and wasn't tested with all possible games and cases. It can behave differently from the upstream builds. Use at your own risk.

##### Manual

1. Download a release from the [Releases](https://github.com/GloriousEggroll/proton-ge-custom/releases) page.
2. Create a `~/snap/steam/common/.steam/steam/compatibilitytools.d/` directory if it does not exist.
3. Extract the release tarball into `~/snap/steam/common/.steam/steam/compatibilitytools.d/`.
   * `tar -xf GE-ProtonVERSION.tar.gz -C ~/snap/steam/common/.steam/steam/compatibilitytools.d/`
4. Restart Steam.
5. [Enable proton-ge-custom in Steam](#enabling).

## Building

1. Clone this repository by executing:

```sh
git clone --recurse-submodules https://github.com/gloriouseggroll/proton-ge-custom
```

2. Drop any custom patches into patches/, then open patches/protonprep-valve-staging.sh and add a patch line for them under `#WINE CUSTOM PATCHES` in the same way the others are done.

3. Apply all of the patches in patches/ by running:

```sh
./patches/protonprep-valve-staging.sh &> patchlog.txt
```

in the main proton-ge-custom directory. Open `patchlog.txt` and search for "fail" to make sure no patch failures occured. An easy way to do this is like so:

```sh
grep -i fail patchlog.txt
grep -i error patchlog.txt 
```

4. Navigate to the parent directory containing the proton-ge-custom folder.

5. Type the following:

```sh
mkdir build && cd build
../configure.sh --build-name=SOME-BUILD-NAME-HERE
make redist &> log
```

The build will be placed within the build directory as SOME-BUILD-NAME-HERE.tar.gz.

## Enabling

1. Right click any game in Steam and click `Properties`.
2. At the bottom of the `Compatibility` tab, Check `Force the use of a specific Steam Play compatibility tool`, then select the desired Proton version.
3. Launch the game.

## Options


<a id="enable-hdr"></a>

###### HDR

HDR is detected automatically; `PROTON_ENABLE_HDR=1` and `PROTON_USE_HDR=1`
are no longer required. The game, monitor, compositor, and Vulkan presentation
path must support HDR, and HDR must be enabled in the desktop or Gamescope.

This covers DX11 through DXVK and DX12 through VKD3D-Proton: both use the
DXVK-provided DXGI for output queries, with their respective Vulkan presenters
checking HDR surface support.

- Detection is per monitor: the game sees HDR only on the monitor it is
  displayed on, and other connected monitors (HDR or SDR) do not affect it.
- Native Wine Wayland uses the compositor's color-management information for
  each output. Select that driver with `PROTON_ENABLE_WAYLAND=1` when using a
  native Wayland desktop outside Gamescope.
- Gamescope's XWayland path uses its HDR output feedback. Ordinary X11/XWayland
  paths without HDR feedback default to SDR; this does not add HDR support to them.

For native Wine Wayland without Gamescope, use:

```bash
PROTON_ENABLE_WAYLAND=1 %command%
```

Remove `PROTON_ENABLE_HDR=1`, `PROTON_USE_HDR=1`, and `DXVK_HDR=1` from the
game's launch options to use automatic detection. This applies to both DX11
and DX12. When using Gamescope, keep its HDR configuration and use Wine's
default XWayland driver instead of adding the Wayland option above.

Use `DXVK_NO_HDR=1 %command%` to disable HDR reporting. The old Proton HDR
options are still accepted for compatibility; setting either to `0` disables
HDR (if both are set, `PROTON_USE_HDR` takes precedence). Setting them to `1`
no longer forces HDR on Wayland; use `PROTON_FORCE_HDR=1` for that. Explicit
HDR opt-in is retained for older X11 HDR WSI implementations without output
feedback.

> [!NOTE]
> Automatic detection does not change your desktop's HDR setting, select Wine
> Wayland automatically, or force the game's own HDR setting on. Gamescope's
> HDR mode and WSI support still need to be configured normally.

###### How native Wayland decides whether a monitor is HDR

Wayland has no "HDR on/off" flag that applications can read. Wine instead
compares two luminance values the compositor reports for each output through
the standard color-management protocol: the maximum luminance, and the
reference luminance (the brightness of SDR white). The output is treated as HDR
only when the maximum is above the reference, i.e. when there is headroom for
highlights brighter than SDR white. This is the same check on every compositor.

###### KDE Plasma: HDR enabled but the game only offers SDR

If Plasma's SDR brightness is set to your monitor's peak brightness, KWin
reports the same value for reference and maximum luminance. That has no HDR
headroom, so Wine reports the monitor as SDR, even though Plasma's HDR toggle
is on. This is common on monitors with a low peak (DisplayHDR 400/600 class,
around 400-600 nits), where raising SDR brightness to the peak makes the
desktop look as bright as it did in SDR mode.

To get HDR in games, either:

- Lower Plasma's SDR brightness below the monitor's peak brightness
  (System Settings → Display & Monitor), then restart the game, or
- Launch with `PROTON_FORCE_HDR=1` (see below).

Why we don't simply read Plasma's HDR toggle: GE-Proton11-10 and 11-11 did
this through KWin's `kde-output-device-v2` protocol
([#838](https://github.com/GloriousEggroll/proton-ge-custom/issues/838)).
KWin and Wayland color-management developers pointed out two problems:

- That protocol is a private interface for Plasma's own display settings, not
  meant for applications, and can change without notice.
- With SDR brightness at the peak, there is genuinely no headroom: a game's
  HDR mode cannot show highlights brighter than the desktop's white, and its
  tone mapping may look flatter than SDR. Reporting SDR there is correct by
  the Wayland definition of HDR.

We agree on both points and removed it, so KDE now uses the same standard
check as every other compositor. `PROTON_FORCE_HDR=1` remains for users who
want HDR offered regardless (for example for its wider color gamut).

###### Forcing HDR: `PROTON_FORCE_HDR=1`

`PROTON_FORCE_HDR=1` reports every Wine Wayland output as HDR-enabled, whatever
the compositor reports. Use it when:

- KDE Plasma reports SDR because SDR brightness is at the monitor's peak (see
  above).
- Your compositor switches a monitor to HDR when a fullscreen game presents
  HDR content, and you keep the desktop in SDR, e.g. Hyprland's
  `render:cm_auto_hdr`. Without the override the game sees an SDR monitor,
  never requests HDR, and the compositor never switches.

```bash
PROTON_ENABLE_WAYLAND=1 PROTON_FORCE_HDR=1 %command%
```

> [!WARNING]
> Only use it per game, on monitors you know can display HDR. On a monitor
> that is really SDR, games may show washed-out or faded colors, and some games
> hang or fail to start (for example Saints Row on NVIDIA,
> [#541](https://github.com/GloriousEggroll/proton-ge-custom/issues/541)).
> That is why `PROTON_ENABLE_HDR=1` no longer forces HDR. `DXVK_NO_HDR=1`
> still takes precedence. The override applies to native Wine Wayland only;
> under Gamescope, Gamescope's own HDR state is used.

##### Enabling NTSync
For NTSync to work, your kernel must be version 6.14 or newer and built with `CONFIG_NTSYNC=y` or `CONFIG_NTSYNC=m`. On non-systemd systems, you must also have a `ulimit -Hn` of 524288 or higher.
If using `CONFIG_NTSYNC=m`, a module loading configuration is required followed by a reboot:

/etc/modules-load.d/ntsync.conf
```
ntsync
```
You can also manually enable the module without reboot, just keep in mind the above configuration is needed for it to persist after reboots:
```
sudo modprobe ntsync
```
If on a non-systemd system with an inadequate `ulimit -Hn`, adjusting limits is required followed by a reboot:

/etc/security/limits.d/26-steam-nofile.conf
```
*               hard    nofile             524288
```

##### Enabling FSR 4

To download and install `amdxcffx64.dll` for FSR 4 upgrades in compatible games with FSR 3.1, use:

```bash
PROTON_FSR4_UPGRADE=1 %command%
```

Use the same option for RDNA3 GPUs. The old `PROTON_FSR4_RDNA3_UPGRADE` option is obsolete and has no effect; replace it with `PROTON_FSR4_UPGRADE`. GPU, driver, and game compatibility are still required.

The default DLL version is selected from the `fsr_40_drv` entries in the [upscaler manifest](https://loathingkernel.github.io/proton-upscalers/manifest.json), not pinned to a version in Proton. As of January 2, 2027, the default is **4.1.2**. To request a specific available version, use, for example, `PROTON_FSR4_UPGRADE=4.1.1 %command%`. If the requested version is absent from the manifest, the downloader falls back to the latest non-development entry.

GE-Proton's DLL downloader remains opt-in: it does not automatically download `amdxcffx64.dll` without enabling this option. Without it, games use the FSR version they ship with, which can be older (e.g. 4.0.3). To enable it for every game, create a file `user_settings.py` in the GE-Proton folder that contains `user_settings = {"PROTON_FSR4_UPGRADE": "1"}`; a game's launch options still take priority, and the file has to be copied to each new GE-Proton version. `PROTON_FSR4_INDICATOR=1` enables the FSR upscaling and frame-generation watermarks.

On AMD GPUs the FSR 4 model follows the GPU. To force one, set `FSR4_MODEL` (or `PROTON_FSR4_MODEL`) to `fp8`, `int8`, `int8_lite` or `int8_rdna2`, for example `PROTON_FSR4_UPGRADE=1 FSR4_MODEL=int8 %command%`. The value is not checked against the GPU. `DXIL_SPIRV_CONFIG=wmma_rdna3_workaround` makes RDNA3 use the FP8 model through emulation; with one of the `int8` values set, the INT8 model is kept. `int8_lite` needs an FSR 4.1.2 or newer `amdxcffx64.dll`; the current default is new enough. To use your own copy of the DLL, give its path: `PROTON_FSR4_UPGRADE=/absolute/path/to/amdxcffx64.dll`.

Environment variable options:

Disable Steam Input for the game before using the Sony controller compatibility options below. This allows Wine to use the physical controller's HIDRAW interface instead of Steam's virtual controller.

Wired [VitaPad v.2.0.0](https://github.com/carlelieser/vitapad/releases/tag/v.2.0.0) (`054c:1337`) is exposed as a DualShock 4 v2 by default through HIDRAW, without an opt-in variable or SDL mapping. This maps the face buttons, both sticks, D-pad, Select/Start to Share/Options, and rear-touch L2/R2 and L3/R3. L2/R2 remain digital; rumble, motion and DS4 touchpad input are not available. The existing `PROTON_SONY_DUALSHOCK4_V2_AS_V1=1` option also applies to VitaPad. Unreleased VitaPad builds with a different button layout are not supported by this mapping.

VitaPad DS4 emulation requires read/write access to its `/dev/hidraw*` device. If your distribution's controller rules do not include VitaPad, a system administrator can add this udev rule to `/etc/udev/rules.d/70-vitapad.rules`, reload the rules, and reconnect the device:

```udev
KERNEL=="hidraw*", ATTRS{idVendor}=="054c", ATTRS{idProduct}=="1337", MODE="0660", TAG+="uaccess"
```

Without HIDRAW access, Wine retains its normal SDL fallback, which does not provide this DS4 emulation. Explicit `PROTON_USE_SDL`/`PROTON_PREFER_SDL` or HIDRAW-disable options also bypass the emulation. Disable Steam Input when testing native DS4 detection and PlayStation button icons.

| Compat config string  | Environment Variable           | Description  |
| :-------------------- | :----------------------------- | :----------- |
|                       | <tt>PROTON_LOG</tt>            | Convenience method for dumping a useful debug log to `$HOME/steam-$APPID.log`. For more thorough logging, use `user_settings.py`. |
|                       | <tt>PROTON_DUMP_DEBUG_COMMANDS</tt> | When running a game, Proton will write some useful debug scripts for that game into `$PROTON_DEBUG_DIR/proton_$USER/`. |
|                       | <tt>PROTON_DEBUG_DIR</tt>      | Root directory for the Proton debug scripts, `/tmp` by default. |
| <tt>wined3d</tt>      | <tt>PROTON_USE_WINED3D</tt>    | Use OpenGL-based wined3d instead of Vulkan-based DXVK for d3d11 and d3d10. This used to be called `PROTON_USE_WINED3D11`, which is now an alias for this same option. |
| <tt>nod8vk</tt>       | <tt>PROTON_NO_D8VK</tt>        | Use OpenGL-based wined3d instead of DXVK's d8vk for d3d8 games. d8vk is the default, and is also disabled by `PROTON_USE_WINED3D`. `PROTON_DXVK_D3D8` is no longer needed. |
| <tt>nod7vk</tt>       | <tt>PROTON_NO_D7VK</tt>        | Use Wine's ddraw instead of D7VK for 32-bit D3D7/6/5/3 games. D7VK is the default (DirectDraw-only calls are passed through to Wine's ddraw), and is also disabled by `PROTON_USE_WINED3D`. `PROTON_USE_D7VK` is no longer needed. |
| <tt>cncddraw</tt>     | <tt>PROTON_USE_CNC_DDRAW</tt>  | Use [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) instead of D7VK for 32-bit 2D DirectDraw games. On by default for Warcraft II: Battle.net Edition (`umu-w2bn`), Warcraft: Orcs & Humans (`umu-war1`), Diablo (`umu-drtl`) and Diablo: Hellfire (`umu-drtl2`), `PROTON_USE_CNC_DDRAW=0` turns it off. Its settings are in `C:\windows\syswow64\ddraw.ini` of the prefix (a section for the game overrides `[ddraw]`), or in the file named by `CNC_DDRAW_CONFIG_FILE`. |
|                       | <tt>PROTON_DOSBOX_WINDOWED</tt> | DOSBox games (`dosbox*.exe` launched directly) are started with `-fullscreen`, using the `fullresolution` of their `dosbox.conf`. Set to `1` to keep the window. Alt+Enter still switches in the game. |
| <tt>nod3d12</tt>      | <tt>PROTON_NO_D3D12</tt>       | Disables DX12. |
| <tt>nod3d11</tt>      | <tt>PROTON_NO_D3D11</tt>       | Disables DX11. |
| <tt>nod3d10</tt>      | <tt>PROTON_NO_D3D10</tt>       | Disables DX10. |
| <tt>nod3d9</tt>      | <tt>PROTON_NO_D3D9</tt>        | Disables DX9.  |
| <tt>noesync</tt>      | <tt>PROTON_NO_ESYNC</tt>       | Do not use eventfd-based in-process synchronization primitives. |
| <tt>nofsync</tt>      | <tt>PROTON_NO_FSYNC</tt>       | Do not use futex-based in-process synchronization primitives. (Automatically disabled on systems with no `FUTEX_WAIT_MULTIPLE` support.) |
| <tt>nontsync</tt>      | <tt>PROTON_NO_NTSYNC</tt>       | Do not use the ntsync kernel module for in-process synchronization primitives. |
| <tt>forcelgadd</tt>   | <tt>PROTON_FORCE_LARGE_ADDRESS_AWARE</tt> | Force Wine to enable the LARGE_ADDRESS_AWARE flag for all executables. |
|                       | <tt>WINE_DISABLE_EXE_ASLR</tt> | Set to `1` to disable ASLR for executable images while leaving DLL relocation enabled. Use this for applications that require the main executable to remain at its preferred base address, such as some 32-bit applications that store data in otherwise unused code-pointer bits. |
| <tt>heapdelayfree</tt>| <tt>PROTON_HEAP_DELAY_FREE</tt>| Delay freeing some memory, to work around application use-after-free bugs. |
| <tt>noxim</tt>        | <tt>PROTON_NO_XIM</tt>         | Don't use the X input method (XIM) in the X11 driver. Games then receive every key press, dead keys included, so keys such as <tt>&#96;</tt>, <tt>'</tt> and <tt>^</tt> can be bound, and dead keys combine like Windows for Latin letters. Leave it unset for Chinese, Japanese or Korean input methods, and for dead keys of other scripts, such as Greek. Has no effect with the Wayland driver. |
|                       | <tt>HOST_LC_ALL</tt>           | Set value to a locale to override all other system locale settings for a game.  This variable should be used instead of `LC_ALL`. |
| <tt>enablenvapi</tt>  | <tt>PROTON_ENABLE_NVAPI</tt>   | Enable NVIDIA's NVAPI GPU support library. |
| <tt>noforcelgadd</tt> |                                | Disable forcelgadd. If both this and `forcelgadd` are set, enabled wins. |
| <tt>oldglstr</tt>     | <tt>PROTON_OLD_GL_STRING</tt>  | Set some driver overrides to limit the length of the GL extension string, for old games that crash on very long extension strings. |
| <tt>cmdlineappend:</tt>|                               | Append the string after the colon as an argument to the game command. May be specified more than once. Escape commas and backslashes with a backslash. |
| <tt>xalia or noxalia</tt>               | <tt>PROTON_USE_XALIA</tt>                 | Enable Xalia, a program that can add a gamepad UI for some keyboard/mouse interfaces, or set to 0 to disable. The default is to enable it dynamically based on window contents. |
| <tt>seccomp</tt>      | <tt>PROTON_USE_SECCOMP</tt>    | Enable seccomp-bpf filter to emulate native syscalls, required for some DRM protections to work. |
| <tt>nowritewatch</tt> | <tt>PROTON_NO_WRITE_WATCH</tt> | Disable support for memory write watches in ntdll. This should only be applied if you have verified that the game can operate without write watches. This can improves performance for some very specific games. |
|                       | <tt>WINE_FULLSCREEN_FSR</tt>   | Enable AMD FidelityFX Super Resolution (FSR), use in conjunction with `WINE_FULLSCREEN_FSR_STRENGTH`. Only works in Vulkan games (DXVK and VKD3D-Proton included). |
|                       | <tt>WINE_FULLSCREEN_FSR_STRENGTH</tt> | AMD FidelityFX Super Resolution (FSR) strength, the default sharpening of 5 is enough without needing modification, but can be changed with 0-5 if wanted. 0 is the maximum sharpness, higher values mean less sharpening. 2 is the AMD recommended default and is set by GE-Proton by default. |
|                       | <tt>WINE_FULLSCREEN_FSR_CUSTOM_MODE</tt> | Set fake resolution of the screen. This can be useful in games that render in native resolution regardless of the selected resolution. Parameter `WIDTHxHEIGHT` |
|                       | <tt>WINE_DO_NOT_CREATE_DXGI_DEVICE_MANAGER</tt> | Set to 1 to enable. Required for video playback in some games to not be miscolored (usually tinted pink) |
|                       | <tt>COPYPREFIX</tt> | Set to 1 to enable. If -steamdeck is used on steam (or SteamDeck=1 is set), copies the game's prefix and shader cache from the game partition to the local steam steamapps folder. Logic is reversed if -steamdeck not enabled (or SteamDeck=0) |
| `fsr4`               | `PROTON_FSR4_UPGRADE`          | Download `amdxcffx64.dll` for FSR 4 upgrades in compatible FSR 3.1 games, including on RDNA3. Set to `1` for the manifest-selected default, or specify an available version such as `4.1.1`. See [Enabling FSR 4](#enabling-fsr-4) for version selection and compatibility notes. |
| `fsr4hud`            | `PROTON_FSR4_INDICATOR`        | Enable the FSR upscaling and frame-generation watermarks (`FSR_WATERMARK=1` and `FSR_FG_WATERMARK=1`). |
| `fsr3`               | `PROTON_FSR3_UPGRADE`          |                                                                                                                                                                                                                                                                                                                                                                                                                                       |
| `dlss`               | `PROTON_DLSS_UPGRADE`          | Automatically download and use newer versions of `nvngx_dlss(d\|g).dll` DLLs. Version to download can be specified by supplying it as a value, like so `PROTON_DLSS_UPGRADE="310.2"`, instead of `1`, to download version `310.2.1.0`. This option also sets `DXVK_NVAPI_DRS_SETTINGS` to use the latest preset. If you provide your own config for it through this environment variable, your configuration is going to be applied.. |
| `dlsshud`            | `PROTON_DLSS_INDICATOR`        | Enable the DLSS indicator through DXVK-NVAPI. This is separate from `PROTON_FSR4_INDICATOR`. |
| `xess`               | `PROTON_XESS_UPGRADE`          |                                                                                                                                                                                                                                                                                                                                                                                                                                       |
| `streamline`         | `PROTON_STREAMLINE_UPGRADE`    | Download a newer NVIDIA Streamline (`sl.*.dll`) and load it instead of the game's copy, for games whose Streamline is too old for driver DLSS overrides (e.g. DLSS Multi Frame Generation). A specific version can be given instead of `1`. Not combined with OptiScaler. |
|                      | `PROTON_ENABLE_NGX_UPDATER`    | NVIDIA driver R620 or newer: let the driver's NGX updater (`nvngx_update.exe`) download newer DLSS versions and use them instead of the game's copies. Also sets `DXVK_NVAPI_DRS_SETTINGS` to the same DLSS overrides as `PROTON_DLSS_UPGRADE`, unless you set it yourself. Does not update Streamline, see `PROTON_STREAMLINE_UPGRADE`. |
| `sdlinput`           | `PROTON_USE_SDL` or `PROTON_PREFER_SDL` | Uses SDL input instead of HIDRAW/Steam Input. |
|                      | `PROTON_SONY_DUALSENSE_EDGE_AS_DUALSENSE` | Expose a native DualSense Edge as a regular DualSense to games without Edge support. Enabled automatically for Diablo IV; set to `0` to disable. Skipped when a Steam Input virtual controller is present. Physical controller identity and native reports are preserved for audio, haptics, and hotplug handling. |
|                      | `PROTON_DUALSENSE_BT_AS_USB` | Enabled by default when Steam Input is disabled for the game: a Bluetooth-connected DualSense or DualSense Edge is presented to games as a wired (USB) controller, so games that only support the USB protocol get adaptive triggers, lightbar, player LEDs, rumble, motion and touchpad over Bluetooth. Set to `0` to keep the Bluetooth report layout. |
|                      | `PROTON_DUALSENSE_BT_HAPTICS` | Enabled by default together with `PROTON_DUALSENSE_BT_AS_USB`: games get the controller's four-channel audio endpoint, and its HD haptics (channels 3 and 4) and speaker audio (channels 1 and 2) are sent to the Bluetooth controller. Speaker audio is played by headphones plugged into the controller, otherwise by its speaker. Set to `0` to disable both. |
|                      | `PROTON_DUALSENSE_SPEAKER` | Set to `0` to mute the speaker of a DualSense or DualSense Edge, over USB and Bluetooth, for games that have no setting for it. Haptics keep working, and so do headphones plugged into the controller (over USB this needs Linux 6.18 or newer: older kernels do not report the headphone jack, so headphones are muted as well). |
|                      | `PROTON_DUALSHOCK4_BT_AS_USB` | Enabled by default when Steam Input is disabled for the game: a Bluetooth-connected DualShock 4 is presented to games as a wired (USB) controller with the USB report layout, so games that only handle a wired DualShock 4 get correct input, rumble, lightbar, motion and touchpad over Bluetooth. Set to `0` to keep the Bluetooth report layout. |
|                      | `PROTON_DUALSHOCK4_BT_AUDIO` | Enabled by default together with `PROTON_DUALSHOCK4_BT_AS_USB`: games get the controller's stereo speaker and headset microphone endpoints. Speaker audio is sent to the Bluetooth controller's speaker, or to a headset plugged into the controller, and the microphone of a plugged-in headset is captured over Bluetooth. Set to `0` to disable. |
|                      | `PROTON_SONY_BT_STEADY_REPORTS` | Enabled by default: when a Bluetooth DualShock 4 or DualSense is presented to the game as a wired DualShock 4, the last controller state is repeated whenever a Bluetooth report is late, so the game gets a steady report stream like from a wired controller. This stops games such as God of War from releasing held buttons over Bluetooth. Repeats stop after 200 ms without a real report. Set to `0` to disable. |
|                      | `PROTON_SONY_DUALSENSE_AS_DUALSHOCK4` | Set to `1` to expose a DualSense or DualSense Edge as a DualShock 4 v2. Use this for older games that support DS4 correctly but have missing or broken DualSense mappings. This preserves the game's DS4 button mappings and icons while translating input, rumble, lightbar, and feature reports. When the Steam Input fallback is active, it also advertises the detected DualSense as a DS4 profile. It is enabled by default for a list of games with good DS4 support; set it to `0` to turn it off for those. |
|                      | `PROTON_SONY_DUALSHOCK4_V2_AS_V1` | Set to `1` to expose a DualShock 4 v2 as a DualShock 4 v1. When combined with `PROTON_SONY_DUALSENSE_AS_DUALSHOCK4=1`, a DualSense or DualSense Edge is exposed directly as DS4 v1. Input, output, feature reports, controller audio, haptics, and hotplug handling continue to use the physical controller internally. |
|                      | `PROTON_STEAM_INPUT_XBOX_PROMPTS` | Set to `1` to report a Steam Deck or Steam Controller to the game as an Xbox One controller through Steam Input, for games that otherwise show keyboard prompts. Enabled by default for Rune Factory 5. |
|                      | `PROTON_SONY_HIDRAW_XINPUT` | Set to `1` to translate a DualShock 4, DualSense, or DualSense Edge HIDRAW device to XInput, including conventional two-motor rumble. Use this when a game has missing or incorrect native Sony mappings. The controller mappings are corrected, but the game's displayed button icons may not change. |
|                      | `PROTON_SONY_AUTO_XINPUT` | Enabled by default, replacing the general per-game forced-XInput list. Provide a Sony XInput fallback and matching Xbox DirectInput VID/PID while keeping native HID available; withdraw that controller's automatic fallback and identity projection when the process consumes native HID input. Where available, Steam Input queries report DS4 or DS5 identity and button origins. Real Steam Input and explicit Sony compatibility overrides take priority. Set to `0` to disable. See [controller details](docs/CONTROLLERS.md#automatic-sony-xinput-fallback). |
|                      | `PROTON_ENABLE_KEYBOARD_GAMEPADS` | Set to `1` to keep the joystick that some keyboards with analog keys (for example Keychron HE boards) expose on their keyboard interface, over USB or Bluetooth. By default it is not presented to games as a controller, because it takes XInput slot 0 from the real controller and games can switch to it when the real one is unplugged. Controllers and mice are not affected. |
|                      | `PROTON_STEAMINPUT_FALLBACK` | Set to `1` to provide an XInput-backed replacement for the Steam Input interface required by some games. This allows controller support outside Steam and can work around unavailable Steam Input profile switching under Wine-Wayland. When native Steam Input is enabled for the current session, the native Steam controller and mappings remain authoritative and the fallback stays inactive. Combine it with `PROTON_SONY_HIDRAW_XINPUT=1` for Sony controllers; Xbox controllers can use the fallback directly. When active, the fallback detects connected DS4 and DualSense/Edge devices dynamically, updates the advertised profile after hotplugging, and defaults to Xbox for other controllers or when none are connected. `PROTON_STEAMINPUT_XINPUT_FALLBACK=1` remains supported as a compatibility alias. |
|                      | `PROTON_STEAMINPUT_LAYOUT_XBOX` | Force the fallback controller to use the Xbox One profile instead of automatic layout detection. |
|                      | `PROTON_STEAMINPUT_LAYOUT_DS4` | Force the fallback controller to use the DualShock 4 profile instead of automatic layout detection. |
|                      | `PROTON_STEAMINPUT_LAYOUT_DS5` | Force the fallback controller to use the DualSense profile instead of automatic layout detection. |
| `pipewire`           | `PROTON_USE_PIPEWIRE` or `PROTON_ENABLE_PIPEWIRE` | Use `winepipewire.drv` (by M0n7y5, from CachyOS) to talk to PipeWire directly instead of through pipewire-pulse. Opt-in for now. Supports audio device hotplug, USB DualSense/DualSense Edge haptics and speaker routing and the DualShock 4 USB endpoints (sent straight to the controller's PipeWire node, with the same endpoint ids and Sony modes as `winepulse.drv`), and the Bluetooth DualSense haptics/speaker and DualShock 4 speaker/microphone audio (`PROTON_DUALSENSE_BT_HAPTICS`, `PROTON_DUALSHOCK4_BT_AUDIO`). Falls back to PulseAudio and ALSA when PipeWire is not available. `WINE_AUDIO_DRIVER` (e.g. `pulse`) overrides the driver list. Note: with a USB DualSense on a profile that exposes the controller as one four-channel output (the default ALSA 4.0 profile, UCM "Direct" or Pro Audio), that output's volume also scales the haptics and speaker. New devices often start at 40%, so set the controller's output to 100% in your sound settings (or `wpctl set-volume <id> 1.0`) for full strength. UCM's split "Default"/"HiFi" profiles are not affected. |
| `wayland`            | `PROTON_USE_WAYLAND` or `PROTON_ENABLE_WAYLAND` | Enables the Wayland driver. |
| `hdr`                | `PROTON_ENABLE_HDR` or `PROTON_USE_HDR` | Legacy HDR overrides; no longer required for automatic detection in DX11 or DX12, and `1` no longer forces HDR on Wayland (use `PROTON_FORCE_HDR`). Set to `0` to disable HDR reporting. If both are set, `PROTON_USE_HDR` takes precedence. Does not select the Wayland driver. See [HDR](#hdr). |
| `forcehdr`           | `PROTON_FORCE_HDR` | Report HDR on every Wine Wayland output even when the compositor reports SDR, e.g. KDE Plasma with SDR brightness at the monitor's peak, or Hyprland's `render:cm_auto_hdr` switching. Can cause faded colors or hangs on real SDR monitors. `DXVK_NO_HDR=1` takes precedence. See [Forcing HDR](#forcing-hdr-proton_force_hdr1). |
|                      | `DXVK_NO_HDR` | Set to `1` to disable HDR reporting on both Wine display drivers, including for DX12 through the shared DXGI implementation. Takes precedence over HDR opt-in flags. |
|                      | `PROTON_USE_X11_EXCLUSIVE` | Under Wine-Wayland, use `winex11.drv` only for the executable specified by this value. Accepts an exact executable basename such as `Launcher.exe` or a case-insensitive Windows path fragment such as `Vendor\\Launcher.exe`; other processes remain on Wine-Wayland. |
| `winebth`            | `PROTON_ENABLE_WINEBTH`        | Enables `winebth.sys`, Wine's Bluetooth driver, which is disabled by default. Needed for Bluetooth LE devices such as smart trainers and controllers in Zwift or Rouvy. Requires BlueZ. |
| `wow64`              | `PROTON_USE_WOW64`             | Enables wow64. |
|                      | `PROTON_WAYLAND_MONITOR` or `WAYLANDDRV_PRIMARY_MONITOR` | Name of the monitor that games see as the primary one and usually open on, such as `eDP-1`. If both are set, `PROTON_WAYLAND_MONITOR` takes precedence. Without it, the primary monitor of the desktop is used, or on desktops without that setting (Hyprland, Sway, labwc) the one with the highest resolution times refresh rate. On Niri it is the monitor where Steam or another X11 window last had the focus, unless another one has a higher refresh rate and at least the same resolution. Requires the Wayland driver. |
|                      | `PROTON_ENABLE_MEDIACONV`      | Enable media converter for winegstreamer. This is not needed for winedmo, since the mediaconverter implementation of the codecs doesn't override the underlying implementation. |
|                      | `WAYLANDDRV_RAWINPUT`          | A value of 0 disables unaccelerated input and uses accelerated input. Any positive real number (like 0.5) adjusts the sensitivity of rawinput. Requires the Wayland driver. |
|                      | `WAYLANDDRV_COMPOSITE_OWNED_WINDOWS` | Set to `0` to give a caption-less popup owned by another process's window its own surface again, instead of having the owner's process draw it inside its window (Autodesk Fusion's Dynamic Input box in drawings). Requires the Wayland driver. |
|                      | `PROTON_KEEP_UBISOFT_LAUNCHER` | Don't close Ubisoft Connect after the game exits. By default, GE-Proton closes it once no Ubisoft Connect window is showing, so Steam no longer shows the game as running. It also stays open if Ubisoft Connect itself is what you launched, for example when added to Steam as a non-Steam game. When it is launched with a `uplay://launch/<id>` argument, as Lutris starts Ubisoft games, it is closed after that game exits, even if its main window is open; its dialogs, such as a cloud save conflict, still keep it open. |
|                      | `PROTON_NO_MIDI_SYNTH`         | Disables the built-in MIDI synth, used for MIDI music when the host has no MIDI device or synth of its own. |
|                      | `PROTON_MIDI_SOUNDFONT`        | Absolute path to an uncompressed `.sf2` sound font for the built-in MIDI synth. Defaults to the bundled GeneralUser GS. `.sf3` files aren't supported. |
| `lowlatencylayer`    | `LOW_LATENCY_LAYER`            | Enables [low_latency_layer](https://github.com/Korthos-Software/low_latency_layer). |

## Known Issues

### Hearthstone stuck at the opening box

On a new prefix, Hearthstone can stop at the opening box animation: the centre disk never appears or can't be clicked, and relaunching sometimes gets a little further. This is a bug in how the game runs under Proton. It happens whether the game is started from the official Battle.net client or from a third-party launcher such as openbattlenet, so the launcher isn't the cause, and it also happens with Valve's Proton (Experimental, 10 and 11). The deadlock is in the game's own startup code (described below), so there's no Proton-side fix yet, only the workaround.

It happens while your account still has the yearly Standard set rotation intro pending. The intro blocks all dialogs while it waits for the startup popups to finish. If a Lucky Draw event popup comes up during that wait (more likely the longer the in-game message window stays open), it is blocked and never shows, and the intro waits forever.

Workaround (needed once per account per yearly rotation):

1. Relaunch until the centre disk appears and you can click it. Closing the in-game message window right away helps.
2. On the Wild / Standard / Casual screen that follows, finish the whole walkthrough instead of quitting there.

Finishing the walkthrough saves the intro as completed on your Blizzard account, so later launches and new prefixes go straight through. There is no prefix or `options.txt` setting that skips it, because the game only reads these settings from your account.

## Credits

The GE-Proton project contains some of my personal tweaks to Proton, but a large amount of the patches, rebases and fixes come from numerous people's projects. 

While I tend to get credited for my builds, a lot of the work that goes into it are from other people as well. I'd like to take some time to point a few of these people out of recognition. 

In future builds, I plan to make clearer and more informative Git commits, as well as attempt to give these people further crediting, as my README may not be sufficient in doing so.

### TKG (Etienne Juvigny)

- https://www.patreon.com/tkglitch
- https://github.com/Frogging-Family/wine-tkg-git

I and many others owe TKG. In regards to both Wind and Proton. He has dedicated a lot of time (2+ years at least) to rebasing Wine and Proton patches, as well as making his own contributions. Before he came along, I did some rebasing work, and mainly only released things for Arch. These days he almost always beats me to rebasing, and it saves myself and others a **lot** of work.

### Guy1524 (Derek Lesho)

- https://github.com/Guy1524

Derek was responsible for the original raw input patches, as well as several various game fixes in the past, just to name a few: MK11, FFXV, MHW, Steep, AC Odyssey FS fix. He has also done a massive amount of work on Media Foundation/MFPlat, which should be hopefully working very soon.

### Joshie (Joshua Ashton)

- https://github.com/Joshua-Ashton/d9vk

Joshua is the creator of D9VK and also a huge contributor of DXVK. He is also known for his recent DOOM Eternal WINE fixes and also many of the Vulkan tweaks and fixes used, such as FS hack interger scaling.

### doitsujin/ドイツ人 (Philip Rebohle)

- https://github.com/doitsujin/dxvk

Philip is the creator of DXVK and a heavy contributor of VKD3D. He also put up a lot of my bug reporting for Warframe years ago when DXVK started.

### HansKristian/themaister (Hans-Kristian Arntzen)

- https://github.com/HansKristian-Work

Hans-Kristian is a heavy contributor of VKD3D and he also created a lot of WINE patches that allowed WoW to work.

### flibitijibibo (Ethan Lee)

- https://github.com/sponsors/flibitijibibo
- https://fna-xna.github.io/

Ethan is the creator of FAudio, and he also listened to my Warframe bug reports years ago.

### simmons-public (Chris Simmons)

- https://github.com/simons-public

Chris is the creator of the original 'protonfixes' project. The portions of 'protonfixes' I've imported are what allow customizations to be made to prefixes for various Proton games. Without 'protonfixes' many games would still be broken and/or require manual prefix modification.

### wine-staging maintainers

I also of course need to thank the wine-staging maintainers: Alistair Leslie-Hughes, Zebediah Figura and Paul Gofman

They have contributed many patches to staging, far beyond what I have done, as well as kept up with regular rebasing. A lot of times when bug reports come to me, if it has to do with staging I end up testing and relaying information to these guys in order to get issues resolved.

### S. Christian Collins

The built-in MIDI synth uses his [GeneralUser GS](https://www.schristiancollins.com/generaluser.php) sound font. Its license is in `soundfonts/GeneralUser-GS-LICENSE.txt`.

### Reporters

Additionally, a thank you is owed to Andrew Aeikum (aeikum), and kisak (kisak-valve) for regularly keeping me in the loop with Proton and fsync patches, as well as accepting pull requests I've made to fix Proton build system issues, or listening to bug reports on early Proton patches before they reach a Proton release.

### Patrons

And finally - to all of my patrons that have supported me, thank you so much. It's because of you that I've been able to keep this project going, getting bug fixes reported, getting Proton/Wine issues fixed, getting various hardware and/or game fixes handled, and so on. Thanks to you, I have been able to use the spare budget in order to both help support the other people that make my project possible, as well as get things necessary for testing such as new game releases or specific hardware that hits odd issues. It's had a huge effect not just for this project, but a large trickle down effect.

My wine-staging co-maintainers are often able to ask me for testing games, or testing on different hardware if they don't have access to it. This also trickles into both Proton bug reporting and Lutris bug reporting, as I'm able to provide bug testing and feedback and custom builds and upgrades to them as well. I'm also able to test driver related issues for things such as mesa and getting things reported + patched. This in turn leads to early patches for Mesa, the kernel, VKD3D, and other packages on my copr repositories as well. The trickle down effect is just one gigantic awesome rabbit hole for getting things fixed. Thank you once again.

## Donations

For anyone else interested, my Patreon can be found here:

https://www.patreon.com/gloriouseggroll


## Tested games

| Name                                                | SteamDB link                                 | ProtonDB link                               | Steambase                                   | Has protonfixes    | Has Media Foundation fixes |
| --------------------------------------------------- | -------------------------------------------- | -------------------------------------------- | -------------------------------------------- | ------------------ | -------------------------- |
| Acceleration of SUGURI 2                            | [SteamDB](https://steamdb.info/app/390710)   | [ProtonDB](https://protondb.com/app/390710)  | [Steambase](https://steambase.io/apps/390710) | :heavy_check_mark: | :heavy_check_mark:         |
| Age of Empires: Definitive Edition                  | [SteamDB](https://steamdb.info/app/1017900)  | [ProtonDB](https://protondb.com/app/1017900) | [Steambase](https://steambase.io/apps/1017900) | :x:                | :heavy_check_mark:         |
| Age of Empires II: Definitive Edition               | [SteamDB](https://steamdb.info/app/813780)   | [ProtonDB](https://protondb.com/app/813780)  | [Steambase](https://steambase.io/apps/813780) | :x:                | :heavy_check_mark:         |
| Age of Empires III: Definitive Edition              | [SteamDB](https://steamdb.info/app/933110)   | [ProtonDB](https://protondb.com/app/933110)  | [Steambase](https://steambase.io/apps/933110) | :x:                | :heavy_check_mark:         |
| Age of Mythology: Extended Edition                  | [SteamDB](https://steamdb.info/app/266840)   | [ProtonDB](https://protondb.com/app/266840)  | [Steambase](https://steambase.io/apps/266840) | :x:                | :heavy_check_mark:         |
| AirMech Strike                                      | [SteamDB](https://steamdb.info/app/206500)   | [ProtonDB](https://protondb.com/app/206500)  | [Steambase](https://steambase.io/apps/206500) | :x:                | :heavy_check_mark:         |
| American Fugitive                                   | [SteamDB](https://steamdb.info/app/934780)   | [ProtonDB](https://protondb.com/app/934780)  | [Steambase](https://steambase.io/apps/934780) | :heavy_check_mark: | :heavy_check_mark:         |
| Anomaly Defenders                                   | [SteamDB](https://steamdb.info/app/294750)   | [ProtonDB](https://protondb.com/app/294750)  | [Steambase](https://steambase.io/apps/294750) | :x:                | :x:                        |
| Apex Legends                                        | [SteamDB](https://steamdb.info/app/1172470)  | [ProtonDB](https://protondb.com/app/1172470) | [Steambase](https://steambase.io/apps/1172470) | :x:                | :heavy_check_mark:         |
| Arkania                                             |                                              |                       |                                          | :x:                | :x:                        |
| Assetto Corsa                                       | [SteamDB](https://steamdb.info/app/244210)   | [ProtonDB](https://protondb.com/app/244210)  | [Steambase](https://steambase.io/apps/244210) | :x:                | :heavy_check_mark:         |
| Astroneer                                           | [SteamDB](https://steamdb.info/app/361420)   | [ProtonDB](https://protondb.com/app/361420)  | [Steambase](https://steambase.io/apps/361420) | :heavy_check_mark: | :heavy_check_mark:         |
| Aven Colony                                         | [SteamDB](https://steamdb.info/app/484900)   | [ProtonDB](https://protondb.com/app/484900)  | [Steambase](https://steambase.io/apps/484900) | :heavy_check_mark: | :heavy_check_mark:         |
| Baldur's Gate 3                                     | [SteamDB](https://steamdb.info/app/1086940)  | [ProtonDB](https://protondb.com/app/1086940) | [Steambase](https://steambase.io/apps/1086940) | :heavy_check_mark: | :x:                        |
| Batman Arkham Asylum                                | [SteamDB](https://steamdb.info/app/35140)    | [ProtonDB](https://protondb.com/app/35140)   | [Steambase](https://steambase.io/apps/35140)   | :heavy_check_mark: | :x:                        |
| Batman Arkham Knight                                | [SteamDB](https://steamdb.info/app/208650)   | [ProtonDB](https://protondb.com/app/208650)  | [Steambase](https://steambase.io/apps/208650)  | :heavy_check_mark: | :x:                        |
| Battlefield: Bad Company 2                          | [SteamDB](https://steamdb.info/app/24960)    | [ProtonDB](https://protondb.com/app/24960)   | [Steambase](https://steambase.io/apps/24960)   | :heavy_check_mark: | :x:                        |
| BeamNG.drive                                        | [SteamDB](https://steamdb.info/app/284160)   | [ProtonDB](https://protondb.com/app/284160)  | [Steambase](https://steambase.io/apps/284160)  | :heavy_check_mark: | :x:                        |
| Bejeweled 3                                         | [SteamDB](https://steamdb.info/app/78000)    | [ProtonDB](https://protondb.com/app/78000)   | [Steambase](https://steambase.io/apps/78000)   | :heavy_check_mark: | :x:                        |
| Beyond Good and Evil                                | [SteamDB](https://steamdb.info/app/15130)    | [ProtonDB](https://protondb.com/app/15130)   | [Steambase](https://steambase.io/apps/15130)   | :heavy_check_mark: | :x:                        |
| BioShock 2 Remastered                               | [SteamDB](https://steamdb.info/app/409720)   | [ProtonDB](https://protondb.com/app/409720)  | [Steambase](https://steambase.io/apps/409720)  | :heavy_check_mark: | :x:                        |
| BIT.TRIP BEAT                                       | [SteamDB](https://steamdb.info/app/205070)   | [ProtonDB](https://protondb.com/app/205070)  | [Steambase](https://steambase.io/apps/205070)  | :heavy_check_mark: | :x:                        |
| BIT.TRIP RUNNER                                     | [SteamDB](https://steamdb.info/app/63710)    | [ProtonDB](https://protondb.com/app/63710)   | [Steambase](https://steambase.io/apps/63710)   | :heavy_check_mark: | :x:                        |
| BlazBlue Centralfiction                             | [SteamDB](https://steamdb.info/app/586140)   | [ProtonDB](https://protondb.com/app/586140)  | [Steambase](https://steambase.io/apps/586140)  | :x:                | :heavy_check_mark:         |
| BlazBlue: Chronophantasma Extend                    | [SteamDB](https://steamdb.info/app/388750)   | [ProtonDB](https://protondb.com/app/388750)  | [Steambase](https://steambase.io/apps/388750)  | :heavy_check_mark: | :x:                        |
| Blood and Bacon                                     | [SteamDB](https://steamdb.info/app/434570)   | [ProtonDB](https://protondb.com/app/434570)  | [Steambase](https://steambase.io/apps/434570)  | :heavy_check_mark: | :x:                        |
| Bloodstained: Ritual of the Night                   | [SteamDB](https://steamdb.info/app/692850)   | [ProtonDB](https://protondb.com/app/692850)  | [Steambase](https://steambase.io/apps/692850)  | :x:                | :heavy_check_mark:         |
| Borderlands 2                                       | [SteamDB](https://steamdb.info/app/49520)    | [ProtonDB](https://protondb.com/app/49520)   | [Steambase](https://steambase.io/apps/49520)   | :heavy_check_mark: | :x:                        |
| Borderlands 3                                       | [SteamDB](https://steamdb.info/app/397540)   | [ProtonDB](https://protondb.com/app/397540)  | [Steambase](https://steambase.io/apps/397540)  | :heavy_check_mark: | :heavy_check_mark:         |
| Call of Duty (2003)                                 | [SteamDB](https://steamdb.info/app/2620)     | [ProtonDB](https://protondb.com/app/2620)    | [Steambase](https://steambase.io/apps/2620)   | :heavy_check_mark: | :x:                        |
| Call of Duty: Black Ops III                         | [SteamDB](https://steamdb.info/app/311210)   | [ProtonDB](https://protondb.com/app/311210)  | [Steambase](https://steambase.io/apps/311210) | :x:                | :heavy_check_mark:         |
| Catherine Classic                                   | [SteamDB](https://steamdb.info/app/893180)   | [ProtonDB](https://protondb.com/app/893180)  | [Steambase](https://steambase.io/apps/893180) | :heavy_check_mark: | :x:                        |
| Chantelise - A Tale of Two Sisters                  | [SteamDB](https://steamdb.info/app/70420)    | [ProtonDB](https://protondb.com/app/70420)   | [Steambase](https://steambase.io/apps/70420)  | :heavy_check_mark: | :x:                        |
| Conan Exiles                                        | [SteamDB](https://steamdb.info/app/440900)   | [ProtonDB](https://protondb.com/app/440900)  | [Steambase](https://steambase.io/apps/440900) | :heavy_check_mark: | :x:                        |
| Crashday Redline Edition                            | [SteamDB](https://steamdb.info/app/508980)   | [ProtonDB](https://protondb.com/app/508980)  | [Steambase](https://steambase.io/apps/508980) | :heavy_check_mark: | :x:                        |
| Crazy Machines 3                                    | [SteamDB](https://steamdb.info/app/351920)   | [ProtonDB](https://protondb.com/app/351920)  | [Steambase](https://steambase.io/apps/351920) | :x:                | :heavy_check_mark:         |
| Cryostasis                                          | [SteamDB](https://steamdb.info/app/7850)     | [ProtonDB](https://protondb.com/app/7850)    | [Steambase](https://steambase.io/apps/7850)   | :heavy_check_mark: | :x:                        |
| Crysis                                              | [SteamDB](https://steamdb.info/app/17300)    | [ProtonDB](https://protondb.com/app/17300)   | [Steambase](https://steambase.io/apps/17300)  | :heavy_check_mark: | :x:                        |
| Danganronpa V3: Killing Harmony                     | [SteamDB](https://steamdb.info/app/567640)   | [ProtonDB](https://protondb.com/app/567640)  | [Steambase](https://steambase.io/apps/567640) | :x:                | :heavy_check_mark:         |
| Dark Souls: Prepare To Die Edition                  | [SteamDB](https://steamdb.info/app/211420)   | [ProtonDB](https://protondb.com/app/211420)  | [Steambase](https://steambase.io/apps/211420) | :heavy_check_mark: | :x:                        |
| Dark Souls: Remastered                              | [SteamDB](https://steamdb.info/app/570940)   | [ProtonDB](https://protondb.com/app/570940)  | [Steambase](https://steambase.io/apps/570940) | :heavy_check_mark: | :x:                        |
| DEAD OR ALIVE 5 Last Round: Core Fighters           | [SteamDB](https://steamdb.info/app/311730)   | [ProtonDB](https://protondb.com/app/311730)  | [Steambase](https://steambase.io/apps/311730) | :heavy_check_mark: | :x:                        |
| Destiny 2                                           | [SteamDB](https://steamdb.info/app/1085660)  | [ProtonDB](https://protondb.com/app/1085660) | [Steambase](https://steambase.io/apps/1085660) | :heavy_check_mark: | :x:                        |
| Devil May Cry 5                                     | [SteamDB](https://steamdb.info/app/601150)   | [ProtonDB](https://protondb.com/app/601150)  | [Steambase](https://steambase.io/apps/601150) | :x:                | :heavy_check_mark:         |
| Divinity Original Sin 2 - Definitive Edition        | [SteamDB](https://steamdb.info/app/435150)   | [ProtonDB](https://protondb.com/app/435150)  | [Steambase](https://steambase.io/apps/435150) | :heavy_check_mark: | :x:                        |
| Doom (2016)                                         | [SteamDB](https://steamdb.info/app/379720)   | [ProtonDB](https://protondb.com/app/379720)  | [Steambase](https://steambase.io/apps/379720) | :heavy_check_mark: | :x:                        |
| Fall Guys: Ultimate Knockout                        | [SteamDB](https://steamdb.info/app/1097150)  | [ProtonDB](https://protondb.com/app/1097150) | [Steambase](https://steambase.io/apps/1097150) | :heavy_check_mark: | :x:                         |
| Fallout 3                                           | [SteamDB](https://steamdb.info/app/22300)    | [ProtonDB](https://protondb.com/app/22300)   | [Steambase](https://steambase.io/apps/22300)   | :heavy_check_mark: | :x:                         |
| Fallout 4                                           | [SteamDB](https://steamdb.info/app/377160)   | [ProtonDB](https://protondb.com/app/377160)  | [Steambase](https://steambase.io/apps/377160)  | :heavy_check_mark: | :x:                         |
| Far Cry 5                                           | [SteamDB](https://steamdb.info/app/552520)   | [ProtonDB](https://protondb.com/app/552520)  | [Steambase](https://steambase.io/apps/552520)  | :heavy_check_mark: | :x:                         |
| FINAL FANTASY X/X-2 HD Remaster                     | [SteamDB](https://steamdb.info/app/359870)   | [ProtonDB](https://protondb.com/app/359870)  | [Steambase](https://steambase.io/apps/359870)  | :heavy_check_mark: | :x:                         |
| FINAL FANTASY IX                                    | [SteamDB](https://steamdb.info/app/377840/) | [ProtonDB](https://protondb.com/app/377840)  | [Steambase](https://steambase.io/apps/377840)  | :heavy_check_mark: | :x:                         |
| FINAL FANTASY XIII                                  | [SteamDB](https://steamdb.info/app/292120/) | [ProtonDB](https://protondb.com/app/292120)  | [Steambase](https://steambase.io/apps/292120)  | :heavy_check_mark: | :x:                         |
| FINAL FANTASY XIV Online                            | [SteamDB](https://steamdb.info/app/39210/)  | [ProtonDB](https://protondb.com/app/39210)   | [Steambase](https://steambase.io/apps/39210)   | :heavy_check_mark: | :x:                         |
| Forts                                               | [SteamDB](https://steamdb.info/app/410900)   | [ProtonDB](https://protondb.com/app/410900)  | [Steambase](https://steambase.io/apps/410900)  | :heavy_check_mark: | :x:                         |
| Gears 5                                             | [SteamDB](https://steamdb.info/app/1097840)  | [ProtonDB](https://protondb.com/app/1097840) | [Steambase](https://steambase.io/apps/1097840) | :heavy_check_mark: | :x:                         |
| Gothic 1                                            | [SteamDB](https://steamdb.info/app/65540)    | [ProtonDB](https://protondb.com/app/65540)   | [Steambase](https://steambase.io/apps/65540)   | :heavy_check_mark: | :x:                         |
| Gothic II: Gold Edition                             | [SteamDB](https://steamdb.info/app/39510)    | [ProtonDB](https://protondb.com/app/39510)   | [Steambase](https://steambase.io/apps/39510)   | :heavy_check_mark: | :x:                         |
| Gothic 3                                            | [SteamDB](https://steamdb.info/app/39500)    | [ProtonDB](https://protondb.com/app/39500)   | [Steambase](https://steambase.io/apps/39500)   | :heavy_check_mark: | :x:                         |
| Gothic 3: Forsaken Gods Enhanced Edition            | [SteamDB](https://steamdb.info/app/65600)    | [ProtonDB](https://protondb.com/app/65600)   | [Steambase](https://steambase.io/apps/65600)   | :heavy_check_mark: | :x:                         |
| Grim Dawn                                           | [SteamDB](https://steamdb.info/app/219990)   | [ProtonDB](https://protondb.com/app/219990)  | [Steambase](https://steambase.io/apps/219990)  | :heavy_check_mark: | :x:                         |
| GT Legends                                          | [SteamDB](https://steamdb.info/app/44690)    | [ProtonDB](https://protondb.com/app/44690)   | [Steambase](https://steambase.io/apps/44690)   | :heavy_check_mark: | :x:                         |
| GUILTY GEAR XX ACCENT CORE PLUS R                   | [SteamDB](https://steamdb.info/app/348550)   | [ProtonDB](https://protondb.com/app/348550)  | [Steambase](https://steambase.io/apps/348550)  | :heavy_check_mark: | :x:                         |
| Halo: The Master Chief Collection                   | [SteamDB](https://steamdb.info/app/976730)   | [ProtonDB](https://protondb.com/app/976730)  | [Steambase](https://steambase.io/apps/976730)  | :heavy_check_mark: | :x:                         |
| Haven                                               | [SteamDB](https://steamdb.info/app/983970)   | [ProtonDB](https://protondb.com/app/983970)  | [Steambase](https://steambase.io/apps/983970)  | :x:                 | :heavy_check_mark:          |
| Heavy Rain                                          | [SteamDB](https://steamdb.info/app/960910)   | [ProtonDB](https://protondb.com/app/960910)  | [Steambase](https://steambase.io/apps/960910)  | :heavy_check_mark: | :x:                         |
| HighFleet                                           | [SteamDB](https://steamdb.info/app/1434950)  | [ProtonDB](https://protondb.com/app/1434950) | [Steambase](https://steambase.io/apps/1434950) | :heavy_check_mark: | :x:                         |
| IMSCARED                                            | [SteamDB](https://steamdb.info/app/429720)   | [ProtonDB](https://protondb.com/app/429720)  | [Steambase](https://steambase.io/apps/429720)  | :heavy_check_mark: | :x:                         
| Industries of Titan                                 | [SteamDB](https://steamdb.info/app/427940)   | [ProtonDB](https://protondb.com/app/427940)  | [Steambase](https://steambase.io/apps/427940)  | :x:                | :heavy_check_mark:         |
| Injustice 2                                         | [SteamDB](https://steamdb.info/app/627270)   | [ProtonDB](https://protondb.com/app/627270)  | [Steambase](https://steambase.io/apps/627270)  | :heavy_check_mark: | :heavy_check_mark:         |
| JUMP FORCE                                          | [SteamDB](https://steamdb.info/app/816020)   | [ProtonDB](https://protondb.com/app/816020)  | [Steambase](https://steambase.io/apps/816020)  | :heavy_check_mark: | :x:                         |
| L.A. Noire                                          | [SteamDB](https://steamdb.info/app/110800)   | [ProtonDB](https://protondb.com/app/110800)  | [Steambase](https://steambase.io/apps/110800)  | :heavy_check_mark: | :x:                         |
| LEGO Batman 2: DC Super Heroes                      | [SteamDB](https://steamdb.info/app/213330)   | [ProtonDB](https://protondb.com/app/213330)  | [Steambase](https://steambase.io/apps/213330)  | :heavy_check_mark: | :x:                         |
| LEGO The Lord of the Rings                          | [SteamDB](https://steamdb.info/app/214510)   | [ProtonDB](https://protondb.com/app/214510)  | [Steambase](https://steambase.io/apps/214510)  | :heavy_check_mark: | :x:                         |
| Little Nightmares                                   | [SteamDB](https://steamdb.info/app/424840)   | [ProtonDB](https://protondb.com/app/424840)  | [Steambase](https://steambase.io/apps/424840)  | :heavy_check_mark: | :x:                         |
| Lord of the Rings: War in the North                 | [SteamDB](https://steamdb.info/app/32800)    | [ProtonDB](https://protondb.com/app/32800)   | [Steambase](https://steambase.io/apps/32800)   | :heavy_check_mark: | :x:                         |
| Mafia II Definitive Edition                         | [SteamDB](https://steamdb.info/app/1030830)  | [ProtonDB](https://protondb.com/app/1030830) | [Steambase](https://steambase.io/apps/1030830) | :heavy_check_mark: | :x:                         |
| Marvel's Avengers                                   | [SteamDB](https://steamdb.info/app/997070)   | [ProtonDB](https://protondb.com/app/997070)  | [Steambase](https://steambase.io/apps/997070)  | :heavy_check_mark: | :x:                         |
| Mass Effect Legendary Edition                       | [SteamDB](https://steamdb.info/app/1328670)  | [ProtonDB](https://protondb.com/app/1328670) | [Steambase](https://steambase.io/apps/1328670) | :heavy_check_mark: | :x:                         |
| Metro 2033                                          | [SteamDB](https://steamdb.info/app/43110)    | [ProtonDB](https://protondb.com/app/43110)   | [Steambase](https://steambase.io/apps/43110)   | :heavy_check_mark: | :x:                         |
| Microsoft Flight Simulator Game of the Year Edition | [SteamDB](https://steamdb.info/app/1250410)  | [ProtonDB](https://protondb.com/app/1250410) | [Steambase](https://steambase.io/apps/1250410) | :heavy_check_mark: | :x:                         |
| Monster Hunter Rise                                 | [SteamDB](https://steamdb.info/app/1446780)  | [ProtonDB](https://protondb.com/app/1446780) | [Steambase](https://steambase.io/apps/1446780) | :x:                | :heavy_check_mark:         |
| Mortal Kombat 11                                    | [SteamDB](https://steamdb.info/app/976310)   | [ProtonDB](https://protondb.com/app/976310)  | [Steambase](https://steambase.io/apps/976310)  | :heavy_check_mark: | :heavy_check_mark:         |
| Mortal Kombat X                                     | [SteamDB](https://steamdb.info/app/307780)   | [ProtonDB](https://protondb.com/app/307780)  | [Steambase](https://steambase.io/apps/307780)  | :heavy_check_mark: | :x:                         |
| Mutant Year Zero: Road to Eden                      | [SteamDB](https://steamdb.info/app/760060)   | [ProtonDB](https://protondb.com/app/760060)  | [Steambase](https://steambase.io/apps/760060)  | :x:                | :heavy_check_mark:         |
| Resident Evil 6                                     | [SteamDB](https://steamdb.info/app/221040)   | [ProtonDB](https://protondb.com/app/221040)  | [Steambase](https://steambase.io/apps/221040)  | :heavy_check_mark: | :heavy_check_mark:         |
| Resident Evil 7 Biohazard                           | [SteamDB](https://steamdb.info/app/418370)   | [ProtonDB](https://protondb.com/app/418370)  | [Steambase](https://steambase.io/apps/418370)  | :x:                | :heavy_check_mark:         |
| Resident Evil 8 Village                             | [SteamDB](https://steamdb.info/app/1196590)  | [ProtonDB](https://protondb.com/app/1196590) | [Steambase](https://steambase.io/apps/1196590) | :x:                | :heavy_check_mark:         |
| Resident Evil Revelations                           | [SteamDB](https://steamdb.info/app/222480)   | [ProtonDB](https://protondb.com/app/222480)  | [Steambase](https://steambase.io/apps/222480)  | :heavy_check_mark: | :heavy_check_mark:         |
| Resident Evil Revelations 2                         | [SteamDB](https://steamdb.info/app/287290)   | [ProtonDB](https://protondb.com/app/287290)  | [Steambase](https://steambase.io/apps/287290)  | :heavy_check_mark: | :heavy_check_mark:         |
| Rise of Nations: Extended Edition                   | [SteamDB](https://steamdb.info/app/287450)   | [ProtonDB](https://protondb.com/app/287450)  | [Steambase](https://steambase.io/apps/287450)  | :heavy_check_mark: | :x:                         |
| Sacred 2 Gold                                       | [SteamDB](https://steamdb.info/app/225640)   | [ProtonDB](https://protondb.com/app/225640)  | [Steambase](https://steambase.io/apps/225640)  | :x:                | :heavy_check_mark:         |
| Scrap Mechanic                                      | [SteamDB](https://steamdb.info/app/387990)   | [ProtonDB](https://protondb.com/app/387990)  | [Steambase](https://steambase.io/apps/387990)  | :x:                | :heavy_check_mark:         |
| Serious Sam 4                                       | [SteamDB](https://steamdb.info/app/257420)   | [ProtonDB](https://protondb.com/app/257420)  | [Steambase](https://steambase.io/apps/257420)  | :x:                | :heavy_check_mark:         |
| Serious Sam: The Random Encounter                   | [SteamDB](https://steamdb.info/app/201480)   | [ProtonDB](https://protondb.com/app/201480)  | [Steambase](https://steambase.io/apps/201480)  | :x:                | :heavy_check_mark:         |
| Seven: Enhanced Edition                             | [SteamDB](https://steamdb.info/app/471010)   | [ProtonDB](https://protondb.com/app/471010)  | [Steambase](https://steambase.io/apps/471010)  | :x:                | :heavy_check_mark:         |
| Sleeping Dogs: Definitive Edition                   | [SteamDB](https://steamdb.info/app/307690)   | [ProtonDB](https://protondb.com/app/307690)  | [Steambase](https://steambase.io/apps/307690)  | :x:                | :heavy_check_mark:         |
| Sonic CD                                            | [SteamDB](https://steamdb.info/app/200940)   | [ProtonDB](https://protondb.com/app/200940)  | [Steambase](https://steambase.io/apps/200940)  | :x:                | :heavy_check_mark:         |
| SOULCALIBUR VI                                      | [SteamDB](https://steamdb.info/app/544750)   | [ProtonDB](https://protondb.com/app/544750)  | [Steambase](https://steambase.io/apps/544750)  | :heavy_check_mark: | :heavy_check_mark:         |
| Space Engineers                                     | [SteamDB](https://steamdb.info/app/244850)   | [ProtonDB](https://protondb.com/app/244850)  | [Steambase](https://steambase.io/apps/244850)  | :x:                | :heavy_check_mark:         |
| Spyro Reignited Trilogy                             | [SteamDB](https://steamdb.info/app/996580)   | [ProtonDB](https://protondb.com/app/996580)  | [Steambase](https://steambase.io/apps/996580)  | :x:                | :heavy_check_mark:         |
| STAR WARS Galactic Battlegrounds Saga               | [SteamDB](https://steamdb.info/app/356500)   | [ProtonDB](https://protondb.com/app/356500)  | [Steambase](https://steambase.io/apps/356500)  | :heavy_check_mark: | :x:                        |
| Stealth Inc 2: A Game of Clones                     | [SteamDB](https://steamdb.info/app/329380)   | [ProtonDB](https://protondb.com/app/329380)  | [Steambase](https://steambase.io/apps/329380)  | :x:                | :heavy_check_mark:         |
| Strange Brigade                                     | [SteamDB](https://steamdb.info/app/312670)   | [ProtonDB](https://protondb.com/app/312670)  | [Steambase](https://steambase.io/apps/312670)  | :x:                | :heavy_check_mark:         |
| Super Lucky's Tale                                  | [SteamDB](https://steamdb.info/app/847360)   | [ProtonDB](https://protondb.com/app/847360)  | [Steambase](https://steambase.io/apps/847360)  | :x:                | :heavy_check_mark:         |
| Super Meat Boy                                      | [SteamDB](https://steamdb.info/app/40800)    | [ProtonDB](https://protondb.com/app/40800)   | [Steambase](https://steambase.io/apps/40800)   | :x:                | :heavy_check_mark:         |
| Syberia                                             | [SteamDB](https://steamdb.info/app/46500)    | [ProtonDB](https://protondb.com/app/46500)   | [Steambase](https://steambase.io/apps/46500)   | :x:                | :heavy_check_mark:         |
| Tesla Effect: A Tex Murphy Adventure                | [SteamDB](https://steamdb.info/app/261510)   | [ProtonDB](https://protondb.com/app/261510)  | [Steambase](https://steambase.io/apps/261510)  | :x:                | :heavy_check_mark:         |
| The Bureau: XCOM Declassified                       | [SteamDB](https://steamdb.info/app/65930)    | [ProtonDB](https://protondb.com/app/65930)   | [Steambase](https://steambase.io/apps/65930)   | :x:                | :heavy_check_mark:         |
| The Elder Scrolls Online                            | [SteamDB](https://steamdb.info/app/306130)   | [ProtonDB](https://protondb.com/app/306130)  | [Steambase](https://steambase.io/apps/306130)  | :x:                | :heavy_check_mark:         |
| The Elder Scrolls V: Skyrim                         | [SteamDB](https://steamdb.info/app/72850)    | [ProtonDB](https://protondb.com/app/72850)   | [Steambase](https://steambase.io/apps/72850)   | :x:                | :heavy_check_mark:         |
| The Elder Scrolls V: Skyrim Special Edition         | [SteamDB](https://steamdb.info/app/489830)   | [ProtonDB](https://protondb.com/app/489830)  | [Steambase](https://steambase.io/apps/489830)  | :x:                | :heavy_check_mark:         |
| The Evil Within                                     | [SteamDB](https://steamdb.info/app/268050)   | [ProtonDB](https://protondb.com/app/268050)  | [Steambase](https://steambase.io/apps/268050)  | :x:                | :heavy_check_mark:         |
| The Lord of the Rings Online                        | [SteamDB](https://steamdb.info/app/212500)   | [ProtonDB](https://protondb.com/app/212500)  | [Steambase](https://steambase.io/apps/212500)  | :x:                | :heavy_check_mark:         |
| Tokyo Xanadu eX+                                    | [SteamDB](https://steamdb.info/app/587260)   | [ProtonDB](https://protondb.com/app/587260)  | [Steambase](https://steambase.io/apps/587260)  | :x:                | :heavy_check_mark:         |
| Total War: WARHAMMER III                            | [SteamDB](https://steamdb.info/app/1142710)  | [ProtonDB](https://protondb.com/app/1142710) | [Steambase](https://steambase.io/apps/1142710) | :x:                | :x:                        |
| Tomb Raider                                         | [SteamDB](https://steamdb.info/app/203160)   | [ProtonDB](https://protondb.com/app/203160)  | [Steambase](https://steambase.io/apps/203160)  | :x:                | :heavy_check_mark:         |
| Tomb Raider I                                       | [SteamDB](https://steamdb.info/app/224960)   | [ProtonDB](https://protondb.com/app/224960)  | [Steambase](https://steambase.io/apps/224960)  | :x:                | :heavy_check_mark:         |
| Tree of Savior                                      | [SteamDB](https://steamdb.info/app/372000)   | [ProtonDB](https://protondb.com/app/372000)  | [Steambase](https://steambase.io/apps/372000)  | :x:                | :heavy_check_mark:         |
| Ultimate Marvel VS. Capcom 3                        | [SteamDB](https://steamdb.info/app/357190)   | [ProtonDB](https://protondb.com/app/357190)  | [Steambase](https://steambase.io/apps/357190)  | :x:                | :heavy_check_mark:         |
| Warframe                                            | [SteamDB](https://steamdb.info/app/230410)   | [ProtonDB](https://protondb.com/app/230410)  | [Steambase](https://steambase.io/apps/230410)  | :x:                | :heavy_check_mark:         |
| Warhammer 40,000: Rogue Trader                      | [SteamDB](https://steamdb.info/app/2186680)  | [ProtonDB](https://protondb.com/app/2186680) | [Steambase](https://steambase.io/apps/2186680) | :x:                | :x:                        |
| Warhammer 40,000: Space Marine 2                    | [SteamDB](https://steamdb.info/app/2183900)  | [ProtonDB](https://protondb.com/app/2183900) | [Steambase](https://steambase.io/apps/2183900) | :x:                | :x:                        |
| Wasteland 3                                         | [SteamDB](https://steamdb.info/app/719040)   | [ProtonDB](https://protondb.com/app/719040)  | [Steambase](https://steambase.io/apps/719040)  | :x:                | :heavy_check_mark:         |
| Watch_Dogs                                          | [SteamDB](https://steamdb.info/app/243470)   | [ProtonDB](https://protondb.com/app/243470)  | [Steambase](https://steambase.io/apps/243470)  | :x:                | :heavy_check_mark:         |
| Watch_Dogs 2                                        | [SteamDB](https://steamdb.info/app/447040)   | [ProtonDB](https://protondb.com/app/447040)  | [Steambase](https://steambase.io/apps/447040)  | :x:                | :heavy_check_mark:         |
| WORLD OF HORROR                                     | [SteamDB](https://steamdb.info/app/913740)   | [ProtonDB](https://protondb.com/app/913740)  | [Steambase](https://steambase.io/apps/913740)  | :x:                | :heavy_check_mark:         |
| Yakuza 0                                            | [SteamDB](https://steamdb.info/app/638970)   | [ProtonDB](https://protondb.com/app/638970)  | [Steambase](https://steambase.io/apps/638970)  | :x:                | :heavy_check_mark:         |
| Yakuza Kiwami                                       | [SteamDB](https://steamdb.info/app/834530)   | [ProtonDB](https://protondb.com/app/834530)  | [Steambase](https://steambase.io/apps/834530)  | :x:                | :heavy_check_mark:         |
| Yesterday Origins                                   | [SteamDB](https://steamdb.info/app/465280)   | [ProtonDB](https://protondb.com/app/465280)  | [Steambase](https://steambase.io/apps/465280)  | :x:                | :heavy_check_mark:         |
| You Need A Budget 4 (YNAB)                          | [SteamDB](https://steamdb.info/app/227320)   | [ProtonDB](https://protondb.com/app/227320)  | [Steambase](https://steambase.io/apps/227320)  | :x:                | :heavy_check_mark:         |
