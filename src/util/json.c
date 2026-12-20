#include "util/json.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *src;
    size_t pos;
    int line;
    int col;
    char *err;
    size_t err_cap;
    bool failed;
} Parser;

static void set_error(Parser *p, const char *msg) {
    if (p->failed) return;
    p->failed = true;
    if (p->err && p->err_cap > 0) {
        snprintf(p->err, p->err_cap, "line %d, col %d: %s", p->line, p->col, msg);
    }
}

static char peek(const Parser *p) {
    return p->src[p->pos];
}

static char advance(Parser *p) {
    char c = p->src[p->pos];
    if (c == '\0') return '\0';
    p->pos++;
    if (c == '\n') {
        p->line++;
        p->col = 1;
    } else {
        p->col++;
    }
    return c;
}

static void skip_ws(Parser *p) {
    for (;;) {
        char c = peek(p);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance(p);
        } else {
            break;
        }
    }
}

static JsonValue *alloc_val(JsonType type) {
    JsonValue *v = calloc(1, sizeof *v);
    if (v) v->type = type;
    return v;
}

static bool buf_push(char **buf, size_t *len, size_t *cap, char c) {
    if (*len + 2 > *cap) {
        size_t ncap = *cap == 0 ? 32 : (*cap * 2);
        char *nbuf = realloc(*buf, ncap);
        if (!nbuf) return false;
        *buf = nbuf;
        *cap = ncap;
    }
    (*buf)[(*len)++] = c;
    (*buf)[*len] = '\0';
    return true;
}

static bool buf_push_utf8(char **buf, size_t *len, size_t *cap, uint32_t cp) {
    if (cp <= 0x7Fu) {
        return buf_push(buf, len, cap, (char)cp);
    }
    if (cp <= 0x7FFu) {
        return buf_push(buf, len, cap, (char)(0xC0u | (cp >> 6))) &&
               buf_push(buf, len, cap, (char)(0x80u | (cp & 0x3Fu)));
    }
    if (cp <= 0xFFFFu) {
        return buf_push(buf, len, cap, (char)(0xE0u | (cp >> 12))) &&
               buf_push(buf, len, cap, (char)(0x80u | ((cp >> 6) & 0x3Fu))) &&
               buf_push(buf, len, cap, (char)(0x80u | (cp & 0x3Fu)));
    }
    if (cp <= 0x10FFFFu) {
        return buf_push(buf, len, cap, (char)(0xF0u | (cp >> 18))) &&
               buf_push(buf, len, cap, (char)(0x80u | ((cp >> 12) & 0x3Fu))) &&
               buf_push(buf, len, cap, (char)(0x80u | ((cp >> 6) & 0x3Fu))) &&
               buf_push(buf, len, cap, (char)(0x80u | (cp & 0x3Fu)));
    }
    return false;
}

static int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool parse_hex4(Parser *p, uint32_t *out) {
    uint32_t val = 0;
    for (int i = 0; i < 4; i++) {
        int d = hex_digit(advance(p));
        if (d < 0) {
            set_error(p, "invalid \\u escape");
            return false;
        }
        val = (val << 4) | (uint32_t)d;
    }
    *out = val;
    return true;
}

static char *parse_raw_string(Parser *p, size_t *out_len) {
    if (advance(p) != '"') {
        set_error(p, "expected '\"'");
        return NULL;
    }
    char *buf = malloc(1);
    if (!buf) {
        set_error(p, "out of memory");
        return NULL;
    }
    buf[0] = '\0';
    size_t len = 0, cap = 1;

    for (;;) {
        char c = advance(p);
        if (c == '\0') {
            set_error(p, "unterminated string");
            free(buf);
            return NULL;
        }
        if (c == '"') break;
        if ((unsigned char)c < 0x20u) {
            set_error(p, "unescaped control character in string");
            free(buf);
            return NULL;
        }
        if (c == '\\') {
            char esc = advance(p);
            switch (esc) {
            case '"':  if (!buf_push(&buf, &len, &cap, '"'))  goto oom; break;
            case '\\': if (!buf_push(&buf, &len, &cap, '\\')) goto oom; break;
            case '/':  if (!buf_push(&buf, &len, &cap, '/'))  goto oom; break;
            case 'b':  if (!buf_push(&buf, &len, &cap, '\b')) goto oom; break;
            case 'f':  if (!buf_push(&buf, &len, &cap, '\f')) goto oom; break;
            case 'n':  if (!buf_push(&buf, &len, &cap, '\n')) goto oom; break;
            case 'r':  if (!buf_push(&buf, &len, &cap, '\r')) goto oom; break;
            case 't':  if (!buf_push(&buf, &len, &cap, '\t')) goto oom; break;
            case 'u': {
                uint32_t cp = 0;
                if (!parse_hex4(p, &cp)) { free(buf); return NULL; }
                if (cp >= 0xD800u && cp <= 0xDBFFu) {
                    if (advance(p) != '\\' || advance(p) != 'u') {
                        set_error(p, "expected low surrogate");
                        free(buf);
                        return NULL;
                    }
                    uint32_t low = 0;
                    if (!parse_hex4(p, &low)) { free(buf); return NULL; }
                    if (low < 0xDC00u || low > 0xDFFFu) {
                        set_error(p, "invalid low surrogate");
                        free(buf);
                        return NULL;
                    }
                    cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                }
                if (!buf_push_utf8(&buf, &len, &cap, cp)) goto oom;
                break;
            }
            default:
                set_error(p, "invalid escape sequence");
                free(buf);
                return NULL;
            }
        } else {
            if (!buf_push(&buf, &len, &cap, c)) goto oom;
        }
    }

    if (out_len) *out_len = len;
    return buf;

oom:
    set_error(p, "out of memory");
    free(buf);
    return NULL;
}

