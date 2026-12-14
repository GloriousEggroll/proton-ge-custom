/*
 * Steam overlay X11 compatibility bridge for native Wine Wayland games.
 *
 * Wayland input is collected by the Vulkan layer on a private event queue and
 * translated here for Steam's existing X11 overlay hooks.
 */

#include "steam_overlay_bridge.h"
#include "x11_focus.h"

#include <dlfcn.h>
#include <link.h>
#include <linux/input.h>
#include <math.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <GL/gl.h>
#include <GL/glx.h>
#include <X11/Xatom.h>
#include <X11/cursorfont.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/Xrandr.h>
#include <X11/Xcursor/Xcursor.h>
#include <X11/extensions/shape.h>
#include <X11/Xlib.h>
#include <X11/Xlibint.h>
#include <X11/Xutil.h>

#define GE_WHEEL_DELTA 120
#define GE_CURSOR_MAP_SIZE 64
#define GE_EVENT_ALL_ACCESS 0x001f0003u
#define GE_OBJ_CASE_INSENSITIVE 0x00000040u
#define GE_OBJ_OPENIF 0x00000080u
#define GE_PROCESS_SESSION_INFORMATION 24

typedef int32_t wine_ntstatus_t;
typedef void *wine_handle_t;

struct wine_unicode_string
{
    uint16_t length;
    uint16_t maximum_length;
    uint16_t *buffer;
};

struct wine_object_attributes
{
    uint32_t length;
    wine_handle_t root_directory;
    struct wine_unicode_string *object_name;
    uint32_t attributes;
    void *security_descriptor;
    void *security_quality_of_service;
};

typedef wine_ntstatus_t (*wine_nt_close_fn)(wine_handle_t);
typedef wine_ntstatus_t (*wine_nt_create_event_fn)(
    wine_handle_t *, uint32_t, const struct wine_object_attributes *, int,
    uint8_t);
typedef wine_ntstatus_t (*wine_nt_query_information_process_fn)(
    wine_handle_t, int, void *, uint32_t, uint32_t *);
typedef wine_ntstatus_t (*wine_nt_reset_event_fn)(wine_handle_t, int32_t *);
typedef wine_ntstatus_t (*wine_nt_set_event_fn)(wine_handle_t, int32_t *);
typedef wine_ntstatus_t (*wine_nt_wait_for_single_object_fn)(
    wine_handle_t, uint8_t, const int64_t *);

struct wine_ntdll_api
{
    void *module;
    wine_nt_close_fn close;
    wine_nt_create_event_fn create_event;
    wine_nt_query_information_process_fn query_information_process;
    wine_nt_reset_event_fn reset_event;
    wine_nt_set_event_fn set_event;
    wine_nt_wait_for_single_object_fn wait_for_single_object;
};

enum overlay_x11_request_type
{
    OVERLAY_X11_CHANGE_WINDOW_ATTRIBUTES = 2,
    OVERLAY_X11_CREATE_CURSOR = 93,
    OVERLAY_X11_CREATE_GLYPH_CURSOR = 94,
    OVERLAY_X11_FREE_CURSOR = 95,
};

struct overlay_x11_request
{
    uint8_t type;
    uint8_t data;
    uint16_t length;
};

struct overlay_x11_resource_request
{
    uint8_t type;
    uint8_t pad;
    uint16_t length;
    uint32_t id;
};

struct overlay_x11_create_cursor_request
{
    uint8_t type;
    uint8_t pad;
    uint16_t length;
    uint32_t cursor;
    uint32_t source;
    uint32_t mask;
    uint16_t foreground_red;
    uint16_t foreground_green;
    uint16_t foreground_blue;
    uint16_t background_red;
    uint16_t background_green;
    uint16_t background_blue;
    uint16_t x;
    uint16_t y;
};

struct overlay_x11_create_glyph_cursor_request
{
    uint8_t type;
    uint8_t pad;
    uint16_t length;
    uint32_t cursor;
    uint32_t source;
    uint32_t mask;
    uint16_t source_char;
    uint16_t mask_char;
    uint16_t foreground_red;
    uint16_t foreground_green;
    uint16_t foreground_blue;
    uint16_t background_red;
    uint16_t background_green;
    uint16_t background_blue;
};

struct overlay_x11_change_window_attributes_request
{
    uint8_t type;
    uint8_t pad;
    uint16_t length;
    uint32_t window;
    uint32_t value_mask;
};

struct overlay_event_match
{
    Window window;
    unsigned long serial;
    int type;
};

struct overlay_cursor_entry
{
    Cursor cursor;
    uint32_t shape;
};

typedef Bool (*xcheck_if_event_fn)(Display *, XEvent *,
                                  Bool (*)(Display *, XEvent *, XPointer),
                                  XPointer);
typedef void (*vulkan_steam_overlay_set_window_type_fn)(uintptr_t, int);
typedef int (*overlay_needs_present_fn)(void);
typedef int (*overlay_is_enabled_fn)(void);
typedef void (*overlay_input_stream_write_fn)(void *, const void *, size_t);
typedef void (*wine_reapply_cursor_fn)(void);
typedef void (*wine_suppress_cursor_fn)(int);

#define STEAM_OVERLAY_WINDOW_TYPE_XLIB 2
#define STEAM_OVERLAY_INPUT_SOURCE_X11 2
#define STEAM_OVERLAY_INPUT_EVENT_CHARACTER 0x102
#define STEAM_OVERLAY_INPUT_EVENT_SIZE 36

/* Bypass gameoverlayrenderer's XPutBackEvent wrapper. The event must first be
 * observed by its wrapped XCheckIfEvent call below. */
extern int _XPutBackEvent(Display *display, XEvent *event);

static pthread_mutex_t overlay_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t cursor_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t wine_cursor_api_once = PTHREAD_ONCE_INIT;
static wine_reapply_cursor_fn wine_reapply_cursor;
static wine_suppress_cursor_fn wine_suppress_cursor;
static pthread_once_t overlay_event_api_once = PTHREAD_ONCE_INIT;
static pthread_mutex_t overlay_event_mutex = PTHREAD_MUTEX_INITIALIZER;
static struct wine_ntdll_api wine_ntdll;
static wine_handle_t overlay_event;
static int overlay_event_owned;
static Display *overlay_display;
static Window overlay_window;
static Window overlay_root;
static Atom overlay_owner_atom;
static int (*previous_after_function)(Display *display);
static xcheck_if_event_fn overlay_check_if_event;
static vulkan_steam_overlay_set_window_type_fn overlay_set_window_type;
static overlay_needs_present_fn overlay_needs_present;
static overlay_is_enabled_fn overlay_is_enabled;
static void **overlay_input_stream_slot;
static void *overlay_renderer_base;
static int overlay_input_stream_scanned;
static int *overlay_screen_width_slot;
static int *overlay_screen_height_slot;
static int overlay_screen_size_scanned;
static unsigned long overlay_serial;
static unsigned int overlay_state;
static int overlay_initialized;
static int overlay_active;
static int overlay_input_active;
static int overlay_focus_owner;
static Window overlay_focus_window;
static int overlay_requested_focus;
static int overlay_advertised_focus = -1;
static int overlay_x11_focus_rejected;
static int overlay_bridge_suspended;
static unsigned int overlay_surface_count;
static unsigned int overlay_focused_surface_count;
static uint64_t overlay_next_init_retry_ms;
static int overlay_wait_logged;
static int pointer_x;
static int pointer_y;
static double pointer_surface_x;
static double pointer_surface_y;
static double pointer_scale_x = 1.0;
static double pointer_scale_y = 1.0;
/* GLX overlay window size over the raw size Wine renders at (Xwayland output
 * scale), see ge_overlay_external_wayland_map_rect(). */
static double overlay_pointer_ratio_x = 1.0;
static double overlay_pointer_ratio_y = 1.0;
/* Position of the GLX overlay window in the game's toplevel surface, which
 * gets the pointer (Wine's client surfaces have an empty input region). */
static int overlay_surface_offset_x;
static int overlay_surface_offset_y;
static struct overlay_cursor_entry overlay_cursor_map[GE_CURSOR_MAP_SIZE];
static uint32_t overlay_cursor_shape = GE_STEAM_OVERLAY_CURSOR_DEFAULT;
static int overlay_cursor_dirty;
static int overlay_opengl_requested;
static GLXContext overlay_glx_context;
static Colormap overlay_glx_colormap;
static int overlay_glx_requested_x;
static int overlay_glx_requested_y;
static int overlay_glx_requested_width;
static int overlay_glx_requested_height;
static int overlay_glx_geometry_dirty;
static pthread_mutex_t overlay_glx_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t overlay_glx_cond = PTHREAD_COND_INITIALIZER;
static pthread_t overlay_glx_thread;
static unsigned long overlay_glx_frame;
static int overlay_glx_thread_running;
static int overlay_glx_thread_ready;
static int overlay_glx_thread_failed;
static int overlay_glx_stop;

/* Steam draws the overlay into the frame of the OpenGL game itself, see
 * ge_overlay_bridge_present_inline(). No GLX window then: the bridge keeps its
 * InputOnly proxy, as for Vulkan, and the game's drawable takes the place of
 * the overlay window for the pointer. */
#define OVERLAY_INLINE_CONTEXTS 16

typedef int (*glx_standin_begin_fn)(Display *, GLXDrawable, GLXContext);
typedef void (*glx_standin_end_fn)(unsigned int *, unsigned int *, unsigned int *);

struct overlay_inline_context
{
    void *context;
    GLXContext token;
    uint64_t used;
};

static int overlay_inline_requested;
static glx_standin_begin_fn glx_standin_begin;
static glx_standin_end_fn glx_standin_end;
/* Offset of the drawable in the game's toplevel surface and its buffer size
 * over its size on screen, both in buffer pixels (overlay_mutex). */
static int overlay_inline_offset_x;
static int overlay_inline_offset_y;
static double overlay_inline_ratio_x = 1.0;
static double overlay_inline_ratio_y = 1.0;
static int overlay_inline_width;
static int overlay_inline_height;
/* Used on the presenting thread only (overlay_inline_mutex). */
static pthread_mutex_t overlay_inline_mutex = PTHREAD_MUTEX_INITIALIZER;
static struct overlay_inline_context overlay_inline_contexts[OVERLAY_INLINE_CONTEXTS];
static XVisualInfo *overlay_inline_visual;
static uint64_t overlay_inline_clock;
static int overlay_inline_window_width;
static int overlay_inline_window_height;
static int overlay_inline_window_shaped;
static int overlay_inline_reported;
static int overlay_inline_errors_ignored;
/* Steam's hook left the frame alone but swapped past the stand-in, or no GLX
 * context could be made: the game's frames are no longer touched. */
static int overlay_inline_failed;
/* Guarded by overlay_mutex: -1 until worked out, see inline_opengl_supported(). */
static int overlay_inline_supported = -1;
static char overlay_inline_refusal[160];
static struct overlay_prime
{
    enum overlay_prime_state
    {
        OVERLAY_PRIME_FIRST_SWAP,
        OVERLAY_PRIME_WAIT_FOCUS,
        OVERLAY_PRIME_WAIT_ENABLE,
        OVERLAY_PRIME_WAIT_DISABLE,
        OVERLAY_PRIME_COMPLETE,
    } state;
    uint64_t deadline;
} overlay_inline_prime;

static int request_overlay_control_state(int closed);

static int overlay_debug_enabled(void)
{
    const char *env = getenv("GE_WAYLAND_STEAM_OVERLAY_DEBUG");
    const char *winedebug;

    if (env) return atoi(env) != 0;
    winedebug = getenv("WINEDEBUG");
    return winedebug && strstr(winedebug, "+waylanddrv");
}

static void overlay_trace(const char *format, ...)
{
    va_list args;

    if (!overlay_debug_enabled()) return;
    fputs("steam-overlay-wayland: ", stderr);
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
}

static void load_wine_cursor_api(void)
{
    void *module;

    if (!(module = dlopen("win32u.so", RTLD_NOW | RTLD_NOLOAD))) return;
    wine_reapply_cursor = (wine_reapply_cursor_fn)dlsym(
        module, "__wine_reapply_driver_cursor");
    wine_suppress_cursor = (wine_suppress_cursor_fn)dlsym(
        module, "__wine_suppress_driver_cursor");
    if (!wine_reapply_cursor && !wine_suppress_cursor) dlclose(module);
}

__thread int ge_overlay_bridge_foreign_thread;

/* Wine calls requested on a foreign thread, run by the next Wine thread that
 * dispatches the bridge (-1: nothing pending). */
static pthread_mutex_t deferred_mutex = PTHREAD_MUTEX_INITIALIZER;
static int deferred_event_active = -1;
static int deferred_cursor_suppress = -1;
static int deferred_cursor_reapply;

static void suppress_wine_game_cursor(int suppress)
{
    if (ge_overlay_bridge_foreign_thread)
    {
        pthread_mutex_lock(&deferred_mutex);
        deferred_cursor_suppress = suppress;
        pthread_mutex_unlock(&deferred_mutex);
        return;
    }
    pthread_once(&wine_cursor_api_once, load_wine_cursor_api);
    if (wine_suppress_cursor) wine_suppress_cursor(suppress);
}

static void reapply_wine_game_cursor(void)
{
    if (ge_overlay_bridge_foreign_thread)
    {
        pthread_mutex_lock(&deferred_mutex);
        deferred_cursor_reapply = 1;
        pthread_mutex_unlock(&deferred_mutex);
        return;
    }
    pthread_once(&wine_cursor_api_once, load_wine_cursor_api);
    if (!wine_reapply_cursor) return;

    overlay_trace("reapplying Wine game cursor\n");
    wine_reapply_cursor();
}

static void load_wine_ntdll_api(void)
{
    void *module;

    module = dlopen("ntdll.so", RTLD_NOW | RTLD_NOLOAD);
    if (!module) return;

    wine_ntdll.close = (wine_nt_close_fn)dlsym(module, "NtClose");
    wine_ntdll.create_event =
        (wine_nt_create_event_fn)dlsym(module, "NtCreateEvent");
    wine_ntdll.query_information_process =
        (wine_nt_query_information_process_fn)dlsym(
            module, "NtQueryInformationProcess");
    wine_ntdll.reset_event =
        (wine_nt_reset_event_fn)dlsym(module, "NtResetEvent");
    wine_ntdll.set_event =
        (wine_nt_set_event_fn)dlsym(module, "NtSetEvent");
    wine_ntdll.wait_for_single_object =
        (wine_nt_wait_for_single_object_fn)dlsym(
            module, "NtWaitForSingleObject");

    if (!wine_ntdll.close || !wine_ntdll.create_event ||
        !wine_ntdll.query_information_process || !wine_ntdll.reset_event ||
        !wine_ntdll.set_event || !wine_ntdll.wait_for_single_object)
    {
        memset(&wine_ntdll, 0, sizeof(wine_ntdll));
        dlclose(module);
        return;
    }

    wine_ntdll.module = module;
}

