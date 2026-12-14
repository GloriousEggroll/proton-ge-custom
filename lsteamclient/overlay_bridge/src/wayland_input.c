#include <linux/input-event-codes.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <wayland-client.h>
#include <wayland-cursor.h>
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon.h>

#include "fractional-scale-v1-client-protocol.h"
#include "relative-pointer-unstable-v1-client-protocol.h"
#include "steam_overlay_bridge.h"

#define GE_WHEEL_DELTA 120

struct ge_overlay_wayland_surface
{
    struct wl_display *display;
    struct wl_surface *target_surface;
    struct wl_surface *keyboard_surface;
    struct wl_surface *pointer_surface;
    struct wl_event_queue *queue;
    struct wl_registry *registry;
    struct wl_compositor *compositor;
    struct wl_subcompositor *subcompositor;
    struct wl_shm *shm;
    struct wl_seat *seat;
    struct wl_keyboard *keyboard;
    struct wl_pointer *pointer;
    struct zwp_relative_pointer_manager_v1 *relative_pointer_manager;
    struct zwp_relative_pointer_v1 *relative_pointer;
    struct wp_fractional_scale_manager_v1 *fractional_scale_manager;
    struct wp_fractional_scale_v1 *overlay_fractional_scale;
    struct wl_cursor_theme *cursor_theme;
    struct wl_surface *overlay_cursor_surface;
    struct wl_subsurface *overlay_cursor_subsurface;
    /* Parent of the cursor surface, owned by the bridge: committing it
     * applies the cursor position without waiting for the game surface. */
    struct wl_surface *overlay_cursor_root_surface;
    struct wl_subsurface *overlay_cursor_root_subsurface;
    struct wl_buffer *overlay_cursor_root_buffer;
    /* The surface the cursor was put above, see ensure_overlay_cursor(). */
    struct wl_surface *overlay_cursor_parent;
    struct xkb_context *xkb_context;
    struct xkb_keymap *xkb_keymap;
    struct xkb_state *xkb_state;
    struct xkb_compose_table *xkb_compose_table;
    struct xkb_compose_state *xkb_compose_state;
    uint32_t seat_name;
    uint32_t subcompositor_name;
    uint32_t relative_pointer_manager_name;
    uint32_t fractional_scale_manager_name;
    uint32_t pointer_serial;
    int relative_motion_seen;
    int relative_pending;
    int last_motion_valid;
    wl_fixed_t last_motion_x;
    wl_fixed_t last_motion_y;
    int bridge_registered;
    int keyboard_focus;
    int pointer_focus;
    int bridge_focus;
    int pointer_x;
    int pointer_y;
    int cursor_hotspot_x;
    int cursor_hotspot_y;
    int overlay_cursor_active;
    double pointer_scale;
    unsigned int refs;
    uint8_t keys[256];
    struct ge_steam_overlay_pointer_frame frame;
    struct ge_steam_overlay_pointer_frame relative_frame;
};

static pthread_mutex_t input_surface_mutex = PTHREAD_MUTEX_INITIALIZER;
/* The GLX overlay draws the cursor in an X11 window above it. */
static int x11_cursor_in_use;
/* The surface that shows the frames Steam draws its overlay into, where Wine
 * tells (OpenGL), and where it starts in the surface that has the pointer.
 * Under focused_pointer_mutex. */
static struct wl_surface *external_frame_surface;
static int external_frame_x;
static int external_frame_y;
static struct ge_overlay_wayland_surface *process_input_surface;
static pthread_mutex_t external_surface_mutex = PTHREAD_MUTEX_INITIALIZER;
static struct ge_overlay_wayland_surface *external_input_surface;
static pthread_mutex_t focused_pointer_mutex = PTHREAD_MUTEX_INITIALIZER;
static struct ge_overlay_wayland_surface *focused_pointer;
static uint32_t requested_cursor_shape = GE_STEAM_OVERLAY_CURSOR_DEFAULT;
static int requested_overlay_active;

static int overlay_debug_enabled(void)
{
    const char *env = getenv("GE_WAYLAND_STEAM_OVERLAY_DEBUG");
    const char *winedebug;

    if (env) return atoi(env) != 0;
    winedebug = getenv("WINEDEBUG");
    return winedebug && strstr(winedebug, "+waylanddrv");
}

static void overlay_trace(const char *message)
{
    if (overlay_debug_enabled())
        fprintf(stderr, "steam-overlay-wayland: %s\n", message);
}

static void update_bridge_focus(struct ge_overlay_wayland_surface *surface)
{
    /* Pointer hover can remain on an inactive game during alt-tab or the
     * compositor overview. Only fall back to it for seats without a keyboard. */
    int focused = surface->keyboard ? surface->keyboard_focus : surface->pointer_focus;

    if (focused == surface->bridge_focus) return;
    surface->bridge_focus = focused;
    ge_overlay_bridge_focus(focused);
}

