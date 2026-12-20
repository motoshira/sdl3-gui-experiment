#ifndef UTIL_UTF8_H
#define UTIL_UTF8_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool utf8_is_cont(unsigned char c);
size_t utf8_clamp_boundary(const char *s, size_t len, size_t byte_pos);
size_t utf8_prev_char(const char *s, size_t byte_pos);
size_t utf8_next_char(const char *s, size_t len, size_t byte_pos);

size_t utf8_prev_word(const char *s, size_t byte_pos);
size_t utf8_next_word(const char *s, size_t len, size_t byte_pos);

size_t utf8_line_start(const char *s, size_t byte_pos);
size_t utf8_line_end(const char *s, size_t len, size_t byte_pos);

size_t utf8_count_chars(const char *s, size_t byte_len);
size_t utf8_char_to_byte(const char *s, size_t byte_len, int char_index);

#endif