static int create_overlay_event_locked(void)
{
    struct wine_object_attributes attributes;
    struct wine_unicode_string name;
    uint16_t path_w[256];
    uint32_t session_id;
    char path[256];
    wine_ntstatus_t status;
    int length;
    int i;

    if (overlay_event) return 1;

    pthread_once(&overlay_event_api_once, load_wine_ntdll_api);
    if (!wine_ntdll.module) return 0;

    status = wine_ntdll.query_information_process(
        (wine_handle_t)(intptr_t)-1, GE_PROCESS_SESSION_INFORMATION,
        &session_id, sizeof(session_id), NULL);
    if (status < 0) return 0;

    length = snprintf(
        path, sizeof(path),
        "\\Sessions\\%u\\BaseNamedObjects\\__wine_steamclient_GameOverlayActivated",
        session_id);
    if (length < 0 || (size_t)length >= sizeof(path) ||
        (size_t)length >= sizeof(path_w) / sizeof(path_w[0]))
        return 0;

    for (i = 0; i <= length; ++i) path_w[i] = (unsigned char)path[i];

    name.length = (uint16_t)(length * sizeof(path_w[0]));
    name.maximum_length = (uint16_t)((length + 1) * sizeof(path_w[0]));
    name.buffer = path_w;

    memset(&attributes, 0, sizeof(attributes));
    attributes.length = sizeof(attributes);
    attributes.object_name = &name;
    attributes.attributes = GE_OBJ_CASE_INSENSITIVE | GE_OBJ_OPENIF;

    status = wine_ntdll.create_event(
        &overlay_event, GE_EVENT_ALL_ACCESS, &attributes,
        0 /* NotificationEvent */, 0);
    if (status < 0 || !overlay_event)
    {
        overlay_event = NULL;
        return 0;
    }

    overlay_trace("opened shared Steam overlay input event\n");
    return 1;
}

static void set_overlay_event_active(int active)
{
    int64_t timeout = 0;

    if (ge_overlay_bridge_foreign_thread)
    {
        pthread_mutex_lock(&deferred_mutex);
        deferred_event_active = active;
        pthread_mutex_unlock(&deferred_mutex);
        return;
    }

    pthread_mutex_lock(&overlay_event_mutex);
    if (!create_overlay_event_locked())
    {
        pthread_mutex_unlock(&overlay_event_mutex);
        return;
    }

    if (active)
    {
        if (wine_ntdll.wait_for_single_object(overlay_event, 0, &timeout))
        {
            if (!wine_ntdll.set_event(overlay_event, NULL))
            {
                overlay_event_owned = 1;
                overlay_trace("signaled shared Steam overlay input event\n");
            }
        }
    }
    else if (overlay_event_owned)
    {
        wine_ntdll.reset_event(overlay_event, NULL);
        overlay_event_owned = 0;
        overlay_trace("reset shared Steam overlay input event\n");
    }
    pthread_mutex_unlock(&overlay_event_mutex);
}

void ge_overlay_bridge_apply_deferred(void)
{
    int event_active, cursor_suppress, cursor_reapply;

    if (ge_overlay_bridge_foreign_thread) return;

    pthread_mutex_lock(&deferred_mutex);
    event_active = deferred_event_active;
    cursor_suppress = deferred_cursor_suppress;
    cursor_reapply = deferred_cursor_reapply;
    deferred_event_active = deferred_cursor_suppress = -1;
    deferred_cursor_reapply = 0;
    pthread_mutex_unlock(&deferred_mutex);

    if (event_active != -1) set_overlay_event_active(event_active);
    if (cursor_suppress != -1) suppress_wine_game_cursor(cursor_suppress);
    if (cursor_reapply) reapply_wine_game_cursor();
}

static void destroy_overlay_event(void)
{
    pthread_mutex_lock(&overlay_event_mutex);
    if (overlay_event)
    {
        if (overlay_event_owned)
            wine_ntdll.reset_event(overlay_event, NULL);
        wine_ntdll.close(overlay_event);
    }
    overlay_event = NULL;
    overlay_event_owned = 0;
    pthread_mutex_unlock(&overlay_event_mutex);
}

static int env_enabled(const char *name, int default_value)
{
    const char *value = getenv(name);
    return value ? atoi(value) != 0 : default_value;
}

static uint64_t monotonic_msec(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return 0;
    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

struct xwayland_output
{
    int x, y, width, height;
};

static pthread_mutex_t xwayland_output_mutex = PTHREAD_MUTEX_INITIALIZER;

/* Find the X11 output showing a Wine monitor. Xwayland uses logical
 * coordinates on scaled outputs, so the output whose size scales to the
 * monitor's raw size, and whose scaled origin is the closest to the monitor's
 * raw origin, is the one; prefer the game surface's own scale when known.
 * libXrandr is loaded on demand. */
static int find_xwayland_output(int32_t monitor_x, int32_t monitor_y,
                                uint32_t monitor_width, uint32_t monitor_height,
                                double surface_scale, struct xwayland_output *output)
{
    static XRRMonitorInfo *(*get_monitors)(Display *, Window, Bool, int *);
    static void (*free_monitors)(XRRMonitorInfo *);
    static struct xwayland_output cached;
    static int32_t cached_key[4];
    static uint64_t cached_time;
    static Display *display;
    static int loaded;
    XRRMonitorInfo *monitors;
    uint64_t now = monotonic_msec();
    double best_score = -1.0;
    int count, i, found = 0;

    pthread_mutex_lock(&xwayland_output_mutex);
    if (cached_time && now - cached_time < 1000 && cached_key[0] == monitor_x &&
        cached_key[1] == monitor_y && cached_key[2] == (int32_t)monitor_width &&
        cached_key[3] == (int32_t)monitor_height)
    {
        *output = cached;
        pthread_mutex_unlock(&xwayland_output_mutex);
        return 1;
    }

    if (!loaded)
    {
        void *module = dlopen("libXrandr.so.2", RTLD_NOW | RTLD_LOCAL);
        const char *display_name = getenv("DISPLAY");

        loaded = 1;
        if (!display_name) display_name = getenv("GAMESCOPE_XWAYLAND_DISPLAY");
        if (module)
        {
            get_monitors = (XRRMonitorInfo *(*)(Display *, Window, Bool, int *))dlsym(module, "XRRGetMonitors");
            free_monitors = (void (*)(XRRMonitorInfo *))dlsym(module, "XRRFreeMonitors");
        }
        if (get_monitors && free_monitors && display_name) display = XOpenDisplay(display_name);
        if (!display) overlay_trace("cannot query X11 outputs, overlay keeps raw coordinates\n");
    }

    if (display && (monitors = get_monitors(display, DefaultRootWindow(display), True, &count)))
    {
        for (i = 0; i < count; i++)
        {
            double scale_x, scale_y, score;

            if (monitors[i].width <= 0 || monitors[i].height <= 0) continue;
            scale_x = (double)monitor_width / monitors[i].width;
            scale_y = (double)monitor_height / monitors[i].height;
            if (fabs(scale_x - scale_y) > 0.01 * scale_x) continue;

            score = fabs(monitors[i].x * scale_x - monitor_x) + fabs(monitors[i].y * scale_y - monitor_y);
            if (surface_scale > 0.0) score += fabs(scale_x - surface_scale) * monitor_width;
            if (found && score >= best_score) continue;

            output->x = monitors[i].x;
            output->y = monitors[i].y;
            output->width = monitors[i].width;
            output->height = monitors[i].height;
            best_score = score;
            found = 1;
        }
        free_monitors(monitors);
    }

    if (found)
    {
        cached = *output;
        cached_key[0] = monitor_x;
        cached_key[1] = monitor_y;
        cached_key[2] = (int32_t)monitor_width;
        cached_key[3] = (int32_t)monitor_height;
        cached_time = now;
    }
    pthread_mutex_unlock(&xwayland_output_mutex);
    return found;
}

/* Wine passes the overlay rect in raw monitor pixels. Xwayland uses logical
 * coordinates on scaled outputs (an X11 screen of 5632x1728 for a 3840x2160
 * output at 125% and one at 150%), so map the rect from its monitor onto the
 * X11 output showing it. Returns 0 if there is no such output. */
int ge_overlay_external_wayland_map_rect(int32_t monitor_x, int32_t monitor_y,
                                         uint32_t monitor_width, uint32_t monitor_height,
                                         int32_t *x, int32_t *y,
                                         uint32_t *width, uint32_t *height)
{
    struct xwayland_output output;
    double ratio_x, ratio_y, surface_scale;

    if (!monitor_width || !monitor_height) return 0;

    pthread_mutex_lock(&overlay_mutex);
    surface_scale = pointer_scale_x != 1.0 ? pointer_scale_x : 0.0;
    pthread_mutex_unlock(&overlay_mutex);

    if (!find_xwayland_output(monitor_x, monitor_y, monitor_width, monitor_height,
                              surface_scale, &output))
    {
        overlay_trace("no X11 output for raw %ux%u%+d%+d, overlay keeps raw coordinates\n",
                      monitor_width, monitor_height, monitor_x, monitor_y);
        return 0;
    }

    ratio_x = (double)output.width / monitor_width;
    ratio_y = (double)output.height / monitor_height;
    *x = output.x + (int32_t)lround((*x - monitor_x) * ratio_x);
    *y = output.y + (int32_t)lround((*y - monitor_y) * ratio_y);
    *width = (uint32_t)fmax(1.0, lround(*width * ratio_x));
    *height = (uint32_t)fmax(1.0, lround(*height * ratio_y));

    if (ratio_x != overlay_pointer_ratio_x || ratio_y != overlay_pointer_ratio_y)
        overlay_trace("output %dx%d%+d%+d for raw %ux%u%+d%+d: overlay %ux%u%+d%+d\n",
                      output.width, output.height, output.x, output.y,
                      monitor_width, monitor_height, monitor_x, monitor_y,
                      *width, *height, *x, *y);

    pthread_mutex_lock(&overlay_mutex);
    overlay_pointer_ratio_x = ratio_x;
    overlay_pointer_ratio_y = ratio_y;
    /* A fullscreen toplevel starts at the origin of its output. */
    overlay_surface_offset_x = *x - output.x;
    overlay_surface_offset_y = *y - output.y;
    pthread_mutex_unlock(&overlay_mutex);
    return 1;
}

static XVisualInfo *choose_overlay_glx_visual(Display *display, int screen)
{
    static const int attributes[] =
    {
        GLX_X_RENDERABLE, True,
        GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT,
        GLX_RENDER_TYPE, GLX_RGBA_BIT,
        GLX_X_VISUAL_TYPE, GLX_TRUE_COLOR,
        GLX_RED_SIZE, 8,
        GLX_GREEN_SIZE, 8,
        GLX_BLUE_SIZE, 8,
        GLX_ALPHA_SIZE, 8,
        GLX_DOUBLEBUFFER, True,
        None,
    };
    GLXFBConfig *configs;
    XVisualInfo *best = NULL;
    int count = 0;
    int i;

    if (!(configs = glXChooseFBConfig(display, screen, attributes, &count)))
        return NULL;

    for (i = 0; i < count; ++i)
    {
        XVisualInfo *visual = glXGetVisualFromFBConfig(display, configs[i]);
        int alpha = 0;

        if (!visual) continue;
        glXGetFBConfigAttrib(display, configs[i], GLX_ALPHA_SIZE, &alpha);
        if (alpha < 8)
        {
            XFree(visual);
            continue;
        }

        if (!best || visual->depth == 32)
        {
            if (best) XFree(best);
            best = visual;
            if (visual->depth == 32) break;
        }
        else
        {
            XFree(visual);
        }
    }

    XFree(configs);
    return best;
}

/* Steam's GLX overlay is opened and closed once, out of sight, when the game
 * first has focus. Returns whether Steam's swap hook may run for this frame:
 * GLX tracking starts with one swap, and Steam's temporary active frame is
 * not shown during the activation/closure handshake. */
static int overlay_prime_step(struct overlay_prime *prime)
{
    if (prime->state == OVERLAY_PRIME_WAIT_FOCUS)
    {
        int focused;

        pthread_mutex_lock(&overlay_mutex);
        focused = overlay_requested_focus && overlay_focus_owner;
        pthread_mutex_unlock(&overlay_mutex);

        if (focused && request_overlay_control_state(0))
        {
            prime->state = OVERLAY_PRIME_WAIT_ENABLE;
            prime->deadline = monotonic_msec() + 1000;
            overlay_trace("requested hidden OpenGL overlay initialization\n");
        }
    }
    else if (prime->state == OVERLAY_PRIME_WAIT_ENABLE)
    {
        if ((overlay_is_enabled && overlay_is_enabled()) ||
            monotonic_msec() >= prime->deadline)
        {
            if (request_overlay_control_state(1))
            {
                prime->state = OVERLAY_PRIME_WAIT_DISABLE;
                prime->deadline = monotonic_msec() + 1000;
                overlay_trace("requested initial OpenGL overlay closure\n");
            }
        }
    }
    else if (prime->state == OVERLAY_PRIME_WAIT_DISABLE)
    {
        if (!overlay_is_enabled || !overlay_is_enabled())
        {
            prime->state = OVERLAY_PRIME_COMPLETE;
            overlay_trace("completed hidden OpenGL overlay initialization\n");
        }
        else if (monotonic_msec() >= prime->deadline)
        {
            request_overlay_control_state(1);
            prime->deadline = monotonic_msec() + 1000;
        }
    }

    if (prime->state == OVERLAY_PRIME_FIRST_SWAP)
    {
        prime->state = OVERLAY_PRIME_WAIT_FOCUS;
        return 1;
    }
    return prime->state == OVERLAY_PRIME_WAIT_FOCUS ||
           prime->state == OVERLAY_PRIME_COMPLETE;
}

static void *run_opengl_presenter(void *arg)
{
    struct overlay_prime prime = {OVERLAY_PRIME_FIRST_SWAP, 0};
    unsigned long frame = 0;
    int window_width = 1, window_height = 1; /* created at 1x1, see init_overlay_bridge */
    int context_current;

    (void)arg;
    /* Use the classic GLX calls intercepted by gameoverlayrenderer. */
    context_current = glXMakeCurrent(overlay_display, overlay_window,
                                     overlay_glx_context);
    pthread_mutex_lock(&overlay_glx_mutex);
    overlay_glx_thread_ready = 1;
    overlay_glx_thread_failed = !context_current;
    pthread_cond_broadcast(&overlay_glx_cond);
    pthread_mutex_unlock(&overlay_glx_mutex);
    if (!context_current)
    {
        overlay_trace("failed to make isolated GLX overlay context current\n");
        return NULL;
    }

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);

    for (;;)
    {
        int geometry_dirty;
        int x, y, width, height;
        int stop;
        int swap;

        pthread_mutex_lock(&overlay_glx_mutex);
        while (!overlay_glx_stop && frame == overlay_glx_frame)
            pthread_cond_wait(&overlay_glx_cond, &overlay_glx_mutex);
        stop = overlay_glx_stop;
        frame = overlay_glx_frame;
        geometry_dirty = overlay_glx_geometry_dirty;
        x = overlay_glx_requested_x;
        y = overlay_glx_requested_y;
        width = overlay_glx_requested_width;
        height = overlay_glx_requested_height;
        if (geometry_dirty)
            overlay_glx_geometry_dirty = 0;
        pthread_mutex_unlock(&overlay_glx_mutex);
        if (stop) break;

        if (geometry_dirty || width != window_width || height != window_height)
        {
            window_width = width;
            window_height = height;
            XMoveResizeWindow(overlay_display, overlay_window, x, y,
                              (unsigned int)width, (unsigned int)height);
            XRaiseWindow(overlay_display, overlay_window);
            XSync(overlay_display, False);
            overlay_trace("resized isolated GLX overlay to %dx%d%+d%+d\n",
                          width, height, x, y);
        }

        glViewport(0, 0, width, height);
        glClear(GL_COLOR_BUFFER_BIT);

        swap = overlay_prime_step(&prime);

        /* This resolves to gameoverlayrenderer.so's GLX hook. It operates on
         * this private drawable and never sees Wine's EGL context or surface. */
        if (overlay_needs_present) overlay_needs_present();

        if (swap) glXSwapBuffers(overlay_display, overlay_window);
    }

    glXMakeCurrent(overlay_display, None, NULL);
    return NULL;
}