static const char *cursor_name(uint32_t shape)
{
    switch (shape)
    {
    case GE_STEAM_OVERLAY_CURSOR_POINTER: return "hand2";
    case GE_STEAM_OVERLAY_CURSOR_TEXT: return "text";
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

static struct wl_cursor_image *get_cursor_image(
    struct ge_overlay_wayland_surface *surface, uint32_t shape)
{
    struct wl_cursor *cursor;
    const char *size_env;
    const char *theme;
    unsigned long size = 24;

    if (!surface || !surface->compositor || !surface->shm) return NULL;

    if (!surface->cursor_theme)
    {
        if ((size_env = getenv("XCURSOR_SIZE")))
        {
            char *end;
            unsigned long parsed = strtoul(size_env, &end, 10);
            if (end != size_env && !*end && parsed >= 8 && parsed <= 256)
                size = parsed;
        }
        theme = getenv("XCURSOR_THEME");
        surface->cursor_theme = wl_cursor_theme_load(
            theme && *theme ? theme : NULL, (int)size, surface->shm);
        if (!surface->cursor_theme) return NULL;
    }

    cursor = wl_cursor_theme_get_cursor(surface->cursor_theme,
                                        cursor_name(shape));
    if (!cursor)
        cursor = wl_cursor_theme_get_cursor(surface->cursor_theme, "left_ptr");
    if (!cursor || !cursor->image_count) return NULL;

    return cursor->images[0];
}

static void destroy_overlay_cursor(struct ge_overlay_wayland_surface *surface)
{
    if (surface->overlay_fractional_scale)
    {
        wp_fractional_scale_v1_destroy(surface->overlay_fractional_scale);
        surface->overlay_fractional_scale = NULL;
    }
    if (surface->overlay_cursor_subsurface)
    {
        wl_subsurface_destroy(surface->overlay_cursor_subsurface);
        surface->overlay_cursor_subsurface = NULL;
    }
    if (surface->overlay_cursor_surface)
    {
        wl_surface_destroy(surface->overlay_cursor_surface);
        surface->overlay_cursor_surface = NULL;
    }
    if (surface->overlay_cursor_root_subsurface)
    {
        wl_subsurface_destroy(surface->overlay_cursor_root_subsurface);
        surface->overlay_cursor_root_subsurface = NULL;
    }
    if (surface->overlay_cursor_root_surface)
    {
        wl_surface_destroy(surface->overlay_cursor_root_surface);
        surface->overlay_cursor_root_surface = NULL;
    }
    if (surface->overlay_cursor_root_buffer)
    {
        wl_buffer_destroy(surface->overlay_cursor_root_buffer);
        surface->overlay_cursor_root_buffer = NULL;
    }
    surface->overlay_cursor_parent = NULL;
}

/* A 1x1 transparent buffer, to map the cursor's parent surface. */
static struct wl_buffer *create_transparent_buffer(struct ge_overlay_wayland_surface *surface)
{
    struct wl_shm_pool *pool;
    struct wl_buffer *buffer;
    int fd;

    if (!surface->shm) return NULL;
    if ((fd = memfd_create("ge-overlay-cursor-root", MFD_CLOEXEC)) < 0) return NULL;
    if (ftruncate(fd, 4) < 0)
    {
        close(fd);
        return NULL;
    }
    pool = wl_shm_create_pool(surface->shm, fd, 4);
    close(fd);
    if (!pool) return NULL;
    buffer = wl_shm_pool_create_buffer(pool, 0, 1, 1, 4, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool);
    if (buffer) wl_proxy_set_queue((struct wl_proxy *)buffer, surface->queue);
    return buffer;
}

/* The cursor position is double-buffered state of its parent. Committing the
 * game's surface is not ours to do, and wlroots compositors (labwc, sway)
 * only apply it with that commit, which a game that rarely presents doesn't
 * send: the overlay cursor stayed where it was created. */
static void commit_overlay_cursor_position(struct ge_overlay_wayland_surface *surface)
{
    /* Smithay compositors (niri, COSMIC) latch it with the subsurface's own
     * commit, committing the unchanged cursor surface works for both. */
    wl_surface_commit(surface->overlay_cursor_surface);
    if (surface->overlay_cursor_root_surface)
        wl_surface_commit(surface->overlay_cursor_root_surface);
}

static void fractional_scale_preferred(
    void *data, struct wp_fractional_scale_v1 *fractional_scale,
    uint32_t scale)
{
    struct ge_overlay_wayland_surface *surface = data;
    struct ge_steam_overlay_pointer_frame frame = {0};

    (void)fractional_scale;
    if (!scale) return;
    surface->pointer_scale = scale / 120.0;
    if (overlay_debug_enabled())
        fprintf(stderr, "steam-overlay-wayland: pointer scale is %.3f\n",
                surface->pointer_scale);

    if (surface->pointer_focus)
    {
        frame.x = surface->pointer_x;
        frame.y = surface->pointer_y;
        frame.scale_x = surface->pointer_scale;
        frame.scale_y = surface->pointer_scale;
        frame.flags = GE_STEAM_OVERLAY_FRAME_ABSOLUTE;
        ge_overlay_bridge_filter_pointer_frame(&frame);
    }
}

static const struct wp_fractional_scale_v1_listener fractional_scale_listener =
{
    .preferred_scale = fractional_scale_preferred,
};

/* The pointer position is relative to the surface that has the pointer. */
static void set_overlay_cursor_position(struct ge_overlay_wayland_surface *surface)
{
    int x = surface->pointer_x - surface->cursor_hotspot_x;
    int y = surface->pointer_y - surface->cursor_hotspot_y;

    if (!surface->target_surface && external_frame_surface &&
        surface->overlay_cursor_parent == external_frame_surface)
    {
        x -= external_frame_x;
        y -= external_frame_y;
    }
    wl_subsurface_set_position(surface->overlay_cursor_subsurface, x, y);
}

static int ensure_overlay_cursor(struct ge_overlay_wayland_surface *surface)
{
    struct wl_region *empty_region;
    struct wl_surface *parent;

    if (surface->overlay_cursor_surface &&
        surface->overlay_cursor_subsurface)
        return 1;
    if (!surface->overlay_cursor_active || !surface->pointer_focus ||
        !surface->pointer_surface || !surface->pointer ||
        !surface->pointer_serial || !surface->compositor ||
        !surface->subcompositor)
        return 0;

    /* The cursor has to be a child of the surface that shows the game's
     * frames: that one is above the surface with the pointer (Wine's toplevel
     * surface), and a new sub-surface is only added when its parent is
     * committed, which Wine doesn't do with every frame of the game. Without
     * such a surface the cursor is added to the toplevel surface as before,
     * where an OpenGL or Vulkan picture hides it. */
    parent = surface->target_surface ? surface->target_surface :
             external_frame_surface ? external_frame_surface :
                                      surface->pointer_surface;

    surface->overlay_cursor_surface =
        wl_compositor_create_surface(surface->compositor);
    if (!surface->overlay_cursor_surface) return 0;
    wl_proxy_set_queue((struct wl_proxy *)surface->overlay_cursor_surface,
                       surface->queue);

    if (surface->fractional_scale_manager)
    {
        surface->overlay_fractional_scale =
            wp_fractional_scale_manager_v1_get_fractional_scale(
                surface->fractional_scale_manager,
                surface->overlay_cursor_surface);
        if (surface->overlay_fractional_scale)
        {
            wl_proxy_set_queue(
                (struct wl_proxy *)surface->overlay_fractional_scale,
                surface->queue);
            wp_fractional_scale_v1_add_listener(
                surface->overlay_fractional_scale,
                &fractional_scale_listener, surface);
        }
    }

    surface->overlay_cursor_root_surface =
        wl_compositor_create_surface(surface->compositor);
    surface->overlay_cursor_root_buffer = create_transparent_buffer(surface);
    if (!surface->overlay_cursor_root_surface || !surface->overlay_cursor_root_buffer)
    {
        destroy_overlay_cursor(surface);
        return 0;
    }
    wl_proxy_set_queue((struct wl_proxy *)surface->overlay_cursor_root_surface,
                       surface->queue);
    surface->overlay_cursor_root_subsurface = wl_subcompositor_get_subsurface(
        surface->subcompositor, surface->overlay_cursor_root_surface, parent);
    if (!surface->overlay_cursor_root_subsurface)
    {
        destroy_overlay_cursor(surface);
        return 0;
    }
    surface->overlay_cursor_parent = parent;
    wl_proxy_set_queue((struct wl_proxy *)surface->overlay_cursor_root_subsurface,
                       surface->queue);
    wl_subsurface_set_desync(surface->overlay_cursor_root_subsurface);
    wl_subsurface_place_above(surface->overlay_cursor_root_subsurface, parent);
    if ((empty_region = wl_compositor_create_region(surface->compositor)))
    {
        wl_surface_set_input_region(surface->overlay_cursor_root_surface,
                                    empty_region);
        wl_region_destroy(empty_region);
    }
    wl_surface_attach(surface->overlay_cursor_root_surface,
                      surface->overlay_cursor_root_buffer, 0, 0);
    wl_surface_damage(surface->overlay_cursor_root_surface, 0, 0, 1, 1);

    surface->overlay_cursor_subsurface = wl_subcompositor_get_subsurface(
        surface->subcompositor, surface->overlay_cursor_surface,
        surface->overlay_cursor_root_surface);
    if (!surface->overlay_cursor_subsurface)
    {
        destroy_overlay_cursor(surface);
        return 0;
    }
    wl_proxy_set_queue((struct wl_proxy *)surface->overlay_cursor_subsurface,
                       surface->queue);
    wl_subsurface_set_desync(surface->overlay_cursor_subsurface);
    wl_surface_commit(surface->overlay_cursor_root_surface);

    /* The visual cursor must never become a pointer-focus target itself. */
    if ((empty_region = wl_compositor_create_region(surface->compositor)))
    {
        wl_surface_set_input_region(surface->overlay_cursor_surface,
                                    empty_region);
        wl_region_destroy(empty_region);
    }

    /* Wine's constrained hardware cursor cannot follow Steam's synthetic
     * X11 coordinates, so hide it while the layer renders the movable cursor. */
    wl_pointer_set_cursor(surface->pointer, surface->pointer_serial,
                          NULL, 0, 0);
    overlay_trace("created movable overlay cursor surface");
    return 1;
}

static void apply_overlay_cursor_shape(
    struct ge_overlay_wayland_surface *surface, uint32_t shape)
{
    struct wl_cursor_image *image;

    if (!ensure_overlay_cursor(surface)) return;
    if (x11_cursor_in_use)
    {
        /* keep the surface, it hides Wine's cursor, but show nothing */
        wl_surface_attach(surface->overlay_cursor_surface, NULL, 0, 0);
        commit_overlay_cursor_position(surface);
        wl_display_flush(surface->display);
        return;
    }
    if (!(image = get_cursor_image(surface, shape))) return;

    surface->cursor_hotspot_x = (int)image->hotspot_x;
    surface->cursor_hotspot_y = (int)image->hotspot_y;
    set_overlay_cursor_position(surface);
    wl_surface_attach(surface->overlay_cursor_surface,
                      wl_cursor_image_get_buffer(image), 0, 0);
    wl_surface_damage(surface->overlay_cursor_surface, 0, 0,
                      (int32_t)image->width, (int32_t)image->height);
    commit_overlay_cursor_position(surface);
    wl_display_flush(surface->display);
}

void ge_overlay_wayland_set_x11_cursor(int in_use)
{
    pthread_mutex_lock(&focused_pointer_mutex);
    x11_cursor_in_use = !!in_use;
    pthread_mutex_unlock(&focused_pointer_mutex);
}

void ge_overlay_wayland_set_cursor_shape(uint32_t shape)
{
    if (shape > GE_STEAM_OVERLAY_CURSOR_HELP)
        shape = GE_STEAM_OVERLAY_CURSOR_DEFAULT;

    pthread_mutex_lock(&focused_pointer_mutex);
    requested_cursor_shape = shape;
    if (focused_pointer && focused_pointer->overlay_cursor_active)
        apply_overlay_cursor_shape(focused_pointer, shape);
    pthread_mutex_unlock(&focused_pointer_mutex);
}

void ge_overlay_wayland_set_cursor_position(int32_t x, int32_t y,
                                            int32_t frame_x, int32_t frame_y)
{
    pthread_mutex_lock(&focused_pointer_mutex);
    external_frame_x = frame_x;
    external_frame_y = frame_y;
    if (focused_pointer)
    {
        focused_pointer->pointer_x = x;
        focused_pointer->pointer_y = y;
        if (focused_pointer->overlay_cursor_subsurface)
        {
            set_overlay_cursor_position(focused_pointer);
            commit_overlay_cursor_position(focused_pointer);
            wl_display_flush(focused_pointer->display);
        }
    }
    pthread_mutex_unlock(&focused_pointer_mutex);
}

void ge_overlay_wayland_set_overlay_active(int active)
{
    pthread_mutex_lock(&focused_pointer_mutex);
    requested_overlay_active = !!active;
    if (focused_pointer)
    {
        focused_pointer->overlay_cursor_active = requested_overlay_active;
        if (active)
            apply_overlay_cursor_shape(focused_pointer,
                                       requested_cursor_shape);
        else
        {
            destroy_overlay_cursor(focused_pointer);
            wl_display_flush(focused_pointer->display);
        }
    }
    pthread_mutex_unlock(&focused_pointer_mutex);
}

static void release_pressed_keys(struct ge_overlay_wayland_surface *surface);

static void destroy_keyboard_state(struct ge_overlay_wayland_surface *surface)
{
    if (surface->xkb_compose_state)
        xkb_compose_state_unref(surface->xkb_compose_state);
    if (surface->xkb_compose_table)
        xkb_compose_table_unref(surface->xkb_compose_table);
    if (surface->xkb_state) xkb_state_unref(surface->xkb_state);
    if (surface->xkb_keymap) xkb_keymap_unref(surface->xkb_keymap);
    if (surface->xkb_context) xkb_context_unref(surface->xkb_context);

    surface->xkb_compose_state = NULL;
    surface->xkb_compose_table = NULL;
    surface->xkb_state = NULL;
    surface->xkb_keymap = NULL;
    surface->xkb_context = NULL;
}

static const char *keyboard_locale(void)
{
    const char *locale;

    if ((locale = getenv("LC_ALL")) && *locale) return locale;
    if ((locale = getenv("LC_CTYPE")) && *locale) return locale;
    if ((locale = getenv("LANG")) && *locale) return locale;
    return "C";
}

static void keyboard_keymap(void *data, struct wl_keyboard *keyboard,
                            uint32_t format, int32_t fd, uint32_t size)
{
    struct ge_overlay_wayland_surface *surface = data;
    struct xkb_compose_table *compose_table = NULL;
    struct xkb_compose_state *compose_state = NULL;
    struct xkb_context *context = NULL;
    struct xkb_keymap *keymap = NULL;
    struct xkb_state *state = NULL;
    char *map;

    (void)keyboard;

    if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 || !size) goto done;
    if ((map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0)) == MAP_FAILED)
        goto done;

    if (!(context = xkb_context_new(XKB_CONTEXT_NO_FLAGS))) goto unmap;
    if (!(keymap = xkb_keymap_new_from_string(
              context, map, XKB_KEYMAP_FORMAT_TEXT_V1,
              XKB_KEYMAP_COMPILE_NO_FLAGS)))
        goto unmap;
    if (!(state = xkb_state_new(keymap))) goto unmap;

    compose_table = xkb_compose_table_new_from_locale(
        context, keyboard_locale(), XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (compose_table)
        compose_state = xkb_compose_state_new(
            compose_table, XKB_COMPOSE_STATE_NO_FLAGS);

    destroy_keyboard_state(surface);
    surface->xkb_context = context;
    surface->xkb_keymap = keymap;
    surface->xkb_state = state;
    surface->xkb_compose_table = compose_table;
    surface->xkb_compose_state = compose_state;
    context = NULL;
    keymap = NULL;
    state = NULL;
    compose_table = NULL;
    compose_state = NULL;
    overlay_trace("loaded Wayland keyboard map for overlay text input");

unmap:
    if (compose_state) xkb_compose_state_unref(compose_state);
    if (compose_table) xkb_compose_table_unref(compose_table);
    if (state) xkb_state_unref(state);
    if (keymap) xkb_keymap_unref(keymap);
    if (context) xkb_context_unref(context);
    munmap(map, size);
done:
    close(fd);
}

static uint32_t keyboard_get_utf32(struct ge_overlay_wayland_surface *surface,
                                   uint32_t key)
{
    enum xkb_compose_status status;
    xkb_keysym_t keysym;
    uint32_t utf32;

    if (!surface->xkb_state) return 0;

    keysym = xkb_state_key_get_one_sym(surface->xkb_state, key + 8);
    if (!surface->xkb_compose_state || keysym == XKB_KEY_NoSymbol)
        return xkb_state_key_get_utf32(surface->xkb_state, key + 8);

    xkb_compose_state_feed(surface->xkb_compose_state, keysym);
    status = xkb_compose_state_get_status(surface->xkb_compose_state);
    if (status == XKB_COMPOSE_COMPOSED)
    {
        utf32 = xkb_keysym_to_utf32(
            xkb_compose_state_get_one_sym(surface->xkb_compose_state));
        xkb_compose_state_reset(surface->xkb_compose_state);
        return utf32;
    }
    if (status == XKB_COMPOSE_CANCELLED)
    {
        xkb_compose_state_reset(surface->xkb_compose_state);
        return 0;
    }
    if (status == XKB_COMPOSE_COMPOSING) return 0;

    return xkb_state_key_get_utf32(surface->xkb_state, key + 8);
}

static void keyboard_enter(void *data, struct wl_keyboard *keyboard,
                           uint32_t serial, struct wl_surface *wl_surface,
                           struct wl_array *keys)
{
    struct ge_overlay_wayland_surface *surface = data;
    uint32_t *key;

    (void)keyboard;
    (void)serial;
    if (!wl_surface) return;

    /* Wine gives Vulkan a client subsurface, while keyboard focus is sent to
     * its parent toplevel.  Both belong to the same Wayland connection, so
     * use the compositor's focused surface rather than comparing proxy
     * pointers with VkWaylandSurfaceCreateInfoKHR::surface. */
    if (surface->keyboard_focus &&
        surface->keyboard_surface != wl_surface)
        release_pressed_keys(surface);

    surface->keyboard_surface = wl_surface;
    surface->keyboard_focus = 1;
    wl_array_for_each(key, keys)
    {
        if (*key >= sizeof(surface->keys) || surface->keys[*key]) continue;
        surface->keys[*key] = 1;
        ge_overlay_bridge_filter_key(0, *key, 1, 0);
    }
    update_bridge_focus(surface);
    overlay_trace("Wayland toplevel gained keyboard focus");
}

static void release_pressed_keys(struct ge_overlay_wayland_surface *surface)
{
    unsigned int key;

    for (key = 0; key < sizeof(surface->keys); ++key)
    {
        if (!surface->keys[key]) continue;
        surface->keys[key] = 0;
        ge_overlay_bridge_filter_key(0, key, 0, 0);
    }
}

static void keyboard_leave(void *data, struct wl_keyboard *keyboard,
                           uint32_t serial, struct wl_surface *wl_surface)
{
    struct ge_overlay_wayland_surface *surface = data;

    (void)keyboard;
    (void)serial;
    if (!surface->keyboard_focus ||
        wl_surface != surface->keyboard_surface)
        return;

    release_pressed_keys(surface);
    surface->keyboard_surface = NULL;
    surface->keyboard_focus = 0;
    update_bridge_focus(surface);
    overlay_trace("Wayland toplevel lost keyboard focus");
}

static void keyboard_key(void *data, struct wl_keyboard *keyboard,
                         uint32_t serial, uint32_t time, uint32_t key,
                         uint32_t state)
{
    struct ge_overlay_wayland_surface *surface = data;
    int pressed = state == WL_KEYBOARD_KEY_STATE_PRESSED;
    uint32_t utf32 = 0;

    (void)keyboard;
    (void)serial;
    if (!surface->keyboard_focus) return;
    if (key < sizeof(surface->keys)) surface->keys[key] = pressed;
    if (pressed) utf32 = keyboard_get_utf32(surface, key);
    ge_overlay_bridge_filter_key(time, key, pressed, utf32);
}

static void keyboard_modifiers(void *data, struct wl_keyboard *keyboard,
                               uint32_t serial, uint32_t depressed,
                               uint32_t latched, uint32_t locked,
                               uint32_t group)
{
    struct ge_overlay_wayland_surface *surface = data;

    (void)keyboard;
    (void)serial;
    if (surface->xkb_state)
        xkb_state_update_mask(surface->xkb_state, depressed, latched, locked,
                              0, 0, group);
}

static void keyboard_repeat_info(void *data, struct wl_keyboard *keyboard,
                                 int32_t rate, int32_t delay)
{
    (void)data;
    (void)keyboard;
    (void)rate;
    (void)delay;
}

static const struct wl_keyboard_listener keyboard_listener =
{
    .keymap = keyboard_keymap,
    .enter = keyboard_enter,
    .leave = keyboard_leave,
    .key = keyboard_key,
    .modifiers = keyboard_modifiers,
    .repeat_info = keyboard_repeat_info,
};

static void pointer_enter(void *data, struct wl_pointer *pointer,
                          uint32_t serial, struct wl_surface *wl_surface,
                          wl_fixed_t x, wl_fixed_t y)
{
    struct ge_overlay_wayland_surface *surface = data;

    (void)pointer;
    if (!wl_surface) return;

    surface->pointer_surface = wl_surface;
    surface->pointer_focus = 1;
    surface->pointer_serial = serial;
    surface->pointer_x = wl_fixed_to_int(x);
    surface->pointer_y = wl_fixed_to_int(y);
    surface->relative_motion_seen = 0;
    surface->last_motion_x = x;
    surface->last_motion_y = y;
    surface->last_motion_valid = 1;
    surface->relative_pending = 0;
    memset(&surface->relative_frame, 0, sizeof(surface->relative_frame));
    surface->frame.time = 0;
    surface->frame.x = surface->pointer_x;
    surface->frame.y = surface->pointer_y;
    surface->frame.scale_x = surface->pointer_scale;
    surface->frame.scale_y = surface->pointer_scale;
    surface->frame.flags |= GE_STEAM_OVERLAY_FRAME_ABSOLUTE;

    pthread_mutex_lock(&focused_pointer_mutex);
    focused_pointer = surface;
    surface->overlay_cursor_active = requested_overlay_active;
    if (surface->overlay_cursor_active)
        apply_overlay_cursor_shape(surface, requested_cursor_shape);
    pthread_mutex_unlock(&focused_pointer_mutex);
    update_bridge_focus(surface);
    overlay_trace("Wayland toplevel gained pointer focus");
}

static void pointer_leave(void *data, struct wl_pointer *pointer,
                          uint32_t serial, struct wl_surface *wl_surface)
{
    struct ge_overlay_wayland_surface *surface = data;

    (void)pointer;
    (void)serial;
    if (!surface->pointer_focus ||
        wl_surface != surface->pointer_surface)
        return;

    pthread_mutex_lock(&focused_pointer_mutex);
    if (focused_pointer == surface) focused_pointer = NULL;
    destroy_overlay_cursor(surface);
    pthread_mutex_unlock(&focused_pointer_mutex);
    surface->pointer_surface = NULL;
    surface->pointer_focus = 0;
    surface->pointer_serial = 0;
    surface->relative_motion_seen = 0;
    surface->last_motion_valid = 0;
    surface->relative_pending = 0;
    memset(&surface->relative_frame, 0, sizeof(surface->relative_frame));
    memset(&surface->frame, 0, sizeof(surface->frame));
    update_bridge_focus(surface);
    overlay_trace("Wayland toplevel lost pointer focus");
}

static void pointer_motion(void *data, struct wl_pointer *pointer,
                           uint32_t time, wl_fixed_t x, wl_fixed_t y)
{
    struct ge_overlay_wayland_surface *surface = data;

    (void)pointer;
    if (!surface->pointer_focus) return;
    /* Compositors such as niri send wl_pointer.motion and relative motion
     * together for every move while the pointer is unconstrained. Absolute
     * coordinates are exact there, so prefer them whenever they change. Only
     * stationary motion events, as sent while Wine has locked the pointer,
     * defer to the relative deltas buffered for this frame. */
    if (surface->last_motion_valid &&
        x == surface->last_motion_x && y == surface->last_motion_y)
        return;
    surface->last_motion_x = x;
    surface->last_motion_y = y;
    surface->last_motion_valid = 1;
    surface->pointer_x = wl_fixed_to_int(x);
    surface->pointer_y = wl_fixed_to_int(y);
    surface->frame.time = time;
    surface->frame.x = surface->pointer_x;
    surface->frame.y = surface->pointer_y;
    surface->frame.scale_x = surface->pointer_scale;
    surface->frame.scale_y = surface->pointer_scale;
    surface->frame.flags |= GE_STEAM_OVERLAY_FRAME_ABSOLUTE;
}

static void pointer_button(void *data, struct wl_pointer *pointer,
                           uint32_t serial, uint32_t time, uint32_t button,
                           uint32_t state)
{
    struct ge_overlay_wayland_surface *surface = data;

    (void)pointer;
    (void)serial;
    if (!surface->pointer_focus) return;
    ge_overlay_bridge_filter_pointer_button(
        time, button, state == WL_POINTER_BUTTON_STATE_PRESSED);
}

static void pointer_axis(void *data, struct wl_pointer *pointer,
                         uint32_t time, uint32_t axis, wl_fixed_t value)
{
    struct ge_overlay_wayland_surface *surface = data;
    double scroll = wl_fixed_to_double(value) / 15.0;

    (void)pointer;
    if (!surface->pointer_focus) return;
    surface->frame.time = time;
    if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL)
    {
        surface->frame.axis += -scroll * GE_WHEEL_DELTA;
        surface->frame.flags |= GE_STEAM_OVERLAY_FRAME_AXIS;
    }
    else if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL)
    {
        surface->frame.horz_axis += scroll * GE_WHEEL_DELTA;
        surface->frame.flags |= GE_STEAM_OVERLAY_FRAME_AXIS_HORZ;
    }
}

