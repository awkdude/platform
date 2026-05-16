#include "util.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// log {{{

void (*logger_func)(int level, const char* file, int line, const char* funcname,
                    const char* fmt, ...) = default_logger_func;
void
default_logger_func(int level, const char* file, int line, const char* funcname,
                    const char* fmt, ...) {
    time_t t = time(NULL);
    char time_str[16];
    const char* type_str;
    switch (level) {
    case LOGLEVEL_DEBUG:
#if !defined(_DEBUG)
        return;
#endif
        type_str = CC_GREEN "DEBUG" CC_NORMAL;
        break;
    case LOGLEVEL_INFO: type_str = CC_BLUE "INFO " CC_NORMAL; break;
    case LOGLEVEL_WARNING: type_str = CC_YELLOW "WARN " CC_NORMAL; break;
    case LOGLEVEL_ERROR: type_str = CC_RED "ERROR" CC_NORMAL; break;
    case LOGLEVEL_FATAL: type_str = CC_MAGENTA "FATAL" CC_NORMAL; break;
    }
    strftime(time_str, sizeof(time_str), "%T", localtime(&t));
    fprintf(stderr, "[%s] --- [%s] [%s:%d:%s()] ", type_str, time_str, file, line,
            funcname);
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
    if (level == LOGLEVEL_FATAL) abort();
}
// }}}

// allocator {{{
void
align_forward(size_t* offset, size_t alignment) {
    assert(is_power_of_2(alignment));

    size_t modulo = *offset & (alignment - 1);
    if (modulo != 0) *offset += alignment - modulo;
}

u8*
bump_allocator_proc(void* alloc_data, Allocator_Mode mode, size_t alloc_size,
                    size_t alignment, u8* old_memory, size_t old_size) {
    Bump_Allocator* bump_allocator = (Bump_Allocator*)alloc_data;
    assert(bump_allocator != NULL || bump_allocator->memory != NULL);
    u8* out_ptr = NULL;
    switch (mode) {
    case ALLOC_MODE_ALLOC: {
        align_forward(&bump_allocator->curr_offset, alignment);
        size_t bytes_remaining = bump_allocator->capacity - bump_allocator->curr_offset;
        if (bytes_remaining < alloc_size) return NULL;
        out_ptr = &bump_allocator->memory[bump_allocator->curr_offset];
        bump_allocator->prev_offset = bump_allocator->curr_offset;
        bump_allocator->curr_offset += alloc_size;
        memset(out_ptr, 0, alloc_size);

        bytes_remaining = bump_allocator->capacity - bump_allocator->curr_offset;
        LOG_DEBUG("Bump curr_offset: %dB / %dB (%d bytes left)",
                  bump_allocator->curr_offset, bump_allocator->capacity, bytes_remaining);
        break;
    }
    case ALLOC_MODE_FREE_ALL: {
        bump_allocator->curr_offset = 0;
        break;
    }
    default: assert(false);
    }
    return out_ptr;
}

void
bump_allocator_init(Bump_Allocator* ba, u8* buffer, size_t capacity) {
    assert(capacity % 8 == 0);
    ba->memory = buffer;
    ba->capacity = capacity;
    ba->curr_offset = 0;
    ba->prev_offset = 0;
    ba->allocator.data = (void*)ba;
    ba->allocator.proc = bump_allocator_proc;
}

u8*
libc_proc(void* alloc_data, Allocator_Mode mode, size_t alloc_size, size_t aligment,
          u8* old_memory, size_t old_size) {
    switch (mode) {
    case ALLOC_MODE_ALLOC: {
        u8* ptr = (u8*)calloc(alloc_size, 1);
        // memset(ptr, 0, alloc_size);
        return ptr;
    }
    case ALLOC_MODE_RESIZE: {
        return (u8*)realloc(old_memory, alloc_size);
    }
    case ALLOC_MODE_FREE: {
        free(old_memory);
        break;
    }
    default: assert(false);
    }
    return NULL;
}
const Allocator LIBC_ALLOCATOR = {NULL, libc_proc};

