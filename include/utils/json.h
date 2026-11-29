#ifndef BONGOCAT_JSON_H
#define BONGOCAT_JSON_H

#include "utils/error.h"

#include <stdbool.h>
#include <stddef.h>

// Appends JSON text to a fixed buffer. The text is always NUL-terminated;
// once something does not fit, overflow stays set and the text is unusable.
typedef struct {
  char *data;
  size_t size;
  size_t length;
  bool overflow;
} json_t;

void json_init(json_t *json, char *buffer, size_t size);
// Appends formatted text verbatim.
void json_append(json_t *json, const char *format, ...) BONGOCAT_PRINTF(2);
// Appends text as a quoted, escaped JSON string, or null when text is NULL.
void json_string(json_t *json, const char *text);

#endif  // BONGOCAT_JSON_H