static void pointer_frame(void *data, struct wl_pointer *pointer)
{
    struct ge_overlay_wayland_surface *surface = data;

    (void)pointer;
    if (!surface->pointer_focus) return;
    if (surface->relative_pending)
    {
        /* Relative deltas only drive the cursor when this frame carried no
         * real absolute movement, i.e. while the game pointer is locked. */
        if (!(surface->frame.flags & GE_STEAM_OVERLAY_FRAME_ABSOLUTE))
            ge_overlay_bridge_filter_pointer_frame(&surface->relative_frame);
        surface->relative_pending = 0;
        memset(&surface->relative_frame, 0, sizeof(surface->relative_frame));
    }
    ge_overlay_bridge_filter_pointer_frame(&surface->frame);
    memset(&surface->frame, 0, sizeof(surface->frame));
}

static void pointer_axis_source(void *data, struct wl_pointer *pointer,
                                uint32_t source)
{
    (void)data;
    (void)pointer;
    (void)source;
}

static void pointer_axis_stop(void *data, struct wl_pointer *pointer,
                              uint32_t time, uint32_t axis)
{
    (void)data;
    (void)pointer;
    (void)time;
    (void)axis;
}

static void pointer_axis_discrete(void *data, struct wl_pointer *pointer,
                                  uint32_t axis, int32_t discrete)
{
    struct ge_overlay_wayland_surface *surface = data;

    (void)pointer;
    if (!surface->pointer_focus || !discrete) return;
    if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL)
    {
        surface->frame.scroll += -GE_WHEEL_DELTA * discrete;
        surface->frame.flags |= GE_STEAM_OVERLAY_FRAME_DISCRETE_WHEEL;
    }
    else if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL)
    {
        surface->frame.horz_scroll += GE_WHEEL_DELTA * discrete;
        surface->frame.flags |= GE_STEAM_OVERLAY_FRAME_DISCRETE_WHEEL_HORZ;
    }
}