u8*
mem_alloc(Allocator allocator, size_t alloc_size) {
    if (allocator.proc == NULL) {
        LOG_FATAL("NO ALLOCATOR PROCEDURE!");
    }
    return allocator.proc(allocator.data, ALLOC_MODE_ALLOC, alloc_size, DEFAULT_ALIGNMENT,
                          NULL, 0);
}

u8*
mem_realloc(Allocator allocator, u8* ptr, size_t size) {
    return allocator.proc(allocator.data, ALLOC_MODE_RESIZE, size, DEFAULT_ALIGNMENT, ptr,
                          0);
}

void
mem_free(Allocator allocator, u8* ptr) {
    allocator.proc(allocator.data, ALLOC_MODE_FREE, 0, 0, ptr, 0);
}

void
mem_free_all(Allocator allocator) {
    allocator.proc(allocator.data, ALLOC_MODE_FREE_ALL, 0, 0, NULL, 0);
}
// }}}

// mem {{{

i64
get_file_size(FILE* file) {
    long old_pos = ftell(file), size;
    fseek(file, 0, SEEK_END);
    size = ftell(file);
    fseek(file, old_pos, SEEK_SET);
    return (i64)size;
}

bool
is_filepath_extension_eq(char* path, const char* desired_ext_str) {
    char* ext_str;
    if (path == NULL || desired_ext_str == NULL) return false;
    ext_str = strrchr(path, '.');
    if (ext_str == NULL || ext_str[1] == '\0') return false;
    return strcmp(&ext_str[1], desired_ext_str) == 0;
}
// }}}

// string {{{

char*
strzcat(char* dest, const char* src) {
    strcpy(&dest[strlen(dest) + 1], src);
    return dest;
}

bool
is_mem_zeroed(void* ptr, size_t size) {
    for (u32 i = 0; i < size; ++i)
        if (((u8*)ptr)[i]) return false;
    return true;
}
// }}}

// dyn array {{{

Dyn_Array
dyn_array_new_cap(Allocator allocator, size_t elem_size, size_t capacity) {
    Dyn_Array arr = {0};
    u8* data = mem_alloc(allocator, capacity * elem_size);
    if (data != NULL) {
        arr.allocator = allocator;
        arr.data = data;
        arr.len = 0;
        arr.capacity = capacity;
        arr.elem_size = elem_size;
    }
    return arr;
}

void
dyn_array_unordered_remove(Dyn_Array* arr, size_t index) {
    if (index < arr->len) {
        --arr->len;
        if (index != arr->len) {
            memcpy(&arr->data[index * arr->elem_size],
                   &arr->data[arr->len * arr->elem_size], arr->elem_size);
        }
    }
}
void
dyn_array_pop(Dyn_Array* arr, void* elem_out) {
    if (arr->len != 0) {
        --arr->len;
        if (elem_out != NULL) {
            memcpy(&arr->data[arr->len], elem_out, arr->elem_size);
        }
    }
}

void
dyn_array_set(Dyn_Array* arr, size_t index, void* elem) {
    if (index < arr->len) {
        memcpy(&arr->data[index * arr->elem_size], elem, arr->elem_size);
    }
}

u8*
dyn_array_get(Dyn_Array* arr, size_t index) {
    return (index < arr->len) ? &arr->data[index * arr->elem_size] : NULL;
}

void
dyn_array_push(Dyn_Array* arr, void* elem) {
    if (arr->len >= arr->capacity) {
        size_t new_capacity = arr->capacity * 2;
        u8* new_data =
            mem_realloc(arr->allocator, (u8*)arr->data, new_capacity * arr->elem_size);
        if (new_data == NULL) return;
        arr->capacity = new_capacity;
        arr->data = new_data;
    }
    memcpy(&arr->data[arr->len++ * arr->elem_size], elem, arr->elem_size);
}
// }}}

// math {{{

i32
next_power_of_2(i32 n) {
    i32 power;
    for (power = 1; power < n; power <<= 1);
    return power;
}

