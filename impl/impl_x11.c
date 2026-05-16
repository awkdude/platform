#include "../platform.h"
#include <GL/glx.h>
#include <X11/X.h>
#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/extensions/XShm.h>
/*#include <X11/extensions/Xdbe.h>*/
#include <X11/extensions/Xrandr.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <time.h>
#include <unistd.h>

// FIXME: Find way to get event when screen resolution/dpi changes
// TODO: Refactor init_window
// TODO: Remove Xdbe as I see no performance gain

typedef Window XWindow;
static bool use_xshm = true;
static Atom wm_delete_window;
static void* framebuffer_pixels;
static int render_width, render_height;
static size_t framebuffer_allocsize;
static Window_Graphics_Type window_graphics_mode;

typedef struct {
    Display* display;
    XWindow window;
    XImage* ximage;
    Pixmap pixmap;

    GC gc;
    Visual* visual;
    int depth;
    XShmSegmentInfo shminfo;
    Cursor cursor;
    GLXContext context;
    Colormap colormap;
    /*XdbeBackBuffer back_buffer;*/
    bool use_glx;
} XWindow_Data;

/* clang-format off */
static GLint glx_attr[] = {
    GLX_X_RENDERABLE,   True,
    GLX_DRAWABLE_TYPE,  GLX_WINDOW_BIT,
    GLX_RENDER_TYPE,    GLX_RGBA_BIT,
    GLX_X_VISUAL_TYPE,  GLX_TRUE_COLOR,
    GLX_RED_SIZE,       8,
    GLX_GREEN_SIZE,     8,
    GLX_BLUE_SIZE,      8,
    GLX_DEPTH_SIZE,     24,
    GLX_STENCIL_SIZE,   8,
    GLX_DOUBLEBUFFER,    True,
    None,
};

static int context_attribs[] = {
    GLX_CONTEXT_MAJOR_VERSION_ARB, 3,
    GLX_CONTEXT_MINOR_VERSION_ARB, 3,
    GLX_CONTEXT_FLAGS_ARB, GLX_CONTEXT_FORWARD_COMPATIBLE_BIT_ARB,
    None,
};
/* clang-format on */

static bool is_extension_supported(Display*, int, const char* ext);
static bool find_best_fb_config(Display*, int, GLXFBConfig* out_fb_config);
typedef GLXContext (*glXCreateContextAttribsARBProc)(Display*, GLXFBConfig, GLXContext,
                                                     Bool, const int*);

static i32 window_width, window_height;

XWindow_Data xdata;

#define XEVENT_MASK                                                                      \
    (SubstructureNotifyMask | KeyPressMask | KeyReleaseMask | ButtonPressMask |          \
     ButtonReleaseMask | PointerMotionMask | FocusChangeMask | EnterWindowMask |         \
     LeaveWindowMask | StructureNotifyMask | SubstructureRedirectMask |                  \
     VisibilityChangeMask)

static u32
translate_xkey(XKeyEvent* xkey) {
    u32 keysym = (u32)XLookupKeysym(xkey, 0);
    if ((keysym >> 8) == 0xff) {
        keysym &= 0xff;
    }
    return keysym;
}