static int start_opengl_presenter(void)
{
    pthread_t thread;
    int failed;

    pthread_mutex_lock(&overlay_glx_mutex);
    overlay_glx_stop = 0;
    overlay_glx_frame = 0;
    if (overlay_glx_requested_width < 1) overlay_glx_requested_width = 1;
    if (overlay_glx_requested_height < 1) overlay_glx_requested_height = 1;
    overlay_glx_geometry_dirty = 0;
    overlay_glx_thread_ready = 0;
    overlay_glx_thread_failed = 0;
    if (pthread_create(&overlay_glx_thread, NULL, run_opengl_presenter, NULL))
    {
        pthread_mutex_unlock(&overlay_glx_mutex);
        overlay_trace("failed to start isolated GLX overlay thread\n");
        return 0;
    }
    overlay_glx_thread_running = 1;
    while (!overlay_glx_thread_ready)
        pthread_cond_wait(&overlay_glx_cond, &overlay_glx_mutex);
    failed = overlay_glx_thread_failed;
    thread = overlay_glx_thread;
    pthread_mutex_unlock(&overlay_glx_mutex);

    if (failed)
    {
        pthread_join(thread, NULL);
        pthread_mutex_lock(&overlay_glx_mutex);
        overlay_glx_thread_running = 0;
        overlay_glx_thread_ready = 0;
        overlay_glx_thread_failed = 0;
        pthread_mutex_unlock(&overlay_glx_mutex);
        return 0;
    }

    overlay_trace("started isolated GLX overlay presenter\n");
    return 1;
}

static void stop_opengl_presenter(void)
{
    pthread_t thread;
    int join = 0;

    pthread_mutex_lock(&overlay_glx_mutex);
    if (overlay_glx_thread_running)
    {
        overlay_glx_stop = 1;
        pthread_cond_broadcast(&overlay_glx_cond);
        thread = overlay_glx_thread;
        join = 1;
    }
    pthread_mutex_unlock(&overlay_glx_mutex);

    if (join) pthread_join(thread, NULL);

    pthread_mutex_lock(&overlay_glx_mutex);
    overlay_glx_thread_running = 0;
    overlay_glx_thread_ready = 0;
    overlay_glx_thread_failed = 0;
    overlay_glx_stop = 0;
    overlay_glx_frame = 0;
    overlay_glx_geometry_dirty = 0;
    pthread_mutex_unlock(&overlay_glx_mutex);
}

static void destroy_opengl_presenter_resources(void)
{
    if (overlay_display && overlay_glx_context)
        glXDestroyContext(overlay_display, overlay_glx_context);
    if (overlay_display && overlay_glx_colormap)
        XFreeColormap(overlay_display, overlay_glx_colormap);

    overlay_glx_context = NULL;
    overlay_glx_colormap = None;
    overlay_glx_requested_x = 0;
    overlay_glx_requested_y = 0;
    overlay_glx_requested_width = 0;
    overlay_glx_requested_height = 0;
    overlay_glx_geometry_dirty = 0;
}

void ge_overlay_bridge_enable_opengl_presenter(int32_t x, int32_t y,
                                               uint32_t width,
                                               uint32_t height)
{
    if (!width) width = 1;
    if (!height) height = 1;
    if (width > 65535) width = 65535;
    if (height > 65535) height = 65535;

    pthread_mutex_lock(&overlay_glx_mutex);
    overlay_glx_requested_x = x;
    overlay_glx_requested_y = y;
    overlay_glx_requested_width = width;
    overlay_glx_requested_height = height;
    overlay_glx_geometry_dirty = 0;
    pthread_mutex_unlock(&overlay_glx_mutex);

    pthread_mutex_lock(&overlay_mutex);
    overlay_opengl_requested = 1;
    pthread_mutex_unlock(&overlay_mutex);
}

void ge_overlay_bridge_present_opengl(int32_t x, int32_t y,
                                      uint32_t width, uint32_t height)
{
    if (!width) width = 1;
    if (!height) height = 1;
    if (width > 65535) width = 65535;
    if (height > 65535) height = 65535;

    pthread_mutex_lock(&overlay_glx_mutex);
    if (overlay_glx_thread_running)
    {
        if (overlay_glx_requested_x != x || overlay_glx_requested_y != y ||
            overlay_glx_requested_width != (int)width ||
            overlay_glx_requested_height != (int)height)
        {
            overlay_glx_requested_x = x;
            overlay_glx_requested_y = y;
            overlay_glx_requested_width = width;
            overlay_glx_requested_height = height;
            overlay_glx_geometry_dirty = 1;
        }
        ++overlay_glx_frame;
        pthread_cond_signal(&overlay_glx_cond);
    }
    pthread_mutex_unlock(&overlay_glx_mutex);
}

/* The GLX presenter drew a frame when the game presented, so the open overlay
 * (a dragged window, a hover highlight) followed at the game's frame rate,
 * which is low in menus that redraw rarely. Let the bridge's own input thread
 * request frames too while the overlay is open, at most 120 per second. */
void ge_overlay_bridge_tick_opengl(void)
{
    static uint64_t last_tick;
    uint64_t now = monotonic_msec();
    int active;

    pthread_mutex_lock(&overlay_mutex);
    active = overlay_active && overlay_opengl_requested;
    pthread_mutex_unlock(&overlay_mutex);
    if (!active || now - last_tick < 8) return;
    last_tick = now;

    pthread_mutex_lock(&overlay_glx_mutex);
    if (overlay_glx_thread_running)
    {
        ++overlay_glx_frame;
        pthread_cond_signal(&overlay_glx_cond);
    }
    pthread_mutex_unlock(&overlay_glx_mutex);
}

static int resolve_overlay_renderer_hook(void)
{
    Dl_info info;
    Dl_info needs_present_info;

    if (overlay_check_if_event) return 1;

    /* Use the process-interposed symbol exactly as an X11 application does.
     * dlsym() on gameoverlayrenderer's handle is allowed to search its
     * dependencies and can silently return libX11's unwrapped implementation. */
    if (!dladdr((void *)XCheckIfEvent, &info) || !info.dli_fname ||
        !strstr(info.dli_fname, "gameoverlayrenderer"))
        return 0;

    overlay_check_if_event = XCheckIfEvent;
    overlay_renderer_base = info.dli_fbase;
    overlay_set_window_type =
        (vulkan_steam_overlay_set_window_type_fn)dlsym(
            RTLD_DEFAULT, "VulkanSteamOverlaySetWindowType");
    overlay_needs_present =
        (overlay_needs_present_fn)dlsym(RTLD_DEFAULT, "BOverlayNeedsPresent");
    if (!overlay_needs_present ||
        !dladdr((void *)overlay_needs_present, &needs_present_info) ||
        needs_present_info.dli_fbase != overlay_renderer_base)
        overlay_needs_present = NULL;
    overlay_is_enabled =
        (overlay_is_enabled_fn)dlsym(RTLD_DEFAULT, "IsOverlayEnabled");
    if (overlay_is_enabled)
    {
        Dl_info enabled_info;

        if (!dladdr((void *)overlay_is_enabled, &enabled_info) ||
            enabled_info.dli_fbase != overlay_renderer_base)
            overlay_is_enabled = NULL;
    }
    overlay_trace("using XCheckIfEvent interposed by %s\n", info.dli_fname);
    if (overlay_needs_present)
        overlay_trace("using Steam overlay present-state poll hook\n");
    return 1;
}

static int resolve_overlay_input_stream(void)
{
#if defined(__x86_64__)
    /* Steam's X11 handler writes WM_CHAR-equivalent records to this private
     * stream after XwcLookupString(). The Wayland renderer has no XIC, so find
     * the same stream through a tightly checked instruction sequence and fail
     * closed when Steam changes its implementation. */
    static const unsigned char stream_load_suffix[] =
        {0x48, 0x8b, 0x07, 0xff, 0x50, 0x18};
    unsigned char *function;
    Dl_info function_info;
    Dl_info slot_info;
    int32_t displacement;
    unsigned int i;

    if (overlay_input_stream_slot) return 1;
    if (overlay_input_stream_scanned) return 0;

    function = (unsigned char *)dlsym(RTLD_DEFAULT, "BOverlayNeedsPresent");
    if (!function || !dladdr(function, &function_info) ||
        function_info.dli_fbase != overlay_renderer_base)
        return 0;

    overlay_input_stream_scanned = 1;
    for (i = 0; i + 13 <= 128; ++i)
    {
        void **slot;

        if (function[i] != 0x48 || function[i + 1] != 0x8b ||
            function[i + 2] != 0x3d ||
            memcmp(function + i + 7, stream_load_suffix,
                   sizeof(stream_load_suffix)))
            continue;

        memcpy(&displacement, function + i + 3, sizeof(displacement));
        slot = (void **)(function + i + 7 + displacement);
        if (!dladdr(slot, &slot_info) ||
            slot_info.dli_fbase != overlay_renderer_base)
            continue;

        overlay_input_stream_slot = slot;
        overlay_trace("resolved Steam overlay character event stream\n");
        return 1;
    }

    overlay_trace("Steam overlay character event stream signature not found\n");
#endif
    return 0;
}

static int request_overlay_control_state(int closed)
{
    overlay_input_stream_write_fn write_event;
    void **vtable;
    void *stream;
    Dl_info writer_info;
    int32_t state = !!closed;

    pthread_mutex_lock(&overlay_mutex);
    if (!resolve_overlay_input_stream() ||
        !(stream = *overlay_input_stream_slot) ||
        !(vtable = *(void ***)stream) ||
        !(write_event = (overlay_input_stream_write_fn)vtable[4]) ||
        !dladdr((void *)write_event, &writer_info) ||
        writer_info.dli_fbase != overlay_renderer_base)
    {
        pthread_mutex_unlock(&overlay_mutex);
        return 0;
    }

    /* Steam's base-input protocol uses 0 to request activation and 1 to
     * request closure. */
    write_event(stream, &state, sizeof(state));
    pthread_mutex_unlock(&overlay_mutex);
    return 1;
}

static int resolve_overlay_screen_size_slots(void)
{
#if defined(__x86_64__)
    static const unsigned char width_load[] = {0x8b, 0x44, 0x24, 0x08, 0x89, 0x05};
    static const unsigned char height_load[] = {0x8b, 0x44, 0x24, 0x0c, 0x89, 0x05};
    /* The steamrt64 build stores the dimensions as a pair, like the i386 one:
     * movd 0x4(%rsp),%xmm1; movd (%rsp),%xmm0; punpckldq %xmm1,%xmm0;
     * movq %xmm0,disp32(%rip). */
    static const unsigned char pair_store[] =
        {0x66, 0x0f, 0x6e, 0x4c, 0x24, 0x04, 0x66, 0x0f, 0x6e, 0x04, 0x24,
         0x66, 0x0f, 0x62, 0xc1, 0x66, 0x0f, 0xd6, 0x05};
    unsigned char *function;
    Dl_info function_info;
    Dl_info width_info;
    Dl_info height_info;
    int32_t displacement;
    unsigned int i;

    if (overlay_screen_width_slot && overlay_screen_height_slot) return 1;
    if (overlay_screen_size_scanned) return 0;
    overlay_screen_size_scanned = 1;

    function = (unsigned char *)dlsym(RTLD_DEFAULT, "glXSwapBuffers");
    if (!function || !dladdr(function, &function_info) ||
        function_info.dli_fbase != overlay_renderer_base)
        return 0;

    /* gameoverlayrenderer stores the dimensions returned by its internal
     * pre-swap path in two module globals. Resolve the stores themselves so
     * the passive overlay receives valid geometry before its first frame. */
    for (i = 0; i + 20 <= 256; ++i)
    {
        int *width;
        int *height;

        if (memcmp(function + i, width_load, sizeof(width_load)) ||
            memcmp(function + i + 10, height_load, sizeof(height_load)))
            continue;

        memcpy(&displacement, function + i + 6, sizeof(displacement));
        width = (int *)(function + i + 10 + displacement);
        memcpy(&displacement, function + i + 16, sizeof(displacement));
        height = (int *)(function + i + 20 + displacement);
        if (!dladdr(width, &width_info) || !dladdr(height, &height_info) ||
            width_info.dli_fbase != overlay_renderer_base ||
            height_info.dli_fbase != overlay_renderer_base)
            continue;

        overlay_screen_width_slot = width;
        overlay_screen_height_slot = height;
        overlay_trace("resolved Steam overlay screen-size slots\n");
        return 1;
    }

    for (i = 0; i + sizeof(pair_store) + 4 <= 256; ++i)
    {
        int *width;

        if (memcmp(function + i, pair_store, sizeof(pair_store))) continue;
        memcpy(&displacement, function + i + sizeof(pair_store), sizeof(displacement));
        width = (int *)(function + i + sizeof(pair_store) + 4 + displacement);
        if (!dladdr(width, &width_info) || !dladdr(width + 1, &height_info) ||
            width_info.dli_fbase != overlay_renderer_base ||
            height_info.dli_fbase != overlay_renderer_base)
            continue;

        overlay_screen_width_slot = width;
        overlay_screen_height_slot = width + 1;
        overlay_trace("resolved Steam overlay screen-size slot pair\n");
        return 1;
    }

    overlay_trace("Steam overlay screen-size signature not found\n");
#elif defined(__i386__)
    /* The i386 build computes its GOT base at the start of glXSwapBuffers
     * (call __x86.get_pc_thunk.bx; add $imm32,%ebx) and stores the pre-swap
     * dimensions as a pair: movd 0x8(%esp),%xmm1; movd 0x4(%esp),%xmm0;
     * punpckldq %xmm1,%xmm0; movq %xmm0,disp32(%ebx). */
    static const unsigned char pair_store[] =
        {0x66, 0x0f, 0x6e, 0x4c, 0x24, 0x08, 0x66, 0x0f, 0x6e, 0x44, 0x24, 0x04,
         0x66, 0x0f, 0x62, 0xc1, 0x66, 0x0f, 0xd6, 0x83};
    unsigned char *function, *got = NULL;
    Dl_info function_info;
    Dl_info slot_info;
    int32_t value;
    unsigned int i;

    if (overlay_screen_width_slot && overlay_screen_height_slot) return 1;
    if (overlay_screen_size_scanned) return 0;
    overlay_screen_size_scanned = 1;

    function = (unsigned char *)dlsym(RTLD_DEFAULT, "glXSwapBuffers");
    if (!function || !dladdr(function, &function_info) ||
        function_info.dli_fbase != overlay_renderer_base)
        return 0;

    for (i = 0; i + 11 <= 32; ++i)
    {
        if (function[i] != 0xe8 || function[i + 5] != 0x81 || function[i + 6] != 0xc3) continue;
        memcpy(&value, function + i + 7, sizeof(value));
        got = function + i + 5 + value;
        break;
    }
    if (!got)
    {
        overlay_trace("Steam overlay GOT base not found\n");
        return 0;
    }

    for (i = 0; i + sizeof(pair_store) + 4 <= 256; ++i)
    {
        int *width;

        if (memcmp(function + i, pair_store, sizeof(pair_store))) continue;
        memcpy(&value, function + i + sizeof(pair_store), sizeof(value));
        width = (int *)(got + value);
        if (!dladdr(width, &slot_info) || slot_info.dli_fbase != overlay_renderer_base ||
            !dladdr(width + 1, &slot_info) || slot_info.dli_fbase != overlay_renderer_base)
            continue;

        overlay_screen_width_slot = width;
        overlay_screen_height_slot = width + 1;
        overlay_trace("resolved Steam overlay screen-size slots\n");
        return 1;
    }

    overlay_trace("Steam overlay screen-size signature not found\n");
#endif
    return 0;
}

