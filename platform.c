#include "platform.h"
// #include "draw.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

// :sound
/*bool (*init_sound)(void);*/
/*Sound_Device* (*open_sound_device_for_playback)(char* device_name);*/
/*void (*close_sound_device)(Sound_Device* device);*/
/*bool (*set_sound_spec_for_device)(Sound_Device* device, Sound_Spec* spec);*/
/*size_t (*write_sound_to_device)(Sound_Device* device, void* stream_buffer,*/
/*                                size_t bufsize);*/
/*size_t (*get_sound_device_buffer_size)(Sound_Device* device);*/
/*void (*shutdown_sound)(void);*/

#if defined(__ANDROID__)
const char* platform_name = "Android";
#elif defined(__linux__)
const char* platform_name = "Linux";
#elif defined(_WIN32)
const char* platform_name = "Windows";
#else
// TODO: Raise compiler error
#endif

Mapping
get_mapping_from_name(char* name) {
    if (strcmp(name, "a") == 0) return MAP_BUTTON_A;
    if (strcmp(name, "b") == 0) return MAP_BUTTON_B;
    if (strcmp(name, "x") == 0) return MAP_BUTTON_X;
    if (strcmp(name, "y") == 0) return MAP_BUTTON_Y;
    if (strcmp(name, "start") == 0) return MAP_BUTTON_START;
    if (strcmp(name, "back") == 0) return MAP_BUTTON_SELECT;
    if (strcmp(name, "guide") == 0) return MAP_BUTTON_GUIDE;
    if (strcmp(name, "leftshoulder") == 0) return MAP_BUTTON_BUMPER_LEFT;
    if (strcmp(name, "rightshoulder") == 0) return MAP_BUTTON_BUMPER_RIGHT;
    if (strcmp(name, "leftstick") == 0) return MAP_BUTTON_THUMB_LEFT;
    if (strcmp(name, "rightstick") == 0) return MAP_BUTTON_THUMB_RIGHT;
    if (strcmp(name, "leftx") == 0) return MAP_AXIS_LEFT_X;
    if (strcmp(name, "lefty") == 0) return MAP_AXIS_LEFT_Y;
    if (strcmp(name, "rightx") == 0) return MAP_AXIS_RIGHT_X;
    if (strcmp(name, "righty") == 0) return MAP_AXIS_RIGHT_Y;
    if (strcmp(name, "lefttrigger") == 0) return MAP_AXIS_TRIGGER_LEFT;
    if (strcmp(name, "righttrigger") == 0) return MAP_AXIS_TRIGGER_RIGHT;
    if (strcmp(name, "-leftx") == 0) return MAP_AXIS_LEFT_X_LEFT;
    if (strcmp(name, "+leftx") == 0) return MAP_AXIS_LEFT_X_RIGHT;
    if (strcmp(name, "-lefty") == 0) return MAP_AXIS_LEFT_Y_UP;
    if (strcmp(name, "+lefty") == 0) return MAP_AXIS_LEFT_Y_DOWN;
    if (strcmp(name, "-rightx") == 0) return MAP_AXIS_RIGHT_X_LEFT;
    if (strcmp(name, "+rightx") == 0) return MAP_AXIS_RIGHT_X_RIGHT;
    if (strcmp(name, "-righty") == 0) return MAP_AXIS_RIGHT_Y_UP;
    if (strcmp(name, "+righty") == 0) return MAP_AXIS_RIGHT_Y_DOWN;
    if (strcmp(name, "dpleft") == 0) return MAP_HAT_LEFT;
    if (strcmp(name, "dpright") == 0) return MAP_HAT_RIGHT;
    if (strcmp(name, "dpup") == 0) return MAP_HAT_UP;
    if (strcmp(name, "dpdown") == 0) return MAP_HAT_DOWN;
    return MAP_NIL;
}