// TODO: Compact this!
bool
x11_init(char* title, i32 width, i32 height, Window_Graphics_Type wg) {
    int key_auto_repeat_supported, major, minor, xscreen;
    Bool can_share_pixmaps;
    XWindow root_window;
    XWindowAttributes window_attr;

    xdata.display = XOpenDisplay(NULL);
    if (xdata.display == NULL) return false;
    window_graphics_mode = wg;
    XkbSetDetectableAutoRepeat(xdata.display, true, &key_auto_repeat_supported);
    wm_delete_window = XInternAtom(xdata.display, "WM_DELETE_WINDOW", False);
    XShmQueryVersion(xdata.display, &major, &minor, &can_share_pixmaps);
    LOG_DEBUG("XSHM:\n\tMajor: %d\n\tMinor: %d\n\tCan share pixmaps: %d", major, minor,
          can_share_pixmaps);
    use_xshm = use_xshm && XShmQueryExtension(xdata.display) && can_share_pixmaps;
    LOG_DEBUG("Using XSHM: %d", use_xshm);
    XRRQueryExtension(xdata.display, &major, &minor);
    LOG_DEBUG("XRandr:\n\tMajor: %d\n\tMinor: %d", major, minor);
    // TODO: Map root window
    xscreen = XDefaultScreen(xdata.display);
    xdata.gc = XDefaultGC(xdata.display, xscreen);
    XSetGraphicsExposures(xdata.display, xdata.gc, false);
    root_window = XDefaultRootWindow(xdata.display);
    XGetWindowAttributes(xdata.display, root_window, &window_attr);

    if (wg == WINDOW_GRAPHICS_SOFTWARE) {
        xdata.depth = XDefaultDepth(xdata.display, xscreen);
        /*XVisualInfo xvinfo;*/
        /*if (XMatchVisualInfo(xdata.display, xscreen, 24, TrueColor, &xvinfo) == 0) {*/
        /*    LOG_FATAL("Could not find a X Visual!");*/
        /*    return NULL;*/
        /*}*/
        xdata.visual = XDefaultVisual(xdata.display, xscreen); // xvinfo.visual;
        Vec2 window_res;
        XSetWindowAttributes window_attr = {0};
        XWindowAttributes attr = {0};

        window_attr.event_mask = (unsigned long)XEVENT_MASK;
        window_attr.backing_store = NotUseful;
        xdata.window =
            XCreateWindow(xdata.display, XRootWindow(xdata.display, xscreen), 0, 0,
                          (u32)width, (u32)height, 0, xdata.depth, InputOutput,
                          xdata.visual, CWEventMask | CWBackingStore, &window_attr);
        if (xdata.window == 0) return NULL;
        if (title == NULL) title = "";
        XChangeProperty(xdata.display, xdata.window, XA_WM_NAME, XA_STRING, 8,
                        PropModeReplace, (unsigned char*)title, (int)strlen(title));
        /*XRRSelectInput(xdata.display, xdata.window,*/
        /*               RRScreenChangeNotifyMask | RROutputChangeNotifyMask |*/
        /*                   RROutputPropertyNotifyMask);*/
        XGetWindowAttributes(xdata.display, xdata.window, &attr);
        // xdata.gc = XDefaultGC(xdata.display, xscreen); // XCreateGC(xdata.display,
        // xdata.window, 0, NULL);
        if (use_xshm) {
            framebuffer_allocsize = (size_t)(width * height * 2 * 4);
            xdata.ximage = XShmCreateImage(
                xdata.display, xdata.visual, (unsigned int)xdata.depth, ZPixmap, NULL,
                &xdata.shminfo, (u32)attr.width, (u32)attr.height * 2);
            assert(xdata.ximage != NULL);
            xdata.shminfo.shmid =
                shmget(IPC_PRIVATE,
                       (size_t)(xdata.ximage->bytes_per_line * xdata.ximage->height),
                       IPC_CREAT | 0777);
            xdata.ximage->height = attr.height;
            assert(xdata.shminfo.shmid >= 0);
            framebuffer_pixels = xdata.shminfo.shmaddr = xdata.ximage->data =
                shmat(xdata.shminfo.shmid, 0, 0);
            assert(xdata.ximage->data != NULL);
            assert(xdata.shminfo.shmaddr != (char*)-1);
            xdata.shminfo.readOnly = False;
            XShmAttach(xdata.display, &xdata.shminfo);
            XSync(xdata.display, False);
            shmctl(xdata.shminfo.shmid, IPC_RMID, 0);
        } else {
            framebuffer_allocsize = (size_t)(width * height * 2 * 4);
            framebuffer_pixels = malloc(framebuffer_allocsize);
            /*xdata.back_buffer =*/
            /*    XdbeAllocateBackBufferName(xdata.display, xdata.window, 0);*/
            /*LOG_DEBUG("Xdbe backbuffer: %d\n", xdata.back_buffer);*/
            xdata.pixmap = XCreatePixmap(xdata.display, xdata.window, (u32)attr.width,
                                         (u32)attr.height, (unsigned int)xdata.depth);
            xdata.ximage = XCreateImage(
                xdata.display, xdata.visual, (unsigned int)xdata.depth, ZPixmap, 0,
                (char*)framebuffer_pixels, (u32)width, (u32)height, 32, (int)width * 4);
        }
        xdata.cursor = None;
        xdata.use_glx = false;
        window_width = attr.width;
        window_height = attr.height;
        XFlush(xdata.display);
    } else if (wg == WINDOW_GRAPHICS_OPENGL) {
        Screen* xscreen = XDefaultScreenOfDisplay(xdata.display);
        int xscreen_id = XDefaultScreen(xdata.display);

        glXCreateContextAttribsARBProc glx_create_context_attribs_ARB =
            (glXCreateContextAttribsARBProc)glXGetProcAddressARB(
                (const GLubyte*)"glXCreateContextAttribsARB");
        GLXFBConfig fb_config;
        if (!find_best_fb_config(xdata.display, xscreen_id, &fb_config)) {
            LOG_ERROR("Failed to retrieve framebuffer!\n");
            return NULL;
        }
        XVisualInfo* visual = glXGetVisualFromFBConfig(xdata.display, fb_config);
        if (visual == NULL) {
            LOG_ERROR("Could not create correct visual window\n");
            return NULL;
        } else if (xscreen_id != visual->screen) {
            LOG_ERROR("Screen ID does not match Visual's screen!\n");
            return NULL;
        }

        XSetWindowAttributes window_attr;
        window_attr.border_pixel = BlackPixel(xdata.display, xscreen_id);
        window_attr.background_pixel = WhitePixel(xdata.display, xscreen_id);
        window_attr.override_redirect = True;
        window_attr.colormap =
            XCreateColormap(xdata.display, XRootWindow(xdata.display, xscreen_id),
                            visual->visual, AllocNone);
        window_attr.event_mask = (unsigned long)XEVENT_MASK;
        xdata.window = XCreateWindow(xdata.display, XRootWindowOfScreen(xscreen), 0, 0,
                                     (unsigned int)width, (unsigned int)height, 1,
                                     visual->depth, InputOutput, visual->visual,
                                     CWColormap | CWEventMask, &window_attr);
        XStoreName(xdata.display, xdata.window, (char*)title);
        XWindowAttributes attr;
        XGetWindowAttributes(xdata.display, xdata.window, &attr);

        GLXContext context;
        if (is_extension_supported(xdata.display, xscreen_id, "GLX_ARB_create_context")) {
            context =
                glXCreateNewContext(xdata.display, fb_config, GLX_RGBA_TYPE, 0, True);
        } else {
            context = glx_create_context_attribs_ARB(xdata.display, fb_config, 0, true,
                                                     context_attribs);
        }
        XSync(xdata.display, False);
        xdata.colormap = window_attr.colormap;
        xdata.context = context;
        xdata.cursor = None;
        xdata.use_glx = true;
        window_width = attr.width;
        window_height = attr.height;
        XFlush(xdata.display);
    }
    XSetWMProtocols(xdata.display, xdata.window, &wm_delete_window, 1);
    XMapWindow(xdata.display, xdata.window);
    XFlush(xdata.display);
    return true;
}

