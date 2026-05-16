#include "platform.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <xcb/xcb.h>
#include <xcb/xcb_image.h>
#include <xcb/xcb_keysyms.h>

/*
 * FIXME:
 * Framebuffer not working as expected.
 * As window size gets smaller, framebuffer only displays up to that size
 */
typedef struct Internal_Data {
    xcb_image_t* ximage;
    xcb_drawable_t xpixmap;
} Internal_Data;

typedef struct GL_Internal_Data {
    xcb_drawable_t xpixmap;
} GL_Internal_Data;

// Since xcb cannot give me an accurate window size!
// unless I find out how to later
typedef struct Window_Size_Pair {
    xcb_window_t window;
    i32 width, height;
} WinSize_Pair;

static WinSize_Pair winsize_pair_list[4];

static WinSize_Pair*
find_winsize_pair(xcb_window_t xwindow) {
    for (size_t i = 0; i < ARRAY_LEN(winsize_pair_list); ++i) {
        if (winsize_pair_list[i].window == xwindow) return &winsize_pair_list[i];
    }
    return NULL;
}

static xcb_connection_t* xconnection;
static xcb_atom_t wm_delete_window;
static xcb_gcontext_t xgc;
static xcb_key_symbols_t* xkey_symbols;
static bool use_xshm = false;

#define X_EVENT_MASK                                                                     \
    (XCB_EVENT_MASK_EXPOSURE | XCB_EVENT_MASK_BUTTON_PRESS |                             \
     XCB_EVENT_MASK_BUTTON_RELEASE | XCB_EVENT_MASK_POINTER_MOTION |                     \
     XCB_EVENT_MASK_ENTER_WINDOW | XCB_EVENT_MASK_LEAVE_WINDOW |                         \
     XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_KEY_RELEASE |                             \
     XCB_EVENT_MASK_RESIZE_REDIRECT)

static int default_screen_num = 0;

static xcb_screen_t*
screen_of_display(xcb_connection_t* xconnection, int screen) {
    xcb_screen_iterator_t iter;

    iter = xcb_setup_roots_iterator(xcb_get_setup(xconnection));
    for (; iter.rem; --screen, xcb_screen_next(&iter)) {
        if (screen == 0) return iter.data;
    }

    return NULL;
}

static xcb_keysym_t
translate_xkey(xcb_key_press_event_t* xkey) {
    return xcb_key_press_lookup_keysym(xkey_symbols, xkey, 0) & 0xff;
}

bool
x11_init(void) {
    int key_auto_repeat_supported, major, minor;
    uint32_t gc_values[2];
    xcb_screen_t* xscreen;
    // Bool can_share_pixmaps;

    xconnection = xcb_connect(NULL, NULL);
    if (xconnection == NULL) return false;

    xscreen = screen_of_display(xconnection, 0);
    xgc = xcb_generate_id(xconnection);
    gc_values[0] = xscreen->black_pixel;
    gc_values[1] = xscreen->white_pixel;
    xcb_create_gc(xconnection, xgc, xscreen->root, XCB_GC_FOREGROUND | XCB_GC_BACKGROUND,
                  gc_values);
    xkey_symbols = xcb_key_symbols_alloc(xconnection);
    // XkbSetDetectableAutoRepeat(xconnection, true, &key_auto_repeat_supported);
    // wm_delete_window = XInternAtom(xconnection, "WM_DELETE_WINDOW", False);
    // XShmQueryVersion(xconnection, &major, &minor, &can_share_pixmaps);
    use_xshm = false; // XShmQueryExtension(xconnection) && can_share_pixmaps;
    printf("Using XSHM: %d\n", use_xshm);
    memset(winsize_pair_list, 0, sizeof(winsize_pair_list));
    return true;
}

void
x11_shutdown(void) {
    xcb_key_symbols_free(xkey_symbols);
    if (xconnection != NULL) xcb_disconnect(xconnection);
    xconnection = NULL;
}

