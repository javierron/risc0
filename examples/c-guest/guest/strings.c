#include "chibicc.h"

void strarray_push(StringArray *arr, char *s) {
  if (!arr->data) {
    arr->data = xcalloc(8, sizeof(char *));
    arr->capacity = 8;
  }

  if (arr->capacity == arr->len) {
    int new_capacity = arr->capacity * 2;
    char **new_data = xcalloc(new_capacity, sizeof(char *));
    for (int i = 0; i < arr->len; i++)
      new_data[i] = arr->data[i];
    arr->data = new_data;
    arr->capacity = new_capacity;
  }

  arr->data[arr->len++] = s;
}

// Takes a printf-style format string and returns a formatted string.
char *format(char *fmt, ...) {
  // Allocate a fixed-size buffer from the arena
  char *buf = (char *)xcalloc(1, 256);
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, 256, fmt, ap);
  va_end(ap);
  return buf;
}