void
x11_shutdown(void) {
    if (xdata.display != NULL) XCloseDisplay(xdata.display);
    xdata.display = NULL;
}

void
x11_destroy_window(void) {
    if (xdata.use_glx) {
        glXMakeCurrent(xdata.display, 0, 0);
        glXDestroyContext(xdata.display, xdata.context);
        XFreeColormap(xdata.display, xdata.colormap);
    } else {
        xdata.ximage->data = NULL;
        XFreeGC(xdata.display, xdata.gc);
        XDestroyImage(xdata.ximage);
        if (xdata.pixmap != 0) XFreePixmap(xdata.display, xdata.pixmap);
    }
    XDestroyWindow(xdata.display, xdata.window);
}

void
x11_set_window_title(char* title) {
    if (title) XStoreName(xdata.display, xdata.window, title);
}

u32
x11_poll_window_events(Window_Event* window_events, u32 array_size) {
    static u8 key_press_bits[32];
    static i32 prev_width, prev_height;
    XEvent xevent;
    Window_Event window_event;
    u32 num_events = 0, char_codepoint = 0;

    if (window_events == NULL) return 0;
    while (num_events < array_size && XPending(xdata.display) > 0) {
        memset(&window_event, 0, sizeof(window_event));
        XNextEvent(xdata.display, &xevent);
        char_codepoint = 0;
        // printf("X11 event: %d\n", xevent.type);
        // Uncomment if this is the correct way to go
        // if(xevent.xconfigure.window == XDefaultRootWindow(xdata.display)) {
        //     printf("New width: %d, New height: %d\n", xevent.xconfigure.width,
        //     xevent.xconfigure.height);
        // continue;
        // }
        switch (xevent.type) {
        case KeyPress:
        case KeyRelease: {
            window_event.key.keycode = (u32)translate_xkey(&xevent.xkey);
            if (xevent.xkey.type == KeyPress &&
                test_bit(key_press_bits, (u32)window_event.key.keycode))
                break;
            window_event.event_type = WINDOW_EVENT_KEY;
            window_event.key.pressed = (xevent.xkey.type == KeyPress);
            modify_bit(key_press_bits, (u32)window_event.key.keycode,
                       (xevent.xkey.type == KeyPress));
            if ((xevent.xkey.state & ShiftMask) != 0)
                window_event.key.modifiers |= KEYMOD_SHIFT;
            if ((xevent.xkey.state & LockMask) != 0)
                window_event.key.modifiers |= KEYMOD_CAPS_LOCK;
            if ((xevent.xkey.state & ControlMask) != 0)
                window_event.key.modifiers |= KEYMOD_CONTROL;
            if ((xevent.xkey.state & Mod1Mask) != 0)
                window_event.key.modifiers |= KEYMOD_ALT;
            if ((xevent.xkey.state & Mod2Mask) != 0)
                window_event.key.modifiers |= KEYMOD_NUM_LOCK;
            // Check for character event
            // FIXME: Use Xutf8lookupstring
            if (window_event.key.pressed) {
                char buffer[8];
                memset(buffer, 0, sizeof(buffer));
                if (XLookupString(&xevent.xkey, buffer, sizeof(buffer), NULL, NULL) !=
                    0) {
                    char_codepoint = (u32)buffer[0];
                }
            }
            break;
        }
        case ButtonPress:
        case ButtonRelease:
            if (xevent.xbutton.button < Button4) {
                window_event.mouse_button.x = (u32)xevent.xbutton.x;
                window_event.mouse_button.y = (u32)xevent.xbutton.y;
                window_event.event_type = WINDOW_EVENT_MOUSE_BUTTON;
                if (xevent.xbutton.button == Button1)
                    window_event.mouse_button.button = MOUSE_BUTTON_LEFT;
                else if (xevent.xbutton.button == Button2)
                    window_event.mouse_button.button = MOUSE_BUTTON_MIDDLE;
                else if (xevent.xbutton.button == Button3)
                    window_event.mouse_button.button = MOUSE_BUTTON_RIGHT;
                window_event.mouse_button.pressed = (xevent.xbutton.type == ButtonPress);
            } else if (xevent.xbutton.type == ButtonPress) {
                window_event.event_type = WINDOW_EVENT_MOUSE_WHEEL;
                // Clear delta before setting
                window_event.mouse_wheel.dx = 0;
                window_event.mouse_wheel.dy = 0;
                window_event.mouse_wheel.x = (u32)xevent.xbutton.x;
                window_event.mouse_wheel.y = (u32)xevent.xbutton.y;
                if (xevent.xbutton.button == Button4) window_event.mouse_wheel.dy = 1;
                else if (xevent.xbutton.button == Button5)
                    window_event.mouse_wheel.dy = -1;
                else if (xevent.xbutton.button == 6) window_event.mouse_wheel.dx = 1;
                else if (xevent.xbutton.button == 7) window_event.mouse_wheel.dx = -1;
            }
            break;
        case MotionNotify:
            if (xevent.xmotion.x < 0 || xevent.xmotion.y < 0) break;
            window_event.event_type = WINDOW_EVENT_MOUSE_MOTION;
            window_event.vec2.x = xevent.xmotion.x;
            window_event.vec2.y = xevent.xmotion.y;
            break;
        case FocusIn: window_event.event_type = WINDOW_EVENT_GAIN_FOCUS; break;
        case FocusOut: window_event.event_type = WINDOW_EVENT_LOSE_FOCUS; break;
        case EnterNotify: window_event.event_type = WINDOW_EVENT_MOUSE_ENTER; break;
        case LeaveNotify: window_event.event_type = WINDOW_EVENT_MOUSE_LEAVE; break;
        case ConfigureNotify: {
            i32 new_width = xevent.xconfigure.width;
            i32 new_height = xevent.xconfigure.height;

            if (prev_width != new_width || prev_height != new_height) {
                window_event.event_type = WINDOW_EVENT_RESIZE;
                window_event.vec2.x = new_width;
                window_event.vec2.y = new_height;
                prev_width = new_width;
                prev_height = new_height;
            }
            break;
        }
        case ResizeRequest: {
            window_event.event_type = WINDOW_EVENT_RESIZE;
            window_event.vec2.x = xevent.xresizerequest.width;
            window_event.vec2.y = xevent.xresizerequest.height;
            break;
        }
        case ClientMessage:
            if ((Atom)xevent.xclient.data.l[0] == wm_delete_window)
                window_event.event_type = WINDOW_EVENT_CLOSE;
            break;
        case UnmapNotify:
            window_event.event_type = WINDOW_EVENT_RESIZE;
            window_event.vec2.x = 0;
            window_event.vec2.y = 0;
            break;
        case 89: window_event.event_type = WINDOW_EVENT_DISPLAY_CHANGE; break;
        case MappingNotify: XRefreshKeyboardMapping(&xevent.xmapping); break;
        // TODO:
        // case VisibilityNotify:
        //     window_event.platform_handle = (void*)xevent.xvisibility.window;
        // LOG_DEBUG("Visibility: %d\n", xevent.xvisibility.state);
        //     break;
        // Don't care about these
        case NoExpose:
        case DestroyNotify:
        case MapNotify:
        case VisibilityNotify:
        case ReparentNotify: continue;
        default: LOG_DEBUG("Unhandled X Event: %d", xevent.type); continue;
        }
        window_events[num_events] = window_event;
        ++num_events;
        if (char_codepoint != 0 && num_events < array_size) {
            Window_Event char_event = {
                .char_codepoint = char_codepoint,
                .event_type = WINDOW_EVENT_CHARACTER,
            };
            window_events[num_events] = char_event;
            ++num_events;
        }
    }
    return num_events;
}

