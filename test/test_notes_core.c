/* Host-side unit tests for notes_core (make test). */
#include <stdio.h>
#include <string.h>

#include "../src/notes_core.h"

static int failures;
#define CHECK(cond)                                          \
  do {                                                       \
    if (!(cond)) {                                           \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                            \
    }                                                        \
  } while (0)

static notes_list_t L; /* ~8 KB, keep off the stack */

static int parse(const char* s) {
  notes_clear(&L);
  return notes_parse(&L, s, (int)strlen(s));
}

static void test_plain_lines(void) {
  CHECK(parse("Milch\nBrot\r\n\n  Käse  \n") == 3);
  CHECK(strcmp(L.items[0].text, "Milch") == 0);
  CHECK(strcmp(L.items[1].text, "Brot") == 0); /* CRLF handled */
  CHECK(strcmp(L.items[2].text, "Käse") == 0); /* trimmed, UTF-8 kept */
  CHECK(!L.items[0].done);
}

static void test_prefixes(void) {
  CHECK(parse("- Eier\n* Butter\n• Äpfel\n1. Mehl\n12) Zucker\n") == 5);
  CHECK(strcmp(L.items[0].text, "Eier") == 0);
  CHECK(strcmp(L.items[1].text, "Butter") == 0);
  CHECK(strcmp(L.items[2].text, "Äpfel") == 0);
  CHECK(strcmp(L.items[3].text, "Mehl") == 0);
  CHECK(strcmp(L.items[4].text, "Zucker") == 0);
}

static void test_checkboxes(void) {
  CHECK(parse("☐ Tomaten\n☑ Gurke\n- [ ] Salz\n- [x] Pfeffer\n✔ Öl\n") == 5);
  CHECK(!L.items[0].done && strcmp(L.items[0].text, "Tomaten") == 0);
  CHECK(L.items[1].done && strcmp(L.items[1].text, "Gurke") == 0);
  CHECK(!L.items[2].done && strcmp(L.items[2].text, "Salz") == 0);
  CHECK(L.items[3].done && strcmp(L.items[3].text, "Pfeffer") == 0);
  CHECK(L.items[4].done && strcmp(L.items[4].text, "Öl") == 0);
}

static void test_not_a_prefix(void) {
  CHECK(parse("2024 Kalender\n-5 Grad\n") == 2);
  CHECK(strcmp(L.items[0].text, "2024 Kalender") == 0); /* number without ". " stays */
  CHECK(strcmp(L.items[1].text, "-5 Grad") == 0);       /* "-" without space stays */
}

static void test_truncation_utf8(void) {
  char line[200];
  int n = 0;
  for (int i = 0; i < 60; i++) line[n++] = (char)0xC3, line[n++] = (char)0xA4; /* "ä" x60 = 120 B */
  notes_clear(&L);
  CHECK(notes_parse(&L, line, n) == 1);
  const int len = (int)strlen(L.items[0].text);
  CHECK(len <= NOTES_ITEM_BYTES - 1);
  CHECK(len % 2 == 0); /* never ends inside a 2-byte sequence */
}

static void test_capacity(void) {
  char big[NOTES_MAX_ITEMS * 4 + 40];
  int n = 0;
  for (int i = 0; i < NOTES_MAX_ITEMS + 10; i++) big[n++] = 'x', big[n++] = '\n';
  notes_clear(&L);
  CHECK(notes_parse(&L, big, n) == NOTES_MAX_ITEMS);
  CHECK(L.count == NOTES_MAX_ITEMS);
  CHECK(!notes_add(&L, "y", 1));
}

static void test_toggle_remove(void) {
  parse("a\nb\nc\nd\n");
  notes_toggle(&L, 1);
  notes_toggle(&L, 3);
  notes_toggle(&L, 9); /* out of range: no effect */
  CHECK(notes_count_open(&L) == 2);
  CHECK(notes_remove_done(&L) == 2);
  CHECK(L.count == 2 && strcmp(L.items[0].text, "a") == 0 && strcmp(L.items[1].text, "c") == 0);
}

static void test_format_roundtrip(void) {
  char buf[512];
  parse("Milch\n☑ Brot\n- Käse\n");
  const int n = notes_format(&L, buf, (int)sizeof buf);
  CHECK(n > 0);
  buf[n] = '\0';
  CHECK(strcmp(buf, "- [ ] Milch\n- [x] Brot\n- [ ] Käse\n") == 0);
  notes_clear(&L);
  CHECK(notes_parse(&L, buf, n) == 3);
  CHECK(L.items[1].done && strcmp(L.items[1].text, "Brot") == 0);
  CHECK(notes_format(&L, buf, 10) == -1);
}

int main(void) {
  test_plain_lines();
  test_prefixes();
  test_checkboxes();
  test_not_a_prefix();
  test_truncation_utf8();
  test_capacity();
  test_toggle_remove();
  test_format_roundtrip();
  if (failures) {
    printf("%d check(s) failed\n", failures);
    return 1;
  }
  printf("notes_core: all tests passed\n");
  return 0;
}