static void prime_overlay_screen_size(unsigned int width, unsigned int height)
{
    if (!resolve_overlay_screen_size_slots()) return;

    __atomic_store_n(overlay_screen_width_slot, (int)width, __ATOMIC_RELAXED);
    __atomic_store_n(overlay_screen_height_slot, (int)height, __ATOMIC_RELAXED);
    overlay_trace("primed Steam overlay screen size to %ux%u\n", width, height);
}

static int dispatch_overlay_character(uint32_t utf32)
{
    unsigned char event[STEAM_OVERLAY_INPUT_EVENT_SIZE] = {0};
    overlay_input_stream_write_fn write_event;
    uint32_t source = STEAM_OVERLAY_INPUT_SOURCE_X11;
    uint32_t message = STEAM_OVERLAY_INPUT_EVENT_CHARACTER;
    uint64_t window;
    int64_t character = utf32;
    void **vtable;
    void *stream;
    Dl_info writer_info;

    if (utf32 < 0x20 || utf32 == 0x7f || utf32 > 0x10ffff ||
        (utf32 >= 0xd800 && utf32 <= 0xdfff))
        return 0;

    pthread_mutex_lock(&overlay_mutex);
    if (overlay_initialized <= 0 || !overlay_window ||
        !resolve_overlay_input_stream() ||
        !(stream = *overlay_input_stream_slot) ||
        !(vtable = *(void ***)stream) ||
        !(write_event = (overlay_input_stream_write_fn)vtable[4]) ||
        !dladdr((void *)write_event, &writer_info) ||
        writer_info.dli_fbase != overlay_renderer_base)
    {
        pthread_mutex_unlock(&overlay_mutex);
        return 0;
    }

    window = overlay_window;
    memcpy(event, &source, sizeof(source));
    memcpy(event + 4, &window, sizeof(window));
    memcpy(event + 12, &message, sizeof(message));
    memcpy(event + 20, &character, sizeof(character));
    write_event(stream, event, sizeof(event));
    pthread_mutex_unlock(&overlay_mutex);
    return 1;
}

static Bool match_overlay_event(Display *display, XEvent *event, XPointer arg)
{
    const struct overlay_event_match *match = (const struct overlay_event_match *)arg;

    (void)display;
    return event->xany.window == match->window &&
           event->xany.serial == match->serial && event->type == match->type;
}

static Bool match_no_overlay_event(Display *display, XEvent *event,
                                   XPointer arg)
{
    (void)display;
    (void)event;
    (void)arg;
    return False;
}

/* An X11 game polls Xlib continuously, so Steam's interposed XCheckIfEvent
 * runs hundreds of times per second and services the overlay from there. The
 * Wayland path only calls it when forwarding input, so poll it once per
 * presented frame while the overlay is open. The predicate never matches. */
void ge_overlay_bridge_pump(void)
{
    XEvent returned;

    pthread_mutex_lock(&overlay_mutex);
    if (overlay_active && overlay_initialized > 0 && overlay_display &&
        overlay_check_if_event)
        overlay_check_if_event(overlay_display, &returned,
                               match_no_overlay_event, NULL);
    pthread_mutex_unlock(&overlay_mutex);
}

static uint32_t cursor_shape_from_glyph(unsigned int glyph)
{
    switch (glyph)
    {
    case XC_hand1:
    case XC_hand2:
        return GE_STEAM_OVERLAY_CURSOR_POINTER;
    case XC_xterm:
        return GE_STEAM_OVERLAY_CURSOR_TEXT;
    case XC_clock:
    case XC_watch:
        return GE_STEAM_OVERLAY_CURSOR_WAIT;
    case XC_cross:
    case XC_cross_reverse:
    case XC_crosshair:
    case XC_diamond_cross:
    case XC_dot:
    case XC_dotbox:
    case XC_iron_cross:
    case XC_plus:
    case XC_target:
    case XC_tcross:
        return GE_STEAM_OVERLAY_CURSOR_CROSSHAIR;
    case XC_fleur:
    case XC_sizing:
        return GE_STEAM_OVERLAY_CURSOR_ALL_RESIZE;
    case XC_left_side:
    case XC_left_tee:
    case XC_right_side:
    case XC_right_tee:
    case XC_sb_h_double_arrow:
        return GE_STEAM_OVERLAY_CURSOR_EW_RESIZE;
    case XC_bottom_side:
    case XC_bottom_tee:
    case XC_sb_v_double_arrow:
    case XC_top_side:
    case XC_top_tee:
        return GE_STEAM_OVERLAY_CURSOR_NS_RESIZE;
    case XC_bottom_right_corner:
    case XC_top_left_corner:
        return GE_STEAM_OVERLAY_CURSOR_NWSE_RESIZE;
    case XC_bottom_left_corner:
    case XC_top_right_corner:
        return GE_STEAM_OVERLAY_CURSOR_NESW_RESIZE;
    case XC_pirate:
        return GE_STEAM_OVERLAY_CURSOR_NOT_ALLOWED;
    case XC_question_arrow:
        return GE_STEAM_OVERLAY_CURSOR_HELP;
    default:
        return GE_STEAM_OVERLAY_CURSOR_DEFAULT;
    }
}

static void record_overlay_cursor(Cursor cursor, uint32_t shape)
{
    unsigned int i;
    unsigned int free_slot = GE_CURSOR_MAP_SIZE;

    for (i = 0; i < GE_CURSOR_MAP_SIZE; ++i)
    {
        if (overlay_cursor_map[i].cursor == cursor)
        {
            overlay_cursor_map[i].shape = shape;
            return;
        }
        if (!overlay_cursor_map[i].cursor && free_slot == GE_CURSOR_MAP_SIZE)
            free_slot = i;
    }

    if (free_slot == GE_CURSOR_MAP_SIZE) free_slot = cursor % GE_CURSOR_MAP_SIZE;
    overlay_cursor_map[free_slot].cursor = cursor;
    overlay_cursor_map[free_slot].shape = shape;
}

static uint32_t find_overlay_cursor_shape(Cursor cursor)
{
    unsigned int i;

    if (!cursor) return GE_STEAM_OVERLAY_CURSOR_DEFAULT;
    for (i = 0; i < GE_CURSOR_MAP_SIZE; ++i)
        if (overlay_cursor_map[i].cursor == cursor)
            return overlay_cursor_map[i].shape;

    return GE_STEAM_OVERLAY_CURSOR_DEFAULT;
}

static void bridge_set_cursor_shape(uint32_t shape)
{
    if (shape > GE_STEAM_OVERLAY_CURSOR_HELP)
        shape = GE_STEAM_OVERLAY_CURSOR_DEFAULT;

    pthread_mutex_lock(&cursor_mutex);
    overlay_cursor_shape = shape;
    overlay_cursor_dirty = 1;
    pthread_mutex_unlock(&cursor_mutex);
}

static unsigned int window_attribute_value_index(unsigned long mask,
                                                 unsigned long attribute)
{
    unsigned int index = 0;
    unsigned long bit;

    for (bit = 1; bit < attribute; bit <<= 1)
        if (mask & bit) ++index;
    return index;
}

static int overlay_x11_after_request(Display *display)
{
    const struct overlay_x11_request *request =
        (const struct overlay_x11_request *)((_XPrivDisplay)display)->private11;

    pthread_mutex_lock(&cursor_mutex);
    if (request)
    {
        switch (request->type)
        {
        case OVERLAY_X11_CREATE_GLYPH_CURSOR:
        {
            const struct overlay_x11_create_glyph_cursor_request *cursor =
                (const struct overlay_x11_create_glyph_cursor_request *)request;
            record_overlay_cursor(cursor->cursor,
                                  cursor_shape_from_glyph(cursor->source_char));
            break;
        }
        case OVERLAY_X11_CREATE_CURSOR:
        {
            const struct overlay_x11_create_cursor_request *cursor =
                (const struct overlay_x11_create_cursor_request *)request;
            record_overlay_cursor(cursor->cursor, GE_STEAM_OVERLAY_CURSOR_DEFAULT);
            break;
        }
        case OVERLAY_X11_FREE_CURSOR:
        {
            const struct overlay_x11_resource_request *cursor =
                (const struct overlay_x11_resource_request *)request;
            unsigned int i;

            for (i = 0; i < GE_CURSOR_MAP_SIZE; ++i)
                if (overlay_cursor_map[i].cursor == cursor->id)
                {
                    overlay_cursor_map[i].cursor = 0;
                    break;
                }
            break;
        }
        case OVERLAY_X11_CHANGE_WINDOW_ATTRIBUTES:
        {
            const struct overlay_x11_change_window_attributes_request *attributes =
                (const struct overlay_x11_change_window_attributes_request *)request;

            if (attributes->value_mask & CWCursor)
            {
                const uint32_t *values = (const uint32_t *)(attributes + 1);
                Cursor cursor = values[window_attribute_value_index(
                    attributes->value_mask, CWCursor)];

                overlay_cursor_shape = find_overlay_cursor_shape(cursor);
                overlay_cursor_dirty = 1;
            }
            break;
        }
        default:
            break;
        }
    }
    pthread_mutex_unlock(&cursor_mutex);

    if (previous_after_function && previous_after_function != overlay_x11_after_request)
        return previous_after_function(display);
    return 0;
}

/* Offset of the GLX overlay window in the game's toplevel surface. */
static int overlay_offset_x(void)
{
    if (overlay_inline_requested) return overlay_inline_offset_x;
    return overlay_opengl_requested ? overlay_surface_offset_x : 0;
}

static int overlay_offset_y(void)
{
    if (overlay_inline_requested) return overlay_inline_offset_y;
    return overlay_opengl_requested ? overlay_surface_offset_y : 0;
}

/* Root coordinates of a position in the GLX overlay window. */
static int overlay_root_x(int x)
{
    return overlay_opengl_requested ? overlay_glx_requested_x + x : x;
}

static int overlay_root_y(int y)
{
    return overlay_opengl_requested ? overlay_glx_requested_y + y : y;
}

/* The GLX overlay is an X11 window above the native Wayland game, and the
 * Wayland cursor surface of the game can't be stacked above another client.
 * Draw the cursor in a small X11 window raised above the overlay instead,
 * which takes no input and isn't focused when it maps. */
static Window overlay_cursor_window;
static GC overlay_cursor_gc;
static Visual *overlay_cursor_visual;
static uint32_t overlay_cursor_window_shape = ~0u;
static int overlay_cursor_hot_x, overlay_cursor_hot_y;
static int overlay_cursor_window_mapped;
static int overlay_cursor_window_failed;
/* X11 doesn't keep the contents of an unmapped window: draw after mapping. */
static XImage *overlay_cursor_image;

static const char *x11_cursor_name(uint32_t shape)
{
    switch (shape)
    {
    case GE_STEAM_OVERLAY_CURSOR_POINTER: return "hand2";
    case GE_STEAM_OVERLAY_CURSOR_TEXT: return "xterm";
    case GE_STEAM_OVERLAY_CURSOR_WAIT: return "watch";
    case GE_STEAM_OVERLAY_CURSOR_CROSSHAIR: return "crosshair";
    case GE_STEAM_OVERLAY_CURSOR_ALL_RESIZE: return "fleur";
    case GE_STEAM_OVERLAY_CURSOR_EW_RESIZE: return "sb_h_double_arrow";
    case GE_STEAM_OVERLAY_CURSOR_NS_RESIZE: return "sb_v_double_arrow";
    case GE_STEAM_OVERLAY_CURSOR_NWSE_RESIZE: return "size_fdiag";
    case GE_STEAM_OVERLAY_CURSOR_NESW_RESIZE: return "size_bdiag";
    case GE_STEAM_OVERLAY_CURSOR_NOT_ALLOWED: return "not-allowed";
    case GE_STEAM_OVERLAY_CURSOR_HELP: return "question_arrow";
    default: return "left_ptr";
    }
}

static void (*destroy_x11_cursor_image)(XcursorImage *);

