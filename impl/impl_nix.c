#define _XOPEN_SOURCE
#define _DEFAULT_SOURCE
#include "../platform.h"
#include <assert.h>
#include <dirent.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

// :system
u64
nix_system_time_usec(void) {
    struct timespec ts;
    assert(clock_gettime(CLOCK_MONOTONIC, &ts) != -1);
    return (u64)ts.tv_sec * 1000000 + (u64)ts.tv_nsec / 1000;
}

// :directory
char*
nix_get_current_directory(char* buffer) {
    return getcwd(buffer, MAX_PATH_LEN);
}

Dir_Iterator*
nix_open_directory(char* dir_path) {
    return (Dir_Iterator*)opendir(dir_path);
}

bool
nix_read_directory(Dir_Iterator* dir_handle, Dir_Entry* dir_entry) {
    struct dirent* d;
    if (dir_handle == 0 || dir_entry == NULL) return false;
    d = readdir((DIR*)dir_handle);
    if (d == NULL) return false;
    strcpy(dir_entry->path, d->d_name);
    dir_entry->is_dir = (d->d_type == DT_DIR);
    return true;
}

void
nix_close_directory(Dir_Iterator* dir_handle) {
    closedir((DIR*)dir_handle);
}

bool
nix_change_directory(char* dir_path) {
    return !chdir(dir_path);
}

u64
nix_get_file_last_modify_time(char* path) {
    struct stat stat_s;
    if (stat(path, &stat_s) != 0) return 0;
    return (u64)stat_s.st_mtime;
}

int
nix_pipe_command(char* command_input, char* command_output, size_t command_output_len) {
    FILE* pipe_stream = popen(command_input, "r");
    fread(command_output, 1, command_output_len, pipe_stream);
    return pclose(pipe_stream);
}

// :dll
void*
nix_load_dynlib(char* path) {
    void* ret = dlopen(path, RTLD_NOW);
    if (ret == NULL) LOG_ERROR("%s", dlerror());
    return ret;
}

void*
nix_dynlib_lookup(void* lib, char* symbol_name) {
    return dlsym(lib, symbol_name);
}

void
nix_unload_dynlib(void* lib) {
    dlclose(lib);
}

// :thread
Mutex
nix_create_mutex(void) {
    pthread_mutex_t* mutex_ptr = (pthread_mutex_t*)calloc(1, sizeof(pthread_mutex_t));
    pthread_mutex_init(mutex_ptr, NULL);
    return (Mutex)mutex_ptr;
}

void
nix_lock_mutex(Mutex mutex) {
    pthread_mutex_lock((pthread_mutex_t*)mutex);
}

void
nix_unlock_mutex(Mutex mutex) {
    pthread_mutex_unlock((pthread_mutex_t*)mutex);
}

bool
nix_try_lock_mutex(Mutex mutex) {
    return pthread_mutex_trylock((pthread_mutex_t*)mutex) == 0;
}

void
nix_destroy_mutex(Mutex mutex) {
    pthread_mutex_destroy((pthread_mutex_t*)mutex);
}

// typedef struct {
//     Thread_Proc proc;
//     void* arg;
// } Thread_Arg;
// static void* pthread_thread_routine(Thread_Proc proc, void* arg) {
//     return (void*)(long)proc(arg);
// }
//
// ThreadID nix_spawn_thread(Thread_Proc proc, void* arg) {
//     // FIXME:
//     pthread_t pthread;
//     if(pthread_create(&pthread, NULL, pthread_thread_routine, arg) != 0) {
//         return (ThreadID)NULL;
//     }
//     return (ThreadID)pthread;
// }
//
// void nix_join_thread(ThreadID thread) {
//     // FIXME: Get return value
//     pthread_join((pthread_t)thread, NULL);
// }
//
// void nix_destroy_thread(ThreadID thread) {
//     // TODO:
// }

// :def
u64 (*const system_time_usec)(void) = nix_system_time_usec;
char* (*const get_current_directory)(char* buffer) = nix_get_current_directory;
Dir_Iterator* (*const open_directory)(char* dir_path) = nix_open_directory;
bool (*const read_directory)(Dir_Iterator* dir_handle, Dir_Entry*) = nix_read_directory;
void (*const close_directory)(Dir_Iterator* dir_handle) = nix_close_directory;
bool (*const change_directory)(char* dir_path) = nix_change_directory;
u64 (*const get_file_last_modify_time)(char* path) = nix_get_file_last_modify_time;
int (*const pipe_command)(char* command_input, char* command_output,
                          size_t command_output_len) = nix_pipe_command;
void* (*const load_dynlib)(char* path) = nix_load_dynlib;
void* (*const dynlib_lookup)(void* lib, char* symbol_name) = nix_dynlib_lookup;
void (*const unload_dynlib)(void* lib) = nix_unload_dynlib;
Mutex (*const create_mutex)(void) = nix_create_mutex;
void (*const lock_mutex)(Mutex mutex) = nix_lock_mutex;
void (*const unlock_mutex)(Mutex mutex) = nix_unlock_mutex;
bool (*const try_lock_mutex)(Mutex mutex) = nix_try_lock_mutex;
void (*const destroy_mutex)(Mutex mutex) = nix_destroy_mutex;
// ThreadID (*const spawn_thread)(Thread_Proc, void* arg) = nix_spawn_thread;
// void (*const join_thread)(ThreadID thread) = nix_join_thread;
// void (*const destroy_thread)(ThreadID thread) = nix_destroy_thread;