static const struct wl_pointer_listener pointer_listener =
{
    .enter = pointer_enter,
    .leave = pointer_leave,
    .motion = pointer_motion,
    .button = pointer_button,
    .axis = pointer_axis,
    .frame = pointer_frame,
    .axis_source = pointer_axis_source,
    .axis_stop = pointer_axis_stop,
    .axis_discrete = pointer_axis_discrete,
};

static void relative_pointer_motion(
    void *data, struct zwp_relative_pointer_v1 *relative_pointer,
    uint32_t utime_hi, uint32_t utime_lo, wl_fixed_t dx, wl_fixed_t dy,
    wl_fixed_t dx_unaccel, wl_fixed_t dy_unaccel)
{
    struct ge_overlay_wayland_surface *surface = data;
    uint64_t usec = ((uint64_t)utime_hi << 32) | utime_lo;

    (void)relative_pointer;
    (void)dx_unaccel;
    (void)dy_unaccel;

    if (!surface->pointer_focus) return;

    /* Relative-pointer events continue while Wine has constrained the game
     * pointer. Buffer them until wl_pointer.frame: pointer_frame() only uses
     * them when the same frame carried no real absolute movement, so an
     * unconstrained pointer keeps its exact surface position. */
    if (!surface->relative_motion_seen)
    {
        surface->relative_motion_seen = 1;
        overlay_trace("relative-pointer motion is active");
    }

    /* Don't depend on wl_pointer.frame after relative-only motion: if earlier
     * deltas are still buffered with no absolute motion since, apply them now
     * so a compositor that skips the frame can't freeze the overlay cursor. */
    if (surface->relative_pending && !(surface->frame.flags & GE_STEAM_OVERLAY_FRAME_ABSOLUTE))
    {
        ge_overlay_bridge_filter_pointer_frame(&surface->relative_frame);
        memset(&surface->relative_frame, 0, sizeof(surface->relative_frame));
    }

    surface->relative_frame.time = (uint32_t)(usec / 1000);
    surface->relative_frame.dx += wl_fixed_to_double(dx);
    surface->relative_frame.dy += wl_fixed_to_double(dy);
    surface->relative_frame.scale_x = surface->pointer_scale;
    surface->relative_frame.scale_y = surface->pointer_scale;
    surface->relative_frame.flags = GE_STEAM_OVERLAY_FRAME_RELATIVE;
    surface->relative_pending = 1;
}