static XcursorImage *load_x11_cursor_image(uint32_t shape)
{
    static XcursorImage *(*load_image)(const char *, const char *, int);
    static int loaded;
    const char *size_env = getenv("XCURSOR_SIZE");
    const char *theme = getenv("XCURSOR_THEME");
    XcursorImage *image;
    int size = 24;

    if (!loaded)
    {
        void *module = dlopen("libXcursor.so.1", RTLD_NOW | RTLD_LOCAL);

        loaded = 1;
        if (module)
        {
            load_image = (XcursorImage *(*)(const char *, const char *, int))dlsym(module, "XcursorLibraryLoadImage");
            destroy_x11_cursor_image = (void (*)(XcursorImage *))dlsym(module, "XcursorImageDestroy");
        }
        if (!destroy_x11_cursor_image) load_image = NULL;
        if (!load_image) overlay_trace("cannot load libXcursor, overlay cursor stays a Wayland surface\n");
    }
    if (!load_image) return NULL;
    if (size_env && atoi(size_env) >= 8 && atoi(size_env) <= 256) size = atoi(size_env);
    if (!(image = load_image(x11_cursor_name(shape), theme && *theme ? theme : NULL, size)))
        image = load_image("left_ptr", theme && *theme ? theme : NULL, size);
    return image;
}

/* overlay_display must be locked */
static int create_overlay_cursor_window(void)
{
    XSetWindowAttributes attributes = {0};
    XVisualInfo visual_info;
    XserverRegion empty;
    Atom window_type, dnd;
    int screen = DefaultScreen(overlay_display);

    if (overlay_cursor_window) return 1;
    if (overlay_cursor_window_failed) return 0;
    if (!XMatchVisualInfo(overlay_display, screen, 32, TrueColor, &visual_info))
    {
        overlay_cursor_window_failed = 1;
        return 0;
    }

    overlay_cursor_visual = visual_info.visual;
    attributes.override_redirect = True;
    attributes.colormap = XCreateColormap(overlay_display, overlay_root, visual_info.visual, AllocNone);
    attributes.border_pixel = 0;
    attributes.background_pixel = 0;
    overlay_cursor_window = XCreateWindow(overlay_display, overlay_root, -64, -64, 1, 1, 0, 32,
                                          InputOutput, visual_info.visual,
                                          CWOverrideRedirect | CWColormap | CWBorderPixel | CWBackPixel,
                                          &attributes);
    if (!overlay_cursor_window)
    {
        overlay_cursor_window_failed = 1;
        return 0;
    }

    /* wlroots doesn't focus override-redirect DND windows when they map */
    window_type = XInternAtom(overlay_display, "_NET_WM_WINDOW_TYPE", False);
    dnd = XInternAtom(overlay_display, "_NET_WM_WINDOW_TYPE_DND", False);
    XChangeProperty(overlay_display, overlay_cursor_window, window_type, XA_ATOM, 32,
                    PropModeReplace, (unsigned char *)&dnd, 1);
    if ((empty = XFixesCreateRegion(overlay_display, NULL, 0)))
    {
        XFixesSetWindowShapeRegion(overlay_display, overlay_cursor_window, ShapeInput, 0, 0, empty);
        XFixesDestroyRegion(overlay_display, empty);
    }
    overlay_cursor_gc = XCreateGC(overlay_display, overlay_cursor_window, 0, NULL);
    overlay_trace("created X11 overlay cursor window %#lx\n", overlay_cursor_window);
    return 1;
}

/* overlay_display must be locked */
static void set_overlay_cursor_window_shape(uint32_t shape)
{
    XcursorImage *cursor;
    XImage *image;
    char *data;

    if (shape == overlay_cursor_window_shape) return;
    if (!(cursor = load_x11_cursor_image(shape))) return;

    if ((data = malloc(cursor->width * cursor->height * 4)))
    {
        memcpy(data, cursor->pixels, cursor->width * cursor->height * 4);
        if ((image = XCreateImage(overlay_display, overlay_cursor_visual, 32, ZPixmap, 0, data,
                                  cursor->width, cursor->height, 32, 0)))
        {
            XResizeWindow(overlay_display, overlay_cursor_window, cursor->width, cursor->height);
            if (overlay_cursor_image) XDestroyImage(overlay_cursor_image);
            overlay_cursor_image = image;
            overlay_cursor_hot_x = (int)cursor->xhot;
            overlay_cursor_hot_y = (int)cursor->yhot;
            overlay_cursor_window_shape = shape;
        }
        else free(data);
    }
    destroy_x11_cursor_image(cursor);
}

/* Move, show or hide the X11 overlay cursor, at a root position. */
static void update_overlay_cursor_window(int active, int x, int y, uint32_t shape)
{
    if (!overlay_display) return;

    XLockDisplay(overlay_display);
    if (!active)
    {
        if (overlay_cursor_window && overlay_cursor_window_mapped)
        {
            XUnmapWindow(overlay_display, overlay_cursor_window);
            overlay_cursor_window_mapped = 0;
            XFlush(overlay_display);
        }
        XUnlockDisplay(overlay_display);
        return;
    }
    if (!create_overlay_cursor_window())
    {
        XUnlockDisplay(overlay_display);
        ge_overlay_wayland_set_x11_cursor(0);
        return;
    }
    set_overlay_cursor_window_shape(shape);
    XMoveWindow(overlay_display, overlay_cursor_window, x - overlay_cursor_hot_x, y - overlay_cursor_hot_y);
    if (!overlay_cursor_window_mapped)
    {
        XMapWindow(overlay_display, overlay_cursor_window);
        overlay_cursor_window_mapped = 1;
    }
    XRaiseWindow(overlay_display, overlay_cursor_window);
    if (overlay_cursor_image)
        XPutImage(overlay_display, overlay_cursor_window, overlay_cursor_gc, overlay_cursor_image,
                  0, 0, 0, 0, overlay_cursor_image->width, overlay_cursor_image->height);
    XFlush(overlay_display);
    XUnlockDisplay(overlay_display);
}

static void apply_overlay_cursor(int force)
{
    uint32_t shape;
    int dirty;

    pthread_mutex_lock(&cursor_mutex);
    shape = overlay_cursor_shape;
    dirty = overlay_cursor_dirty;
    overlay_cursor_dirty = 0;
    pthread_mutex_unlock(&cursor_mutex);

    if (dirty || force)
    {
        overlay_trace("applying overlay cursor shape %u\n", shape);
        if (overlay_opengl_requested && overlay_active)
            update_overlay_cursor_window(1, overlay_root_x(pointer_x), overlay_root_y(pointer_y), shape);
        ge_overlay_wayland_set_cursor_shape(shape);
    }
}

static int update_overlay_active(void)
{
    int active;
    int changed;

    pthread_mutex_lock(&overlay_mutex);
    active = overlay_input_active;
    changed = active != overlay_active;
    overlay_active = active;
    pthread_mutex_unlock(&overlay_mutex);

    if (active)
        set_overlay_event_active(1);
    else if (changed)
        set_overlay_event_active(0);

    if (changed)
    {
        overlay_trace("overlay is now %s\n", active ? "active" : "inactive");
        if (active)
        {
            suppress_wine_game_cursor(1);
            bridge_set_cursor_shape(GE_STEAM_OVERLAY_CURSOR_DEFAULT);
        }
        if (overlay_opengl_requested)
        {
            ge_overlay_wayland_set_x11_cursor(active);
            update_overlay_cursor_window(active, overlay_root_x(pointer_x), overlay_root_y(pointer_y),
                                         GE_STEAM_OVERLAY_CURSOR_DEFAULT);
        }
        ge_overlay_wayland_set_overlay_active(active);
        if (!active)
        {
            suppress_wine_game_cursor(0);
            reapply_wine_game_cursor();
        }
    }

    return active;
}

static void update_overlay_input_ownership(int consumed)
{
    int changed;

    pthread_mutex_lock(&overlay_mutex);
    changed = consumed != overlay_input_active;
    overlay_input_active = consumed;
    pthread_mutex_unlock(&overlay_mutex);

    if (changed)
        overlay_trace("overlay %s ownership through X11 input\n",
                      consumed ? "acquired" : "released");
}

static int forward_overlay_x11_event(XEvent *event)
{
    struct overlay_event_match match;
    XEvent returned;
    int consumed;

    pthread_mutex_lock(&overlay_mutex);
    if (overlay_initialized <= 0 || !overlay_display || !overlay_check_if_event)
    {
        pthread_mutex_unlock(&overlay_mutex);
        return 0;
    }

    event->xany.display = overlay_display;
    event->xany.window = overlay_window;
    event->xany.send_event = False;
    event->xany.serial = ++overlay_serial;

    match.window = overlay_window;
    match.serial = overlay_serial;
    match.type = event->type;

    XLockDisplay(overlay_display);
    _XPutBackEvent(overlay_display, event);
    XUnlockDisplay(overlay_display);

    consumed = !overlay_check_if_event(overlay_display, &returned,
                                       match_overlay_event, (XPointer)&match);
    pthread_mutex_unlock(&overlay_mutex);
    return consumed;
}

static int init_overlay_bridge(int force_retry)
{
    XSetWindowAttributes attributes = {0};
    XClassHint class_hint;
    XVisualInfo *glx_visual = NULL;
    Visual *window_visual = (Visual *)CopyFromParent;
    const char *display_name;
    const char *env;
    char owner_selection[160];
    char window_class[128];
    unsigned long window_mask = CWOverrideRedirect | CWEventMask;
    unsigned long pid;
    unsigned long bypass_compositor = 0;
    unsigned int window_width = 1;
    unsigned int window_height = 1;
    unsigned int window_type = InputOnly;
    int window_depth = 0;
    int window_x = -1;
    int window_y = -1;
    int screen;
    Atom bypass_compositor_atom;
    Atom net_wm_pid;
    uint64_t now;

    pthread_mutex_lock(&overlay_mutex);
    if (overlay_bridge_suspended)
    {
        pthread_mutex_unlock(&overlay_mutex);
        return 0;
    }

    if (overlay_initialized)
    {
        int ready = overlay_initialized > 0;
        pthread_mutex_unlock(&overlay_mutex);
        return ready;
    }

    if (!env_enabled("WINE_WAYLAND_STEAM_OVERLAY_LAYER", 0) ||
        env_enabled("DISABLE_WINE_WAYLAND_STEAM_OVERLAY_LAYER", 0) ||
        !env_enabled("WAYLANDDRV_STEAM_OVERLAY_X11", 1))
        goto disabled;

    now = monotonic_msec();
    if (!force_retry && overlay_next_init_retry_ms &&
        now < overlay_next_init_retry_ms)
    {
        pthread_mutex_unlock(&overlay_mutex);
        return 0;
    }

    if (!resolve_overlay_renderer_hook())
        goto retry;

    display_name = getenv("DISPLAY");
    if (!display_name) display_name = getenv("GAMESCOPE_XWAYLAND_DISPLAY");
    if (!display_name) goto retry;

    XInitThreads();
    if (!(overlay_display = XOpenDisplay(display_name))) goto retry;

    screen = DefaultScreen(overlay_display);
    overlay_root = DefaultRootWindow(overlay_display);
    attributes.override_redirect = True;
    attributes.event_mask = KeyPressMask | KeyReleaseMask | ButtonPressMask |
                            ButtonReleaseMask | PointerMotionMask;

    if (overlay_opengl_requested)
    {
        if (!(glx_visual = choose_overlay_glx_visual(overlay_display, screen)))
        {
            overlay_trace("failed to find an ARGB GLX visual\n");
            XCloseDisplay(overlay_display);
            overlay_display = NULL;
            goto retry;
        }

        /* Create the window at 1x1 and let the presenter resize it: Steam only
         * learns the drawable size from a resize (or when the overlay opens),
         * and lays the first overlay out for an unknown size otherwise,
         * missing its background and some panels until it is opened again. */
        pthread_mutex_lock(&overlay_glx_mutex);
        window_x = overlay_glx_requested_x;
        window_y = overlay_glx_requested_y;
        window_width = 1;
        window_height = 1;
        pthread_mutex_unlock(&overlay_glx_mutex);
        window_type = InputOutput;
        window_depth = glx_visual->depth;
        window_visual = glx_visual->visual;
        overlay_glx_colormap = XCreateColormap(
            overlay_display, overlay_root, window_visual, AllocNone);
        if (!overlay_glx_colormap)
        {
            XFree(glx_visual);
            glx_visual = NULL;
            XCloseDisplay(overlay_display);
            overlay_display = NULL;
            goto retry;
        }

        attributes.colormap = overlay_glx_colormap;
        attributes.background_pixel = 0;
        attributes.border_pixel = 0;
        window_mask |= CWColormap | CWBackPixel | CWBorderPixel;
    }

    /* Steam focuses its event target when opening the overlay, independently
     * of our focus proxy. Vulkan needs no X11 drawable: an InputOutput target
     * can deactivate the Wayland game and send subsequent Guide presses to
     * Steam's desktop context. Only the GLX presenter needs InputOutput. */
    overlay_window = XCreateWindow(
        overlay_display, overlay_root, window_x, window_y,
        window_width, window_height, 0, window_depth, window_type,
        window_visual, window_mask, &attributes);
    if (!overlay_window)
    {
        if (glx_visual) XFree(glx_visual);
        destroy_opengl_presenter_resources();
        XCloseDisplay(overlay_display);
        overlay_display = NULL;
        goto retry;
    }

    if (overlay_opengl_requested)
    {
        XserverRegion input_region;

        /* Steam's GLX renderer owns this drawable. Wayland input continues
        * through the private bridge queue, so the XWayland surface itself
         * must never intercept compositor input. */
        input_region = XFixesCreateRegion(overlay_display, NULL, 0);
        if (!input_region)
        {
            overlay_trace("failed to create empty GLX overlay input region\n");
            XFree(glx_visual);
            glx_visual = NULL;
            XDestroyWindow(overlay_display, overlay_window);
            overlay_window = None;
            destroy_opengl_presenter_resources();
            XCloseDisplay(overlay_display);
            overlay_display = NULL;
            goto retry;
        }
        XFixesSetWindowShapeRegion(overlay_display, overlay_window,
                                   ShapeInput, 0, 0, input_region);
        XFixesDestroyRegion(overlay_display, input_region);

        bypass_compositor_atom = XInternAtom(
            overlay_display, "_NET_WM_BYPASS_COMPOSITOR", False);
        XChangeProperty(overlay_display, overlay_window,
                        bypass_compositor_atom, XA_CARDINAL, 32,
                        PropModeReplace,
                        (unsigned char *)&bypass_compositor, 1);

        overlay_glx_context = glXCreateContext(
            overlay_display, glx_visual, NULL, True);
        XFree(glx_visual);
        glx_visual = NULL;
        if (!overlay_glx_context)
        {
            overlay_trace("failed to create isolated GLX overlay context\n");
            XDestroyWindow(overlay_display, overlay_window);
            overlay_window = None;
            destroy_opengl_presenter_resources();
            XCloseDisplay(overlay_display);
            overlay_display = NULL;
            goto retry;
        }
    }

    if (overlay_set_window_type)
    {
        overlay_set_window_type((uintptr_t)overlay_window,
                                STEAM_OVERLAY_WINDOW_TYPE_XLIB);
        overlay_trace("registered X11 input proxy as an Xlib overlay window\n");
    }

    XSelectInput(overlay_display, overlay_window, attributes.event_mask);
    env = getenv("SteamAppId");
    if (env && env[0])
    {
        snprintf(window_class, sizeof(window_class), "steam_app_%s", env);
        snprintf(owner_selection, sizeof(owner_selection),
                 "_WINE_WAYLAND_STEAM_FOCUS_%s", env);
    }
    else
    {
        snprintf(window_class, sizeof(window_class), "steam_proton");
        snprintf(owner_selection, sizeof(owner_selection),
                 "_WINE_WAYLAND_STEAM_FOCUS_DEFAULT");
    }

    overlay_owner_atom = XInternAtom(overlay_display, owner_selection, False);
    class_hint.res_name = window_class;
    class_hint.res_class = window_class;
    XSetClassHint(overlay_display, overlay_window, &class_hint);
    XStoreName(overlay_display, overlay_window, window_class);

    pid = (unsigned long)getpid();
    net_wm_pid = XInternAtom(overlay_display, "_NET_WM_PID", False);
    XChangeProperty(overlay_display, overlay_window, net_wm_pid, XA_CARDINAL, 32,
                    PropModeReplace, (unsigned char *)&pid, 1);

    /* wlroots compositors (labwc, sway) give keyboard focus to an
     * override-redirect window when it maps, unless its type is one that
     * doesn't take focus. The GLX presenter is an InputOutput window over the
     * native Wayland game, so mapping it took keyboard focus from the game.
     * The overlay doesn't need it: sync_overlay_focus() sends Steam's
     * renderer its focus events. Leave gamescope's case as it was. */
    if (window_type == InputOutput && !getenv("GAMESCOPE_WAYLAND_DISPLAY"))
    {
        Atom net_wm_window_type = XInternAtom(overlay_display, "_NET_WM_WINDOW_TYPE", False);
        Atom utility = XInternAtom(overlay_display, "_NET_WM_WINDOW_TYPE_UTILITY", False);

        XChangeProperty(overlay_display, overlay_window, net_wm_window_type, XA_ATOM, 32,
                        PropModeReplace, (unsigned char *)&utility, 1);
    }

    overlay_focus_window = ge_overlay_create_x11_focus_window(overlay_display,
                                                              window_class);
    if (!overlay_focus_window)
    {
        XDestroyWindow(overlay_display, overlay_window);
        overlay_window = None;
        destroy_opengl_presenter_resources();
        XCloseDisplay(overlay_display);
        overlay_display = NULL;
        goto retry;
    }

    previous_after_function =
        XSetAfterFunction(overlay_display, overlay_x11_after_request);
    XMapWindow(overlay_display, overlay_window);
    if (overlay_opengl_requested) XRaiseWindow(overlay_display, overlay_window);
    XSync(overlay_display, False);
    if (overlay_opengl_requested)
    {
        unsigned int prime_width, prime_height;

        /* the window starts at 1x1, prime the size the presenter resizes it to */
        pthread_mutex_lock(&overlay_glx_mutex);
        prime_width = overlay_glx_requested_width ? (unsigned int)overlay_glx_requested_width : window_width;
        prime_height = overlay_glx_requested_height ? (unsigned int)overlay_glx_requested_height : window_height;
        pthread_mutex_unlock(&overlay_glx_mutex);
        prime_overlay_screen_size(prime_width, prime_height);
    }
    if (overlay_opengl_requested && !start_opengl_presenter())
    {
        XSetAfterFunction(overlay_display, previous_after_function);
        previous_after_function = NULL;
        XDestroyWindow(overlay_display, overlay_window);
        overlay_window = None;
        ge_overlay_destroy_x11_focus_window(overlay_display, overlay_focus_window);
        overlay_focus_window = None;
        destroy_opengl_presenter_resources();
        XCloseDisplay(overlay_display);
        overlay_display = NULL;
        goto retry;
    }
    overlay_initialized = 1;
    overlay_next_init_retry_ms = 0;
    overlay_wait_logged = 0;
    pthread_mutex_unlock(&overlay_mutex);

    overlay_trace("created X11 %s window %#lx\n",
                  overlay_opengl_requested ? "GLX overlay" : "InputOnly input proxy",
                  overlay_window);
    overlay_trace("created InputOnly Steam focus window %#lx\n", overlay_focus_window);
    return 1;

retry:
    overlay_next_init_retry_ms = now + 200;
    if (!overlay_wait_logged)
    {
        overlay_trace("waiting for gameoverlayrenderer X11 hooks\n");
        overlay_wait_logged = 1;
    }
    pthread_mutex_unlock(&overlay_mutex);
    return 0;

disabled:
    overlay_initialized = -1;
    pthread_mutex_unlock(&overlay_mutex);
    return 0;
}

