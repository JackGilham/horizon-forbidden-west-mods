#pragma once

enum { LAB_QUANTITY_LIMIT = 9999 };
typedef enum { MAT_ALL, MAT_MACHINE, MAT_WILDLIFE, MAT_OTHER } MaterialGroup;
typedef struct {
    const char *name;
    MaterialGroup group;
    unsigned char uuid[16], key[16];
} LabMaterial;
