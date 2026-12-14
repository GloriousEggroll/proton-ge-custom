/*
 * GLX stand-in for Steam's OpenGL overlay on Wine's Wayland driver.
 *
 * Steam's gameoverlayrenderer.so draws the overlay of OpenGL games, and takes
 * screenshots of them, in its glXSwapBuffers hook only. A game on Wine's
 * Wayland driver presents through EGL, so that hook never runs for it. The
 * overlay bridge calls the hook itself, on the game's thread with the game's
 * EGL context current, right before Wine swaps the frame. Steam then draws
 * into the game's own back buffer, as it does on X11.
 *
 * Two things in that call have no GLX answer, and this library gives them:
 *
 *  - glXGetCurrentContext() returns NULL, as no GLX context is current. The
 *    bridge hands in a GLX context that stands for the game's EGL context.
 *  - Steam ends its hook with the real glXSwapBuffers(), on the drawable the
 *    bridge passed in. That is the bridge's X11 input window, not a GLX
 *    drawable; the swap is dropped here, Wine swaps the frame through EGL.
 *
 * Steam looks its real functions up after itself in the search order, so the
 * library has to be preloaded after gameoverlayrenderer.so. It answers only
 * between ge_steam_overlay_glx_standin_begin() and _end() on the calling
 * thread. Everything else, on every other thread and in every other program
 * that inherits the preload, goes to the next library unchanged.
 */

#include <dlfcn.h>
#include <stddef.h>

#include <X11/Xlib.h>
#include <GL/glx.h>

#define STANDIN_API __attribute__((visibility("default")))

typedef void *(*dlsym_fn)(void *, const char *);
typedef void (*swap_buffers_fn)(Display *, GLXDrawable);
typedef GLXContext (*get_current_context_fn)(void);
typedef Bool (*make_current_fn)(Display *, GLXDrawable, GLXContext);

static __thread int standin_active;
static __thread Display *standin_display;
static __thread GLXDrawable standin_drawable;
static __thread GLXContext standin_context;
static __thread unsigned int standin_swaps;
static __thread unsigned int standin_context_queries;
static __thread unsigned int standin_make_currents;

STANDIN_API int ge_steam_overlay_glx_standin_begin(Display *display,
                                                   GLXDrawable drawable,
                                                   GLXContext context);
STANDIN_API void ge_steam_overlay_glx_standin_end(unsigned int *swaps,
                                                  unsigned int *context_queries,
                                                  unsigned int *make_currents);
STANDIN_API void glXSwapBuffers(Display *display, GLXDrawable drawable);
STANDIN_API GLXContext glXGetCurrentContext(void);
STANDIN_API Bool glXMakeCurrent(Display *display, GLXDrawable drawable,
                                GLXContext context);

/* gameoverlayrenderer.so exports its own dlsym(), which looks RTLD_NEXT up
 * from Steam's place in the search order and so finds this library again.
 * Take the C library's by its symbol version instead. */
static void *next_symbol(const char *name, void *self)
{
    static dlsym_fn libc_dlsym;
    static void *libgl_handle;
    dlsym_fn lookup = __atomic_load_n(&libc_dlsym, __ATOMIC_ACQUIRE);
    void *symbol, *libgl;

    if (!lookup)
    {
        lookup = (dlsym_fn)dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.34");
#if defined(__x86_64__)
        if (!lookup) lookup = (dlsym_fn)dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.2.5");
#elif defined(__i386__)
        if (!lookup) lookup = (dlsym_fn)dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.0");
#elif defined(__aarch64__)
        if (!lookup) lookup = (dlsym_fn)dlvsym(RTLD_NEXT, "dlsym", "GLIBC_2.17");
#endif
        if (!lookup) return NULL;
        __atomic_store_n(&libc_dlsym, lookup, __ATOMIC_RELEASE);
    }

    symbol = lookup(RTLD_NEXT, name);
    if (symbol && symbol != self) return symbol;

    /* A program that loaded libGL for one of its libraries only: it is not
     * in the search order then. The caller of a GLX function has it loaded. */
    if (!(libgl = __atomic_load_n(&libgl_handle, __ATOMIC_ACQUIRE)))
    {
        if (!(libgl = dlopen("libGL.so.1", RTLD_LAZY | RTLD_NOLOAD))) return NULL;
        __atomic_store_n(&libgl_handle, libgl, __ATOMIC_RELEASE);
    }
    symbol = lookup(libgl, name);
    return symbol == self ? NULL : symbol;
}

/* Returns 1: the bridge uses it to tell the stand-in is there and answers. */
int ge_steam_overlay_glx_standin_begin(Display *display, GLXDrawable drawable,
                                       GLXContext context)
{
    if (!display || !drawable || !context) return 0;

    standin_display = display;
    standin_drawable = drawable;
    standin_context = context;
    standin_swaps = 0;
    standin_context_queries = 0;
    standin_make_currents = 0;
    standin_active = 1;
    return 1;
}

void ge_steam_overlay_glx_standin_end(unsigned int *swaps,
                                      unsigned int *context_queries,
                                      unsigned int *make_currents)
{
    standin_active = 0;
    if (swaps) *swaps = standin_swaps;
    if (context_queries) *context_queries = standin_context_queries;
    if (make_currents) *make_currents = standin_make_currents;
}

void glXSwapBuffers(Display *display, GLXDrawable drawable)
{
    static swap_buffers_fn next;
    swap_buffers_fn real;

    if (standin_active && display == standin_display &&
        drawable == standin_drawable)
    {
        ++standin_swaps;
        return;
    }

    if (!(real = __atomic_load_n(&next, __ATOMIC_ACQUIRE)))
    {
        if (!(real = (swap_buffers_fn)next_symbol("glXSwapBuffers",
                                                  (void *)glXSwapBuffers)))
            return;
        __atomic_store_n(&next, real, __ATOMIC_RELEASE);
    }
    real(display, drawable);
}

GLXContext glXGetCurrentContext(void)
{
    static get_current_context_fn next;
    get_current_context_fn real;

    if (standin_active)
    {
        ++standin_context_queries;
        return standin_context;
    }

    if (!(real = __atomic_load_n(&next, __ATOMIC_ACQUIRE)))
    {
        if (!(real = (get_current_context_fn)next_symbol(
                  "glXGetCurrentContext", (void *)glXGetCurrentContext)))
            return NULL;
        __atomic_store_n(&next, real, __ATOMIC_RELEASE);
    }
    return real();
}

/* The game's context is an EGL one and stays current during the call: there
 * is nothing to bind, and a GLX context can't be made current on a thread
 * with a current EGL context anyway (libglvnd raises BadAccess). */
Bool glXMakeCurrent(Display *display, GLXDrawable drawable, GLXContext context)
{
    static make_current_fn next;
    make_current_fn real;

    if (standin_active)
    {
        ++standin_make_currents;
        return True;
    }

    if (!(real = __atomic_load_n(&next, __ATOMIC_ACQUIRE)))
    {
        if (!(real = (make_current_fn)next_symbol("glXMakeCurrent",
                                                  (void *)glXMakeCurrent)))
            return False;
        __atomic_store_n(&next, real, __ATOMIC_RELEASE);
    }
    return real(display, drawable, context);
}