void
x11_move_window(i32 x, i32 y) {
    XWindowChanges changes = {.x = (int)x, .y = (int)y};
    XConfigureWindow(xdata.display, xdata.window, CWX | CWY, &changes);
}

void
x11_resize_window(i32 width, i32 height) {
    XWindowChanges changes = {.width = (int)width, .height = (int)height};
    XConfigureWindow(xdata.display, xdata.window, CWWidth | CWHeight, &changes);
}

void
x11_set_window_size_limits(i32 min_w, i32 min_h, i32 max_w, i32 max_h) {
    XSizeHints hints;
    hints.flags = PMinSize | PMaxSize;
    hints.min_width = (int)min_w;
    hints.min_height = (int)min_h;
    hints.max_width = (int)max_w;
    hints.max_height = (int)max_h;
    XSetWMNormalHints(xdata.display, xdata.window, &hints);
    // window_min_width = min_w;
    // window_min_height = min_h;
    // window_max_width = max_w;
    // window_max_height = max_h;
}

Vec2
x11_get_window_size(void) {
    XWindowAttributes attr;
    Vec2 res;
    XGetWindowAttributes(xdata.display, xdata.window, &attr);
    res.x = (i32)attr.width;
    res.y = (i32)attr.height;
    return res;
}

Vec2
x11_get_display_size(void) {
    Vec2 size;
    int xscreen = XDefaultScreen(xdata.display);
    size.x = (i32)XDisplayWidth(xdata.display, xscreen);
    size.y = (i32)XDisplayHeight(xdata.display, xscreen);
    return size;
}

