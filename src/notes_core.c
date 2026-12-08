#include "notes_core.h"

/* Prefixes that start a list item. `done` is the ticked state they imply. */
typedef struct prefix {
  const char* text;
  bool done;
} prefix_t;

static const prefix_t kPrefixes[] = {
    /* checkbox forms first so "- [ ] " wins over "- " */
    {"- [ ] ", false}, {"- [x] ", true}, {"- [X] ", true}, {"* [ ] ", false}, {"* [x] ", true},
    {"[ ] ", false},   {"[x] ", true},   {"[X] ", true},
    {"\xE2\x98\x90 ", false}, /* ☐ */
    {"\xE2\x98\x91 ", true},  /* ☑ */
    {"\xE2\x98\x92 ", true},  /* ☒ */
    {"\xE2\x9C\x93 ", true},  /* ✓ */
    {"\xE2\x9C\x94 ", true},  /* ✔ */
    {"\xE2\x80\xA2 ", false}, /* • */
    {"- ", false},     {"* ", false},    {"+ ", false},
};

static int starts_with(const char* s, int len, const char* p) {
  int i = 0;
  for (; p[i]; i++) {
    if (i >= len || s[i] != p[i]) return 0;
  }
  return i;
}

static bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r'; }

/* Copies at most cap-1 bytes, never splitting a UTF-8 sequence, and NUL-terminates. */
static void copy_utf8(char* dst, int cap, const char* src, int len) {
  int n = len < cap - 1 ? len : cap - 1;
  if (n < len) {
    /* Back off continuation bytes (10xxxxxx) so the cut lands on a boundary. */
    while (n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80) n--;
  }
  for (int i = 0; i < n; i++) dst[i] = src[i];
  dst[n] = '\0';
}

void notes_clear(notes_list_t* l) { l->count = 0; }

bool notes_add(notes_list_t* l, const char* text, int len) {
  if (l->count >= NOTES_MAX_ITEMS || len <= 0) return false;
  notes_item_t* it = &l->items[l->count++];
  copy_utf8(it->text, NOTES_ITEM_BYTES, text, len);
  it->done = false;
  return true;
}

/* Parses one line (without the newline). Returns true if an item was added. */
static bool parse_line(notes_list_t* l, const char* s, int len) {
  while (len > 0 && is_space(*s)) s++, len--;
  while (len > 0 && is_space(s[len - 1])) len--;
  if (len == 0) return false;

  bool done = false;
  for (unsigned i = 0; i < sizeof kPrefixes / sizeof kPrefixes[0]; i++) {
    const int n = starts_with(s, len, kPrefixes[i].text);
    if (n) {
      s += n, len -= n;
      done = kPrefixes[i].done;
      break;
    }
  }
  /* Numbered lists: "12. " or "12) " */
  int d = 0;
  while (d < len && d < 3 && s[d] >= '0' && s[d] <= '9') d++;
  if (d > 0 && d + 1 < len && (s[d] == '.' || s[d] == ')') && s[d + 1] == ' ') s += d + 2, len -= d + 2;

  while (len > 0 && is_space(*s)) s++, len--;
  if (!notes_add(l, s, len)) return false;
  l->items[l->count - 1].done = done;
  return true;
}

int notes_parse(notes_list_t* l, const char* text, int len) {
  int added = 0, start = 0;
  for (int i = 0; i <= len; i++) {
    if (i == len || text[i] == '\n') {
      if (l->count >= NOTES_MAX_ITEMS) break;
      added += parse_line(l, text + start, i - start);
      start = i + 1;
    }
  }
  return added;
}

void notes_toggle(notes_list_t* l, int index) {
  if (index >= 0 && index < l->count) l->items[index].done = !l->items[index].done;
}

int notes_remove_done(notes_list_t* l) {
  int w = 0;
  for (int r = 0; r < l->count; r++) {
    if (l->items[r].done) continue;
    if (w != r) {
      /* field-wise copy: a struct assignment would emit memcpy */
      for (int i = 0; i < NOTES_ITEM_BYTES; i++) l->items[w].text[i] = l->items[r].text[i];
      l->items[w].done = false;
    }
    w++;
  }
  const int removed = l->count - w;
  l->count = w;
  return removed;
}

int notes_count_open(const notes_list_t* l) {
  int n = 0;
  for (int i = 0; i < l->count; i++) n += !l->items[i].done;
  return n;
}

int notes_format(const notes_list_t* l, char* buf, int len) {
  int o = 0;
  for (int i = 0; i < l->count; i++) {
    const char* p = l->items[i].done ? "- [x] " : "- [ ] ";
    for (; *p; p++) {
      if (o >= len) return -1;
      buf[o++] = *p;
    }
    for (const char* t = l->items[i].text; *t; t++) {
      if (o >= len) return -1;
      buf[o++] = *t;
    }
    if (o >= len) return -1;
    buf[o++] = '\n';
  }
  return o;
}