static JsonValue *parse_value(Parser *p, int depth);

static JsonValue *parse_array(Parser *p, int depth) {
    advance(p); /* '[' */
    JsonValue *arr = alloc_val(JSON_ARRAY);
    if (!arr) { set_error(p, "out of memory"); return NULL; }

    skip_ws(p);
    if (peek(p) == ']') {
        advance(p);
        return arr;
    }

    for (;;) {
        skip_ws(p);
        JsonValue *item = parse_value(p, depth + 1);
        if (!item) { json_free(arr); return NULL; }

        if (arr->as.array.len == arr->as.array.cap) {
            size_t ncap = arr->as.array.cap == 0 ? 8 : arr->as.array.cap * 2;
            JsonValue **nitems = realloc(arr->as.array.items, ncap * sizeof *nitems);
            if (!nitems) { json_free(item); json_free(arr); set_error(p, "out of memory"); return NULL; }
            arr->as.array.items = nitems;
            arr->as.array.cap = ncap;
        }
        arr->as.array.items[arr->as.array.len++] = item;

        skip_ws(p);
        char c = peek(p);
        if (c == ',') {
            advance(p);
        } else if (c == ']') {
            advance(p);
            break;
        } else {
            set_error(p, "expected ',' or ']' in array");
            json_free(arr);
            return NULL;
        }
    }
    return arr;
}

static JsonValue *parse_object(Parser *p, int depth) {
    advance(p); /* '{' */
    JsonValue *obj = alloc_val(JSON_OBJECT);
    if (!obj) { set_error(p, "out of memory"); return NULL; }

    skip_ws(p);
    if (peek(p) == '}') {
        advance(p);
        return obj;
    }

    for (;;) {
        skip_ws(p);
        if (peek(p) != '"') {
            set_error(p, "expected string key in object");
            json_free(obj);
            return NULL;
        }
        char *key = parse_raw_string(p, NULL);
        if (!key) { json_free(obj); return NULL; }

        skip_ws(p);
        if (advance(p) != ':') {
            free(key);
            set_error(p, "expected ':' after object key");
            json_free(obj);
            return NULL;
        }

        skip_ws(p);
        JsonValue *val = parse_value(p, depth + 1);
        if (!val) { free(key); json_free(obj); return NULL; }

        if (obj->as.object.len == obj->as.object.cap) {
            size_t ncap = obj->as.object.cap == 0 ? 8 : obj->as.object.cap * 2;
            JsonEntry *nentries = realloc(obj->as.object.entries, ncap * sizeof *nentries);
            if (!nentries) {
                free(key);
                json_free(val);
                json_free(obj);
                set_error(p, "out of memory");
                return NULL;
            }
            obj->as.object.entries = nentries;
            obj->as.object.cap = ncap;
        }
        obj->as.object.entries[obj->as.object.len++] = (JsonEntry){.key = key, .value = val};

        skip_ws(p);
        char c = peek(p);
        if (c == ',') {
            advance(p);
        } else if (c == '}') {
            advance(p);
            break;
        } else {
            set_error(p, "expected ',' or '}' in object");
            json_free(obj);
            return NULL;
        }
    }
    return obj;
}

