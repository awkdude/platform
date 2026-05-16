#define _DEFAULT_SOURCE
#include "../platform.h"
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <unistd.h>

void
nix_sleep_usec(u64 microsec) {
    usleep((useconds_t)microsec);
}

// Uses zenity
// NOTE: Won't work with well with UTF-8
bool 
nix_open_file_dialog(Allocator allocator, char* path, Filter filters[], size_t num_filters, int flags, Open_File_Dialog_Result* result) {
    FILE* pipe_stream;
    const size_t BUFFER_SIZE = KILOBYTES(4); 
    char* command_buffer = (char*)calloc(BUFFER_SIZE, 1);
    char* return_buffer = (char*)calloc(BUFFER_SIZE, 1);
    size_t return_buffer_len, num_paths = 0, str_offset = 0;
    strcat(command_buffer, "zenity --file-selection ");
    if ((flags & FILE_DIALOG_DIRECTORIES_ONLY) != 0) strcat(command_buffer, "--directory ");

    if ((flags & FILE_DIALOG_MULTIPLE_FILES) != 0) strcat(command_buffer, "--multiple ");

    for(size_t i = 0; i < num_filters; ++i) {
        // FIXME:
        // sprintf(&command_buffer[strlen(command_buffer)], "--file-filter=%s ", filter);
    }
    if (path != NULL) sprintf(&command_buffer[strlen(command_buffer)], "--filename=%s ", path);

    pipe_stream = popen(command_buffer, "r");
    return_buffer_len = fread(return_buffer, 1, BUFFER_SIZE, pipe_stream);
    pclose(pipe_stream);
    free(command_buffer);
    // If no characters, there was nothing selected
    if (return_buffer_len == 0) return result;

    result->count = 1;
    for(size_t i = 0; i < return_buffer_len; ++i) {
        if(return_buffer[i] == '|')
            ++result->count;
    }
    mem_alloc(allocator, result->count * sizeof(char*));
    size_t i = 0;
    char* token = strtok(return_buffer, "|");
    for(size_t i = 0; token != NULL; ++i) {
        result->paths[i] = mem_alloc(allocator, strlen(token)+1);
        strcpy(result->paths[i], token);
    }
    free(return_buffer);
    return result;
}

bool
nix_save_file_dialog(char* default_filename, char* out_path) {
    // TODO:
    if (out_path == NULL) return false;
    const size_t BUFFER_SIZE = KILOBYTES(4);
    char* command_buffer = (char*)calloc(BUFFER_SIZE, 1);
    strcat(command_buffer, "zenity --file-selection --save ");
    if (default_filename != NULL && default_filename[0] != '\0') {
        strcat(command_buffer, "--filename='");
        strcat(command_buffer, default_filename);
        strcat(command_buffer, "' ");
    }
    LOG_DEBUG("Command: %s", command_buffer);
    int ret_code = pipe_command(command_buffer, out_path, MAX_PATH_LEN);
    free(command_buffer);
    return (ret_code == 0);
}

// :gamepad-evdev
#if defined(IMPL_GAMEPAD)
#include <linux/input.h>
#include <sys/inotify.h>

typedef struct {
    int fd;
    char name[64], guid[33], path[268];
    struct input_absinfo abs_info[ABS_CNT];
    i16 rumble_effect_id;
    Gamepad_Map map;
    i32 key_map[KEY_CNT - BTN_MISC];
    i32 abs_map[ABS_CNT];
    bool has_rumble, connected, dropped;
} Linux_Gamepad;

static Linux_Gamepad linux_gamepad;
static int inotify_fd = -1, watch_fd = -1;

void
evdev_init(void) {
    if (inotify_fd <= 0) {
        inotify_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        if (inotify_fd != -1) {
            watch_fd = inotify_add_watch(inotify_fd, "/dev/input",
                                         IN_CREATE | IN_ATTRIB | IN_DELETE);
        }
        if (watch_fd == -1 || inotify_fd == -1) {
            LOG_WARN("Can't detect gamepad disconnection!");
        }
    }
}

