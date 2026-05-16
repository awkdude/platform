#ifndef UTIL_H
#define UTIL_H

#if defined(__cplusplus)
extern "C" {
#endif

#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef uint8_t u8;
typedef int8_t i8;
typedef uint16_t u16;
typedef int16_t i16;
typedef uint32_t u32;
typedef int32_t i32, fp32;
typedef uint64_t u64;
typedef int64_t i64;
typedef float f32;
typedef double f64;
typedef long double f128;

// NOTE: byte order depends on platform
typedef uint32_t Color4b;

// ring buffer {{{
typedef struct {
    u8* buffer;
    u32 head, tail;
    u32 buf_size;
    bool full;
} RingBuffer;
// }}}

// iterator {{{
typedef struct {
    char* str;
    int start;
    char delimiter;
} Split_Iter;

bool split_iter_next(Split_Iter* iter, char* buf);
// }}}

// math {{{
#define BOUNDS(x0, y0, x1, y1) ((Bounds){x0, y0, x1, y1})

#define ABS_VALUE(n)           ((n) < 0 ? -(n) : (n))
#define MIN_VALUE(x, y)        ((x) < (y) ? (x) : (y))
#define MAX_VALUE(x, y)        ((x) > (y) ? (x) : (y))
#define IN_RANGE(n, x, y)      ((n) >= (x) && (n) < (y))
#define IN_RANGE_INCL(n, x, y) ((n) >= (x) && (n) <= (y))
#define ARRAY_LEN(arr)         (sizeof(arr) / sizeof(arr[0]))
#define BITS_TO_BYTES(n)       ((((n) / 8) < 1) ? ((n) / 8 + 1) : ((n) / 8))
#define MATH_PI                3.141592f
#define MATH_TAU               (2.0f * (float)MATH_PI)

#define CLAMP(n, x, y) ((n) < (x) ? (x) : ((n) > (y) ? (y) : (n)))

typedef struct {
    i32 x, y;
} Vec2;

typedef struct {
    f32 x, y;
} Vec2f;

typedef struct {
    i32 x, y, w, h;
} Rect;

typedef struct {
    i32 x0, y0, x1, y1;
} Bounds;

typedef struct Bounds3f {
    f32 x0, y0, z0, x1, y1, z1;
} Bounds3f;

i32 next_power_of_2(i32 n);

bool point_in_rect_wh(Vec2 pt, Rect rect);

Rect rect_from_centered(Rect rc);

Rect bounds_to_rect(Bounds bounds);

Bounds rect_to_bounds(Rect rect);

Rect rect_from_centered(Rect rc);

f32 normalize_to_range(f32 value, f32 mini, f32 maxi, f32 minf, f32 maxf);

Vec2f normalize_vec_to_bounds(Vec2 in, Bounds in_bounds, Bounds out_bounds);

bool is_power_of_2(size_t n);

// }}}

// log {{{
#define CC_NORMAL  "\x1B[0m"
#define CC_RED     "\x1B[31m"
#define CC_GREEN   "\x1B[32m"
#define CC_YELLOW  "\x1B[33m"
#define CC_BLUE    "\x1B[34m"
#define CC_MAGENTA "\x1B[35m"
#define CC_CYAN    "\x1B[36m"
#define CC_WHITE   "\x1B[37m"
typedef enum {
    LOGLEVEL_DEBUG,
    LOGLEVEL_INFO,
    LOGLEVEL_WARNING,
    LOGLEVEL_ERROR,
    LOGLEVEL_FATAL,
} Logger_Level;

/*EXTERN void (*logger_func)(int level, const char* file, int line, const char*
 * funcname,*/
/*                           const char* fmt, ...);*/

#define LOG_DEBUG(...)                                                                   \
    logger_func(LOGLEVEL_DEBUG, __FILE__, __LINE__, __FUNCTION__, __VA_ARGS__)
#define LOG_INFO(...)                                                                    \
    logger_func(LOGLEVEL_INFO, __FILE__, __LINE__, __FUNCTION__, __VA_ARGS__)
#define LOG_WARN(...)                                                                    \
    logger_func(LOGLEVEL_WARNING, __FILE__, __LINE__, __FUNCTION__, __VA_ARGS__)
#define LOG_ERROR(...)                                                                   \
    logger_func(LOGLEVEL_ERROR, __FILE__, __LINE__, __FUNCTION__, __VA_ARGS__)
#define LOG_FATAL(...)                                                                   \
    logger_func(LOGLEVEL_FATAL, __FILE__, __LINE__, __FUNCTION__, __VA_ARGS__)

#if !defined stderr
#define stderr stdout
#endif
void default_logger_func(int level, const char* file, int line, const char* funcname,
                         const char* fmt, ...);

extern void (*logger_func)(int level, const char* file, int line, const char* funcname,
                           const char* fmt, ...);
// }}}

// mem {{{
#define KILOBYTES(n) ((n) * 1024)
#define MEGABYTES(n) ((n) * 1024 * 1024)
#define GIGABYTES(n) ((n) * 1024 * 1024 * 1024)

i64 get_file_size(FILE* file);

static inline u16
byte_swap16(u16 n) {
    return (u16)(n << 8) | (u16)(n >> 8);
}
static inline u32
byte_swap32(u32 n) {
    return (n << 24) | ((n & 0xff00) << 8) | ((n & 0xff0000) >> 8) | (n >> 24);
}
static inline u64
byte_swap64(u64 n) {
    return (n << 56) | ((n & 0xff00) << 40) | ((n & 0xff0000) << 24) |
           ((n & 0xff000000) << 8) | ((n >> 8) & 0xff000000) | ((n >> 24) & 0xff0000) |
           ((n >> 40) & 0xff00) | (n >> 56);
}

bool is_filepath_extension_eq(char* path, const char* desired_ext_str);
// }}}

// bit array {{{
void bitarray_modify(u8* bit_array, u32 bit_idx, bool state);

void bitarray_toggle(u8* bit_array, u32 bit_idx);

bool bitarray_test(u8* bit_array, u32 bit_idx);

char* bitarray_print(u8* bit_array, size_t bit_size);
// }}}

// allocator {{{
#define DEFAULT_ALIGNMENT 16
typedef enum {
    ALLOC_MODE_ALLOC,
    ALLOC_MODE_RESIZE,
    ALLOC_MODE_FREE,
    ALLOC_MODE_FREE_ALL,
} Allocator_Mode;

typedef struct {
    void* data;
    u8* (*proc)(void* data, Allocator_Mode mode, size_t size, size_t alignment,
                u8* old_memory, size_t old_size);
} Allocator;

typedef struct {
    u8* memory;
    size_t capacity, curr_offset, prev_offset;
    Allocator allocator;
} Bump_Allocator;

void align_forward(size_t* offset, size_t alignment);

u8* mem_alloc(Allocator allocator, size_t alloc_size);

u8* mem_realloc(Allocator allocator, u8* ptr, size_t size);

void mem_free(Allocator allocator, u8* ptr);

void mem_free_all(Allocator allocator);

u8* bump_allocator_proc(void* alloc_data, Allocator_Mode mode, size_t alloc_size,
                        size_t alignment, u8* old_memory, size_t old_size);

void bump_allocator_init(Bump_Allocator* ba, u8* buffer, size_t capacity);

u8* libc_proc(void* alloc_data, Allocator_Mode mode, size_t alloc_size, size_t aligment,
              u8* old_memory, size_t old_size);

extern const Allocator LIBC_ALLOCATOR;
// }}}

// string {{{
typedef struct {
    Allocator allocator;
    u8* ptr;
    size_t len;
} String_Builder;

char* strzcat(char* dest, const char* src);

bool is_mem_zeroed(void* ptr, size_t size);
// }}}

// dyn array {{{
typedef struct {
    Allocator allocator;
    u8* data;
    size_t len, capacity, elem_size;
} Dyn_Array;

Dyn_Array dyn_array_new_cap(Allocator allocator, size_t elem_size, size_t capacity);

void dyn_array_unordered_remove(Dyn_Array* dyn_array, size_t index);

u8* dyn_array_get(Dyn_Array* dyn_array, size_t index);

void dyn_array_push(Dyn_Array* dyn_array, void* elem);

void dyn_array_pop(Dyn_Array* dyn_array, void* elem_out);

void dyn_array_set(Dyn_Array* dyn_array, size_t index, void* elem);

u8* dyn_array_get(Dyn_Array* dyn_array, size_t index);
//}}}

// extra {{{
/* clang-format off */
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
static inline u16 to_le16(u16 n) { return byte_swap16(n); }
static inline u32 to_le32(u32 n) { return byte_swap32(n); }
static inline u64 to_le64(u64 n) { return byte_swap64(n); }
static inline u16 to_be16(u16 n) { return n; }
static inline u32 to_be32(u32 n) { return n; }
static inline u64 to_be64(u64 n) { return n; }
#else
static inline u16 to_le16(u16 n) { return n; }
static inline u32 to_le32(u32 n) { return n; }
static inline u64 to_le64(u64 n) { return n; }
static inline u16 to_be16(u16 n) { return byte_swap16(n); }
static inline u32 to_be32(u32 n) { return byte_swap32(n); }
static inline u64 to_be64(u64 n) { return byte_swap64(n); }
#endif
static inline u16 u16_from_le_bytes(u8* bytes) { return to_le16(*(u16*)bytes); }
static inline u16 u16_from_be_bytes(u8* bytes) { return to_be16(*(u16*)bytes); }
static inline u32 u32_from_le_bytes(u8* bytes) { return to_le32(*(u32*)bytes); }
static inline u32 u32_from_be_bytes(u8* bytes) { return to_be32(*(u32*)bytes); }

static inline f32   abs_f32   (f32  n)         { return fabsf(n);     }
static inline f64   abs_f64   (f64  n)         { return fabs(n);      }
// static inline f128  abs_f128  (f128 n)         { return fabsl(n);     }
static inline f32   sqrt_f32  (f32  n)         { return sqrtf(n);     }
static inline f64   sqrt_f64  (f64  n)         { return sqrt(n);      }
// static inline f128  sqrt_f128 (f128 n)         { return sqrtl(n);     }
static inline f32   hypot_f32 (f32 x, f32 y)   { return hypotf(x, y); }
static inline f64   hypot_f64 (f64 x, f64 y)   { return hypot(x, y);  }
// static inline f128  hypot_f128(f128 x, f128 y) { return hypotl(x, y); }
static inline f32   sin_f32  (f32  n)          { return sinf(n);      }
static inline f64   sin_f64  (f64  n)          { return sin(n);       }
// static inline f128  sin_f128 (f128 n)          { return sinl(n);      }
static inline f32   cos_f32  (f32  n)          { return cosf(n);      }
static inline f64   cos_f64  (f64  n)          { return cos(n);       }
// static inline f128  cos_f128 (f128 n)          { return cosl(n);      }
static inline f32   atan_f32 (f32  n)          { return atanf(n);     }
static inline f64   atan_f64 (f64  n)          { return atan(n);      }
// static inline f128  atan_f128(f128 n)          { return atanl(n);     }
/* clang-format on */
// }}}

#if defined(__cplusplus)
}
#endif
#endif