/* Whether a loaded object has a definition of its own for a dynamic symbol:
 * 1 if it has, 0 if not, -1 if its symbol table cannot be read. */
static int object_defines_symbol(const struct dl_phdr_info *info,
                                 const char *name)
{
    const ElfW(Dyn) *dyn = NULL;
    const ElfW(Sym) *symtab = NULL;
    const ElfW(Sym) *sym;
    const uint32_t *gnu_hash = NULL;
    const uint32_t *sysv_hash = NULL;
    const unsigned char *c;
    const char *strtab = NULL;
    uintptr_t base = (uintptr_t)info->dlpi_addr;
    size_t strsz = 0;
    uint32_t hash, index, steps;
    int i;

    for (i = 0; i < info->dlpi_phnum; ++i)
        if (info->dlpi_phdr[i].p_type == PT_DYNAMIC)
            dyn = (const ElfW(Dyn) *)(base + info->dlpi_phdr[i].p_vaddr);
    if (!dyn) return 0;

    for (; dyn->d_tag != DT_NULL; ++dyn)
    {
        /* The loader has turned these into addresses where it could write
         * to the dynamic section; where it could not they are offsets. */
        uintptr_t ptr = (uintptr_t)dyn->d_un.d_ptr;

        if (ptr < base) ptr += base;
        if (dyn->d_tag == DT_SYMTAB) symtab = (const ElfW(Sym) *)ptr;
        else if (dyn->d_tag == DT_STRTAB) strtab = (const char *)ptr;
        else if (dyn->d_tag == DT_GNU_HASH) gnu_hash = (const uint32_t *)ptr;
        else if (dyn->d_tag == DT_HASH) sysv_hash = (const uint32_t *)ptr;
        else if (dyn->d_tag == DT_STRSZ) strsz = (size_t)dyn->d_un.d_val;
    }
    if (!symtab || !strtab || !strsz) return -1;

    if (gnu_hash)
    {
        uint32_t nbuckets = gnu_hash[0];
        uint32_t first = gnu_hash[1];
        const uint32_t *buckets = (const uint32_t *)
            ((const ElfW(Addr) *)&gnu_hash[4] + gnu_hash[2]);
        const uint32_t *chain = buckets + nbuckets;

        if (!nbuckets) return 0;
        for (hash = 5381, c = (const unsigned char *)name; *c; ++c)
            hash = hash * 33 + *c;
        if ((index = buckets[hash % nbuckets]) < first) return 0;
        for (;; ++index)
        {
            uint32_t entry = chain[index - first];

            sym = &symtab[index];
            if (!((entry ^ hash) >> 1) && sym->st_shndx != SHN_UNDEF &&
                sym->st_name < strsz && !strcmp(strtab + sym->st_name, name))
                return 1;
            if (entry & 1) return 0;
        }
    }

    if (sysv_hash)
    {
        uint32_t nbucket = sysv_hash[0];
        uint32_t nchain = sysv_hash[1];
        const uint32_t *bucket = &sysv_hash[2];
        const uint32_t *chain = bucket + nbucket;

        if (!nbucket) return 0;
        for (hash = 0, c = (const unsigned char *)name; *c; ++c)
        {
            uint32_t high;

            hash = (hash << 4) + *c;
            if ((high = hash & 0xf0000000)) hash ^= high >> 24;
            hash &= ~high;
        }
        for (index = bucket[hash % nbucket], steps = 0;
             index && index < nchain && steps < nchain;
             index = chain[index], ++steps)
        {
            sym = &symtab[index];
            if (sym->st_shndx != SHN_UNDEF && sym->st_name < strsz &&
                !strcmp(strtab + sym->st_name, name))
                return 1;
        }
        return 0;
    }
    return -1;
}

struct object_order
{
    const void *renderer;
    const void *standin;
    int index;
    int renderer_index;
    int standin_index;
    /* a library loaded between the two with GLX functions of its own */
    char between[64];
};

static int object_order_callback(struct dl_phdr_info *info, size_t size, void *data)
{
    /* what gameoverlayrenderer.so has to get from the stand-in */
    static const char *const standin_functions[] =
    {
        "glXSwapBuffers", "glXGetCurrentContext", "glXMakeCurrent",
    };
    struct object_order *order = data;
    int is_renderer = 0;
    int is_standin = 0;
    size_t n;
    int i;

    (void)size;
    for (i = 0; i < info->dlpi_phnum; ++i)
    {
        const ElfW(Phdr) *phdr = &info->dlpi_phdr[i];
        uintptr_t start = (uintptr_t)info->dlpi_addr + phdr->p_vaddr;

        if (phdr->p_type != PT_LOAD) continue;
        if ((uintptr_t)order->renderer - start < phdr->p_memsz) is_renderer = 1;
        if ((uintptr_t)order->standin - start < phdr->p_memsz) is_standin = 1;
    }
    if (is_renderer) order->renderer_index = order->index;
    if (is_standin) order->standin_index = order->index;

    if (!is_renderer && !is_standin && order->renderer_index >= 0 &&
        order->standin_index < 0 && !order->between[0])
    {
        for (n = 0; n < sizeof(standin_functions) / sizeof(standin_functions[0]); ++n)
        {
            const char *name = info->dlpi_name ? info->dlpi_name : "";
            const char *file = strrchr(name, '/');

            if (!object_defines_symbol(info, standin_functions[n])) continue;
            file = file ? file + 1 : name;
            snprintf(order->between, sizeof(order->between), "%s",
                     *file ? file : "a library");
            break;
        }
    }
    ++order->index;
    return 0;
}

/* Whether the process is set up for it. Called with overlay_mutex held. The
 * answer is worked out once: Wine asks before its first frame and chooses its
 * EGL functions by it, so it must not change afterwards. Nothing here depends
 * on more than the environment and the libraries preloaded into the process. */
static int inline_opengl_supported(void)
{
    struct object_order order = {.renderer_index = -1, .standin_index = -1};
    glx_standin_begin_fn begin;
    glx_standin_end_fn end;
    const char *reason = NULL;
    char between[160];
    Dl_info info;

    if (overlay_inline_supported >= 0) return overlay_inline_supported;

    begin = (glx_standin_begin_fn)dlsym(RTLD_DEFAULT,
                                        "ge_steam_overlay_glx_standin_begin");
    end = (glx_standin_end_fn)dlsym(RTLD_DEFAULT,
                                    "ge_steam_overlay_glx_standin_end");
    if (!env_enabled("WINE_WAYLAND_STEAM_OVERLAY_INLINE", 1))
        reason = "it is turned off";
    else if (!resolve_overlay_renderer_hook())
        reason = "gameoverlayrenderer.so is not loaded";
    else if (!begin || !end)
        reason = "the GLX stand-in is not preloaded";
    else if (!dladdr((void *)glXSwapBuffers, &info) ||
             info.dli_fbase != overlay_renderer_base)
        reason = "glXSwapBuffers is not Steam's hook";
    else
    {
        /* Steam finds its real glXSwapBuffers in the next library after
         * itself in the search order that has one. That has to be the
         * stand-in: not libGL, and not the hook of another preloaded
         * library either. MangoHud's, for one, swaps through libGL itself,
         * so the stand-in behind it would never be called. */
        order.renderer = (const void *)overlay_check_if_event;
        order.standin = (const void *)begin;
        dl_iterate_phdr(object_order_callback, &order);
        if (order.renderer_index < 0 || order.standin_index < order.renderer_index)
            reason = "the GLX stand-in is not loaded after gameoverlayrenderer.so";
        else if (order.between[0])
        {
            snprintf(between, sizeof(between),
                     "%s has GLX functions between gameoverlayrenderer.so "
                     "and the GLX stand-in", order.between);
            reason = between;
        }
    }

    if (!reason)
    {
        glx_standin_begin = begin;
        glx_standin_end = end;
    }
    else
        snprintf(overlay_inline_refusal, sizeof(overlay_inline_refusal), "%s", reason);
    overlay_inline_supported = !reason;
    return overlay_inline_supported;
}

/* For Wine, before it draws: whether ge_overlay_bridge_enable_inline_opengl()
 * is going to choose the game's frame. Changes nothing in the bridge. */
int ge_overlay_bridge_inline_opengl_supported(void)
{
    int supported;

    pthread_mutex_lock(&overlay_mutex);
    supported = !overlay_opengl_requested && inline_opengl_supported();
    pthread_mutex_unlock(&overlay_mutex);
    return supported;
}

/* Whether Steam draws into the game's OpenGL frame in this process. */
int ge_overlay_bridge_inline_opengl_requested(void)
{
    int requested;

    pthread_mutex_lock(&overlay_mutex);
    requested = overlay_inline_requested;
    pthread_mutex_unlock(&overlay_mutex);
    return requested;
}

/* Steam draws the overlay of an OpenGL game, and takes its screenshots, in its
 * glXSwapBuffers hook. With the GLX stand-in preloaded behind Steam's library
 * the bridge can call that hook on the game's own EGL context, and no overlay
 * window is needed. Returns 0 where that isn't possible; the caller uses the
 * overlay window then. */
int ge_overlay_bridge_enable_inline_opengl(void)
{
    char refusal[sizeof(overlay_inline_refusal)] = "";

    pthread_mutex_lock(&overlay_mutex);
    if (overlay_inline_requested)
    {
        pthread_mutex_unlock(&overlay_mutex);
        return 1;
    }

    if (overlay_opengl_requested)
        snprintf(refusal, sizeof(refusal), "the overlay window is in use");
    else if (!inline_opengl_supported())
        snprintf(refusal, sizeof(refusal), "%s", overlay_inline_refusal);
    else
        overlay_inline_requested = 1;
    pthread_mutex_unlock(&overlay_mutex);

    if (refusal[0])
        overlay_trace("not drawing into the game's OpenGL frame: %s\n", refusal);
    else
        overlay_trace("Steam draws the OpenGL overlay into the game's frame\n");
    return !refusal[0];
}

