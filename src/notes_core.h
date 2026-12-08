/*
 * notes_core.h - to-do/shopping list model, independent of drawing, input and
 * transfer. Plain C, no libc: builds into the loadable app and into host tests.
 *
 * Text in and out is UTF-8, one item per line. Input accepts common list
 * prefixes ("- ", "* ", "• ", "☐ ", "☑ ", "✓ ", "✔ ", "- [ ] ", "- [x] ",
 * "1. ", "1) ") and keeps the ticked state where the prefix carries one.
 * Output is "- [ ] item" / "- [x] item" (round-trips through the parser).
 */
#ifndef NOTES_CORE_H
#define NOTES_CORE_H

#include <stdbool.h>
#include <stdint.h>

#define NOTES_MAX_ITEMS 100
#define NOTES_ITEM_BYTES 80 /* incl. terminating NUL; longer items are cut at a UTF-8 boundary */

typedef struct notes_item {
  char text[NOTES_ITEM_BYTES];
  bool done;
} notes_item_t;

typedef struct notes_list {
  int count;
  notes_item_t items[NOTES_MAX_ITEMS];
} notes_list_t;

void notes_clear(notes_list_t* l);

/* Appends the items found in text[0..len). Returns the number added; stops
 * silently when the list is full. */
int notes_parse(notes_list_t* l, const char* text, int len);

/* Appends one item (prefixes are not interpreted). Returns false if full or empty. */
bool notes_add(notes_list_t* l, const char* text, int len);

void notes_toggle(notes_list_t* l, int index);
/* Removes all ticked items, keeping the order of the rest. Returns how many. */
int notes_remove_done(notes_list_t* l);
int notes_count_open(const notes_list_t* l);

/* Writes the list as text. Returns bytes written (no NUL), or -1 if buf is too small. */
int notes_format(const notes_list_t* l, char* buf, int len);

#endif /* NOTES_CORE_H */