const char*
get_name_from_mapping(Mapping mapping) {
    switch (mapping) {
    case MAP_NIL: return "NIL";
    case MAP_BUTTON_A: return "a";
    case MAP_BUTTON_B: return "b";
    case MAP_BUTTON_X: return "x";
    case MAP_BUTTON_Y: return "y";
    case MAP_BUTTON_START: return "start";
    case MAP_BUTTON_SELECT: return "select";
    case MAP_BUTTON_GUIDE: return "guide";
    case MAP_BUTTON_BUMPER_LEFT: return "leftshoulder";
    case MAP_BUTTON_BUMPER_RIGHT: return "rightshoulder";
    case MAP_BUTTON_THUMB_LEFT: return "leftstick";
    case MAP_BUTTON_THUMB_RIGHT: return "rightstick";
    case MAP_AXIS_LEFT_X: return "leftx";
    case MAP_AXIS_LEFT_Y: return "lefty";
    case MAP_AXIS_RIGHT_X: return "rightx";
    case MAP_AXIS_RIGHT_Y: return "righty";
    case MAP_AXIS_TRIGGER_LEFT: return "lefttrigger";
    case MAP_AXIS_TRIGGER_RIGHT: return "righttrigger";
    case MAP_AXIS_LEFT_X_LEFT: return "-leftx";
    case MAP_AXIS_LEFT_X_RIGHT: return "+leftx";
    case MAP_AXIS_LEFT_Y_DOWN: return "-lefty";
    case MAP_AXIS_LEFT_Y_UP: return "+lefty";
    case MAP_AXIS_RIGHT_X_LEFT: return "-rightx";
    case MAP_AXIS_RIGHT_X_RIGHT: return "+rightx";
    case MAP_AXIS_RIGHT_Y_DOWN: return "-righty";
    case MAP_AXIS_RIGHT_Y_UP: return "+righty";
    case MAP_HAT_LEFT: return "dpleft";
    case MAP_HAT_RIGHT: return "dpright";
    case MAP_HAT_UP: return "dpup";
    case MAP_HAT_DOWN: return "dpdown";
    }
    return "?";
}

bool
find_gamepad_mapping(char* guid, Gamepad_Map* map) {
    static bool did_check_db_existence = false;
    // Load entire file
    FILE* file = fopen("gamecontrollerdb.txt", "r");
    if (file == NULL) {
        if (!did_check_db_existence) {
            LOG_WARN(
                "gamecontrollerdb.txt doesn't exist! No gamepad mapping can be found.");
            did_check_db_existence = true;
        }
        return false;
    }
    // Get file size
    fseek(file, 0, SEEK_END);
    size_t file_size = (size_t)ftell(file) + 1;
    fseek(file, 0, SEEK_SET);
    char* db = malloc(file_size);
    memset(db, 0, file_size);
    if (db == NULL) return false;
    fread(db, 1, file_size, file);
    fclose(file);
    int line_count = 0;
    // Count number of lines
    for (char* c = db; *c != '\0'; ++c) {
        if (*c == '\n') ++line_count;
    }
    memset(map, 0, sizeof(*map));
    Split_Iter line_iter = {.str = db, .start = 0, .delimiter = '\n'};
    char line[1024], field[1024];
    memset(line, 0, sizeof(line));
    memset(field, 0, sizeof(field));
    for (int line_i = 0; line_i < line_count; ++line_i) {
        if (!split_iter_next(&line_iter, line)) break;
        if (line[0] == '#' || strlen(line) == 0) continue;
        // Filter out line without matching platform name
        if (strstr(line, platform_name) == NULL) continue;
        Split_Iter comma_iter = {.str = line, .start = 0, .delimiter = ','};
        i32 num_buttonspings = 0, num_axespings = 0;
        // Get GUID
        split_iter_next(&comma_iter, field);
        // Compare GUID; If not match then skip to next line
        if (strcmp(guid, field) != 0) continue;
        // strcpy(map->guid, field);

        // Get name
        split_iter_next(&comma_iter, field);
        // strcpy(map->name, field);

        while (split_iter_next(&comma_iter, field)) {
            Mapping mapping = MAP_NIL;
            char* field_key = field;
            char* field_value = strchr(field, ':');
            // assert(field_value != NULL);
            *field_value++ = '\0';
            mapping = get_mapping_from_name(field_key);

            if (mapping != MAP_NIL) {
                i32 index;
                switch (field_value[0]) {
                case 'b':
                    index = (i32)strtol(&field_value[1], NULL, 10);
                    map->buttons[index] = mapping;
                    break;
                case 'a':
                    index = (i32)strtol(&field_value[1], NULL, 10);
                    map->axes[0][index] = mapping;
                    break;
                case '+':
                    index = (i32)strtol(&field_value[2], NULL, 10);
                    map->axes[POLAR_POSITIVE][index] = mapping;
                    break;
                case '-':
                    index = (i32)strtol(&field_value[2], NULL, 10);
                    map->axes[POLAR_NEGATIVE][index] = mapping;
                    break;
                case 'h':
                    // Assumng there's only `h0.[1248]`
                    i32 index;
                    switch (field_value[3]) {
                    case '1': index = HAT_UP; break;
                    case '2': index = HAT_RIGHT; break;
                    case '4': index = HAT_DOWN; break;
                    case '8': index = HAT_LEFT; break;
                    default: LOG_ERROR("There should only be h0.[1248]!\n"); exit(1);
                    }
                    map->hat[index] = mapping;
                    break;
                default: printf("Invalid field value: %s\n", field_value); exit(1);
                }
            }
        }
        return true;
    }
    return false;
}