static const struct zwp_relative_pointer_v1_listener relative_pointer_listener =
{
    .relative_motion = relative_pointer_motion,
};

static void create_relative_pointer(struct ge_overlay_wayland_surface *surface)
{
    if (surface->relative_pointer || !surface->relative_pointer_manager ||
        !surface->pointer)
        return;

    surface->relative_pointer =
        zwp_relative_pointer_manager_v1_get_relative_pointer(
            surface->relative_pointer_manager, surface->pointer);
    if (!surface->relative_pointer) return;

    wl_proxy_set_queue((struct wl_proxy *)surface->relative_pointer,
                       surface->queue);
    zwp_relative_pointer_v1_add_listener(surface->relative_pointer,
                                         &relative_pointer_listener, surface);
    overlay_trace("attached relative-pointer listener");
}

static void destroy_relative_pointer(struct ge_overlay_wayland_surface *surface)
{
    if (!surface->relative_pointer) return;
    zwp_relative_pointer_v1_destroy(surface->relative_pointer);
    surface->relative_pointer = NULL;
    surface->relative_motion_seen = 0;
}

static void destroy_seat_devices(struct ge_overlay_wayland_surface *surface)
{
    surface->keyboard_focus = 0;
    surface->pointer_focus = 0;
    if (surface->bridge_focus)
    {
        surface->bridge_focus = 0;
        ge_overlay_bridge_focus(0);
    }
    pthread_mutex_lock(&focused_pointer_mutex);
    if (focused_pointer == surface) focused_pointer = NULL;
    destroy_overlay_cursor(surface);
    pthread_mutex_unlock(&focused_pointer_mutex);

    surface->keyboard_surface = NULL;
    surface->pointer_surface = NULL;
    release_pressed_keys(surface);

    destroy_relative_pointer(surface);
    if (surface->pointer)
    {
        wl_pointer_release(surface->pointer);
        surface->pointer = NULL;
    }
    if (surface->keyboard)
    {
        wl_keyboard_release(surface->keyboard);
        surface->keyboard = NULL;
    }
    if (surface->seat)
    {
        wl_seat_release(surface->seat);
        surface->seat = NULL;
    }
    destroy_keyboard_state(surface);
    surface->seat_name = 0;
}