bool
evdev_open_gamepad(void) {
    char pathbuf[268];
    u8 key_bits[KEY_CNT / 8 + 1];
    u8 abs_bits[ABS_CNT / 8 + 1];
    if (linux_gamepad.fd > 0) {
        close(linux_gamepad.fd);
        memset(&linux_gamepad, 0, sizeof(linux_gamepad));
        linux_gamepad.fd = -1;
    }
    for (int event_i = 0; event_i < 32; ++event_i) {
        sprintf(pathbuf, "/dev/input/event%d", event_i);
        int fd = open(pathbuf, O_RDWR | O_NONBLOCK);
        if (fd == -1) continue;

        ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(key_bits)), key_bits);
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs_bits)), abs_bits);
        if (test_bit(key_bits, BTN_GAMEPAD)) {
            // Set stuff
            memset(&linux_gamepad, 0, sizeof(linux_gamepad));
            linux_gamepad.fd = fd;
            ioctl(fd, EVIOCGNAME(sizeof(linux_gamepad.name)), linux_gamepad.name);
            struct input_id id;
            ioctl(fd, EVIOCGID, &id);
            // NOTE: Got GUID generation from glfw source
            if (id.vendor != 0 && id.product != 0 && id.version != 0) {
                sprintf(linux_gamepad.guid,
                        "%02x%02x0000%02x%02x0000%02x%02x0000%02x%02x0000",
                        id.bustype & 0xff, id.bustype >> 8, id.vendor & 0xff,
                        id.vendor >> 8, id.product & 0xff, id.product >> 8,
                        id.version & 0xff, id.version >> 8);
            } else {
                sprintf(linux_gamepad.guid,
                        "%02x%02x0000%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x00",
                        id.bustype & 0xff, id.bustype >> 8, linux_gamepad.name[0],
                        linux_gamepad.name[1], linux_gamepad.name[2],
                        linux_gamepad.name[3], linux_gamepad.name[4],
                        linux_gamepad.name[5], linux_gamepad.name[6],
                        linux_gamepad.name[7], linux_gamepad.name[8],
                        linux_gamepad.name[9], linux_gamepad.name[10]);
            }
            LOG_DEBUG("GUID: %s", linux_gamepad.guid);
            if (!find_gamepad_mapping(linux_gamepad.guid, &linux_gamepad.map)) {
                close(fd);
                continue;
            }
            linux_gamepad.connected = true;
            strcpy(linux_gamepad.path, pathbuf);
            int button_count = 0, axis_count = 0;
            for (u32 code = BTN_MISC; code < KEY_CNT; ++code) {
                i32 value = -1;
                if (test_bit(key_bits, code)) {
                    value = button_count++;
                }
                linux_gamepad.key_map[code - BTN_MISC] = value;
            }
            for (u32 code = 0; code < ABS_CNT; ++code) {
                i32 value = -1;
                if (test_bit(abs_bits, code)) {
                    value = axis_count++;
                }
                linux_gamepad.abs_map[code] = value;
            }

            for (unsigned int i = ABS_X; i < ABS_CNT; ++i) {
                ioctl(fd, EVIOCGABS(i), &linux_gamepad.abs_info[i]);
            }
            linux_gamepad.connected = true;

            struct ff_effect effect;
            effect.type = FF_RUMBLE;
            effect.id = -1;
            if (ioctl(fd, EVIOCSFF, &effect) != -1) {
                linux_gamepad.rumble_effect_id = effect.id;
                linux_gamepad.has_rumble = true;
            }
            char mapping_debug_info[KILOBYTES(4)];
            // Print mappings
            printf("Button mappings:\n");
            for (u32 j = 0; j < ARRAY_LEN(linux_gamepad.map.buttons); ++j) {
                if (linux_gamepad.map.buttons[j] != MAP_NIL)
                    printf("\tb%d -> %s\n", j,
                           get_name_from_mapping(linux_gamepad.map.buttons[j]));
            }
            printf("Axis mappings:\n");
            for (u32 j = 0; j < ARRAY_LEN(linux_gamepad.map.axes[0]); ++j) {
                if (linux_gamepad.map.axes[NONPOLAR][j] != MAP_NIL)
                    printf("\ta%d -> %s\n", j,
                           get_name_from_mapping(linux_gamepad.map.axes[NONPOLAR][j]));
            }
            for (u32 j = 0; j < ARRAY_LEN(linux_gamepad.map.axes[POLAR_NEGATIVE]); ++j) {
                if (linux_gamepad.map.axes[POLAR_NEGATIVE][j] != MAP_NIL)
                    printf(
                        "\t-a%d -> %s\n", j,
                        get_name_from_mapping(linux_gamepad.map.axes[POLAR_NEGATIVE][j]));
            }
            for (u32 j = 0; j < ARRAY_LEN(linux_gamepad.map.axes[POLAR_POSITIVE]); ++j) {
                if (linux_gamepad.map.axes[POLAR_POSITIVE][j] != MAP_NIL)
                    printf(
                        "\t+a%d -> %s\n", j,
                        get_name_from_mapping(linux_gamepad.map.axes[POLAR_POSITIVE][j]));
            }

            printf("Hat mappings:\n");
            for (u32 j = 0; j < ARRAY_LEN(linux_gamepad.map.hat); ++j) {
                if (linux_gamepad.map.hat[j] != MAP_NIL) {
                    i32 code;
                    switch (j) {
                    case HAT_UP: code = 1; break;
                    case HAT_RIGHT: code = 2; break;
                    case HAT_DOWN: code = 4; break;
                    case HAT_LEFT: code = 8; break;
                    }
                    printf("\th0.%d -> %s\n", code,
                           get_name_from_mapping(linux_gamepad.map.hat[j]));
                }
            }
            return true;
        }
        close(fd);
    }
    return false;
}

