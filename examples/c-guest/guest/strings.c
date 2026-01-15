#include "chibicc.h"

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
