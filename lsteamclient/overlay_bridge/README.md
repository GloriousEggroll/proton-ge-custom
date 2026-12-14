# lsteamclient native overlay bridge

This native helper owns the Steam overlay compatibility state shared by the
Wine-Wayland Vulkan and OpenGL paths. It manages the private Wayland input
queue, X11 Steam focus target, cursor forwarding, keyboard and pointer event
translation, and process-local teardown.

The Vulkan layer links to this library and supplies each `wl_display` and
`wl_surface` discovered through `vkCreateWaylandSurfaceKHR`. Generic Wine
`win32u` loads the same library for native EGL and supplies its Wayland display.
No graphics API is implemented or translated by this helper.

The Steam Input focus identity is an offscreen, root-level X11 `InputOnly`
window, separate from the renderer's Vulkan event target or GLX drawable.
Focusing an `InputOutput` proxy can make Mutter deactivate the native Wayland
game, even with `override_redirect`. Both render paths receive translated
focus events locally; the focus-only window bypasses Steam's rendering hooks.
On keyboard-capable seats, keyboard focus controls this identity, not pointer
hover. See [#754](https://github.com/GloriousEggroll/proton-ge-custom/issues/754).

The Vulkan event target must also be `InputOnly`, with depth zero and no
visual. Steam focuses that target itself when opening the overlay; making only
the separate focus proxy input-only does not prevent this second focus change
from deactivating the Wayland game and routing Guide presses to the desktop.
The OpenGL presenter still requires an `InputOutput` GLX drawable.

## OpenGL: drawing into the game's frame

Steam draws the overlay of an OpenGL game, and takes its screenshots, only in
its `glXSwapBuffers` hook. A game on Wine's Wayland driver swaps through EGL.
By default the bridge therefore calls Steam's hook itself, from
`ge_overlay_external_wayland_present()`: `win32u` calls that on the game's
thread, with the game's EGL context current and a viewport covering the
drawable, right before it swaps the frame. Steam draws into the game's back
buffer, as on X11, and its screenshots contain the game. No GLX window exists
in this mode; the event target is the `InputOnly` proxy, as for Vulkan, given
the size of the game's buffer because Steam reads the drawable size from the
X server.

`liblsteamclient_overlay_glx.so` (`src/glx_standin.c`) answers the two things
Steam's hook asks GLX during that call: `glXGetCurrentContext()` returns a GLX
context of the bridge's display that stands for the game's EGL context (Steam
keeps its GL objects per context; one per game context, never made current),
and the real `glXSwapBuffers()` Steam ends with is dropped. It passes every
other call through.

Steam takes its real functions from the next library after itself in the
search order that has them, so the Proton script puts the stand-in directly
after `gameoverlayrenderer.so` in `LD_PRELOAD`. Directly matters: the hook of
another preloaded library in between would be what Steam calls, and such hooks
need not call what follows them. MangoHud's (`libMangoHud_shim.so`, appended to
`LD_PRELOAD` by the `mangohud` wrapper) swaps through libGL itself: with the
stand-in behind it the proxy window was swapped for real, and the X11 error of
that crashed the game at the next key press. Before it uses this mode the
bridge checks that `glXSwapBuffers` is Steam's hook, that the stand-in is
loaded after Steam's library and that no library between the two has
`glXSwapBuffers`, `glXGetCurrentContext` or `glXMakeCurrent` of its own.

Libraries after the stand-in are not called for the bridge's swap. MangoHud's
OpenGL display in a Steam game on the Wayland driver used to come from its GLX
hook drawing into the bridge's overlay window. Its EGL hook was not reached:
`win32u` asks for `eglGetProcAddress` with `dlsym()`, MangoHud hands out its
EGL functions from a `dlsym()` hook, and `gameoverlayrenderer.so`, first in
the preload list, exports `dlsym()` too and does not pass the calls on. In
this mode `win32u` therefore takes `eglGetProcAddress` from the first library
in the search order that has one, which is MangoHud's when it is preloaded and
libEGL's otherwise, and MangoHud draws in the game's EGL swap, after Steam.

`win32u` has to choose that before the first frame, and must not choose it
where the overlay window is used: MangoHud would be called from both swaps
(a test program died that way). It asks
`ge_overlay_external_wayland_inline_opengl()`. The answer is worked out once
from the environment and the preloaded libraries, changes nothing in the
bridge, and is the one the bridge itself goes by when the first frame arrives.