static bool
did_gamepad_disconnect(void) {
    // Can't detect disconnect
    if (inotify_fd <= 0 || watch_fd <= 0) {
        LOG_DEBUG("NO WATCH");
        return false;
    }
    u8 buffer[16 * 1024];
    ssize_t offset = 0;
    ssize_t size = read(inotify_fd, buffer, sizeof(buffer));
    while (size > offset) {
        struct inotify_event* event = (struct inotify_event*)(buffer + offset);
        offset += (ssize_t)sizeof(struct inotify_event) + event->len;
        char full_path[268];
        if ((event->mask & IN_DELETE) != 0) {
            sprintf(full_path, "/dev/input/%s", event->name);
            if (strcmp(full_path, linux_gamepad.path) == 0) {
                return true;
            }
        }
    }
    return false;
}

bool
evdev_get_gamepad_state(Gamepad_State* out_state) {
    if (did_gamepad_disconnect()) {
        LOG_DEBUG("GAMEPAD DISCONNECTED");
        if (linux_gamepad.fd > 0) {
            close(linux_gamepad.fd);
            memset(&linux_gamepad, 0, sizeof(linux_gamepad));
            linux_gamepad.fd = -1;
        }
        return false;
    }
    if (!linux_gamepad.connected) return false;
    struct input_event event;
    while (read(linux_gamepad.fd, &event, sizeof(event)) > 0) {
        if (event.type == EV_SYN) {
            if (event.code == SYN_DROPPED) {
                linux_gamepad.dropped = true;
            } else if (event.code == SYN_REPORT) {
                linux_gamepad.dropped = false;
            }
        }
        if (linux_gamepad.dropped) continue;
        if (event.type == EV_ABS) {
            if (event.code == ABS_HAT0X) {
                Mapping left_mapping = linux_gamepad.map.hat[HAT_LEFT];
                Mapping right_mapping = linux_gamepad.map.hat[HAT_RIGHT];
                // NOTE: This assumes that is left and right map to same type of mapping
                if (IN_RANGE_INCL(left_mapping, MAP_HAT_INDEX_FIRST,
                                  MAP_HAT_INDEX_LAST)) {
                    out_state->hat[HAT_LEFT] = (event.value < 0.0);
                    out_state->hat[HAT_RIGHT] = (event.value > 0.0);
                }

            } else if (event.code == ABS_HAT0Y) {
                Mapping down_mapping = linux_gamepad.map.hat[HAT_DOWN];
                Mapping up_mapping = linux_gamepad.map.hat[HAT_UP];
                // NOTE: This assumes that is up and down map to same type of mapping
                if (IN_RANGE_INCL(down_mapping, MAP_HAT_INDEX_FIRST,
                                  MAP_HAT_INDEX_LAST)) {
                    out_state->hat[HAT_UP] = (event.value < 0.0);
                    out_state->hat[HAT_DOWN] = (event.value > 0.0);
                }

            } else {
                i32 abs_offset = (i32)event.code - ABS_X;
                i32 axis_index = linux_gamepad.abs_map[abs_offset];

                Mapping negative_mapping =
                    linux_gamepad.map.axes[POLAR_NEGATIVE][axis_index];
                Mapping positive_mapping =
                    linux_gamepad.map.axes[POLAR_POSITIVE][axis_index];
                Mapping nonpolar_mapping = linux_gamepad.map.axes[0][axis_index];

                // NOTE: Should only work for axis to hat mapping
                if (negative_mapping >= MAP_HAT_INDEX_FIRST) {
                    out_state->hat[negative_mapping - MAP_HAT_INDEX_FIRST] =
                        (event.value != 0);
                }
                if (positive_mapping >= MAP_HAT_INDEX_FIRST) {
                    out_state->hat[positive_mapping - MAP_HAT_INDEX_FIRST] =
                        (event.value != 0);
                }
                if (nonpolar_mapping != MAP_NIL) {
                    // Normalize to range [0.0, 1.0] if a trigger, else range [-1.0, 1.0]
                    f32 min_axis_value = (nonpolar_mapping == MAP_AXIS_TRIGGER_LEFT ||
                                          nonpolar_mapping == MAP_AXIS_TRIGGER_RIGHT)
                                             ? 0.0f
                                             : -1.0f;
                    f32 normalized_value = normalize_to_range(
                        (f32)event.value, (f32)linux_gamepad.abs_info[axis_index].minimum,
                        (f32)linux_gamepad.abs_info[axis_index].maximum, min_axis_value,
                        1.0f);
                    out_state->axes[(i32)nonpolar_mapping - MAP_AXIS_INDEX_FIRST] =
                        normalized_value;
                }
            }
        } else if (event.type == EV_KEY) {
            i32 btn_offset = (i32)event.code - BTN_MISC;
            if (btn_offset < 0) continue;
            i32 button_index = linux_gamepad.key_map[btn_offset];
            assert(button_index >= 0);
            Mapping mapping = linux_gamepad.map.buttons[button_index];
            /*LOG_DEBUG("Code: %d (btn_offset: %d) (b%d), value: %d\n", event.code,
             * btn_offset,*/
            /*      button_index, event.value);*/
            if (IN_RANGE_INCL(mapping, MAP_BUTTON_INDEX_FIRST, MAP_BUTTON_INDEX_LAST)) {
                LOG_DEBUG("%s", get_name_from_mapping(mapping));
                out_state->buttons[mapping - MAP_BUTTON_INDEX_FIRST] = (event.value != 0);
            } else if (IN_RANGE_INCL(mapping, MAP_POLAR_AXIS_FIRST,
                                     MAP_POLAR_AXIS_LAST)) {
                // TODO: if b[0-*] maps to axis
            }
        }
    }
    return true;
}