u32
x11_get_display_dpi(void) {
    int xscreen = XDefaultScreen(xdata.display);
    f32 dots = (f32)XDisplayWidth(xdata.display, xscreen);
    f32 size = (f32)XDisplayWidthMM(xdata.display, xscreen);
    return (u32)(roundf(dots / (size / 25.4f)));
}

void
x11_get_framebuffer(void** pixels, int* width, int* height) {
    if (xdata.use_glx) {
        LOG_FATAL("software graphics mode not enabled!");
        abort();
    }
    // assert(!xdata.use_glx);
    Vec2 size = get_window_size();
    render_width = size.x;
    render_height = size.y;
    size_t required_allocsize = (size_t)(render_width * render_height * 4);
    if (required_allocsize > framebuffer_allocsize) {
        LOG_DEBUG("REALLOC");
        if (use_xshm) {
            XShmDetach(xdata.display, &xdata.shminfo);
            XSync(xdata.display, False);
            XDestroyImage(xdata.ximage);
            shmdt(xdata.shminfo.shmaddr);
            shmctl(xdata.shminfo.shmid, IPC_RMID, 0);
            framebuffer_allocsize = required_allocsize * 2;
            xdata.ximage = XShmCreateImage(
                xdata.display, xdata.visual, (unsigned int)xdata.depth, ZPixmap, NULL,
                &xdata.shminfo, (u32)render_width, (u32)render_height * 2);
            assert(xdata.ximage != NULL);
            xdata.shminfo.shmid =
                shmget(IPC_PRIVATE,
                       (size_t)(xdata.ximage->bytes_per_line * xdata.ximage->height),
                       IPC_CREAT | 0777);
            xdata.ximage->height = render_height;
            assert(xdata.shminfo.shmid >= 0);
            framebuffer_pixels = xdata.shminfo.shmaddr = xdata.ximage->data =
                shmat(xdata.shminfo.shmid, 0, 0);
            assert(xdata.ximage->data != NULL);
            assert(xdata.shminfo.shmaddr != (char*)-1);
            xdata.shminfo.readOnly = False;
            XShmAttach(xdata.display, &xdata.shminfo);
            XSync(xdata.display, False);
            shmctl(xdata.shminfo.shmid, IPC_RMID, 0);
            XSync(xdata.display, False);
        } else {
            framebuffer_allocsize = required_allocsize * 2;
            framebuffer_pixels = realloc(framebuffer_pixels, framebuffer_allocsize);
            xdata.ximage->data = (char*)framebuffer_pixels;
        }
    }
    if (use_xshm) {
        *pixels = xdata.ximage->data;
    } else {
        // NOTE: Comment out if not using pixmap
        if (window_width != render_width || window_height != render_height) {
            window_width = render_width;
            window_height = render_height;
            XFreePixmap(xdata.display, xdata.pixmap);
            xdata.pixmap = XCreatePixmap(xdata.display, xdata.window, (u32)window_width,
                                         (u32)window_height, (unsigned int)xdata.depth);
        }
        // NOTE END
        *pixels = framebuffer_pixels;
    }
    xdata.ximage->width = render_width;
    xdata.ximage->height = render_height;
    xdata.ximage->bytes_per_line = render_width * 4;
    *width = render_width;
    *height = render_height;
}