/* Steam keeps its GL objects per GLX context. The game's contexts are EGL
 * ones, so each gets a GLX context of the bridge's display to stand for it.
 * These are never made current; real ones, so that nothing Steam does with
 * the value can fault. */
static GLXContext overlay_inline_token(void *context)
{
    struct overlay_inline_context *slot = &overlay_inline_contexts[0];
    GLXContext token;
    int i;

    for (i = 0; i < OVERLAY_INLINE_CONTEXTS; ++i)
    {
        struct overlay_inline_context *entry = &overlay_inline_contexts[i];

        if (entry->token && entry->context == context)
        {
            entry->used = ++overlay_inline_clock;
            return entry->token;
        }
        if (slot->token && (!entry->token || entry->used < slot->used))
            slot = entry;
    }

    if (!overlay_inline_visual)
    {
        int double_buffered[] = {GLX_RGBA, GLX_DOUBLEBUFFER, None};
        int single_buffered[] = {GLX_RGBA, None};
        int screen = DefaultScreen(overlay_display);

        overlay_inline_visual = glXChooseVisual(overlay_display, screen,
                                                double_buffered);
        if (!overlay_inline_visual)
            overlay_inline_visual = glXChooseVisual(overlay_display, screen,
                                                    single_buffered);
    }
    if (!overlay_inline_visual ||
        !(token = glXCreateContext(overlay_display, overlay_inline_visual,
                                   NULL, True)))
    {
        overlay_trace("failed to create a GLX context for the game's context, "
                      "no longer drawing into the game's frame\n");
        overlay_inline_failed = 1;
        return NULL;
    }

    /* Made before the replaced one goes, so that it can't get its address:
     * Steam would take it for the context it knew. */
    if (slot->token) glXDestroyContext(overlay_display, slot->token);
    slot->context = context;
    slot->token = token;
    slot->used = ++overlay_inline_clock;
    overlay_trace("GLX context %p stands for the game's context %p\n",
                  (void *)token, context);
    return token;
}

static void destroy_inline_resources(void)
{
    int i;

    for (i = 0; i < OVERLAY_INLINE_CONTEXTS; ++i)
    {
        if (overlay_display && overlay_inline_contexts[i].token)
            glXDestroyContext(overlay_display, overlay_inline_contexts[i].token);
    }
    memset(overlay_inline_contexts, 0, sizeof(overlay_inline_contexts));
    if (overlay_inline_visual) XFree(overlay_inline_visual);
    overlay_inline_visual = NULL;
    overlay_inline_window_width = 0;
    overlay_inline_window_height = 0;
    overlay_inline_window_shaped = 0;
    overlay_inline_reported = 0;
    overlay_inline_errors_ignored = 0;
    overlay_inline_failed = 0;
    overlay_inline_prime.state = OVERLAY_PRIME_FIRST_SWAP;
    overlay_inline_prime.deadline = 0;
}

/* Steam's hook is given the proxy window as its drawable, on the game's
 * thread. An X11 error from anything it does with that, such as a real GLX
 * swap of it, must not reach the process-wide Xlib error handler: the default
 * one exits the game, and the one gameoverlayrenderer.so puts in its place
 * calls the handler of the program, which a Wayland game does not have.
 * XSetErrorHandler is process-wide, so handle the errors of this private
 * connection only. Xlib asks this handler only about errors it reads while
 * it waits for a reply, which is why the caller syncs where one may be
 * pending. */
static int ignore_inline_x11_error(Display *display, xError *error,
                                   XExtCodes *codes, int *ret_code)
{
    (void)display;
    (void)error;
    (void)codes;
    *ret_code = 0;
    return 1;
}

/* Steam reads the size of the drawable it is given from the X server. Give
 * the proxy the size of the game's buffer, at the origin as its events are
 * in buffer pixels. It takes its events from the bridge and none from the X
 * server, and must not take any from the X11 windows below it. */
static int resize_inline_window(int width, int height)
{
    if (!overlay_inline_window_shaped)
    {
        XserverRegion region = XFixesCreateRegion(overlay_display, NULL, 0);

        if (region)
        {
            XFixesSetWindowShapeRegion(overlay_display, overlay_window,
                                       ShapeInput, 0, 0, region);
            XFixesDestroyRegion(overlay_display, region);
            overlay_inline_window_shaped = 1;
        }
        else
        {
            overlay_trace("failed to create an empty input region for the proxy\n");
            overlay_inline_window_shaped = -1;
        }
    }
    if (overlay_inline_window_shaped < 0)
    {
        overlay_inline_failed = 1;
        return 0;
    }

    XMoveResizeWindow(overlay_display, overlay_window, 0, 0,
                      (unsigned int)width, (unsigned int)height);
    prime_overlay_screen_size((unsigned int)width, (unsigned int)height);
    overlay_inline_window_width = width;
    overlay_inline_window_height = height;
    overlay_trace("the game's OpenGL frame is %dx%d\n", width, height);
    return 1;
}

/* Called on the game's thread with its context current, its back buffer
 * finished and a viewport covering it, before Wine swaps the frame. context
 * identifies the game's context. The drawable is raw_width x raw_height
 * pixels on screen at offset_x,offset_y in the game's toplevel surface, and
 * its buffer is width x height. Returns whether Steam's hook ran. */
int ge_overlay_bridge_present_inline(void *context, int32_t offset_x, int32_t offset_y,
                                     uint32_t raw_width, uint32_t raw_height,
                                     uint32_t width, uint32_t height)
{
    unsigned int swaps = 0, context_queries = 0, make_currents = 0;
    double ratio_x, ratio_y;
    GLXContext token;
    int ready;
    int ret = 0;

    if (!context || !width || !height) return 0;
    if (width > 65535) width = 65535;
    if (height > 65535) height = 65535;

    pthread_mutex_lock(&overlay_mutex);
    ready = overlay_inline_requested;
    pthread_mutex_unlock(&overlay_mutex);
    if (!ready || !init_overlay_bridge(0)) return 0;

    ratio_x = raw_width ? (double)width / raw_width : 1.0;
    ratio_y = raw_height ? (double)height / raw_height : 1.0;

    /* Also keeps the bridge from being destroyed during the call. */
    pthread_mutex_lock(&overlay_inline_mutex);
    pthread_mutex_lock(&overlay_mutex);
    ready = overlay_initialized > 0 && overlay_display && overlay_window;
    if (ready)
    {
        overlay_inline_ratio_x = ratio_x;
        overlay_inline_ratio_y = ratio_y;
        overlay_inline_offset_x = (int)lround(offset_x * ratio_x);
        overlay_inline_offset_y = (int)lround(offset_y * ratio_y);
        overlay_inline_width = (int)width;
        overlay_inline_height = (int)height;
    }
    pthread_mutex_unlock(&overlay_mutex);
    if (!ready || overlay_inline_failed) goto done;

    if (!overlay_inline_errors_ignored)
    {
        XExtCodes *codes = XAddExtension(overlay_display);

        if (!codes)
        {
            overlay_inline_failed = 1;
            goto done;
        }
        XESetError(overlay_display, codes->extension, ignore_inline_x11_error);
        overlay_inline_errors_ignored = 1;
    }

    if (((int)width != overlay_inline_window_width ||
         (int)height != overlay_inline_window_height) &&
        !resize_inline_window((int)width, (int)height))
        goto done;

    if (!(token = overlay_inline_token(context))) goto done;

    ready = overlay_prime_step(&overlay_inline_prime);
    if (overlay_needs_present) overlay_needs_present();
    if (!ready || !glx_standin_begin(overlay_display, overlay_window, token))
        goto done;

    /* gameoverlayrenderer.so's hook: it draws into the current context's back
     * buffer and ends with the real swap, which the stand-in drops. */
    glXSwapBuffers(overlay_display, overlay_window);
    glx_standin_end(&swaps, &context_queries, &make_currents);
    ret = 1;

    if (!swaps)
    {
        /* The proxy window was swapped for real, which the X server answers
         * with an error. Take that here, before anything else reads from
         * the connection, and don't call the hook again. */
        XSync(overlay_display, False);
        overlay_inline_failed = 1;
        overlay_trace("Steam's swap hook did not reach the stand-in, "
                      "no longer drawing into the game's frame\n");
    }
    else if (!overlay_inline_reported)
    {
        /* Likewise for anything Steam's first use of the proxy window as
         * an OpenGL drawable may have been refused. */
        XSync(overlay_display, False);
        overlay_inline_reported = 1;
        overlay_trace("Steam's swap hook ran on the game's context "
                      "(%u context queries, %u context switches)\n",
                      context_queries, make_currents);
    }

done:
    pthread_mutex_unlock(&overlay_inline_mutex);
    return ret;
}

static void sync_overlay_focus(void)
{
    XEvent event = {0};
    Window current_focus;
    Window selection_owner;
    int advertise_focus = 0;
    int focused;
    int revert_to;

    pthread_mutex_lock(&overlay_mutex);
    if (overlay_initialized <= 0 || !overlay_display)
    {
        pthread_mutex_unlock(&overlay_mutex);
        return;
    }

    focused = overlay_requested_focus;
    if (overlay_advertised_focus == focused)
    {
        pthread_mutex_unlock(&overlay_mutex);
        return;
    }

    XLockDisplay(overlay_display);
    overlay_x11_focus_rejected = 0;
    if (focused)
    {
        selection_owner =
            XGetSelectionOwner(overlay_display, overlay_owner_atom);
        if (selection_owner != overlay_window)
        {
            /* The native Wayland process that actually has keyboard focus
             * must own the per-game proxy.  Transfer ownership directly from
             * a launcher or an earlier process instead of waiting for that
             * process to exit and retrying from a foreign helper thread. */
            XSetSelectionOwner(overlay_display, overlay_owner_atom,
                               overlay_window, CurrentTime);
            XSync(overlay_display, False);
        }
        overlay_focus_owner = XGetSelectionOwner(
            overlay_display, overlay_owner_atom) == overlay_window;

        if (overlay_focus_owner)
        {
            XSetInputFocus(overlay_display, overlay_focus_window,
                           RevertToParent, CurrentTime);
            advertise_focus = 1;
        }
    }
    else if (overlay_focus_owner)
    {
        XGetInputFocus(overlay_display, &current_focus, &revert_to);
        if (current_focus == overlay_focus_window || current_focus == overlay_window)
            XSetInputFocus(overlay_display, PointerRoot,
                           RevertToPointerRoot, CurrentTime);

        /* Retain ownership until bridge_destroy(). Releasing it on every
         * FocusOut makes gameoverlayrenderer tear down and reacquire its
         * per-game input path while the game is still alive. */
        advertise_focus = 1;
    }
    else
    {
        overlay_advertised_focus = 0;
    }
    XFlush(overlay_display);
    XUnlockDisplay(overlay_display);

    if (advertise_focus) overlay_advertised_focus = focused;
    pthread_mutex_unlock(&overlay_mutex);

    if (!advertise_focus)
        return;

    overlay_trace("X11 focus proxy is now %s\n",
                  focused ? "focused" : "unfocused");
    /* The drawable no longer receives server focus events. Notify Steam's
     * renderer locally for both Vulkan and GLX, without activating a native
     * XWayland surface over the game. */
    event.type = focused ? FocusIn : FocusOut;
    event.xfocus.mode = NotifyNormal;
    event.xfocus.detail = NotifyNonlinear;
    forward_overlay_x11_event(&event);
    update_overlay_active();
}

static void update_overlay_focus(void)
{
    sync_overlay_focus();
}

int ge_overlay_bridge_needs_controller_focus(void)
{
    Window current_focus;
    int revert_to;
    int needed;

    if (pthread_mutex_trylock(&overlay_mutex)) return -1;
    needed = overlay_initialized > 0 && !overlay_bridge_suspended &&
             overlay_requested_focus && overlay_focus_owner;
    if (needed)
    {
        /* Xwayland can accept XSetInputFocus before the compositor resets it
         * to PointerRoot. Check the current state, not the initial reply. */
        XLockDisplay(overlay_display);
        needed = XGetSelectionOwner(overlay_display, overlay_owner_atom) == overlay_window;
        if (needed)
        {
            XGetInputFocus(overlay_display, &current_focus, &revert_to);
            needed = current_focus != overlay_focus_window;
            if (overlay_x11_focus_rejected != needed)
                overlay_trace("controller focus fallback %s (X11 focus %#lx, proxy %#lx)\n",
                              needed ? "required" : "not required", current_focus,
                              overlay_focus_window);
            overlay_x11_focus_rejected = needed;
        }
        XUnlockDisplay(overlay_display);
    }
    pthread_mutex_unlock(&overlay_mutex);
    return needed;
}

static int dispatch_overlay_event(XEvent *event)
{
    int active;
    int consumed;

    if (!init_overlay_bridge(0)) return 0;
    update_overlay_focus();
    consumed = forward_overlay_x11_event(event);

    if (event->type == MotionNotify || event->type == KeyPress ||
        event->type == KeyRelease || event->type == ButtonPress ||
        event->type == ButtonRelease)
        update_overlay_input_ownership(consumed);

    active = update_overlay_active();
    if (active) apply_overlay_cursor(0);
    return consumed || active;
}

static void update_key_state(uint32_t key, int pressed)
{
    unsigned int mask = 0;

    switch (key)
    {
    case KEY_LEFTSHIFT:
    case KEY_RIGHTSHIFT:
        mask = ShiftMask;
        break;
    case KEY_LEFTCTRL:
    case KEY_RIGHTCTRL:
        mask = ControlMask;
        break;
    case KEY_LEFTALT:
    case KEY_RIGHTALT:
        mask = Mod1Mask;
        break;
    case KEY_LEFTMETA:
    case KEY_RIGHTMETA:
        mask = Mod4Mask;
        break;
    case KEY_CAPSLOCK:
        if (pressed) overlay_state ^= LockMask;
        return;
    case KEY_NUMLOCK:
        if (pressed) overlay_state ^= Mod2Mask;
        return;
    default:
        return;
    }

    if (pressed) overlay_state |= mask;
    else overlay_state &= ~mask;
}

static unsigned int button_to_xbutton(uint32_t button)
{
    switch (button)
    {
    case BTN_LEFT:
        return Button1;
    case BTN_MIDDLE:
        return Button2;
    case BTN_RIGHT:
        return Button3;
    case BTN_SIDE:
    case BTN_BACK:
        return 8;
    case BTN_EXTRA:
    case BTN_FORWARD:
        return 9;
    default:
        return 0;
    }
}


