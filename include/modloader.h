#ifndef MODLOADER_H
#define MODLOADER_H

#define MOD_PATH            "/data/adb/modules"
#define SERVICE_PATH        "/data/adb/service.d"
#define POST_FS_DATA_PATH   "/data/adb/post-fs-data.d"

#include <stddef.h>

#define BOOT            (1 << 0)
#define POST_FS_DATA    (1 << 1)

typedef struct generic_dynamic_array_header {
    void *elements;
    size_t count;
    size_t capacity;
} generic_array_h;

typedef struct dirent_dynamic_array_header {
    struct dirent *entries;
    size_t count;
    size_t capacity;
} dirent_array_h;


#endif
