#include "test_helpers.h"
#include "utils/json.h"

#include <string.h>

int main(void) {
  char buffer[128];
  json_t json;
  json_init(&json, buffer, sizeof(buffer));
  json_append(&json, "{\"a\":%d,\"b\":", 1);
  json_string(&json, "q\"b\\n\nr\rt\t\x01\x1f");
  json_append(&json, ",\"c\":");
  json_string(&json, NULL);
  json_append(&json, "}");
  TEST_ASSERT(!json.overflow);
  TEST_ASSERT(strcmp(buffer, "{\"a\":1,\"b\":\"q\\\"b\\\\n\\nr\\rt\\t"
                             "\\u0001\\u001f\",\"c\":null}") == 0);
  TEST_ASSERT(json.length == strlen(buffer));

  // Text that does not fit sets a sticky overflow and stays terminated.
  char small[4];
  json_init(&json, small, sizeof(small));
  json_string(&json, "long");
  TEST_ASSERT(json.overflow && strlen(small) < sizeof(small));
  json_append(&json, "x");
  TEST_ASSERT(json.overflow && strlen(small) < sizeof(small));
  return 0;
}