Window_t*
x11_create_window(char* title, i32 width, i32 height) {
    Window_t window = {0};
    xcb_window_t xwindow;
    xcb_screen_t* xscreen = screen_of_display(xconnection, 0);
    Rect_WH window_rect;
    xcb_image_t* ximage;
    xcb_drawable_t xpixmap;
    Internal_Data internal_data;
    i32 render_width, render_height;
    uint32_t window_mask = XCB_CW_EVENT_MASK;
    uint32_t window_values[] = {X_EVENT_MASK};

    xwindow = xcb_generate_id(xconnection);
    xcb_create_window(xconnection, XCB_COPY_FROM_PARENT, xwindow, xscreen->root, 0, 0,
                      (uint16_t)width, (uint16_t)height, 1, XCB_WINDOW_CLASS_INPUT_OUTPUT,
                      xscreen->root_visual, window_mask, window_values);

    if (xwindow == 0) return NULL;
    if (title == NULL) title = "";
    xcb_change_property(xconnection, XCB_PROP_MODE_REPLACE, xwindow, XCB_ATOM_WM_NAME,
                        XCB_ATOM_STRING, 8, (uint32_t)strlen(title), title);

    // XSetWMProtocols(xconnection, xwindow, &wm_delete_window, 1);
    // XGetWindowAttributes(xconnection, xwindow, &attr);
    window.window_handle = (uintptr_t)xwindow;
    window.width = width;
    window.height = height;
    render_width = width;
    render_height = height;
    internal_data.ximage = NULL;
    window.opaque = calloc(1, sizeof(internal_data));
    memcpy(window.opaque, &internal_data, sizeof(internal_data));
    window.render_width = render_width;
    window.render_height = render_height;
    xcb_flush(xconnection);
    Window_t* ptr = (Window_t*)malloc(sizeof(window));
    memcpy(ptr, &window, sizeof(window));
    // Store window and size into window_size_list
    for (size_t i = 0; i < ARRAY_LEN(winsize_pair_list); ++i) {
        if (winsize_pair_list[i].window == 0) {
            winsize_pair_list[i].window = xwindow;
            winsize_pair_list[i].width = width;
            winsize_pair_list[i].height = height;
            // DELETE
            printf("IN %d\n", i);
            break;
        }
    }
    return ptr;
}

void
x11_destroy_window(Window_t* window) {
    Internal_Data* internal_data = (Internal_Data*)window->opaque;
    internal_data->ximage->base = NULL;
    xcb_image_destroy(internal_data->ximage);
    free(window->opaque);
    WinSize_Pair* winsize_ptr = find_winsize_pair((xcb_window_t)window->window_handle);
    memset(winsize_ptr, 0, sizeof(*winsize_ptr));
    // TODO: xcb_destroy_window(xconnection, window->window_handle);
}

void
x11_set_window_title(Window_t* window, char* title) {
    xcb_change_property(xconnection, XCB_PROP_MODE_REPLACE,
                        (xcb_window_t)window->window_handle, XCB_ATOM_WM_NAME,
                        XCB_ATOM_STRING, 8, (uint32_t)strlen(title), title);
}

void
x11_show_window(Window_t* window, bool show) {
    if (show) xcb_map_window(xconnection, (xcb_window_t)window->window_handle);
    else xcb_unmap_window(xconnection, (xcb_window_t)window->window_handle);
    xcb_flush(xconnection);
}

