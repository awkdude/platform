#ifndef PLATFORM_H
#define PLATFORM_H

#ifdef __cplusplus
extern "C" {
#endif

// Platform-independent interface

#include "util.h"

#if defined(_MSC_VER) && !defined(IN_PLATFORM)
#define EXTERN __declspec(dllimport) extern
#else
#define EXTERN extern
#endif

typedef enum {
    WINDOW_GRAPHICS_SOFTWARE,
    WINDOW_GRAPHICS_OPENGL,
} Window_Graphics_Type;

// :system
EXTERN void (*const sleep_usec)(u64 microsec);
EXTERN u64 (*const system_time_usec)(void);

// :directory {{{
#define MAX_FILENAME_LEN 256
#define MAX_PATH_LEN     4096

struct Dir_Iterator;
typedef struct Dir_Iterator Dir_Iterator;

typedef struct {
    char path[MAX_FILENAME_LEN];
    bool is_dir;
} Dir_Entry;

extern char* (*const get_current_directory)(char* buffer);
EXTERN Dir_Iterator* (*const open_directory)(char* dir_path);
EXTERN bool (*const read_directory)(Dir_Iterator* dir_handle, Dir_Entry* dir_entry);
EXTERN void (*const close_directory)(Dir_Iterator* dir_handle);
extern bool (*const change_directory)(char* dir_path);
extern u64 (*const get_file_last_modify_time)(char* path);

// }}}

// Could use system() instead of this...
extern int (*const pipe_command)(char* command_input, char* command_output,
                                 size_t command_output_len);

// :dll {{{
extern void* (*const load_dynlib)(char* path);
extern void* (*const dynlib_lookup)(void* lib, char* symbol_name);
extern void (*const unload_dynlib)(void* lib);
// }}}

// :file-dialog {{{
#define FILE_DIALOG_MAX_PATHS 64
enum { FILE_DIALOG_DIRECTORIES_ONLY = 1, FILE_DIALOG_MULTIPLE_FILES = 2 };

typedef struct {
    char** paths;
    size_t count;
} Open_File_Dialog_Result;

typedef struct {
    char* name;
    char* pattern;
} Filter;

EXTERN bool (*const open_file_dialog)(Allocator allocator, char* path, Filter filters[],
                                      size_t num_filters, int flags,
                                      Open_File_Dialog_Result* result);
// }}}

// extern bool (*const save_file_dialog)(char* default_filename, char* out_path);

// :window {{{

typedef enum {
    WINDOW_EVENT_NONE,
    WINDOW_EVENT_KEY = 1,
    WINDOW_EVENT_MOUSE_BUTTON,
    WINDOW_EVENT_MOUSE_WHEEL,
    WINDOW_EVENT_MOUSE_MOTION,
    WINDOW_EVENT_RESIZE,
    WINDOW_EVENT_MOUSE_ENTER,
    WINDOW_EVENT_MOUSE_LEAVE,
    WINDOW_EVENT_GAIN_FOCUS,
    WINDOW_EVENT_LOSE_FOCUS,
    WINDOW_EVENT_DISPLAY_CHANGE,
    WINDOW_EVENT_CHARACTER,
    WINDOW_EVENT_CLOSE,
    WINDOW_EVENT_RAW_MOUSE,
} Window_Event_Type;

enum { MOUSE_BUTTON_LEFT = 1, MOUSE_BUTTON_MIDDLE = 2, MOUSE_BUTTON_RIGHT = 4 };

typedef struct {
    u32 keycode;
    int modifiers;
    bool pressed, repeated;
} Window_Event_Key;

typedef struct {
    u32 x, y;
    int button;
    bool pressed;
} Window_Event_Mouse_Button;

typedef struct {
    u32 x, y;
    i32 dx, dy;
} Window_Event_Mouse_Wheel;

typedef struct {
    union {
        struct {
            u32 keycode;
            int modifiers;
            bool pressed, repeated;
        } key;
        struct {
            u32 x, y;
            int button;
            bool pressed;
        } mouse_button;
        struct {
            u32 x, y;
            i32 dx, dy;
        } mouse_wheel;
        Vec2 vec2;
        u32 char_codepoint;
    };
    Window_Event_Type event_type;
} Window_Event;

typedef enum {
    CURSOR_NORMAL,
    CURSOR_WAIT,
    CURSOR_IBEAM,
    CURSOR_HAND,
    NUM_CURSOR_TYPES
} Cursor_Type;

void swizzle_bgra_to_rgba(u8* pixels, i32 width, i32 height);
extern bool (*const init_window)(char* titie, int width, int height,
                                 Window_Graphics_Type wg);
extern void (*const shutdown_window)(void);
extern u32 (*const poll_window_events)(Window_Event* window_events, u32 array_size);
EXTERN void (*const set_window_title)(char* title);
extern void (*const show_window)(bool show);
extern void (*const move_window)(i32 x, i32 y);
extern void (*const resize_window)(i32 width, i32 height);
extern void (*const set_window_size_limits)(i32 min_w, i32 min_h, i32 max_w, i32 max_h);
extern Vec2 (*const get_display_size)(void);
extern u32 (*const get_display_dpi)(void);
/*extern Vec2 (*const get_display_dimensions_mm)(void);*/
extern Vec2 (*const get_window_size)(void);
extern void (*const update_framebuffer)(void);
extern void (*const get_framebuffer)(void** pixels, i32* width, i32* height);
extern void (*const show_framebuffer)(void);
extern void (*const capture_mouse_pointer)(void);
extern void (*const release_mouse_pointer)(void);
extern void (*const move_mouse_pointer)(i32 x, i32 y);
extern void (*const set_mouse_cursor_icon)(Cursor_Type cursor);
extern void (*const set_clipboard_text)(char* text);
extern u32 (*const get_clipboard_text)(char* textbuf, u32 bufsize);
// }}}

// :gl {{{
extern void (*const make_context_current)(void);
extern void* (*const get_proc_address)(char* name);
extern void (*const swap_buffers)(void);
// }}}

// :gamepad {{{
typedef enum {
    MAP_NIL,
    MAP_BUTTON_INDEX_FIRST,
    MAP_BUTTON_A = MAP_BUTTON_INDEX_FIRST, // a
    MAP_BUTTON_B,                          // b
    MAP_BUTTON_X,                          // x
    MAP_BUTTON_Y,                          // y
    MAP_BUTTON_START,                      // start
    MAP_BUTTON_SELECT,                     // select
    MAP_BUTTON_GUIDE,                      // guide
    MAP_BUTTON_BUMPER_LEFT,                // leftshoulder
    MAP_BUTTON_BUMPER_RIGHT,               // righshoulder
    MAP_BUTTON_THUMB_LEFT,                 // leftstick
    MAP_BUTTON_THUMB_RIGHT,                // rightstick
    MAP_BUTTON_INDEX_LAST = MAP_BUTTON_THUMB_RIGHT,
    MAP_AXIS_INDEX_FIRST,
    MAP_AXIS_LEFT_X = MAP_AXIS_INDEX_FIRST, // leftx
    MAP_AXIS_LEFT_Y,                        // lefty
    MAP_AXIS_RIGHT_X,                       // rightx
    MAP_AXIS_RIGHT_Y,                       // righty
    MAP_AXIS_TRIGGER_LEFT,                  // lefttrigger
    MAP_AXIS_TRIGGER_RIGHT,                 // righttrigger
    MAP_AXIS_INDEX_LAST = MAP_AXIS_TRIGGER_RIGHT,
    MAP_POLAR_AXIS_FIRST,
    MAP_AXIS_LEFT_X_LEFT = MAP_POLAR_AXIS_FIRST, // -leftx
    MAP_AXIS_LEFT_X_RIGHT,                       // +leftx
    MAP_AXIS_LEFT_Y_UP,                          // -lefty
    MAP_AXIS_LEFT_Y_DOWN,                        // +lefty
    MAP_AXIS_RIGHT_X_LEFT,                       // -rightx
    MAP_AXIS_RIGHT_X_RIGHT,                      // +rightx
    MAP_AXIS_RIGHT_Y_UP,                         // -righty
    MAP_AXIS_RIGHT_Y_DOWN,                       // +righty
    MAP_POLAR_AXIS_LAST = MAP_AXIS_RIGHT_Y_DOWN,
    MAP_HAT_INDEX_FIRST,
    MAP_HAT_LEFT = MAP_HAT_INDEX_FIRST, // dpleft
    MAP_HAT_RIGHT,                      // dpright
    MAP_HAT_UP,                         // dpup
    MAP_HAT_DOWN,                       // dpdown
    MAP_HAT_INDEX_LAST = MAP_HAT_DOWN,
} Mapping;

typedef enum {
    BUTTON_A,
    BUTTON_B,
    BUTTON_X,
    BUTTON_Y,
    BUTTON_START,
    BUTTON_SELECT,
    BUTTON_GUIDE,
    BUTTON_BUMPER_LEFT,
    BUTTON_BUMPER_RIGHT,
    BUTTON_THUMB_LEFT,
    BUTTON_THUMB_RIGHT,
    NUM_BUTTONS,
} Gamepad_Button;

typedef enum {
    AXIS_LEFT_X,
    AXIS_LEFT_Y,
    AXIS_RIGHT_X,
    AXIS_RIGHT_Y,
    AXIS_TRIGGER_LEFT,
    AXIS_TRIGGER_RIGHT,
    NUM_AXES,
} Gamepad_Axis;

typedef enum {
    HAT_UP,
    HAT_RIGHT,
    HAT_DOWN,
    HAT_LEFT,
    NUM_HAT_VALUES,
} Gamepad_Hat;

enum {
    NONPOLAR,
    POLAR_POSITIVE,
    POLAR_NEGATIVE,
};

// NOTE: For now, any gamepad with a button index > 32 or axis index > 32  won't be
// supported
typedef struct {
    Mapping axes[3][32];
    Mapping buttons[32];
    Mapping hat[4];
} Gamepad_Map;

typedef struct {
    bool buttons[NUM_BUTTONS], hat[NUM_HAT_VALUES];
    // u32 buttons, hat; TODO: use bit set instead
    f32 axes[NUM_AXES];
} Gamepad_State;

const char* get_name_from_mapping(Mapping mapping);
Mapping get_mapping_from_name(char* name);
bool find_gamepad_mapping(char* guid, Gamepad_Map* map);

EXTERN void (*const init_gamepad_system)(void);
EXTERN void (*const shutdown_gamepad_system)(void);
EXTERN bool (*const open_gamepad)(void);
// EXTERN bool (*const is_gamepad_connected)(void);
EXTERN char* (*const get_gamepad_name)(void);
EXTERN bool (*const get_gamepad_state)(Gamepad_State* out_state);
// TODO: Use floating point for paramters
EXTERN bool (*const set_gamepad_rumble)(f32 left_motor, f32 right_motor);

// }}}

// :sound {{{
#define SOUND_RES_SIGNED (1 << 7)

enum {
    SOUND_RES_U8 = 8,
    SOUND_RES_S8 = 8 | SOUND_RES_SIGNED,
    SOUND_RES_U16 = 16,
    SOUND_RES_S16 = 16 | SOUND_RES_SIGNED,
    SOUND_RES_U24 = 24,
    SOUND_RES_S24 = 24 | SOUND_RES_SIGNED,
    SOUND_RES_F32 = 32,
};

typedef struct {
    int num_channels, sample_rate, bit_format;
} Sound_Spec;

EXTERN bool (*const init_sound)(void);
EXTERN bool (*const set_sound_spec)(Sound_Spec* spec);
EXTERN size_t (*const get_sound_buffer_size)(void);
EXTERN size_t (*const write_sound)(void* stream_buffer, size_t bufsize);
EXTERN void (*const shutdown_sound)(void);
// }}}

// :thread {{{
typedef void* Mutex;

EXTERN Mutex (*const create_mutex)(void);
EXTERN void (*const lock_mutex)(Mutex mutex);
EXTERN void (*const unlock_mutex)(Mutex mutex);
EXTERN bool (*const try_lock_mutex)(Mutex mutex);
EXTERN void (*const destroy_mutex)(Mutex mutex);
// typedef uintptr_t ThreadID;
// typedef i32 (*Thread_Proc)(void* arg);
// EXTERN ThreadID (*const spawn_thread)(Thread_Proc, void* arg);
// EXTERN void (*const join_thread)(ThreadID thread);
// EXTERN void (*const destroy_thread)(ThreadID thread);
// }}}

// :keys {{{
// If too long, put in keys.h
#define KEY_BACKSPACE 0x08
#define KEY_TAB       0x09
#define KEY_RETURN    0x0d
#define KEY_ESCAPE    0x1b
#define KEY_SPACE     0x20
#define KEY_PAGE_UP   0x21
#define KEY_PAGE_DOWN 0x22
#define KEY_END       0x23
#define KEY_HOME      0x24
#define KEY_LEFT      0x25
#define KEY_UP        0x26
#define KEY_RIGHT     0x27
#define KEY_DOWN      0x28
#define KEY_A         ((u32)'A')
#define KEY_B         ((u32)'B')
#define KEY_C         ((u32)'C')
#define KEY_D         ((u32)'D')
#define KEY_E         ((u32)'E')
#define KEY_F         ((u32)'F')
#define KEY_G         ((u32)'G')
#define KEY_H         ((u32)'H')
#define KEY_I         ((u32)'I')
#define KEY_J         ((u32)'J')
#define KEY_K         ((u32)'K')
#define KEY_L         ((u32)'L')
#define KEY_M         ((u32)'M')
#define KEY_N         ((u32)'N')
#define KEY_O         ((u32)'O')
#define KEY_P         ((u32)'P')
#define KEY_Q         ((u32)'Q')
#define KEY_R         ((u32)'R')
#define KEY_S         ((u32)'S')
#define KEY_T         ((u32)'T')
#define KEY_U         ((u32)'U')
#define KEY_V         ((u32)'V')
#define KEY_W         ((u32)'W')
#define KEY_X         ((u32)'X')
#define KEY_Y         ((u32)'Y')
#define KEY_Z         ((u32)'Z')
enum {
    // mods
    KEYMOD_CONTROL = (1 << 0),
    KEYMOD_ALT = (1 << 1),
    KEYMOD_SHIFT = (1 << 2),
    KEYMOD_NUM_LOCK = (1 << 3),
    KEYMOD_CAPS_LOCK = (1 << 4),
};
// }}}
#ifdef __cplusplus
}
#endif
#endif
