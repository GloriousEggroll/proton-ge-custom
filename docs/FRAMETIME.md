# Frame-time interface

Proton can publish when a game presents its frames, so that other programs (performance monitors, frame rate
tuners, benchmarks) can read frame rates and frame times without loading anything into the game. It can be switched on
while the game runs, and needs no launch options.

The interface is a folder in shared memory. A reader creates it, which switches the interface on; each process that
presents then keeps one file there, a ring buffer with the times of its last 2048 presents. Without the folder
nothing is written.

A build of Proton has the interface if its `win32u.so` contains the string `PROTON_FRAMETIME_DIR`.

## Folder

`/dev/shm/proton-frametime-<uid>/`, with the numeric user ID, contains one file `<pid>` per process that presents.

* The reader creates the folder, with mode 0700 (or 0755 to let other users read). It then has to check with `lstat`
  that this is a real folder of its own, because on `/dev/shm` another user could have created it, or a link, first.
  Proton does the same check, and ignores a folder that is writable for the group or for others.
* Proton looks for the folder once per second when a frame is presented. Files appear with the first present after
  that, and are complete as soon as they have their name.
* When its file or the folder is removed, a process stops writing there within a second of presenting, and creates a
  new file if the folder is still there. Removing the folder switches the interface off.
* Files of processes that have ended stay behind, and readers should delete them. A file is only stale if
  `/proc/<pid>` does not exist and there was no new record for at least 10 seconds: the PID is the one in the PID
  namespace of the game, so in a sandbox it can be unknown to the reader while the game runs.
* There can be several readers. Create the folder again if it is missing, expect that files vanish, and remove the
  folder only if you are the only reader.
* A game and its launcher are separate processes, with a file each.

`PROTON_FRAMETIME_DIR=<absolute path>` selects another folder, which the reader also has to create. An empty value
disables the interface. The folder must be on a tmpfs: on a disk, writing the file back can delay the game's presents,
and a full disk can crash the game.

If Steam runs in a sandbox with its own `/dev/shm`, run the reader in the sandbox too, or select a folder on a tmpfs
that both can see. The same goes for a user namespace that changes the user ID (`unshare -r`): the game then looks for the
folder of the other ID. Use one folder per PID namespace, as processes with the same PID would replace each other's file.

## File format, version 1

Little-endian, 69632 bytes, the same for 32-bit and 64-bit games. The file starts with the header; the bytes from
52 to `header_size` are 0.

| Offset | Size | Field           | Value |
| -----: | ---: | :-------------- | :---- |
|      0 |    8 | `magic`         | `PROTONFT` |
|      8 |    4 | `version`       | 1, only changes when the format becomes incompatible |
|     12 |    4 | `header_size`   | 4096, the offset of the first record |
|     16 |    4 | `record_size`   | 32 |
|     20 |    4 | `capacity`      | 2048, the number of records, always a power of two |
|     24 |    4 | `clock_id`      | 1 for `CLOCK_MONOTONIC` |
|     28 |    4 | `pid`           | process ID, in the PID namespace of the game |
|     32 |    8 | `start_time_ns` | time when the file was created |
|     40 |    8 | `game_id`       | `SteamGameId`, or `SteamAppId`, or 0 |
|     48 |    4 | `head`          | number of records written so far, modulo 2^32 |

Record number `i` is at `header_size + (i % capacity) * record_size`:

| Offset | Size | Field         | Value |
| -----: | ---: | :------------ | :---- |
|      0 |    8 | `time_ns`     | time when the present was called |
|      8 |    4 | `duration_ns` | time spent in the call, at most 2^32 - 1; long when it waits for vsync |
|     12 |    4 | `surface`     | the window (low 32 bits of the HWND), or 0 |
|     16 |    4 | `flags`       | bits 0-7: 1 for Vulkan (also Direct3D through it), 2 for OpenGL; bit 8 (0x100): the call failed |
|     20 |   12 | reserved      | 0 |

Later versions of Proton may use reserved bytes for new fields, where 0 means that the value is not provided. Readers
should take `header_size`, `record_size` and `capacity` from the file, ignore flags they don't know, and reject files
with another `magic` or `version`.

## Reading

1. Open the file with `O_RDONLY | O_NOFOLLOW | O_NONBLOCK`, check that it is a regular file with the size that follows
   from its header, and map it. Never write to it or truncate it, the latter crashes the game.
2. Read `head` (with acquire semantics) and copy the records from the last one read up to `head`.
3. Issue an acquire fence and read `head` again. Drop each record `i` with `head - i >= capacity` (modulo 2^32), it
   may have been overwritten during the copy.