void
x11_show_framebuffer(void) {
    int xscreen = XDefaultScreen(xdata.display);

    if (xdata.use_glx) {
        LOG_FATAL("software graphics mode not enabled!");
        abort();
    }
    assert(!xdata.use_glx);

    // swizzle_bgra_to_rgba(framebuffer_pixels, render_width, render_height);

    // Draw to pixmap to window
    if (use_xshm) {
        Vec2 size = get_window_size();
        // memset(xdata.ximage->data, value, (size_t)(render_width * render_height * 4));
        XShmPutImage(xdata.display, xdata.window, xdata.gc, xdata.ximage, 0, 0, 0, 0,
                     (u32)render_width, (u32)render_height, False);
    } else {
        XPutImage(xdata.display, xdata.pixmap, xdata.gc, xdata.ximage, 0, 0, 0, 0,
                  (u32)render_width, (u32)render_height);
        XCopyArea(xdata.display, xdata.pixmap, xdata.window, xdata.gc, 0, 0,
                  (u32)render_width, (u32)render_height, 0, 0);
        // NOTE: Doing this below will cause screen flickering
        /*XPutImage(xdata.display, xdata.window, xdata.gc, xdata.ximage, 0, 0, 0,*/
        /*          0, (u32)render_width, (u32)render_height);*/
        // Backbuffer
        /*XPutImage(xdata.display, xdata.back_buffer, xdata.gc, xdata.ximage, 0, 0, 0,*/
        /*          0, (u32)render_width, (u32)render_height);*/
        /*XdbeSwapInfo swap_info = {.swap_window = xdata.window, .swap_action = 0};*/
        /*XdbeSwapBuffers(xdata.display, &swap_info, 1);*/
    }
    XSync(xdata.display, False);
}