static void seat_capabilities(void *data, struct wl_seat *seat, uint32_t caps)
{
    struct ge_overlay_wayland_surface *surface = data;

    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !surface->keyboard)
    {
        surface->keyboard = wl_seat_get_keyboard(seat);
        wl_proxy_set_queue((struct wl_proxy *)surface->keyboard, surface->queue);
        wl_keyboard_add_listener(surface->keyboard, &keyboard_listener, surface);
    }
    else if (!(caps & WL_SEAT_CAPABILITY_KEYBOARD) && surface->keyboard)
    {
        release_pressed_keys(surface);
        surface->keyboard_focus = 0;
        wl_keyboard_release(surface->keyboard);
        surface->keyboard = NULL;
        destroy_keyboard_state(surface);
    }

    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !surface->pointer)
    {
        surface->pointer = wl_seat_get_pointer(seat);
        wl_proxy_set_queue((struct wl_proxy *)surface->pointer, surface->queue);
        wl_pointer_add_listener(surface->pointer, &pointer_listener, surface);
        create_relative_pointer(surface);
    }
    else if (!(caps & WL_SEAT_CAPABILITY_POINTER) && surface->pointer)
    {
        pthread_mutex_lock(&focused_pointer_mutex);
        if (focused_pointer == surface) focused_pointer = NULL;
        destroy_overlay_cursor(surface);
        pthread_mutex_unlock(&focused_pointer_mutex);
        surface->pointer_focus = 0;
        destroy_relative_pointer(surface);
        wl_pointer_release(surface->pointer);
        surface->pointer = NULL;
    }
    update_bridge_focus(surface);
}