bool
point_in_rect_wh(Vec2 pt, Rect rect) {
    return pt.x >= rect.x && pt.x <= (rect.x + rect.w) && pt.y >= rect.y &&
           pt.y <= (rect.y + rect.h);
}

Rect rect_from_centered(Rect rc);

Rect
bounds_to_rect(Bounds bounds) {
    // FIXME: x1 might be less than x0
    i32 temp;
    if (bounds.x1 < bounds.x0) {
        temp = bounds.x0;
        bounds.x0 = bounds.x1;
        bounds.x1 = temp;
    }
    if (bounds.y1 < bounds.y0) {
        temp = bounds.y0;
        bounds.y0 = bounds.y1;
        bounds.y1 = temp;
    }
    Rect r;
    r.x = bounds.x0;
    r.y = bounds.y0;
    r.w = bounds.x1 - bounds.x0;
    r.h = bounds.y1 - bounds.y0;
    return r;
}

Bounds
rect_to_bounds(Rect rect) {
    Bounds b;
    b.x0 = rect.x;
    b.y0 = rect.y;
    b.x1 = rect.x + rect.w;
    b.y1 = rect.y + rect.h;
    return b;
}

Rect
rect_from_centered(Rect rc) {
    Rect r;
    r.x = rc.x - rc.w / 2;
    r.y = rc.y - rc.h / 2;
    r.w = rc.w;
    r.h = rc.h;
    return r;
}

f32
normalize_to_range(f32 value, f32 mini, f32 maxi, f32 minf, f32 maxf) {
    return ((value - mini) / (maxi - mini)) * (maxf - minf) + minf;
}

bool
is_power_of_2(size_t n) {
    return (n & (n - 1)) == 0;
}

Vec2f
normalize_vec_to_bounds(Vec2 in, Bounds in_bounds, Bounds out_bounds) {
    return (Vec2f){
        .x = normalize_to_range((f32)in.x, (f32)in_bounds.x0, (f32)in_bounds.x1,
                                (f32)out_bounds.x0, (f32)out_bounds.x1),
        .y = normalize_to_range((f32)in.y, (f32)in_bounds.y0, (f32)in_bounds.y1,
                                (f32)out_bounds.y0, (f32)out_bounds.y1),
    };
}
// }}}

// iterator {{{

bool
split_iter_next(Split_Iter* iter, char* buf) {
    if (iter->str == NULL || iter->str[iter->start] == '\0') return false;
    int c;
    for (c = iter->start; iter->str[c] != iter->delimiter && iter->str[c] != '\0'; ++c);
    memcpy(buf, &iter->str[iter->start], (size_t)(c - iter->start));
    buf[c - iter->start] = '\0';
    iter->start = c + 1;
    return true;
}
// }}}

// bit array {{{
void
bitarray_modify(u8* bit_array, u32 bit_idx, bool state) {
    size_t byte_idx = bit_idx / 8;
    u8 bit = bit_idx % 8;

    if (state) bit_array[byte_idx] |= (1 << bit);
    else bit_array[byte_idx] &= (u8) ~(1 << bit);
}

void
bitarray_toggle(u8* bit_array, u32 bit_idx) {
    size_t byte_idx = bit_idx / 8;
    u8 bit = bit_idx % 8;

    bit_array[bit_idx / 8] ^= (1 << bit);
}

bool
bitarray_test(u8* bit_array, u32 bit_idx) {
    size_t byte_idx = bit_idx / 8;
    u8 bit = bit_idx % 8;

    return (bit_array[byte_idx] & (1 << bit)) != 0;
}

char*
bitarray_print(u8* bit_array, size_t bit_size) {
    // NOTE: Not thread-safe
    static char buffer[256];
    for (int i = 0; i < bit_size; ++i) {
        char bit_char = bitarray_test(bit_array, i) ? '1' : '0';
        buffer[255 - i] = bit_char;
    }
    return buffer;
}
// }}}
