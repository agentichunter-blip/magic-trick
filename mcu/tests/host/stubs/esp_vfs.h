#pragma once
#include <stddef.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "esp_err.h"
#define ESP_VFS_FLAG_DEFAULT 0
typedef struct {
    int flags;
    int (*open)(const char *, int, int);
    ssize_t (*read)(int, void *, size_t);
    off_t (*lseek)(int, off_t, int);
    int (*close)(int);
    int (*fstat)(int, struct stat *);
    int (*stat)(const char *, struct stat *);
} esp_vfs_t;
esp_err_t esp_vfs_register(const char *, const esp_vfs_t *, void *);