In a display mode lower than the screen's the game's buffer used to have the
mode's size and the compositor scaled it, the overlay in it included. The
Proton script now turns Wine's OpenGL fullscreen hack on in this mode
(`WINE_DISABLE_OPENGL_FULLSCREEN_HACK=0`, which `1` overrides): Wine scales
what the game draws into a buffer of the window's size on screen, then calls
the bridge with the default framebuffer bound, so the overlay, and MangoHud,
keep the screen's resolution. As with Vulkan on the Wayland driver the buffer
covers the game's picture, not the bars beside it. The hack also applies a
gamma ramp the game sets, which the Wayland driver otherwise ignores.

The pointer cursor of the open overlay is a sub-surface of the bridge's own
(Wine's cursor is hidden meanwhile, and the pointer may be locked by the
game). It has to be a child of the surface that shows the game's frames: the
toplevel surface, the one the pointer events name, is below Wine's client
surface, and a new sub-surface only appears when its parent is committed,
which Wine does not do with every frame. `winewayland` therefore tells the
bridge the surface before each OpenGL frame is committed
(`ge_overlay_external_wayland_opengl_surface()`), and takes it back when the
drawable is destroyed (`..._destroyed()`); the Vulkan layer passes its surface
when it is created. With an older `winewayland` the cursor is created on the
toplevel surface as before and is not visible over an OpenGL game. The cursor
is positioned relative to the frame's surface, so it follows Steam's pointer in
windowed games and in pillarboxed display modes.

The isolated GLX presenter window remains for everything else: an older
`win32u`, the library not preloaded or in the wrong place, another library's
GLX hooks between Steam's and it, `PROTON_WAYLAND_GL_OVERLAY_WINDOW=1`, and
umu launches. Steam's screenshots do
not see the game there, and the window is misplaced over a game in a window.

If Steam's hook ever swaps past the stand-in all the same, the bridge stops
calling it for the rest of the process and syncs with the X server at once.
The sync is what keeps the error of that swap harmless: the bridge has an
error handler for its own connection (`XESetError`), but Xlib only asks such a
handler about errors it reads while waiting for a reply; any other goes to the
process-wide handler. `gameoverlayrenderer.so` wraps `XSetErrorHandler` and
calls the program's handler from its own, and a game on the Wayland driver has
none, so an X11 error that gets there is a call through a null pointer.

Runtime status: verified with a stand-in for Steam's drawing, and with
MangoHud, in a headless compositor. With the Steam client the overlay itself
was confirmed working (2026-12-14); the cursor fix was only run in the
headless compositor so far.

On compositors that reject the InputOnly focus request, lsteamclient's
`steam_overlay_focus.h` checks Steam's controller context from its regular
callback path. It restores the game assignment only when the game's overlay
is focused/open and Steam has switched to Desktop or the desktop overlay's
ClientUI context. ClientUI is eligible only when the public
`ISteamUtils::IsSteamInBigPictureMode()` query returns false; missing public
interfaces leave that context untouched. It preserves Big Picture and other
games, and releases its own assignment on real focus loss. The
bridge rechecks current X11 focus and proxy selection ownership, returning
unknown if its mutex is busy. The initial X11 focus reply is insufficient:
the compositor can revoke focus asynchronously after that reply. Steam IPC
runs only after the bridge releases its locks, never from a Wayland listener.
No additional Steam pipe or worker is created.

This uses a private API, currently validated only for the Linux x86_64
`steamclient.so` build IDs `7b0847f04cf284f01a1a165561df054902df31a7` and
`24adc837a4068a882b963cc9531cf05a11a50a0c`. Each has its own inspected method
offsets. The loaded ELF build ID and interface entries are checked before use.
Unknown libraries and other architectures retain the existing focus path, not
guessed calls.
A Steam update therefore requires inspecting the ABI before extending support.
Games must keep servicing Steam callbacks for this path to update focus.

While the overlay owns the cursor, the bridge uses generic win32u suppression
alongside cursor replay. Wine keeps the latest game cursor cached but supplies
a hidden cursor to its driver until the overlay closes. This also keeps driver
pointer re-entry from drawing the game cursor over the overlay subsurface.
Neither cursor policy nor Steam focus IPC is added to winewayland; its OpenGL
code only names the surface of the frames to the bridge, see above.

When testing focus changes, check repeated Guide open/close cycles without
moving the mouse, Shift+Tab and text entry, controller navigation, and that
game input stays blocked while the overlay is open. Also check real alt-tab
away/back so the bridge does not retain Steam Input focus on the desktop.
Check pointer leave/re-entry with the overlay open, custom/hidden game cursor
restoration on close, and Vulkan/OpenGL plus XWayland regressions. Include a
fresh desktop-Steam launch without an intervening Alt+Tab, controller-settings
navigation, and a genuine Big Picture launch. Guide closing was confirmed
working after focus recovery in the September 27 test, but automatic ClientUI
recovery still needs integrated retesting. See
[the investigation](tests/steam-focus-investigation.md) for evidence and
remaining checks.
