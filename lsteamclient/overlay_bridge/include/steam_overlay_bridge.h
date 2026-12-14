#ifndef GE_STEAM_OVERLAY_BRIDGE_H
#define GE_STEAM_OVERLAY_BRIDGE_H

#include <stdint.h>

struct wl_display;
struct wl_surface;

#if defined(__GNUC__)
#define GE_OVERLAY_API __attribute__((visibility("default")))
#else
#define GE_OVERLAY_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

enum ge_steam_overlay_cursor_shape
{
    GE_STEAM_OVERLAY_CURSOR_DEFAULT,
    GE_STEAM_OVERLAY_CURSOR_POINTER,
    GE_STEAM_OVERLAY_CURSOR_TEXT,
    GE_STEAM_OVERLAY_CURSOR_WAIT,
    GE_STEAM_OVERLAY_CURSOR_CROSSHAIR,
    GE_STEAM_OVERLAY_CURSOR_ALL_RESIZE,
    GE_STEAM_OVERLAY_CURSOR_EW_RESIZE,
    GE_STEAM_OVERLAY_CURSOR_NS_RESIZE,
    GE_STEAM_OVERLAY_CURSOR_NWSE_RESIZE,
    GE_STEAM_OVERLAY_CURSOR_NESW_RESIZE,
    GE_STEAM_OVERLAY_CURSOR_NOT_ALLOWED,
    GE_STEAM_OVERLAY_CURSOR_HELP,
};

enum ge_steam_overlay_pointer_frame_flags
{
    GE_STEAM_OVERLAY_FRAME_ABSOLUTE = 1u << 0,
    GE_STEAM_OVERLAY_FRAME_DISCRETE_WHEEL = 1u << 1,
    GE_STEAM_OVERLAY_FRAME_DISCRETE_WHEEL_HORZ = 1u << 2,
    GE_STEAM_OVERLAY_FRAME_AXIS = 1u << 3,
    GE_STEAM_OVERLAY_FRAME_AXIS_HORZ = 1u << 4,
    GE_STEAM_OVERLAY_FRAME_RELATIVE = 1u << 5,
};

struct ge_steam_overlay_pointer_frame
{
    uint32_t time;
    int32_t x;
    int32_t y;
    double dx;
    double dy;
    double axis;
    double horz_axis;
    int32_t scroll;
    int32_t horz_scroll;
    double scale_x;
    double scale_y;
    uint32_t flags;
};

struct ge_overlay_wayland_surface;

GE_OVERLAY_API void ge_overlay_focus_proxy_instance_created(void);
GE_OVERLAY_API void ge_overlay_focus_proxy_instance_destroyed(void);
/* Rechecks X11 focus; returns -1 if the bridge is busy. No Steam IPC. */
GE_OVERLAY_API int ge_overlay_bridge_needs_controller_focus(void);

GE_OVERLAY_API struct ge_overlay_wayland_surface *ge_overlay_wayland_surface_create(
    struct wl_display *display, struct wl_surface *surface);
GE_OVERLAY_API void ge_overlay_wayland_surface_destroy(struct ge_overlay_wayland_surface *surface);
GE_OVERLAY_API void ge_overlay_wayland_surface_dispatch(struct ge_overlay_wayland_surface *surface);
void ge_overlay_wayland_set_cursor_shape(uint32_t shape);
/* x,y: the pointer in the surface that has it; frame_x,frame_y: where the
 * frame with the overlay starts in that surface. */
void ge_overlay_wayland_set_cursor_position(int32_t x, int32_t y,
                                            int32_t frame_x, int32_t frame_y);
void ge_overlay_wayland_set_overlay_active(int active);
void ge_overlay_wayland_set_x11_cursor(int in_use);
/* Set on bridge threads Wine didn't create: they can't call into Wine. */
extern __thread int ge_overlay_bridge_foreign_thread;
void ge_overlay_bridge_apply_deferred(void);
void ge_overlay_bridge_tick_opengl(void);

GE_OVERLAY_API void ge_overlay_external_wayland_attach(
    struct wl_display *display, int32_t x, int32_t y,
    uint32_t width, uint32_t height);
GE_OVERLAY_API void ge_overlay_external_wayland_dispatch(
    int32_t x, int32_t y, uint32_t width, uint32_t height);
/* Lets Steam draw the overlay into the frame of an OpenGL game, where the
 * bridge does that instead of showing an overlay window. Called on the game's
 * thread with its context current, its back buffer finished and a viewport
 * covering it, before the frame is swapped. context identifies the game's
 * context. The drawable is raw_width x raw_height pixels on screen at x,y in
 * the game's toplevel surface, its buffer is width x height. Returns whether
 * Steam drew. */
GE_OVERLAY_API int ge_overlay_external_wayland_present(
    void *context, int32_t x, int32_t y,
    uint32_t raw_width, uint32_t raw_height,
    uint32_t width, uint32_t height);
/* Whether ge_overlay_external_wayland_present() is going to be used rather
 * than an overlay window. Can be asked before the first frame, and the answer
 * holds for the process: Wine takes the EGL hooks of other preloaded libraries
 * (MangoHud) only then, as they draw on the overlay window otherwise. */
GE_OVERLAY_API int ge_overlay_external_wayland_inline_opengl(void);
/* The surface that shows the frames ge_overlay_external_wayland_present()
 * draws into, told before a frame is committed to it: the pointer cursor of
 * the open overlay is a child of it. ..._destroyed() has to be called before
 * a surface that was told here is destroyed. */
GE_OVERLAY_API void ge_overlay_external_wayland_opengl_surface(
    struct wl_surface *surface);
GE_OVERLAY_API void ge_overlay_external_wayland_opengl_surface_destroyed(
    struct wl_surface *surface);
/* Maps a rect in raw monitor pixels onto the X11 output showing that monitor. */
GE_OVERLAY_API int ge_overlay_external_wayland_map_rect(
    int32_t monitor_x, int32_t monitor_y,
    uint32_t monitor_width, uint32_t monitor_height,
    int32_t *x, int32_t *y, uint32_t *width, uint32_t *height);

void ge_overlay_bridge_surface_created(void);
void ge_overlay_bridge_surface_destroyed(void);
void ge_overlay_bridge_enable_opengl_presenter(int32_t x, int32_t y,
                                               uint32_t width,
                                               uint32_t height);
void ge_overlay_bridge_present_opengl(int32_t x, int32_t y,
                                      uint32_t width, uint32_t height);
int ge_overlay_bridge_enable_inline_opengl(void);
int ge_overlay_bridge_inline_opengl_supported(void);
int ge_overlay_bridge_inline_opengl_requested(void);
int ge_overlay_bridge_present_inline(void *context, int32_t offset_x, int32_t offset_y,
                                     uint32_t raw_width, uint32_t raw_height,
                                     uint32_t width, uint32_t height);
void ge_overlay_bridge_focus(int focused);
void ge_overlay_bridge_pump(void);
int ge_overlay_bridge_filter_key(uint32_t time, uint32_t key, int pressed,
                                 uint32_t utf32);
int ge_overlay_bridge_filter_pointer_button(uint32_t time, uint32_t button,
                                            int pressed);
int ge_overlay_bridge_filter_pointer_frame(
    const struct ge_steam_overlay_pointer_frame *frame);

#ifdef __cplusplus
}
#endif

#endif
