#include <linux/limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <sys/statvfs.h>
#include <sys/wait.h>

#include "../include/modloader.h"


int array_add_element(void *generic_array, void *element, size_t element_size) {
    generic_array_h *array = generic_array;
    if (array->count >= array->capacity) {
        array->capacity = array->capacity ? array->capacity * 2 : 4;

        void *new_elements = realloc(array->elements, array->capacity * element_size);
        if (new_elements == NULL) {
            perror("modloader: failed to reallocate an array");
            return -1;
        }
        array->elements = new_elements;
    }
    memcpy(array->elements + (array->count * element_size), element, element_size);
    array->count++;
    return 0;
}

uint32_t flags;
char *shell = "/system/bin/sh";

void parse_flags(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--boot") == 0) {
            if (!(flags & POST_FS_DATA))
                flags |= BOOT;
        }
        else if (strcmp(argv[i], "--post-fs-data") == 0) {
            if (!(flags & BOOT))
                flags |= POST_FS_DATA;
        }
        else if (strcmp(argv[i], "--help") == 0) {
            printf("Usage:\n");
            printf(" modloader [options]\n\n");
            printf("mount modules from /data/adb/modules\n\n");
            printf("options:\n");
            printf("--boot            run service scripts\n");
            printf("--post-fs-data    run post-fs-data scripts and apply modules\n\n");
            printf("if you will specify more than one boot stage, then only the first will count");

            exit(0);
        }
        else {
            fprintf(stderr, "modloader: invalid option \"%s\"\n", argv[i]);
            fprintf(stderr, "try \"modloader --help\" for more information\n");
            exit(1);
        }
    }
    if (!(flags & BOOT) && !(flags & POST_FS_DATA)) {
        fprintf(stderr, "modloader: specify boot stage");
        exit(1);
    }
}

int64_t count_files(DIR *dir, dirent_array_h *dirent_header, uint8_t type) {
    struct dirent *module_entry;
    int64_t count = 0;
    while ((module_entry = readdir(dir)) != NULL) {
        if (type) {
            if (module_entry->d_type == DT_DIR) { 
                if (strcmp(module_entry->d_name, ".") == 0 || strcmp(module_entry->d_name, "..") == 0)
                    continue;

                if (array_add_element(dirent_header, module_entry, sizeof(struct dirent)) != 0) {
                    return -1;
                }
                count++;
            }
        }
        else
            if (module_entry->d_type == DT_REG) { 
                if (array_add_element(dirent_header, module_entry, sizeof(struct dirent)) != 0) {
                    return -1;
                }
                count++;
            }
    }
    return count;
}

void mount_module(const char *path, const char *sys_path) {
    DIR *mod_dir = opendir(path);
            
    struct dirent *dir_entry;
    while ((dir_entry = readdir(mod_dir)) != NULL) {
        if (strcmp(dir_entry->d_name, ".") == 0 || strcmp(dir_entry->d_name, "..") == 0)
            continue;

        char dir_path[PATH_MAX];
        char dst_path[PATH_MAX];

        snprintf(dir_path, sizeof(dir_path), "%s/%s", path, dir_entry->d_name);
        
        struct stat dir_sb, dst_sb;
        if (lstat(dir_path, &dir_sb) != 0) {
            printf("%s is not present\n", dir_path);
            continue;
        }
        snprintf(dst_path, sizeof(dst_path), "%s/%s", sys_path, dir_entry->d_name);
        
        if (lstat(dst_path, &dst_sb) == 0) {
            if (S_ISDIR(dir_sb.st_mode) && S_ISDIR(dst_sb.st_mode)) {
                mount_module(dir_path, dst_path);
            }
            else {
                mount(dir_path, dst_path, NULL, MS_BIND, NULL);
            }
        }
        else {
            struct statvfs st;
            if (statvfs(sys_path, &st) != 0) {
                fprintf(stderr, "modloader: %s ", sys_path);
                perror("lstat failed");
                continue;
            }
            if ((st.f_flag & ST_RDONLY) == 0) {
                symlink(dir_path, dst_path);
            }
            else {
                fprintf(stderr, "target path %s is read only\n", dst_path);
            }
        }
    }
    closedir(mod_dir);
}

int main(int argc, char **argv) {
    char *script = NULL;
    char path[PATH_MAX];

    uid_t uid = getuid();
    if (uid != 0) {
        fprintf(stderr, "krooted modloader should be only ran as root!\n");
        return 1;
    }
    parse_flags(argc, argv);

    DIR *user_scripts = opendir((flags & BOOT) ? SERVICE_PATH : POST_FS_DATA_PATH);
    dirent_array_h scripts_header = { 0 };
    if (count_files(user_scripts, &scripts_header, 0) < 0)
        return 1;

    if (flags & BOOT)
        script = "service.sh";
    else if (flags & POST_FS_DATA)
        script = "post-fs-data.sh";
    
    for (size_t i = 0; i < scripts_header.count; i++) {
        snprintf(path, sizeof(path), "%s/%s", (flags & BOOT) ? SERVICE_PATH : POST_FS_DATA_PATH, scripts_header.entries[i].d_name);
        char *argv[] = { shell, path, NULL };
        pid_t pid = fork();
        if (pid == 0) {
            execv(shell, argv);
            _exit(0);
        }
        if (flags & POST_FS_DATA) {
            int status;
            waitpid(pid, &status, 0);
        }
    }
    closedir(user_scripts);

    printf("completed %s\n", (flags & BOOT) ? SERVICE_PATH : POST_FS_DATA_PATH);

    DIR *modules_dir = opendir(MOD_PATH);
    if (modules_dir == NULL) {
        perror("modloader: failed to open modules path");
        return 1;
    }
    dirent_array_h dirent_header = { 0 };

    if (count_files(modules_dir, &dirent_header, 1) < 0)
        return 1;
    
    int modulesfd = dirfd(modules_dir);

    for (size_t i = 0; i < dirent_header.count; i++) {
        int modfd = openat(modulesfd, dirent_header.entries[i].d_name, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (flags & POST_FS_DATA) {
            snprintf(path, sizeof(path), "%s/%s", MOD_PATH, dirent_header.entries[i].d_name);

            DIR *mod_dir = opendir(path);
            struct dirent *module_entry;
            char sys_path[PATH_MAX];
            while ((module_entry = readdir(mod_dir)) != NULL) {
                if (module_entry->d_type == DT_DIR ) { 
                    if (strcmp(module_entry->d_name, ".") == 0 || strcmp(module_entry->d_name, "..") == 0)
                        continue;
                    snprintf(path, sizeof(path), "%s/%s/%s", MOD_PATH, dirent_header.entries[i].d_name, module_entry->d_name);
                    snprintf(sys_path, sizeof(sys_path), "/%s", module_entry->d_name);
                    struct stat sys_sb;
                    if (lstat(sys_path, &sys_sb) != 0)
                        continue;
                    mount_module(path, sys_path);
                }
            }
            closedir(mod_dir);
        }
        if (faccessat(modfd, script, F_OK, 0) == 0) {
            snprintf(path, sizeof(path), "%s/%s/%s", MOD_PATH, dirent_header.entries[i].d_name, script);
            char *argv[] = { shell, path, NULL };
            pid_t pid = fork();
            if (pid == 0) {
                execv(shell, argv);
                _exit(0);
            }
            if (flags & POST_FS_DATA) {
                int status;
                waitpid(pid, &status, 0);
            }
        }
        close(modfd);
    }
    closedir(modules_dir);

    free(dirent_header.entries);

    return 0;
}