u32
x11_poll_window_events(Window_Event* window_events, u32 array_size) {
    static u8 key_press_bitarray[32];
    xcb_generic_event_t* xevent;
    Window_Event window_event = {0};
    u32 num_events = 0;

    while (num_events < array_size) {
        window_event.event_type = 0;
        xevent = xcb_poll_for_event(xconnection);
        if (xevent == NULL) break;
        switch (xevent->response_type & ~0x80) {
        case XCB_BUTTON_PRESS:
        case XCB_BUTTON_RELEASE: {
            xcb_button_press_event_t* button_event = (xcb_button_press_event_t*)xevent;
            window_event.platform_handle = (void*)button_event->event;
            if (button_event->detail < 4) {
                window_event.mouse_button.x = (u32)button_event->event_x;
                window_event.mouse_button.y = (u32)button_event->event_y;
                window_event.event_type = WINDOW_EVENT_MOUSE_BUTTON;
                if (button_event->detail == 1)
                    window_event.mouse_button.button = MOUSE_BUTTON_LEFT;
                else if (button_event->detail == 2)
                    window_event.mouse_button.button = MOUSE_BUTTON_MIDDLE;
                else if (button_event->detail == 3)
                    window_event.mouse_button.button = MOUSE_BUTTON_RIGHT;
                window_event.mouse_button.pressed =
                    (button_event->response_type == XCB_BUTTON_PRESS);
            } else if (button_event->response_type == XCB_BUTTON_PRESS) {
                // Clear delta before setting
                window_event.event_type = WINDOW_EVENT_MOUSE_WHEEL;
                window_event.mouse_wheel.dx = 0;
                window_event.mouse_wheel.dy = 0;
                window_event.mouse_wheel.x = (u32)button_event->event_x;
                window_event.mouse_wheel.y = (u32)button_event->event_y;
                switch (button_event->detail) {
                case 4: window_event.mouse_wheel.dy = 1; break;
                case 5: window_event.mouse_wheel.dy = -1; break;
                case 6: window_event.mouse_wheel.dx = 1; break;
                case 7: window_event.mouse_wheel.dx = -1; break;
                }
            }

            break;
        }
        case XCB_KEY_PRESS:
        case XCB_KEY_RELEASE: {
            bool is_pressed;
            xcb_key_press_event_t* key_event = (xcb_key_press_event_t*)xevent;
            is_pressed = key_event->response_type == XCB_KEY_PRESS;
            window_event.key.keycode = (u32)translate_xkey(key_event);
            if (is_pressed &&
                test_bitarray_bit(key_press_bitarray, (u32)window_event.key.keycode))
                break;

            window_event.event_type = WINDOW_EVENT_KEY;
            window_event.platform_handle = (void*)key_event->event;
            window_event.key.pressed = is_pressed;
            set_bitarray_bit(key_press_bitarray, (u32)window_event.key.keycode,
                             is_pressed);
            break;
        }
        case XCB_MOTION_NOTIFY: {
            xcb_motion_notify_event_t* mouse_motion_event =
                (xcb_motion_notify_event_t*)xevent;
            window_event.platform_handle = (void*)mouse_motion_event->event;
            if (mouse_motion_event->event_x < 0 || mouse_motion_event->event_y < 0) break;
            window_event.event_type = WINDOW_EVENT_MOUSE_MOTION;
            window_event.vec2.x = mouse_motion_event->event_x;
            window_event.vec2.y = mouse_motion_event->event_y;
            break;
        }
        case XCB_RESIZE_REQUEST: {
            xcb_resize_request_event_t* resize_event =
                (xcb_resize_request_event_t*)xevent;
            // printf("RES %d\n", resize_event->width);

            window_event.platform_handle = (void*)resize_event->window;
            window_event.event_type = WINDOW_EVENT_RESIZE;
            window_event.vec2.x = resize_event->width;
            window_event.vec2.y = resize_event->height;
            WinSize_Pair* winsize_ptr = find_winsize_pair(resize_event->window);
            winsize_ptr->width = resize_event->width;
            winsize_ptr->height = resize_event->height;
            // window_event.source_window->prev_width = resize_event->width;
            // window_event.source_window->prev_height = resize_event->height;
            break;
        }
        case XCB_ENTER_NOTIFY: {
            xcb_enter_notify_event_t* enter_event = (xcb_enter_notify_event_t*)xevent;
            window_event.platform_handle = (void*)enter_event->event;
            window_event.event_type = WINDOW_EVENT_MOUSE_ENTER;
            break;
        }
        case XCB_LEAVE_NOTIFY: {
            xcb_leave_notify_event_t* leave_event = (xcb_leave_notify_event_t*)xevent;
            window_event.platform_handle = (void*)leave_event->event;
            window_event.event_type = WINDOW_EVENT_MOUSE_LEAVE;
            break;
        }
        case XCB_UNMAP_NOTIFY: {
            xcb_unmap_notify_event_t* unmap_event = (xcb_unmap_notify_event_t*)xevent;
            window_event.platform_handle = (void*)unmap_event->window;
            window_event.event_type = WINDOW_EVENT_RESIZE;
            window_event.vec2.x = 0;
            window_event.vec2.y = 0;
            break;
        }
            // Don't care about these
        case XCB_EXPOSE: goto event_free;
        default:
            if (xevent->response_type != 0) {
                printf("Unhandled xcb event: %d\n", xevent->response_type);
            }
            goto event_free;
        }
        window_events[num_events] = window_event;
        ++num_events;
    event_free:
        free(xevent);
    }

    return num_events;
}

void
x11_move_window(Window_t* window, i32 x, i32 y) {
    uint32_t changes[] = {(uint32_t)x, (uint32_t)y};
    xcb_configure_window(xconnection, (xcb_window_t)window->window_handle,
                         XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y, &changes);
}

void
x11_resize_window(Window_t* window, i32 width, i32 height) {
    uint32_t changes[] = {(uint32_t)width, (uint32_t)height};
    xcb_configure_window(xconnection, (xcb_window_t)window->window_handle,
                         XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, &changes);
}

void
x11_set_window_size_limits(Window_t* window, i32 min_w, i32 min_h, i32 max_w, i32 max_h) {
    // XSizeHints hints;
    // hints.flags = PMinSize | PMaxSize;
    // hints.min_width = (int)min_w;
    // hints.min_height = (int)min_h;
    // hints.max_width = (int)max_w;
    // hints.max_height = (int)max_h;
    // XSetWMNormalHints(xconnection, window->window_handle, &hints);
    // window->min_width = min_w;
    // window->min_height = min_h;
    // window->max_width = max_w;
    // window->max_height = max_h;
}