static void seat_name(void *data, struct wl_seat *seat, const char *name)
{
    (void)data;
    (void)seat;
    (void)name;
}

static const struct wl_seat_listener seat_listener =
{
    .capabilities = seat_capabilities,
    .name = seat_name,
};

static void registry_global(void *data, struct wl_registry *registry,
                            uint32_t name, const char *interface,
                            uint32_t version)
{
    struct ge_overlay_wayland_surface *surface = data;

    if (!strcmp(interface, wl_compositor_interface.name) && !surface->compositor)
    {
        surface->compositor = wl_registry_bind(
            registry, name, &wl_compositor_interface, version < 4 ? version : 4);
        wl_proxy_set_queue((struct wl_proxy *)surface->compositor, surface->queue);
    }
    else if (!strcmp(interface, wl_subcompositor_interface.name) &&
             !surface->subcompositor)
    {
        surface->subcompositor_name = name;
        surface->subcompositor = wl_registry_bind(
            registry, name, &wl_subcompositor_interface, 1);
        wl_proxy_set_queue((struct wl_proxy *)surface->subcompositor,
                           surface->queue);
    }
    else if (!strcmp(interface, wl_shm_interface.name) && !surface->shm)
    {
        surface->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
        wl_proxy_set_queue((struct wl_proxy *)surface->shm, surface->queue);
    }
    else if (!strcmp(interface, wl_seat_interface.name) && !surface->seat &&
             version >= 5)
    {
        surface->seat_name = name;
        surface->seat = wl_registry_bind(registry, name, &wl_seat_interface, 5);
        wl_proxy_set_queue((struct wl_proxy *)surface->seat, surface->queue);
        wl_seat_add_listener(surface->seat, &seat_listener, surface);
    }
    else if (!strcmp(interface, zwp_relative_pointer_manager_v1_interface.name) &&
             !surface->relative_pointer_manager)
    {
        surface->relative_pointer_manager_name = name;
        surface->relative_pointer_manager = wl_registry_bind(
            registry, name, &zwp_relative_pointer_manager_v1_interface, 1);
        wl_proxy_set_queue((struct wl_proxy *)surface->relative_pointer_manager,
                           surface->queue);
        create_relative_pointer(surface);
    }
    else if (!strcmp(interface, wp_fractional_scale_manager_v1_interface.name) &&
             !surface->fractional_scale_manager)
    {
        surface->fractional_scale_manager_name = name;
        surface->fractional_scale_manager = wl_registry_bind(
            registry, name, &wp_fractional_scale_manager_v1_interface, 1);
        wl_proxy_set_queue((struct wl_proxy *)surface->fractional_scale_manager,
                           surface->queue);
    }
}

static void registry_global_remove(void *data, struct wl_registry *registry,
                                   uint32_t name)
{
    struct ge_overlay_wayland_surface *surface = data;

    (void)registry;
    if (surface->seat_name == name) destroy_seat_devices(surface);
    if (surface->subcompositor_name == name)
    {
        destroy_overlay_cursor(surface);
        wl_subcompositor_destroy(surface->subcompositor);
        surface->subcompositor = NULL;
        surface->subcompositor_name = 0;
    }
    if (surface->relative_pointer_manager_name == name)
    {
        destroy_relative_pointer(surface);
        zwp_relative_pointer_manager_v1_destroy(
            surface->relative_pointer_manager);
        surface->relative_pointer_manager = NULL;
        surface->relative_pointer_manager_name = 0;
    }
    if (surface->fractional_scale_manager_name == name)
    {
        destroy_overlay_cursor(surface);
        wp_fractional_scale_manager_v1_destroy(
            surface->fractional_scale_manager);
        surface->fractional_scale_manager = NULL;
        surface->fractional_scale_manager_name = 0;
        surface->pointer_scale = 1.0;
    }
}

static const struct wl_registry_listener registry_listener =
{
    .global = registry_global,
    .global_remove = registry_global_remove,
};

struct ge_overlay_wayland_surface *ge_overlay_wayland_surface_create(
    struct wl_display *display, struct wl_surface *target_surface)
{
    struct ge_overlay_wayland_surface *surface;
    struct wl_display *display_wrapper;

    if (!display) return NULL;

    pthread_mutex_lock(&input_surface_mutex);
    if (process_input_surface)
    {
        if (process_input_surface->display != display)
        {
            pthread_mutex_unlock(&input_surface_mutex);
            return NULL;
        }
        ++process_input_surface->refs;
        surface = process_input_surface;
        pthread_mutex_unlock(&input_surface_mutex);
        return surface;
    }

    if (!(surface = calloc(1, sizeof(*surface))))
    {
        pthread_mutex_unlock(&input_surface_mutex);
        return NULL;
    }

    surface->display = display;
    surface->target_surface = target_surface;
    surface->pointer_scale = 1.0;
    surface->refs = 1;
    if (!(surface->queue = wl_display_create_queue(display))) goto fail;

    if (!(display_wrapper = (struct wl_display *)wl_proxy_create_wrapper(display)))
        goto fail;
    wl_proxy_set_queue((struct wl_proxy *)display_wrapper, surface->queue);
    surface->registry = wl_display_get_registry(display_wrapper);
    wl_proxy_wrapper_destroy(display_wrapper);
    if (!surface->registry) goto fail;

    wl_registry_add_listener(surface->registry, &registry_listener, surface);
    if (wl_display_roundtrip_queue(display, surface->queue) < 0 ||
        wl_display_roundtrip_queue(display, surface->queue) < 0)
        goto fail;

    ge_overlay_bridge_surface_created();
    surface->bridge_registered = 1;
    process_input_surface = surface;
    pthread_mutex_unlock(&input_surface_mutex);
    overlay_trace("attached input listeners to process Wayland connection");
    return surface;

fail:
    destroy_seat_devices(surface);
    if (surface->relative_pointer_manager)
        zwp_relative_pointer_manager_v1_destroy(
            surface->relative_pointer_manager);
    destroy_overlay_cursor(surface);
    if (surface->fractional_scale_manager)
        wp_fractional_scale_manager_v1_destroy(
            surface->fractional_scale_manager);
    if (surface->cursor_theme) wl_cursor_theme_destroy(surface->cursor_theme);
    if (surface->shm) wl_shm_destroy(surface->shm);
    if (surface->compositor) wl_compositor_destroy(surface->compositor);
    if (surface->subcompositor)
        wl_subcompositor_destroy(surface->subcompositor);
    if (surface->registry) wl_registry_destroy(surface->registry);
    if (surface->queue) wl_event_queue_destroy(surface->queue);
    free(surface);
    pthread_mutex_unlock(&input_surface_mutex);
    return NULL;
}

