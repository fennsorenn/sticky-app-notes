/*
 * md.h - the Markdown subset notes use, independent of drawing and storage.
 * Plain C, no libc: builds into the loadable app and into host tests.
 *
 * Every source line is one display line (a single newline is a line break,
 * as in most notes apps). Recognised per line: headings (#..######),
 * bullets (- * +), numbered items (1. 1)), task items (- [ ] / - [x]),
 * quotes (>), rules (--- *** ___), fenced code (``` or ~~~) and blank lines.
 * Inline markers (**bold**, *em*, `code`, ~~strike~~, [link](url), \escapes)
 * are removed for display; the device has one text style per line.
 */
#ifndef NOTES_MD_H
#define NOTES_MD_H

#include <stdint.h>

#define MD_MAX_LINES 400
#define MD_MAX_TEXT (48 * 1024) /* bytes of a note that are shown; the rest is cut */

enum {
  MD_BLANK = 0,
  MD_TEXT,
  MD_HEADING, /* level 1..6 */
  MD_BULLET,  /* level = nesting depth; numbered items keep their number in the text */
  MD_TASK,    /* level = nesting depth; checked; box = offset of the ' ' or 'x' */
  MD_QUOTE,
  MD_RULE,
  MD_CODE, /* a line inside a fence, shown as is */
};

typedef struct md_line {
  uint32_t raw;       /* offset of the line's content in the source (after markers) */
  uint16_t raw_len;   /* its length in the source */
  uint32_t text;      /* offset of the display text in doc->plain */
  uint16_t text_len;  /* its length */
  uint32_t box;       /* MD_TASK: offset of the box character in the source */
  uint8_t kind;       /* MD_* */
  uint8_t level;
  uint8_t checked;
  uint8_t numbered; /* MD_BULLET: "1." style, the number is part of the text */
} md_line_t;

typedef struct md_doc {
  const char* src; /* the source the offsets point into (not owned) */
  int src_len;
  char plain[MD_MAX_TEXT];
  int plain_len;
  md_line_t lines[MD_MAX_LINES];
  int count;
} md_doc_t;

/* Parses src[0..len). Lines beyond MD_MAX_LINES or text beyond MD_MAX_TEXT are dropped. */
void md_parse(md_doc_t* d, const char* src, int len);

/* Writes the display text of an inline Markdown span (markers removed). Returns the length. */
int md_inline(const char* s, int n, char* out, int cap);

/* The nth (0-based) task line whose source content equals content[0..n), or -1. */
int md_find_task(const md_doc_t* d, const char* content, int n, int nth);
/* How many task lines before line index i have the same source content as line i. */
int md_task_occurrence(const md_doc_t* d, int i);

/* ---- layout ---- */

/* Width in pixels of text[0..n) as drawn for a line of the given kind. */
typedef int32_t (*md_width_fn)(void* ctx, const char* text, int n, int kind);

typedef struct md_row {
  uint16_t line;  /* index into doc->lines */
  uint32_t start; /* offset in doc->plain */
  uint16_t len;
  uint8_t first; /* first row of its line: draws the bullet / box */
} md_row_t;

typedef struct md_layout {
  md_width_fn width;
  void* ctx;
  int32_t line_w;               /* usable width of a row */
  int32_t indent_step;          /* per nesting level */
  int32_t marker_w;             /* room for a bullet or a box */
} md_layout_t;

/* Left edge (relative to the text area) of a line's text. */
int32_t md_text_x(const md_layout_t* l, const md_line_t* line);

/* Word-wraps every line into rows. Returns the number of rows (at most max). */
int md_wrap(const md_doc_t* d, const md_layout_t* l, md_row_t* rows, int max);

#endif /* NOTES_MD_H */
