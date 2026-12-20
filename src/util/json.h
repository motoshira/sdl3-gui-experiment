#ifndef UTIL_JSON_H
#define UTIL_JSON_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    JSON_NULL,
    JSON_BOOL,
    JSON_NUMBER,
    JSON_STRING,
    JSON_ARRAY,
    JSON_OBJECT
} JsonType;

typedef struct JsonValue JsonValue;

typedef struct {
    char *key;
    JsonValue *value;
} JsonEntry;

struct JsonValue {
    JsonType type;
    union {
        bool boolean;
        double number;
        struct {
            char *data;
            size_t len;
        } string;
        struct {
            JsonValue **items;
            size_t len;
            size_t cap;
        } array;
        struct {
            JsonEntry *entries;
            size_t len;
            size_t cap;
        } object;
    } as;
};

JsonValue *json_parse(const char *src, char *err, size_t err_cap);
JsonValue *json_parse_file(const char *path, char *err, size_t err_cap);
void json_free(JsonValue *v);

const JsonValue *json_obj_get(const JsonValue *obj, const char *key);
const char *json_as_string(const JsonValue *v);

#endif