Vec2
x11_get_display_dimensions_mm(void) {
    Vec2 size;
    int xscreen = XDefaultScreen(xdata.display);
    size.x = (i32)XDisplayWidthMM(xdata.display, xscreen);
    size.y = (i32)XDisplayHeightMM(xdata.display, xscreen);
    return size;
}

void
x11_set_mouse_cursor(Cursor_Type cursor) {
    /* NOTE: I get an error when calling XUndefineCursor() so I guess it isn't needed for
     * "font cursors"
     */
    unsigned int shape = XC_arrow;
    switch (cursor) {
    case CURSOR_NORMAL: shape = XC_arrow; break;
    case CURSOR_WAIT: shape = XC_watch; break;
    case CURSOR_HAND: shape = XC_hand1; break;
    case CURSOR_IBEAM: shape = XC_xterm; break;
    default: break;
    }
    xdata.cursor = XCreateFontCursor(xdata.display, shape);
    XDefineCursor(xdata.display, xdata.window, xdata.cursor);
}

void
x11_capture_mouse_pointer(void) {
    // FIXME:
    if (XGrabPointer(xdata.display, xdata.window, true,
                     PointerMotionMask | ButtonPressMask | ButtonReleaseMask,
                     GrabModeAsync, GrabModeAsync, None, None,
                     CurrentTime) == GrabNotViewable) {
        LOG_ERROR("could not grab pointer!\n");
    }
}
void
x11_release_mouse_pointer(void) {
    XUngrabPointer(xdata.display, CurrentTime);
}

void
x11_move_mouse_pointer(i32 x, i32 y) {
    XWarpPointer(xdata.display, None, xdata.window, 0, 0, 0, 0, x, y);
}

// :gl
void*
x11_get_proc_address(char* proc_name) {
    return glXGetProcAddressARB((const GLubyte*)proc_name);
}

void
x11_make_context_current(void) {
    if (!xdata.use_glx) {
        LOG_FATAL("opengl graphics mode not enabled!");
        abort();
    }
    glXMakeCurrent(xdata.display, xdata.window, xdata.context);
}

void
x11_swap_buffers(void) {
    if (!xdata.use_glx) {
        LOG_FATAL("opengl graphics mode not enabled!");
        abort();
    }
    glXSwapBuffers(xdata.display, xdata.window);
}

