#include "util/utf8.h"

bool utf8_is_cont(unsigned char c) {
    return (c & 0xC0u) == 0x80u;
}

size_t utf8_clamp_boundary(const char *s, size_t len, size_t byte_pos) {
    if (!s) return 0;
    if (byte_pos >= len) return len;
    while (byte_pos > 0 && utf8_is_cont((unsigned char)s[byte_pos])) {
        byte_pos--;
    }
    return byte_pos;
}

size_t utf8_prev_char(const char *s, size_t byte_pos) {
    if (!s || byte_pos == 0) return 0;
    size_t i = byte_pos - 1;
    while (i > 0 && utf8_is_cont((unsigned char)s[i])) {
        i--;
    }
    return i;
}

size_t utf8_next_char(const char *s, size_t len, size_t byte_pos) {
    if (!s || byte_pos >= len) return len;
    size_t i = byte_pos + 1;
    while (i < len && utf8_is_cont((unsigned char)s[i])) {
        i++;
    }
    return i;
}

static int char_class(unsigned char c) {
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') return 0; /* whitespace */
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '_') {
        return 1; /* ASCII word */
    }
    if (c >= 0x80u) return 2; /* non-ASCII (e.g. Japanese / CJK) */
    return 3; /* punctuation */
}

size_t utf8_prev_word(const char *s, size_t byte_pos) {
    if (!s || byte_pos == 0) return 0;
    size_t i = utf8_prev_char(s, byte_pos);
    while (i > 0 && char_class((unsigned char)s[i]) == 0) {
        i = utf8_prev_char(s, i);
    }
    int cls = char_class((unsigned char)s[i]);
    while (i > 0) {
        size_t prev = utf8_prev_char(s, i);
        if (char_class((unsigned char)s[prev]) != cls) break;
        i = prev;
    }
    return i;
}

size_t utf8_next_word(const char *s, size_t len, size_t byte_pos) {
    if (!s || byte_pos >= len) return len;
    size_t i = byte_pos;
    int cls = char_class((unsigned char)s[i]);
    while (i < len && char_class((unsigned char)s[i]) == cls) {
        i = utf8_next_char(s, len, i);
    }
    while (i < len && char_class((unsigned char)s[i]) == 0) {
        i = utf8_next_char(s, len, i);
    }
    return i;
}

size_t utf8_line_start(const char *s, size_t byte_pos) {
    if (!s || byte_pos == 0) return 0;
    size_t i = byte_pos;
    while (i > 0 && s[i - 1] != '\n') {
        i--;
    }
    return i;
}

size_t utf8_line_end(const char *s, size_t len, size_t byte_pos) {
    if (!s || byte_pos >= len) return len;
    size_t i = byte_pos;
    while (i < len && s[i] != '\n') {
        i++;
    }
    return i;
}

size_t utf8_count_chars(const char *s, size_t byte_len) {
    if (!s) return 0;
    size_t count = 0;
    for (size_t i = 0; i < byte_len; i++) {
        if (!utf8_is_cont((unsigned char)s[i])) count++;
    }
    return count;
}

size_t utf8_char_to_byte(const char *s, size_t byte_len, int char_index) {
    if (!s || char_index <= 0) return 0;
    size_t i = 0;
    int c = 0;
    while (i < byte_len && c < char_index) {
        i = utf8_next_char(s, byte_len, i);
        c++;
    }
    return i;
}
