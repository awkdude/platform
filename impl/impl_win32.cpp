#define IN_PLATFORM
#include "../platform.h"
#include <assert.h>
#include <shobjidl.h>
#include <string.h>
#include <windows.h>
#include <windowsx.h>
#include <xinput.h>

extern "C" {
HWND window_handle;
}

wchar_t*
clone_byte_to_wide_string(Allocator allocator, char* byte_string) {
    size_t string_len = strlen(byte_string);
    size_t alloc_size = (string_len + 1) * 2;
    wchar_t* buffer = reinterpret_cast<wchar_t*>(mem_alloc(allocator, alloc_size));
    memset(buffer, 0, alloc_size);
    MultiByteToWideChar(CP_UTF8, 0, byte_string, (int)string_len, buffer, alloc_size);
    return buffer;
}

char*
clone_wide_to_byte_string(Allocator allocator, wchar_t* wide_string) {
    size_t wide_string_len = wcslen(wide_string);
    size_t alloc_size = wide_string_len + 1;
    char* buffer = reinterpret_cast<char*>(mem_alloc(allocator, alloc_size));
    memset(buffer, 0, alloc_size);
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide_string, (int)wide_string_len,
                        buffer, (int)alloc_size, NULL, NULL);
    return buffer;
}

void
win32_set_window_title(char* title) {
    SetWindowTextA(window_handle, title);
}

u64
win32_get_file_last_modify_time(char* path) {
    WIN32_FIND_DATA find_data;
    FILETIME last_modify_time;
    ULARGE_INTEGER output;
    FindFirstFileA(path, &find_data);
    last_modify_time = find_data.ftLastWriteTime;
    output.LowPart = last_modify_time.dwLowDateTime;
    output.HighPart = last_modify_time.dwHighDateTime;
    return output.QuadPart;
}

u64
win32_system_time_usec(void) {
    LARGE_INTEGER performance_count, frequency;
    QueryPerformanceCounter(&performance_count);
    QueryPerformanceFrequency(&frequency);
    return (u64)((f32)performance_count.QuadPart /
                 ((f32)frequency.QuadPart / 1000000.0f));
}

struct {
    HANDLE handle;
    WIN32_FIND_DATA find_data;
    bool valid;
} win32_dir_iter;

Dir_Iterator*
win32_open_directory(char* _dir_path) {
    char dir_path[MAX_FILENAME_LEN];
    strcpy(dir_path, _dir_path);
    // Assume that /* wasn't added
    LOG_DEBUG("In open");
    if (strstr(dir_path, "/*") == NULL && strstr(dir_path, "\\*") == NULL)
        strcat(dir_path, "/*");
    win32_dir_iter.handle = FindFirstFileA(dir_path, &win32_dir_iter.find_data);
    if (win32_dir_iter.handle != INVALID_HANDLE_VALUE) {
        win32_dir_iter.valid = true;
    } else {
        win32_dir_iter.valid = false;
        win32_dir_iter.handle = NULL;
    }
    return (Dir_Iterator*)win32_dir_iter.handle;
}