Rect_WH
x11_get_window_rect(Window_t* window) {
    WinSize_Pair* winsize_ptr = find_winsize_pair((xcb_window_t)window->window_handle);
    Rect_WH rect = {0, 0, winsize_ptr->width, winsize_ptr->height};
    return rect;
    // Only returns original size....
    // xcb_get_geometry_cookie_t geom_cookie =
    //     xcb_get_geometry(xconnection, (xcb_window_t)window->window_handle);
    // xcb_get_geometry_reply_t *geom =
    //     xcb_get_geometry_reply(xconnection, geom_cookie, NULL);
    // rect.x = geom->x;
    // rect.y = geom->y;
    // rect.w = geom->width;
    // rect.h = geom->height;
    // free(geom);
    // rect.w = window->prev_width;
    // rect.h = window->prev_height;
    // return rect;
}

Vec2
x11_get_display_resolution(void) {
    Vec2 size = {0, 0};
    xcb_screen_t* xscreen = screen_of_display(xconnection, 0);
    if (xscreen != NULL) {
        size.x = (i32)xscreen->width_in_pixels;
        size.y = (i32)xscreen->height_in_pixels;
    }
    return size;
}

void
x11_blit_to_window(Window_t* window, void* pixels, int width, int height) {
    // FIXME: Not drawing to the rest of the window for some reason...
    Rect_WH window_rect = get_window_rect(window);
    xcb_screen_t* xscreen = screen_of_display(xconnection, default_screen_num);
    Internal_Data* internal_data = (Internal_Data*)window->opaque;
    Color* temp;
    i32 window_width = window_rect.w;
    i32 window_height = window_rect.h;

    if (internal_data->ximage == NULL) {
        internal_data->ximage = xcb_image_create_native(
            xconnection, (uint16_t)width, (uint16_t)height, XCB_IMAGE_FORMAT_Z_PIXMAP,
            xscreen->root_depth, NULL, (uint32_t)(width * height * 4), (uint8_t*)pixels);
    }

    internal_data->ximage->data = (uint8_t*)pixels;
    internal_data->ximage->width = (uint16_t)width;
    internal_data->ximage->height = (uint16_t)height;
    internal_data->ximage->stride = (uint32_t)width * 4;
    internal_data->ximage->size = (uint32_t)height * internal_data->ximage->stride;

    swizzle_rgba(pixels, width, height);

    // Draw to pixmap to window
    if (use_xshm) {
        // TODO:
    } else {
        xcb_image_put(xconnection, (xcb_window_t)window->window_handle, xgc,
                      internal_data->ximage, 0, 0, 0);
    }
    xcb_flush(xconnection);
}

Vec2
x11_get_display_dimensions_mm(void) {
    Vec2 size = {0, 0};
    xcb_screen_t* xscreen = screen_of_display(xconnection, 0);
    if (xscreen != NULL) {
        size.x = (i32)xscreen->width_in_millimeters;
        size.y = (i32)xscreen->height_in_millimeters;
    }
    return size;
}

// :gl
Window_t*
x11_create_gl_window(char* title, int width, int height) {
    Window_t window = {0};
    // TODO:
    GL_Internal_Data internal_data;
    // TODO:

    window.opaque = calloc(1, sizeof(internal_data));
    memcpy(window.opaque, &internal_data, sizeof(internal_data));
    Window_t* ptr = (Window_t*)malloc(sizeof(window));
    memcpy(ptr, &window, sizeof(window));
    return ptr;
}

void
x11_destroy_gl_window(Window_t* window) {
    GL_Internal_Data* internal_data = (GL_Internal_Data*)window->opaque;
    // TODO:
    xcb_destroy_window(xconnection, (xcb_window_t)window->window_handle);
    free(internal_data);
    free(window);
}

void*
x11_get_gl_proc_address(char* proc_name) {
    // TODO:
    return NULL;
}

void
x11_make_context_current(Window_t* window) {
    // TODO:
}

void
x11_swap_buffers(Window_t* window) {
    // TODO:
}

void
x11_set_all(void) {
    init_window = x11_init;
    shutdown_window = x11_shutdown;
    create_window = x11_create_window;
    show_window = x11_show_window;
    move_window = x11_move_window;
    resize_window = x11_resize_window;
    poll_window_events = x11_poll_window_events;
    destroy_window = x11_destroy_window;
    set_window_title = x11_set_window_title;
    set_window_size_limits = x11_set_window_size_limits;
    get_display_resolution = x11_get_display_resolution;
    get_window_rect = x11_get_window_rect;
    blit_to_window = x11_blit_to_window;
    get_display_dimensions_mm = x11_get_display_dimensions_mm;
    create_gl_window = x11_create_gl_window;
    destroy_gl_window = x11_destroy_gl_window;
    get_gl_proc_address = x11_get_gl_proc_address;
    make_context_current = x11_make_context_current;
    swap_buffers = x11_swap_buffers;
}