static unsigned int button_to_mask(unsigned int button)
{
    switch (button)
    {
    case Button1:
        return Button1Mask;
    case Button2:
        return Button2Mask;
    case Button3:
        return Button3Mask;
    case Button4:
        return Button4Mask;
    case Button5:
        return Button5Mask;
    default:
        return 0;
    }
}

static int dispatch_button(uint32_t time, unsigned int button, int pressed)
{
    XEvent event = {0};
    int consumed;

    event.type = pressed ? ButtonPress : ButtonRelease;
    event.xbutton.root = overlay_root;
    event.xbutton.subwindow = None;
    event.xbutton.time = time;
    event.xbutton.x = pointer_x;
    event.xbutton.y = pointer_y;
    event.xbutton.x_root = overlay_root_x(pointer_x);
    event.xbutton.y_root = overlay_root_y(pointer_y);
    event.xbutton.state = overlay_state;
    event.xbutton.button = button;
    event.xbutton.same_screen = True;

    consumed = dispatch_overlay_event(&event);
    if (pressed) overlay_state |= button_to_mask(button);
    else overlay_state &= ~button_to_mask(button);
    return consumed;
}

static int dispatch_wheel(uint32_t time, int value, int horizontal)
{
    unsigned int button;
    int count;
    int i;
    int consumed = 0;

    if (!value) return update_overlay_active();

    button = horizontal ? (value > 0 ? 7 : 6) :
                          (value > 0 ? Button4 : Button5);
    count = abs(value) / GE_WHEEL_DELTA;
    if (count > 32) count = 32;
    for (i = 0; i < count && !consumed; ++i)
    {
        consumed = dispatch_button(time, button, 1);
        if (!consumed) consumed = dispatch_button(time, button, 0);
    }

    return consumed || update_overlay_active();
}

void ge_overlay_bridge_focus(int focused)
{
    pthread_mutex_lock(&overlay_mutex);
    if (focused)
        ++overlay_focused_surface_count;
    else if (overlay_focused_surface_count)
        --overlay_focused_surface_count;
    overlay_requested_focus = overlay_focused_surface_count != 0;
    pthread_mutex_unlock(&overlay_mutex);

    if (!init_overlay_bridge(1)) return;
    update_overlay_focus();
}

int ge_overlay_bridge_filter_key(uint32_t time, uint32_t key, int pressed,
                                 uint32_t utf32)
{
    XEvent event = {0};
    int consumed;

    if (!init_overlay_bridge(1)) return 0;
    update_overlay_focus();
    if (key > 247) return update_overlay_active();

    event.type = pressed ? KeyPress : KeyRelease;
    event.xkey.root = overlay_root;
    event.xkey.subwindow = None;
    event.xkey.time = time;
    event.xkey.x = pointer_x;
    event.xkey.y = pointer_y;
    event.xkey.x_root = overlay_root_x(pointer_x);
    event.xkey.y_root = overlay_root_y(pointer_y);
    event.xkey.state = overlay_state;
    event.xkey.keycode = key + 8;
    event.xkey.same_screen = True;

    consumed = dispatch_overlay_event(&event);
    if (pressed && update_overlay_active())
        dispatch_overlay_character(utf32);
    update_key_state(key, pressed);
    return consumed;
}

int ge_overlay_bridge_filter_pointer_button(uint32_t time, uint32_t button,
                                             int pressed)
{
    unsigned int xbutton;

    if (!init_overlay_bridge(1)) return 0;
    update_overlay_focus();
    if (!(xbutton = button_to_xbutton(button))) return update_overlay_active();
    return dispatch_button(time, xbutton, pressed);
}

int ge_overlay_bridge_filter_pointer_frame(
    const struct ge_steam_overlay_pointer_frame *frame)
{
    XEvent event = {0};
    int consumed = 0;
    int scroll = 0;
    int horz_scroll = 0;
    int motion_x = 0;
    int motion_y = 0;
    int frame_x = 0;
    int frame_y = 0;
    double scale_x;
    double scale_y;

    if (!frame || !init_overlay_bridge(0)) return 0;
    update_overlay_focus();

    scale_x = frame->scale_x > 0.0 ? frame->scale_x : 1.0;
    scale_y = frame->scale_y > 0.0 ? frame->scale_y : 1.0;
    /* The GLX overlay window is in X11 coordinates, not raw pixels. */
    pthread_mutex_lock(&overlay_mutex);
    if (overlay_opengl_requested)
    {
        scale_x *= overlay_pointer_ratio_x;
        scale_y *= overlay_pointer_ratio_y;
    }
    /* The overlay in the game's frame is in the pixels of its buffer. */
    else if (overlay_inline_requested)
    {
        scale_x *= overlay_inline_ratio_x;
        scale_y *= overlay_inline_ratio_y;
    }
    pthread_mutex_unlock(&overlay_mutex);

    if (frame->flags & GE_STEAM_OVERLAY_FRAME_ABSOLUTE)
    {
        pthread_mutex_lock(&overlay_mutex);
        pointer_surface_x = frame->x;
        pointer_surface_y = frame->y;
        pointer_scale_x = scale_x;
        pointer_scale_y = scale_y;
        pointer_x = (int)round(pointer_surface_x * pointer_scale_x) - overlay_offset_x();
        pointer_y = (int)round(pointer_surface_y * pointer_scale_y) - overlay_offset_y();
        pthread_mutex_unlock(&overlay_mutex);
    }
    else if (frame->flags & GE_STEAM_OVERLAY_FRAME_RELATIVE)
    {
        pthread_mutex_lock(&overlay_mutex);
        if (pointer_scale_x != scale_x || pointer_scale_y != scale_y)
        {
            pointer_scale_x = scale_x;
            pointer_scale_y = scale_y;
            pointer_x = (int)round(pointer_surface_x * pointer_scale_x) - overlay_offset_x();
            pointer_y = (int)round(pointer_surface_y * pointer_scale_y) - overlay_offset_y();
        }
        pointer_surface_x += frame->dx;
        pointer_surface_y += frame->dy;
        pointer_x += (int)round(frame->dx * pointer_scale_x);
        pointer_y += (int)round(frame->dy * pointer_scale_y);
        /* The position is relative to the overlay: keep a locked pointer in
         * the GLX overlay window rather than in the whole X11 screen, or it
         * drifts past the game and clicks miss the overlay. */
        if (overlay_opengl_requested && overlay_glx_requested_width > 1 &&
            overlay_glx_requested_height > 1)
        {
            pointer_x = fmax(0, fmin(pointer_x, overlay_glx_requested_width - 1));
            pointer_y = fmax(0, fmin(pointer_y, overlay_glx_requested_height - 1));
        }
        else if (overlay_inline_requested && overlay_inline_width > 1 &&
                 overlay_inline_height > 1)
        {
            pointer_x = fmax(0, fmin(pointer_x, overlay_inline_width - 1));
            pointer_y = fmax(0, fmin(pointer_y, overlay_inline_height - 1));
        }
        else
        {
            pointer_x = fmax(0, fmin(pointer_x,
                DisplayWidth(overlay_display, DefaultScreen(overlay_display)) - 1));
            pointer_y = fmax(0, fmin(pointer_y,
                DisplayHeight(overlay_display, DefaultScreen(overlay_display)) - 1));
        }
        pointer_surface_x = (pointer_x + overlay_offset_x()) / pointer_scale_x;
        pointer_surface_y = (pointer_y + overlay_offset_y()) / pointer_scale_y;
        pthread_mutex_unlock(&overlay_mutex);
    }

    if (frame->flags & (GE_STEAM_OVERLAY_FRAME_ABSOLUTE |
                        GE_STEAM_OVERLAY_FRAME_RELATIVE))
    {
        pthread_mutex_lock(&overlay_mutex);
        event.type = MotionNotify;
        event.xmotion.root = overlay_root;
        event.xmotion.subwindow = None;
        event.xmotion.time = frame->time;
        event.xmotion.x = pointer_x;
        event.xmotion.y = pointer_y;
        event.xmotion.x_root = overlay_root_x(pointer_x);
        event.xmotion.y_root = overlay_root_y(pointer_y);
        event.xmotion.state = overlay_state;
        event.xmotion.is_hint = NotifyNormal;
        event.xmotion.same_screen = True;
        motion_x = (int)round(pointer_surface_x);
        motion_y = (int)round(pointer_surface_y);
        /* where the frame with the overlay starts in that surface */
        frame_x = (int)round(overlay_offset_x() / pointer_scale_x);
        frame_y = (int)round(overlay_offset_y() / pointer_scale_y);
        pthread_mutex_unlock(&overlay_mutex);
        consumed = dispatch_overlay_event(&event);
        ge_overlay_wayland_set_cursor_position(motion_x, motion_y, frame_x, frame_y);
        if (overlay_opengl_requested && overlay_active)
        {
            uint32_t shape;

            pthread_mutex_lock(&cursor_mutex);
            shape = overlay_cursor_shape;
            pthread_mutex_unlock(&cursor_mutex);
            update_overlay_cursor_window(1, overlay_root_x(pointer_x), overlay_root_y(pointer_y), shape);
        }
    }

    if (frame->flags & GE_STEAM_OVERLAY_FRAME_DISCRETE_WHEEL)
        scroll = frame->scroll;
    else if (frame->flags & GE_STEAM_OVERLAY_FRAME_AXIS)
        scroll = (int)trunc(frame->axis / GE_WHEEL_DELTA) * GE_WHEEL_DELTA;

    if (frame->flags & GE_STEAM_OVERLAY_FRAME_DISCRETE_WHEEL_HORZ)
        horz_scroll = frame->horz_scroll;
    else if (frame->flags & GE_STEAM_OVERLAY_FRAME_AXIS_HORZ)
        horz_scroll =
            (int)trunc(frame->horz_axis / GE_WHEEL_DELTA) * GE_WHEEL_DELTA;

    if (!consumed) consumed = dispatch_wheel(frame->time, scroll, 0);
    if (!consumed) consumed = dispatch_wheel(frame->time, horz_scroll, 1);
    return consumed || update_overlay_active();
}

void ge_overlay_bridge_surface_created(void)
{
    int first_surface;

    pthread_mutex_lock(&overlay_mutex);
    first_surface = !overlay_surface_count++;
    if (overlay_bridge_suspended)
    {
        overlay_bridge_suspended = 0;
        overlay_trace("re-enabled bridge for a new Wayland toplevel\n");
    }
    pthread_mutex_unlock(&overlay_mutex);

    if (!first_surface) return;

    /* Toplevel creation normally follows gameoverlayrenderer loading. Set up
     * the proxy now instead of dropping the first shortcut while waiting for
     * a passive retry interval to expire. */
    if (init_overlay_bridge(1)) update_overlay_focus();
}

static void destroy_overlay_bridge(void)
{
    Window current_focus;
    int revert_to;

    stop_opengl_presenter();
    destroy_overlay_event();
    /* waits for a frame Steam is drawing into */
    pthread_mutex_lock(&overlay_inline_mutex);
    pthread_mutex_lock(&overlay_mutex);
    overlay_requested_focus = 0;
    overlay_bridge_suspended = 1;
    overlay_advertised_focus = -1;
    overlay_x11_focus_rejected = 0;
    overlay_next_init_retry_ms = 0;
    overlay_wait_logged = 0;
    if (overlay_initialized <= 0)
    {
        overlay_initialized = 0;
        overlay_check_if_event = NULL;
        overlay_set_window_type = NULL;
        overlay_is_enabled = NULL;
        overlay_input_stream_slot = NULL;
        overlay_renderer_base = NULL;
        overlay_input_stream_scanned = 0;
        overlay_screen_width_slot = NULL;
        overlay_screen_height_slot = NULL;
        overlay_screen_size_scanned = 0;
        pthread_mutex_unlock(&overlay_mutex);
        pthread_mutex_unlock(&overlay_inline_mutex);
        return;
    }

    XLockDisplay(overlay_display);
    if (overlay_focus_owner &&
        XGetSelectionOwner(overlay_display, overlay_owner_atom) == overlay_window)
        XSetSelectionOwner(overlay_display, overlay_owner_atom, None, CurrentTime);

    XGetInputFocus(overlay_display, &current_focus, &revert_to);
    if (current_focus == overlay_focus_window || current_focus == overlay_window)
        XSetInputFocus(overlay_display, PointerRoot,
                       RevertToPointerRoot, CurrentTime);

    XSetAfterFunction(overlay_display, previous_after_function);
    ge_overlay_destroy_x11_focus_window(overlay_display, overlay_focus_window);
    overlay_focus_window = None;
    XDestroyWindow(overlay_display, overlay_window);
    XSync(overlay_display, False);
    XUnlockDisplay(overlay_display);
    destroy_opengl_presenter_resources();
    destroy_inline_resources();
    XCloseDisplay(overlay_display);

    overlay_display = NULL;
    overlay_window = None;
    overlay_root = None;
    overlay_owner_atom = None;
    previous_after_function = NULL;
    overlay_serial = 0;
    overlay_state = 0;
    overlay_initialized = 0;
    overlay_active = 0;
    overlay_input_active = 0;
    overlay_focus_owner = 0;
    overlay_check_if_event = NULL;
    overlay_set_window_type = NULL;
    overlay_is_enabled = NULL;
    overlay_input_stream_slot = NULL;
    overlay_renderer_base = NULL;
    overlay_input_stream_scanned = 0;
    overlay_screen_width_slot = NULL;
    overlay_screen_height_slot = NULL;
    overlay_screen_size_scanned = 0;
    pointer_x = 0;
    pointer_y = 0;
    pointer_surface_x = 0.0;
    pointer_surface_y = 0.0;
    pointer_scale_x = 1.0;
    pointer_scale_y = 1.0;

    pthread_mutex_lock(&cursor_mutex);
    memset(overlay_cursor_map, 0, sizeof(overlay_cursor_map));
    overlay_cursor_shape = GE_STEAM_OVERLAY_CURSOR_DEFAULT;
    overlay_cursor_dirty = 0;
    pthread_mutex_unlock(&cursor_mutex);
    pthread_mutex_unlock(&overlay_mutex);
    pthread_mutex_unlock(&overlay_inline_mutex);

    ge_overlay_wayland_set_overlay_active(0);
    suppress_wine_game_cursor(0);
    reapply_wine_game_cursor();
    ge_overlay_wayland_set_cursor_shape(GE_STEAM_OVERLAY_CURSOR_DEFAULT);
    overlay_trace("destroyed X11 overlay bridge window\n");
}

void ge_overlay_bridge_surface_destroyed(void)
{
    int last_surface = 0;

    pthread_mutex_lock(&overlay_mutex);
    if (overlay_surface_count && !--overlay_surface_count)
    {
        overlay_focused_surface_count = 0;
        last_surface = 1;
    }
    pthread_mutex_unlock(&overlay_mutex);

    if (last_surface) destroy_overlay_bridge();
}