bool
win32_read_directory(Dir_Iterator* dir_handle, Dir_Entry* dir_entry) {
    if (dir_handle == NULL || !win32_dir_iter.valid) return false;
    strcpy(dir_entry->path, win32_dir_iter.find_data.cFileName);
    dir_entry->is_dir =
        (win32_dir_iter.find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
    win32_dir_iter.valid =
        FindNextFileA(win32_dir_iter.handle, &win32_dir_iter.find_data);
    return true;
}

void
win32_close_directory(Dir_Iterator* dir_handle) {
    FindClose((HANDLE)dir_handle);
}

void*
win32_load_dynlib(char* path) {
    return (void*)LoadLibraryA(path);
}
void*
win32_dynlib_lookup(void* lib, char* symbol_name) {
    return (void*)GetProcAddress((HMODULE)lib, symbol_name);
}
void
win32_unload_dynlib(void* lib) {
    FreeLibrary((HMODULE)lib);
}

bool
win32_set_gamepad_rumble(f32 left_motor, f32 right_motor) {
    XINPUT_VIBRATION vibration;
    left_motor = CLAMP(left_motor, 0.0f, 1.0f);
    right_motor = CLAMP(right_motor, 0.0f, 1.0f);
    vibration.wLeftMotorSpeed = (DWORD)(left_motor * (f32)UINT16_MAX);
    vibration.wRightMotorSpeed = (DWORD)(right_motor * (f32)UINT16_MAX);
    XInputSetState(0, &vibration);
    return false;
}

bool
win32_open_file_dialog(Allocator allocator, char* start_path, Filter filters[],
                       size_t num_filters, int flags,
                       Open_File_Dialog_Result* ofd_result) {
    CoInitialize(NULL);
    IFileOpenDialog* ifile_open_dialog;
    IShellItemArray* shell_item_array;
    HRESULT result =
        CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_ALL, IID_IFileOpenDialog,
                         reinterpret_cast<LPVOID*>(&ifile_open_dialog));
    if (!SUCCEEDED(result)) {
        return false;
    }
    u32 fos = 0;
    if ((flags & FILE_DIALOG_MULTIPLE_FILES) != 0) {
        fos |= FOS_ALLOWMULTISELECT;
    }
    if ((flags & FILE_DIALOG_DIRECTORIES_ONLY) != 0) {
        fos |= FOS_PICKFOLDERS;
    }
    ifile_open_dialog->SetOptions(fos);
    if (start_path != NULL) {
        // TODO:
    }
    const wchar_t* default_title =
        ((flags & FILE_DIALOG_DIRECTORIES_ONLY) != 0) ? L"Select Folder" : L"Select File";
    ifile_open_dialog->SetTitle(default_title);
    COMDLG_FILTERSPEC filter_spec_array[16];
    assert(num_filters <= ARRAY_LEN(filter_spec_array));
    for (size_t i = 0; i < num_filters; ++i) {
        COMDLG_FILTERSPEC filter_spec;
        filter_spec.pszName = clone_byte_to_wide_string(allocator, filters[i].name);
        filter_spec.pszSpec = clone_byte_to_wide_string(allocator, filters[i].pattern);
        filter_spec_array[i] = filter_spec;
    }
    ifile_open_dialog->SetFileTypes(num_filters, filter_spec_array);

    result = ifile_open_dialog->Show(NULL);
    if (!SUCCEEDED(result)) {
        LOG_DEBUG("error after IFileOpenDialog->Show()");
        return false;
    }
    result = ifile_open_dialog->GetResults(&shell_item_array);
    if (!SUCCEEDED(result)) {
        LOG_DEBUG("error after IFileOpenDialog->GetResults()");
        return false;
    }
    DWORD num_items;
    shell_item_array->GetCount(&num_items);
    ofd_result->paths = (char**)mem_alloc(allocator, num_items * sizeof(char*));
    ofd_result->count = (size_t)num_items;

    LOG_DEBUG("Item count: %d", num_items);
    for (DWORD i = 0; i < num_items; ++i) {
        IShellItem* item;
        wchar_t* name;
        shell_item_array->GetItemAt(i, &item);
        item->GetDisplayName(SIGDN_FILESYSPATH, &name);
        // wprintf(L"%d: %s\n", i, name);
        // printf("%d: %s\n", i, clone_wide_to_byte_string(allocator, name));
        ofd_result->paths[i] = clone_wide_to_byte_string(allocator, name);
    }
    ifile_open_dialog->Release();
    return true;
}

extern "C" {
void (*const set_window_title)(char* title) = win32_set_window_title;
u64 (*const get_file_last_modify_time)(char* path) = win32_get_file_last_modify_time;
u64 (*const system_time_usec)(void) = win32_system_time_usec;
Dir_Iterator* (*const open_directory)(char* dir_path) = win32_open_directory;
bool (*const read_directory)(Dir_Iterator* dir_handle,
                             Dir_Entry* dir_entry) = win32_read_directory;
void (*const close_directory)(Dir_Iterator* dir_handle) = win32_close_directory;
bool (*const set_gamepad_rumble)(f32 left_motor,
                                 f32 right_motor) = win32_set_gamepad_rumble;
void* (*const load_dynlib)(char* path) = win32_load_dynlib;
void* (*const dynlib_lookup)(void* lib, char* symbol_name) = win32_dynlib_lookup;
void (*const unload_dynlib)(void* lib) = win32_unload_dynlib;
bool (*const open_file_dialog)(Allocator allocator, char* path, Filter filters[],
                               size_t num_filters, int flags,
                               Open_File_Dialog_Result* result) = win32_open_file_dialog;
}
