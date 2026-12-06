#ifndef DEVICES_H
#define DEVICES_H

#include <stddef.h>

#include "config/config.h"

enum {
    DEV_NONE = 0,
    DEV_DETECTOR,
    DEV_LED,
    DEV_LCD,
    DEV_CAMERA
};
typedef struct {
    const char* id;
    int kind;
    int index;
} DeviceRef;
int device_count(const Config* c);
DeviceRef device_at(const Config* c, int n);
DeviceRef device_find(const Config* c, const char* id);
const char* device_kind_ko(int kind);
void device_where(const Config* c, DeviceRef d, char* buf, size_t n);
void device_signature(const Config* c, DeviceRef d, char* buf, size_t n);

#endif