void ge_overlay_wayland_surface_dispatch(struct ge_overlay_wayland_surface *surface)
{
    if (!surface || !surface->display || !surface->queue) return;
    if (wl_display_dispatch_queue_pending(surface->display, surface->queue) < 0)
        overlay_trace("failed to dispatch private Wayland input queue");
    ge_overlay_bridge_pump();
    ge_overlay_bridge_apply_deferred();
}

void ge_overlay_wayland_surface_destroy(struct ge_overlay_wayland_surface *surface)
{
    if (!surface) return;

    pthread_mutex_lock(&input_surface_mutex);
    if (surface != process_input_surface || !surface->refs)
    {
        pthread_mutex_unlock(&input_surface_mutex);
        return;
    }
    if (--surface->refs)
    {
        pthread_mutex_unlock(&input_surface_mutex);
        return;
    }
    process_input_surface = NULL;
    pthread_mutex_unlock(&input_surface_mutex);

    destroy_seat_devices(surface);
    if (surface->relative_pointer_manager)
        zwp_relative_pointer_manager_v1_destroy(
            surface->relative_pointer_manager);
    destroy_overlay_cursor(surface);
    if (surface->fractional_scale_manager)
        wp_fractional_scale_manager_v1_destroy(
            surface->fractional_scale_manager);
    if (surface->cursor_theme) wl_cursor_theme_destroy(surface->cursor_theme);
    if (surface->shm) wl_shm_destroy(surface->shm);
    if (surface->compositor) wl_compositor_destroy(surface->compositor);
    if (surface->subcompositor)
        wl_subcompositor_destroy(surface->subcompositor);
    if (surface->registry) wl_registry_destroy(surface->registry);
    if (surface->queue) wl_event_queue_destroy(surface->queue);
    if (surface->bridge_registered) ge_overlay_bridge_surface_destroyed();
    free(surface);
}

/* Wine's event thread reads the connection and queues the bridge's events,
 * but they were only dispatched when the game presented: a game that redraws
 * its menu rarely made the overlay cursor and input lag. Dispatch them on a
 * timer as well. */
static void *external_dispatch_thread(void *arg)
{
    struct timespec interval = {0, 4 * 1000 * 1000};

    (void)arg;
    ge_overlay_bridge_foreign_thread = 1;
    for (;;)
    {
        pthread_mutex_lock(&external_surface_mutex);
        if (external_input_surface)
        {
            ge_overlay_wayland_surface_dispatch(external_input_surface);
            ge_overlay_bridge_tick_opengl();
        }
        pthread_mutex_unlock(&external_surface_mutex);
        nanosleep(&interval, NULL);
    }
    return NULL;
}

void ge_overlay_external_wayland_attach(struct wl_display *display,
                                        int32_t x, int32_t y,
                                        uint32_t width, uint32_t height)
{
    pthread_mutex_lock(&external_surface_mutex);
    if (!external_input_surface && display)
    {
        /* Steam draws into the game's own frame where it can; the overlay
         * window is for where it can't. */
        if (!ge_overlay_bridge_enable_inline_opengl())
            ge_overlay_bridge_enable_opengl_presenter(x, y, width, height);
        external_input_surface =
            ge_overlay_wayland_surface_create(display, NULL);
        if (external_input_surface)
        {
            pthread_t thread;

            overlay_trace("attached external Wayland input bridge");
            if (!pthread_create(&thread, NULL, external_dispatch_thread, NULL))
                pthread_detach(thread);
        }
    }
    pthread_mutex_unlock(&external_surface_mutex);
}

int ge_overlay_external_wayland_inline_opengl(void)
{
    return ge_overlay_bridge_inline_opengl_supported();
}

void ge_overlay_external_wayland_opengl_surface(struct wl_surface *wl_surface)
{
    int changed;

    if (!wl_surface) return;

    pthread_mutex_lock(&focused_pointer_mutex);
    changed = wl_surface != external_frame_surface;
    pthread_mutex_unlock(&focused_pointer_mutex);
    /* The overlay window, where that is used, has a cursor window above it. */
    if (!changed || !ge_overlay_bridge_inline_opengl_requested()) return;

    pthread_mutex_lock(&focused_pointer_mutex);
    external_frame_surface = wl_surface;
    if (focused_pointer && !focused_pointer->target_surface)
    {
        if (focused_pointer->overlay_cursor_surface &&
            focused_pointer->overlay_cursor_parent != wl_surface)
            destroy_overlay_cursor(focused_pointer);
        if (focused_pointer->overlay_cursor_active)
            apply_overlay_cursor_shape(focused_pointer, requested_cursor_shape);
        wl_display_flush(focused_pointer->display);
    }
    pthread_mutex_unlock(&focused_pointer_mutex);
    overlay_trace("the overlay cursor goes above the surface of the game's OpenGL frame");
}

void ge_overlay_external_wayland_opengl_surface_destroyed(struct wl_surface *wl_surface)
{
    if (!wl_surface) return;

    pthread_mutex_lock(&focused_pointer_mutex);
    if (external_frame_surface == wl_surface) external_frame_surface = NULL;
    if (focused_pointer && !focused_pointer->target_surface &&
        focused_pointer->overlay_cursor_parent == wl_surface)
    {
        destroy_overlay_cursor(focused_pointer);
        wl_display_flush(focused_pointer->display);
    }
    pthread_mutex_unlock(&focused_pointer_mutex);
}

int ge_overlay_external_wayland_present(void *context, int32_t x, int32_t y,
                                        uint32_t raw_width, uint32_t raw_height,
                                        uint32_t width, uint32_t height)
{
    return ge_overlay_bridge_present_inline(context, x, y, raw_width, raw_height,
                                            width, height);
}

void ge_overlay_external_wayland_dispatch(int32_t x, int32_t y,
                                          uint32_t width, uint32_t height)
{
    pthread_mutex_lock(&external_surface_mutex);
    if (external_input_surface)
    {
        ge_overlay_wayland_surface_dispatch(external_input_surface);
        ge_overlay_bridge_present_opengl(x, y, width, height);
    }
    pthread_mutex_unlock(&external_surface_mutex);
}
