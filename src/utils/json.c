#include "utils/json.h"

#include <stdarg.h>
#include <stdio.h>

void json_init(json_t *json, char *buffer, size_t size) {
  *json = (json_t){.data = buffer, .size = size, .overflow = size == 0};
  if (size) {
    buffer[0] = '\0';
  }
}

void json_append(json_t *json, const char *format, ...) {
  if (json->overflow) {
    return;
  }
  va_list args;
  va_start(args, format);
  int written = vsnprintf(json->data + json->length, json->size - json->length,
                          format, args);
  va_end(args);
  if (written < 0 || (size_t)written >= json->size - json->length) {
    json->overflow = true;
    json->data[json->length] = '\0';  // Drop the truncated part
    return;
  }
  json->length += (size_t)written;
}

void json_string(json_t *json, const char *text) {
  if (!text) {
    json_append(json, "null");
    return;
  }
  json_append(json, "\"");
  for (const unsigned char *c = (const unsigned char *)text; *c; c++) {
    switch (*c) {
    case '"':
      json_append(json, "\\\"");
      break;
    case '\\':
      json_append(json, "\\\\");
      break;
    case '\n':
      json_append(json, "\\n");
      break;
    case '\r':
      json_append(json, "\\r");
      break;
    case '\t':
      json_append(json, "\\t");
      break;
    default:
      if (*c < 0x20) {
        json_append(json, "\\u%04x", *c);
      } else {
        json_append(json, "%c", *c);
      }
    }
  }
  json_append(json, "\"");
}