4. Check once in a while that the file is still the same one (`st_ino`), and whether it is stale.

At 240 frames per second the buffer holds more than 8 seconds, so reading once per second is enough.

The frame time is the difference between the `time_ns` of successive records with the same `surface`, also across two
reads. Skip records with bit 8, they are not frames. Records are written when the call returns, so if several threads
present, sort by `time_ns` first. A present of several swapchains gives one record for each, with the same `time_ns`.

```python
#!/usr/bin/env python3
import mmap, os, stat, struct, time

folder = os.environ.get("PROTON_FRAMETIME_DIR") or f"/dev/shm/proton-frametime-{os.getuid()}"
files = {}      # name: [inode, map, records read, {window: time of its last frame}]

def check_folder():
    try:
        os.mkdir(folder, 0o700)                             # switches the interface on
    except FileExistsError:
        pass
    st = os.lstat(folder)
    if not stat.S_ISDIR(st.st_mode) or st.st_uid != os.getuid() or st.st_mode & 0o022:
        raise SystemExit(f"{folder} is not a safe folder")

def open_file(path):
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    try:
        st = os.fstat(fd)
        if not stat.S_ISREG(st.st_mode) or st.st_size < 4096:
            raise ValueError("not a frame-time file")
        data = mmap.mmap(fd, 0, access=mmap.ACCESS_READ)
    finally:
        os.close(fd)
    magic, version, offset, size, capacity = struct.unpack_from("<8s4I", data)
    if magic != b"PROTONFT" or version != 1 or len(data) != offset + capacity * size:
        raise ValueError("unknown format")
    return [st.st_ino, data, 0, {}]

def poll(name):
    path = os.path.join(folder, name)
    if name not in files or files[name][0] != os.lstat(path).st_ino:
        files[name] = open_file(path)
    inode, data, last, previous = files[name]
    offset, size, capacity, clock, pid, start, game, head = struct.unpack_from("<5I2QI", data, 12)
    record = lambda i: struct.unpack_from("<Q3I", data, offset + i % capacity * size)

    newest = record(head - 1)[0] if head else start
    if time.monotonic_ns() - newest > 10 * 10**9 and not os.path.exists(f"/proc/{name}"):
        os.unlink(path)                                     # the process has ended
        del files[name]
        return

    new = (head - last) & 0xffffffff
    records = [(head - n, record(head - n)) for n in range(min(new, capacity), 0, -1)]
    now, = struct.unpack_from("<I", data, 48)
    records = [r for i, r in records if (now - i) & 0xffffffff < capacity]
    files[name][2] = head
    if len(records) < new:                                  # some were overwritten: don't measure across the hole
        previous.clear()
    for surface in {r[2] for r in records}:
        times = {r[0] for r in records if r[2] == surface and not r[3] & 0x100}
        times = sorted(t for t in times | {previous.get(surface, 0)} if t and t >= previous.get(surface, 0))
        if times:
            previous[surface] = times[-1]
        gaps = [b - a for a, b in zip(times, times[1:])]
        if gaps:
            print(f"pid {name}, game {game}, window {surface:#x}: {len(gaps)} frames,"
                  f" {len(gaps) * 1e9 / sum(gaps):.1f} fps, longest {max(gaps) / 1e6:.1f} ms")

while True:
    check_folder()
    for name in filter(str.isdigit, os.listdir(folder)):
        try:
            poll(name)
        except (OSError, ValueError):                       # vanished, or not a frame-time file
            files.pop(name, None)
    time.sleep(1)
```

## Limits

* The times are taken when the present call arrives in Wine, not when the frame is shown on the screen. For Direct3D
  that is when DXVK or VKD3D-Proton calls `vkQueuePresentKHR` on its own thread: single intervals can differ from the
  game's own by tens of milliseconds, averages agree.
* Presents of hidden or minimised windows are recorded too.
* Generated frames are counted if the game presents them itself (DLSS or FSR frame generation), but not if they are
  added below Wine (lsfg-vk, the driver, gamescope).
* Software-rendered windows (GDI) and front buffer rendering in OpenGL are not counted.
* Tested with Direct3D 11 through DXVK (Vulkan) and wined3d, and with OpenGL on X11, each in 32-bit and 64-bit, and with
  Direct3D 12 through VKD3D-Proton in 64-bit (also a game in Steam's container, on a Steam Deck). D7VK, OpenGL on Wayland,
  Flatpak and aarch64 are expected to work, but untested.
