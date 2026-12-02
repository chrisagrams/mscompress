/**
 * @file json_buf.c
 * @brief Growable string buffer for building JSON (the .mszx manifest,
 *        --describe output).
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mscompress.h"

void json_buf_reserve(json_buf_t* j, size_t extra) {
   if (j->oom) return;
   if (j->len + extra + 1 <= j->cap) return;
   size_t nc = (j->cap + extra + 64) * 2;
   char* tmp = realloc(j->buf, nc);
   if (!tmp) {
      j->oom = 1;
      return;
   }
   j->buf = tmp;
   j->cap = nc;
}

void json_buf_putn(json_buf_t* j, const char* s, size_t n) {
   json_buf_reserve(j, n);
   if (j->oom) return;
   memcpy(j->buf + j->len, s, n);
   j->len += n;
   j->buf[j->len] = '\0';
}

void json_buf_puts(json_buf_t* j, const char* s) {
   json_buf_putn(j, s, strlen(s));
}

void json_buf_i64(json_buf_t* j, int64_t v) {
   char num[32];
   snprintf(num, sizeof(num), "%lld", (long long)v);
   json_buf_puts(j, num);
}

void json_buf_escaped(json_buf_t* j, const char* s) {
   for (const char* p = s; *p && !j->oom; ++p) {
      char esc[8];
      int el;
      if (*p == '"' || *p == '\\') {
         esc[0] = '\\';
         esc[1] = *p;
         el = 2;
      } else if ((unsigned char)*p < 0x20) {
         el = snprintf(esc, sizeof(esc), "\\u%04x", (unsigned char)*p);
      } else {
         esc[0] = *p;
         el = 1;
      }
      json_buf_putn(j, esc, (size_t)el);
   }
}

void json_buf_str(json_buf_t* j, const char* s) {
   json_buf_puts(j, "\"");
   json_buf_escaped(j, s);
   json_buf_puts(j, "\"");
}

void json_buf_kv_str(json_buf_t* j, const char* key, const char* value) {
   json_buf_str(j, key);
   json_buf_puts(j, ": ");
   json_buf_str(j, value);
}