// void
// x11_set_all(void) {
//     init_window = x11_init;
//     shutdown_window = x11_shutdown;
//     // create_window = x11_create_window;
//     // destroy_window = x11_destroy_window;
//     // show_window = x11_show_window;
//     move_window = x11_move_window;
//     resize_window = x11_resize_window;
//     poll_window_events = x11_poll_window_events;
//     set_window_title = x11_set_window_title;
//     set_window_size_limits = x11_set_window_size_limits;
//     get_display_size = x11_get_display_size;
//     get_window_size = x11_get_window_size;
//     blit_to_window = x11_blit_to_window;
//     get_display_dimensions_mm = x11_get_display_dimensions_mm;
//     set_mouse_cursor = x11_set_mouse_cursor;
//     capture_mouse_pointer = x11_capture_mouse_pointer;
//     release_mouse_pointer = x11_release_mouse_pointer;
//     move_mouse_pointer = x11_move_mouse_pointer;
//     // create_gl_window = x11_create_gl_window;
//     // destroy_gl_window = x11_destroy_gl_window;
//     // get_gl_proc_address = x11_get_gl_proc_address;
//     make_context_current = x11_make_context_current;
//     swap_buffers = x11_swap_buffers;
// }

static bool
is_extension_supported(Display* display, int xscreen_id, const char* ext) {
    const char* glx_exts = glXQueryExtensionsString(display, xscreen_id);
    const char* start = glx_exts;
    const char *where, *terminator;

    while (true) {
        where = strstr(start, ext);

        if (where == NULL) {
            break;
        }
        terminator = where + strlen(ext);
        if (where == start || *(where - 1) == ' ') {
            if (*terminator == ' ' || *terminator == '\0') {
                return true;
            }
        }
        start = terminator;
    }
    return false;
}

static bool
find_best_fb_config(Display* display, int xscreen_id, GLXFBConfig* out_fb_config) {
    int fb_count, best_fbc_idx = -1, best_num_samples = -1;
    GLXFBConfig* fb_configs = glXChooseFBConfig(display, xscreen_id, glx_attr, &fb_count);
    if (fb_configs == NULL) {
        return false;
    }
    for (int i = 0; i < fb_count; ++i) {
        XVisualInfo* vi = glXGetVisualFromFBConfig(display, fb_configs[i]);
        if (vi != NULL) {
            int sample_buf, samples;
            glXGetFBConfigAttrib(display, fb_configs[i], GLX_SAMPLE_BUFFERS, &sample_buf);
            glXGetFBConfigAttrib(display, fb_configs[i], GLX_SAMPLES, &samples);

            if (best_fbc_idx < 0 || (sample_buf && samples > best_num_samples)) {
                best_fbc_idx = i;
                best_num_samples = samples;
            }
        }
        XFree(vi);
    }
    *out_fb_config = fb_configs[best_fbc_idx];
    XFree(fb_configs);
    return true;
}

bool (*const init_window)(char* titie, int width, int height,
                          Window_Graphics_Type wg) = x11_init;
void (*const shutdown_window)(void) = x11_shutdown;
u32 (*const poll_window_events)(Window_Event* window_events,
                                u32 array_size) = x11_poll_window_events;
void (*const set_window_title)(char* title) = x11_set_window_title;
void (*const move_window)(i32 x, i32 y) = x11_move_window;
void (*const resize_window)(i32 width, i32 height) = x11_resize_window;
void (*const set_window_size_limits)(i32 min_w, i32 min_h, i32 max_w,
                                     i32 max_h) = x11_set_window_size_limits;
Vec2 (*const get_display_size)(void) = x11_get_display_size;
u32 (*const get_display_dpi)(void) = x11_get_display_dpi;
/*Vec2 (*const get_display_dimensions_mm)(void) = x11_get_display_dimensions_mm;*/
Vec2 (*const get_window_size)(void) = x11_get_window_size;
void (*const get_framebuffer)(void** pixels, i32* width,
                              i32* height) = x11_get_framebuffer;
void (*const show_framebuffer)(void) = x11_show_framebuffer;
void (*const set_mouse_cursor_icon)(Cursor_Type cursor) = x11_set_mouse_cursor;
void (*const capture_mouse_pointer)(void) = x11_capture_mouse_pointer;
void (*const release_mouse_pointer)(void) = x11_release_mouse_pointer;
void (*const move_mouse_pointer)(i32 x, i32 y) = x11_move_mouse_pointer;
void (*const make_context_current)(void) = x11_make_context_current;
void* (*const get_proc_address)(char*) = x11_get_proc_address;
void (*const swap_buffers)(void) = x11_swap_buffers;