bool
evdev_set_gamepad_rumble(f32 left_motor, f32 right_motor) {
    if (!linux_gamepad.connected) return false;
    struct ff_effect effect;
    effect.type = FF_RUMBLE;
    effect.id = linux_gamepad.rumble_effect_id;
    effect.replay.length = 5000;
    effect.replay.delay = 0;
    // FIXME: Use floating-point value!
    // effect.u.rumble.weak_magnitude = (u16)left_motor;
    // effect.u.rumble.strong_magnitude = (u16)right_motor;
    ioctl(linux_gamepad.fd, EVIOCSFF, &effect);

    struct input_event play;
    play.type = EV_FF;
    play.code = (u16)linux_gamepad.rumble_effect_id;
    play.value = 1;
    write(linux_gamepad.fd, &play, sizeof(play));
    return true;
}

char*
evdev_get_gamepad_device_name(void) {
    if (!linux_gamepad.connected) return NULL;
    return linux_gamepad.name;
}

void
evdev_shutdown(void) {
    if (watch_fd > 0) {
        // TODO:
    }
    if (inotify_fd > 0) {
        close(inotify_fd);
        inotify_fd = -1;
    }
    if (linux_gamepad.fd > 0) {
        close(linux_gamepad.fd);
        linux_gamepad.fd = -1;
    }
    linux_gamepad.connected = false;
}

bool
linux_init(int argc, char** argv) {
    return true;
}

void (*const sleep_usec)(u64 microsec) = nix_sleep_usec;
bool (*const open_file_dialog)(Allocator allocator, char* path, Filter filters[],
                                                  size_t num_filters, int flags, Open_File_Dialog_Result* result) = nix_open_file_dialog;
bool (*const save_file_dialog)(char* default_filename,
                               char* out_path) = nix_save_file_dialog;

void (*const init_gamepad_system)(void) = evdev_init;
bool (*const open_gamepad)(void) = evdev_open_gamepad;
char* (*const get_gamepad_name)(void) = evdev_get_gamepad_device_name;
bool (*const get_gamepad_state)(Gamepad_State* out_state) = evdev_get_gamepad_state;
bool (*const set_gamepad_rumble)(f32 left_motor,
                                 f32 right_motor) = evdev_set_gamepad_rumble;
void (*const shutdown_gamepad_system)(void) = evdev_shutdown;
#endif
