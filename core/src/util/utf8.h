/* utf8.h - minimal UTF-8 decoding. */
#ifndef MB_UTF8_H
#define MB_UTF8_H
#include <stdint.h>
/* Decode one code point at *s and advance *s. Invalid bytes decode as U+FFFD. */
uint32_t utf8_next(const char **s);
/* Encode cp into out (at least 5 bytes); returns the number of bytes written. */
int utf8_encode(uint32_t cp, char *out);
#endif