static JsonValue *parse_number(Parser *p) {
    const char *start = p->src + p->pos;
    char *end = NULL;
    double num = strtod(start, &end);
    if (end == start) {
        set_error(p, "invalid number");
        return NULL;
    }
    size_t consumed = (size_t)(end - start);
    for (size_t i = 0; i < consumed; i++) advance(p);
    JsonValue *v = alloc_val(JSON_NUMBER);
    if (!v) { set_error(p, "out of memory"); return NULL; }
    v->as.number = num;
    return v;
}

static bool match_literal(Parser *p, const char *lit) {
    size_t n = strlen(lit);
    if (strncmp(p->src + p->pos, lit, n) != 0) return false;
    for (size_t i = 0; i < n; i++) advance(p);
    return true;
}

static JsonValue *parse_value(Parser *p, int depth) {
    if (depth > 64) {
        set_error(p, "maximum nesting depth exceeded");
        return NULL;
    }
    skip_ws(p);
    char c = peek(p);
    if (c == '{') return parse_object(p, depth);
    if (c == '[') return parse_array(p, depth);
    if (c == '"') {
        size_t len = 0;
        char *s = parse_raw_string(p, &len);
        if (!s) return NULL;
        JsonValue *v = alloc_val(JSON_STRING);
        if (!v) { free(s); set_error(p, "out of memory"); return NULL; }
        v->as.string.data = s;
        v->as.string.len = len;
        return v;
    }
    if (c == '-' || isdigit((unsigned char)c)) return parse_number(p);
    if (match_literal(p, "true")) {
        JsonValue *v = alloc_val(JSON_BOOL);
        if (v) v->as.boolean = true;
        return v;
    }
    if (match_literal(p, "false")) {
        JsonValue *v = alloc_val(JSON_BOOL);
        if (v) v->as.boolean = false;
        return v;
    }
    if (match_literal(p, "null")) {
        return alloc_val(JSON_NULL);
    }
    set_error(p, "unexpected token");
    return NULL;
}

JsonValue *json_parse(const char *src, char *err, size_t err_cap) {
    if (!src) {
        if (err && err_cap > 0) snprintf(err, err_cap, "null input");
        return NULL;
    }
    Parser p = {.src = src, .pos = 0, .line = 1, .col = 1, .err = err, .err_cap = err_cap};
    JsonValue *root = parse_value(&p, 0);
    if (!root) return NULL;
    skip_ws(&p);
    if (peek(&p) != '\0') {
        set_error(&p, "trailing characters after JSON value");
        json_free(root);
        return NULL;
    }
    return root;
}

JsonValue *json_parse_file(const char *path, char *err, size_t err_cap) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        if (err && err_cap > 0) snprintf(err, err_cap, "failed to open '%s'", path);
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        if (err && err_cap > 0) snprintf(err, err_cap, "failed to seek '%s'", path);
        return NULL;
    }
    long size = ftell(fp);
    if (size < 0) {
        fclose(fp);
        if (err && err_cap > 0) snprintf(err, err_cap, "failed to measure '%s'", path);
        return NULL;
    }
    rewind(fp);
    char *buf = malloc((size_t)size + 1);
    if (!buf) {
        fclose(fp);
        if (err && err_cap > 0) snprintf(err, err_cap, "out of memory reading '%s'", path);
        return NULL;
    }
    size_t read_n = fread(buf, 1, (size_t)size, fp);
    fclose(fp);
    buf[read_n] = '\0';

    JsonValue *root = json_parse(buf, err, err_cap);
    free(buf);
    return root;
}

void json_free(JsonValue *v) {
    if (!v) return;
    switch (v->type) {
    case JSON_STRING:
        free(v->as.string.data);
        break;
    case JSON_ARRAY:
        for (size_t i = 0; i < v->as.array.len; i++) {
            json_free(v->as.array.items[i]);
        }
        free(v->as.array.items);
        break;
    case JSON_OBJECT:
        for (size_t i = 0; i < v->as.object.len; i++) {
            free(v->as.object.entries[i].key);
            json_free(v->as.object.entries[i].value);
        }
        free(v->as.object.entries);
        break;
    default:
        break;
    }
    free(v);
}

const JsonValue *json_obj_get(const JsonValue *obj, const char *key) {
    if (!obj || obj->type != JSON_OBJECT || !key) return NULL;
    for (size_t i = 0; i < obj->as.object.len; i++) {
        if (strcmp(obj->as.object.entries[i].key, key) == 0) {
            return obj->as.object.entries[i].value;
        }
    }
    return NULL;
}

const char *json_as_string(const JsonValue *v) {
    if (!v || v->type != JSON_STRING) return NULL;
    return v->as.string.data;
}
