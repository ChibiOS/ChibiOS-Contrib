/*
    ChibiOS - Copyright (C) 2026 Fabien Poussin

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

/*
 * Minimal implementation of the C library functions used by the demo, this
 * allows to use toolchains not including a bare metal C library.
 */

#include <stdint.h>
#include <string.h>

/* The compiler must not replace the loops with calls to the same functions.*/
#pragma GCC optimize ("no-tree-loop-distribute-patterns")

void *memcpy(void *dst, const void *src, size_t n) {
  uint8_t *dp = (uint8_t *)dst;
  const uint8_t *sp = (const uint8_t *)src;

  while (n-- > 0U) {
    *dp++ = *sp++;
  }

  return dst;
}

void *memset(void *dst, int c, size_t n) {
  uint8_t *dp = (uint8_t *)dst;

  while (n-- > 0U) {
    *dp++ = (uint8_t)c;
  }

  return dst;
}

int memcmp(const void *s1, const void *s2, size_t n) {
  const uint8_t *p1 = (const uint8_t *)s1;
  const uint8_t *p2 = (const uint8_t *)s2;

  while (n-- > 0U) {
    if (*p1 != *p2) {
      return (int)*p1 - (int)*p2;
    }
    p1++;
    p2++;
  }

  return 0;
}

int strncmp(const char *s1, const char *s2, size_t n) {
  const uint8_t *p1 = (const uint8_t *)s1;
  const uint8_t *p2 = (const uint8_t *)s2;

  while (n-- > 0U) {
    if ((*p1 != *p2) || (*p1 == 0U)) {
      return (int)*p1 - (int)*p2;
    }
    p1++;
    p2++;
  }

  return 0;
}

char *strncpy(char *dst, const char *src, size_t n) {
  char *dp = dst;

  while ((n > 0U) && (*src != '\0')) {
    *dp++ = *src++;
    n--;
  }
  while (n-- > 0U) {
    *dp++ = '\0';
  }

  return dst;
}
