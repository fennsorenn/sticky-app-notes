/* Notes app for the seed OS: shows the Markdown notes in /Notes on the SD
 * card and ticks their task items. Notes are written on the phone (companion
 * page) and synced as files over Bluetooth.
 *
 * Input:
 * - swipe left/right: next/previous note (notes loop)
 * - DOWN, swipe up: next page; at the last page the next note
 * - UP, swipe down: previous page; at the first page the last page of the
 *   previous note
 * - tap a task item: tick/untick it; the file is re-read first and the item
 *   found again by its text, so a newer version from the phone is never
 *   overwritten by an old copy
 * - Action: read the notes again
 * Files changed by the phone arrive as STICKY_EV_FILES and are re-read.
 */
#include <stddef.h>
#include <sticky_api.h>
#include <sticky_ui.h>

#include "md.h"
#include "strings.h"
#include "icon.h"

#define NOTES_DIR "/Notes"
#define MAX_NOTES 50
#define NAME_CAP 96
#define SRC_CAP (64 * 1024)
#define MAX_ROWS 1500
#define MAX_PAGES 200

#define PAD 16
#define HEADER_H 60
#define FOOTER_H 44
#define INDENT 26
#define MARKER_W 36
#define BOX 22

static const sticky_api_t* g_api;
static int g_has_files;

static char g_names[MAX_NOTES][NAME_CAP];
static int g_count;
static int g_cur;
static int g_storage_ok = 1;

static char g_src[SRC_CAP];
static int g_src_len;
static int g_truncated;
static md_doc_t g_doc;
static md_row_t g_rows[MAX_ROWS];
static int g_row_count;
static int g_page_start[MAX_PAGES + 1];
static int g_pages = 1;
static int g_page;
static const char* g_msg; /* shown in the footer until the next change */

/* ---- small helpers (no libc) ---- */

static void copy(char* dst, const char* src, int n) {
  for (int i = 0; i < n; i++) dst[i] = src[i];
}

static int str_eq(const char* a, const char* b) {
  while (*a && *a == *b) a++, b++;
  return *a == *b;
}

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static int ends_with_md(const char* s) {
  const int n = sui_strlen(s);
  return n > 3 && s[n - 3] == '.' && lower(s[n - 2]) == 'm' && lower(s[n - 1]) == 'd';
}

/* Natural order: digit runs compare by value, letters ignore case. */
static int name_cmp(const char* a, const char* b) {
  while (*a && *b) {
    if (*a >= '0' && *a <= '9' && *b >= '0' && *b <= '9') {
      const char *ea = a, *eb = b;
      while (*a == '0') a++;
      while (*b == '0') b++;
      ea = a, eb = b;
      while (*ea >= '0' && *ea <= '9') ea++;
      while (*eb >= '0' && *eb <= '9') eb++;
      if (ea - a != eb - b) return (int)((ea - a) - (eb - b));
      for (; a < ea; a++, b++)
        if (*a != *b) return *a - *b;
      continue;
    }
    const char ca = lower(*a), cb = lower(*b);
    if (ca != cb) return (unsigned char)ca - (unsigned char)cb;
    a++, b++;
  }
  return (unsigned char)*a - (unsigned char)*b;
}

static void note_path(char* out, int cap, int i) {
  out[0] = '\0';
  sui_cat(out, cap, NOTES_DIR "/");
  sui_cat(out, cap, g_names[i]);
}

/* ---- fonts and layout ---- */

static int32_t font_of(int kind) { return kind == MD_HEADING ? STICKY_FONT_LARGE : STICKY_FONT_NORMAL; }
static uint32_t flags_of(int kind) { return kind == MD_HEADING ? STICKY_TEXT_BOLD : 0u; }

static int32_t measure(void* ctx, const char* t, int n, int kind) {
  (void)ctx;
  char buf[512];
  if (n > (int)sizeof buf - 1) n = (int)sizeof buf - 1;
  copy(buf, t, n);
  buf[n] = '\0';
  return g_api->text_width(font_of(kind), buf, flags_of(kind));
}

static md_layout_t layout_params(void) {
  md_layout_t l = {measure, 0, g_api->screen_width() - 2 * PAD, INDENT, MARKER_W};
  return l;
}

static int32_t row_h(const md_row_t* r) {
  const md_line_t* line = &g_doc.lines[r->line];
  int32_t h = g_api->line_height(font_of(line->kind)) + 6;
  if (line->kind == MD_HEADING && r->first) h += 8; /* air above a heading */
  if (line->kind == MD_TASK && h < BOX + 12) h = BOX + 12;
  if (line->kind == MD_BLANK) h = h / 2;
  return h;
}

static int32_t body_h(void) { return g_api->screen_height() - HEADER_H - FOOTER_H - 8; }

static void layout(void) {
  const md_layout_t l = layout_params();
  g_row_count = md_wrap(&g_doc, &l, g_rows, MAX_ROWS);
  g_pages = 0;
  int32_t y = 0;
  const int32_t room = body_h();
  for (int r = 0; r < g_row_count; r++) {
    const int32_t h = row_h(&g_rows[r]);
    const int blank = g_doc.lines[g_rows[r].line].kind == MD_BLANK;
    if (g_pages == 0 || (y + h > room && y > 0)) {
      if (blank && g_pages > 0) continue; /* no blank line at the top of a page */
      if (g_pages == MAX_PAGES) break;
      g_page_start[g_pages++] = r;
      y = 0;
    }
    y += h;
  }
  if (g_pages == 0) g_page_start[g_pages++] = 0;
  g_page_start[g_pages] = g_row_count;
  if (g_page >= g_pages) g_page = g_pages - 1;
}

/* ---- storage ---- */

static void remember_current(void) {
  if (g_count > 0) g_api->kv_set("cur", g_names[g_cur], (uint32_t)sui_strlen(g_names[g_cur]) + 1);
}

/* Reads the current note into g_src. Returns 0 on failure. */
static int read_current(void) {
  g_src_len = 0;
  g_truncated = 0;
  if (g_count == 0) return 0;
  char path[NAME_CAP + 16];
  note_path(path, sizeof path, g_cur);
  const int32_t size = g_api->file_size(path);
  if (size < 0) return 0;
  g_truncated = size > SRC_CAP;
  const int want = g_truncated ? SRC_CAP : (int)size;
  while (g_src_len < want) {
    const int32_t got = g_api->file_read(path, (uint32_t)g_src_len, g_src + g_src_len, (uint32_t)(want - g_src_len));
    if (got <= 0) break;
    g_src_len += got;
  }
  return 1;
}

static void load_current(void) {
  if (!read_current()) g_src_len = 0;
  md_parse(&g_doc, g_src, g_src_len);
  layout();
}

/* Lists /Notes again and keeps showing the same note if it still exists. */
static void scan(void) {
  char keep[NAME_CAP];
  keep[0] = '\0';
  if (g_count > 0) sui_cat(keep, NAME_CAP, g_names[g_cur]);
  else g_api->kv_get("cur", keep, NAME_CAP);
  keep[NAME_CAP - 1] = '\0';

  g_count = 0;
  g_storage_ok = 1;
  char name[NAME_CAP];
  uint32_t info = 0;
  for (uint32_t i = 0; g_count < MAX_NOTES; i++) {
    const int32_t r = g_api->file_list(NOTES_DIR, i, name, NAME_CAP, &info);
    if (r == STICKY_FILE_ENOENT && i == 0) {
      if (g_api->file_mkdir(NOTES_DIR) < 0) g_storage_ok = 0;
      break;
    }
    if (r < 0) {
      g_storage_ok = 0;
      break;
    }
    if (r == 0) break;
    if ((info & STICKY_FILE_DIR) || !ends_with_md(name) || sui_strlen(name) >= NAME_CAP - 1) continue;
    /* insertion sort */
    int at = g_count;
    while (at > 0 && name_cmp(g_names[at - 1], name) > 0) {
      copy(g_names[at], g_names[at - 1], NAME_CAP);
      at--;
    }
    g_names[at][0] = '\0';
    sui_cat(g_names[at], NAME_CAP, name);
    g_count++;
  }
  g_cur = 0;
  for (int i = 0; i < g_count; i++)
    if (str_eq(g_names[i], keep)) g_cur = i;
}

/* Ticks or unticks task line li, against the newest version of the file. */
static void toggle(int li) {
  if (g_truncated) {
    g_msg = S_TOO_BIG;
    return;
  }
  const md_line_t* l = &g_doc.lines[li];
  char content[1024];
  if (l->raw_len >= sizeof content) return;
  const int n = l->raw_len;
  copy(content, g_src + l->raw, n);
  const int nth = md_task_occurrence(&g_doc, li);

  if (!read_current() || g_truncated) {
    load_current();
    return;
  }
  md_parse(&g_doc, g_src, g_src_len);
  const int idx = md_find_task(&g_doc, content, n, nth);
  if (idx >= 0) {
    char* box = &g_src[g_doc.lines[idx].box];
    *box = *box == ' ' ? 'x' : ' ';
    char path[NAME_CAP + 16];
    note_path(path, sizeof path, g_cur);
    if (g_api->file_write(path, g_src, (uint32_t)g_src_len) < 0) {
      *box = *box == ' ' ? 'x' : ' ';
      g_msg = S_NO_STORAGE;
    }
    md_parse(&g_doc, g_src, g_src_len);
  }
  /* idx < 0: the phone changed that item meanwhile; just show the new version */
  layout();
}

/* ---- navigation ---- */

static void show_note(int i, int last_page) {
  if (g_count == 0) return;
  g_cur = ((i % g_count) + g_count) % g_count;
  g_page = 0;
  load_current();
  if (last_page) g_page = g_pages - 1;
  remember_current();
  g_api->request_redraw(STICKY_REDRAW_FULL);
}

static void next_page(void) {
  if (g_page + 1 < g_pages) {
    g_page++;
    g_api->request_redraw(STICKY_REDRAW_FAST);
  } else {
    show_note(g_cur + 1, 0);
  }
}

static void prev_page(void) {
  if (g_page > 0) {
    g_page--;
    g_api->request_redraw(STICKY_REDRAW_FAST);
  } else {
    show_note(g_cur - 1, 1);
  }
}

static void reload(void) {
  scan();
  load_current();
  g_api->request_redraw(STICKY_REDRAW_FULL);
}

/* ---- screen: one function for drawing and input (sticky_ui) ---- */

static void draw_row_text(const md_row_t* r, int32_t x, int32_t y, int32_t h, int kind, int strike) {
  char buf[512];
  int n = r->len < sizeof buf ? r->len : (int)sizeof buf - 1;
  copy(buf, g_doc.plain + r->start, n);
  buf[n] = '\0';
  const int32_t font = font_of(kind);
  const int32_t ty = y + (h - g_api->line_height(font)) / 2;
  sui_text(font, x, ty, buf, flags_of(kind));
  if (strike && n > 0) sui_fill(x, y + h / 2, g_api->text_width(font, buf, flags_of(kind)), 2, 1);
}

static void header(int32_t w) {
  if (!sui_drawing()) return;
  char title[NAME_CAP + 4];
  title[0] = '\0';
  if (g_count > 0) {
    sui_cat(title, NAME_CAP, g_names[g_cur]);
    title[sui_strlen(title) - 3] = '\0'; /* without ".md" */
  } else {
    sui_cat(title, sizeof title, S_APP_NAME);
  }
  char pos[16];
  pos[0] = '\0';
  if (g_count > 1) {
    sui_cat_int(pos, sizeof pos, g_cur + 1);
    sui_cat(pos, sizeof pos, "/");
    sui_cat_int(pos, sizeof pos, g_count);
  }
  const int32_t pos_w = g_api->text_width(STICKY_FONT_NORMAL, pos, 0);
  const int32_t room = w - 2 * PAD - pos_w - 12;
  /* cut the title to fit, at a character boundary, with an ellipsis */
  if (g_api->text_width(STICKY_FONT_LARGE, title, STICKY_TEXT_BOLD) > room) {
    int n = sui_strlen(title);
    while (n > 0) {
      do n--;
      while (n > 0 && ((unsigned char)title[n] & 0xC0) == 0x80);
      title[n] = '\0';
      char t[NAME_CAP + 4];
      t[0] = '\0';
      sui_cat(t, sizeof t, title);
      sui_cat(t, sizeof t, "…");
      if (g_api->text_width(STICKY_FONT_LARGE, t, STICKY_TEXT_BOLD) <= room) {
        sui_cat(title, sizeof title, "…");
        break;
      }
    }
  }
  const int32_t lh = g_api->line_height(STICKY_FONT_LARGE);
  sui_text(STICKY_FONT_LARGE, PAD, (HEADER_H - lh) / 2, title, STICKY_TEXT_BOLD);
  sui_text(STICKY_FONT_NORMAL, w - PAD - pos_w, (HEADER_H - g_api->line_height(STICKY_FONT_NORMAL)) / 2, pos, 0);
  sui_fill(0, HEADER_H - 2, w, 2, 1);
}

static void footer(int32_t w, int32_t h) {
  if (!sui_drawing()) return;
  const int32_t y = h - FOOTER_H;
  sui_fill(0, y, w, 1, 1);
  char line[48];
  line[0] = '\0';
  if (g_msg) {
    sui_cat(line, sizeof line, g_msg);
  } else if (g_pages > 1) {
    sui_cat(line, sizeof line, S_PAGE " ");
    sui_cat_int(line, sizeof line, g_page + 1);
    sui_cat(line, sizeof line, "/");
    sui_cat_int(line, sizeof line, g_pages);
  }
  sui_text_centered(STICKY_FONT_SMALL, w / 2, y + (FOOTER_H - g_api->line_height(STICKY_FONT_SMALL)) / 2, line, 0);
}

static void empty_state(int32_t w, int32_t h) {
  if (!sui_drawing()) return;
  const char* big = g_storage_ok ? S_NO_NOTES : S_NO_STORAGE;
  const int32_t y = h / 2 - 40;
  sui_text_centered(STICKY_FONT_LARGE, w / 2, y, big, STICKY_TEXT_BOLD);
  if (g_storage_ok) sui_text_centered(STICKY_FONT_SMALL, w / 2, y + 50, S_NO_NOTES_HINT, 0);
}

static void screen(void) {
  const int32_t w = g_api->screen_width(), h = g_api->screen_height();
  sui_frame(0, 0, w, h, SUI_ROT_0);
  header(w);
  if (!g_has_files) {
    if (sui_drawing()) sui_text_centered(STICKY_FONT_NORMAL, w / 2, h / 2, S_NEED_OS, 0);
    return;
  }
  if (g_count == 0) {
    empty_state(w, h);
    return;
  }
  const md_layout_t l = layout_params();
  int32_t y = HEADER_H + 8;
  for (int r = g_page_start[g_page]; r < g_page_start[g_page + 1]; r++) {
    const md_row_t* row = &g_rows[r];
    const md_line_t* line = &g_doc.lines[row->line];
    const int32_t rh = row_h(row);
    const int32_t top = line->kind == MD_HEADING && row->first ? y + 8 : y;
    const int32_t th = line->kind == MD_HEADING && row->first ? rh - 8 : rh;
    const int32_t x = PAD + md_text_x(&l, line);
    if (line->kind == MD_TASK && sui_tap_in(0, y, w, rh)) {
      g_msg = 0;
      toggle(row->line);
      g_api->request_redraw(STICKY_REDRAW_FAST);
      return; /* rows changed */
    }
    if (sui_drawing()) {
      switch (line->kind) {
        case MD_RULE:
          sui_fill(PAD, y + rh / 2, w - 2 * PAD, 2, 1);
          break;
        case MD_TASK:
          if (row->first) {
            const int32_t bx = x - MARKER_W + 4, by = top + (th - BOX) / 2;
            if (line->checked) {
              sui_fill(bx, by, BOX, BOX, 1);
              sui_fill(bx + 5, by + 5, BOX - 10, BOX - 10, 0); /* filled box with a white core */
              sui_fill(bx + 8, by + 8, BOX - 16, BOX - 16, 1);
            } else {
              sui_rect(bx, by, BOX, BOX, 2, 1);
            }
          }
          draw_row_text(row, x, top, th, line->kind, line->checked);
          break;
        case MD_BULLET:
          if (row->first && !line->numbered) sui_fill(x - MARKER_W + 10, top + th / 2 - 4, 8, 8, 1);
          draw_row_text(row, x, top, th, line->kind, 0);
          break;
        case MD_QUOTE:
          sui_fill(PAD + 2, y, 4, rh, 1);
          draw_row_text(row, x, top, th, line->kind, 0);
          break;
        case MD_BLANK:
          break;
        default:
          draw_row_text(row, x, top, th, line->kind, 0);
      }
    }
    y += rh;
  }
  footer(w, h);
}

/* ---- app callbacks ---- */

static int notes_start(void) {
  if (g_has_files) {
    scan();
    load_current();
  }
  return 0;
}

static void notes_resume(void) {
  if (g_has_files) {
    scan(); /* the phone may have synced meanwhile */
    load_current();
  }
  g_api->request_redraw(STICKY_REDRAW_FULL);
}

static void notes_event(const sticky_event_t* ev) {
  if (!g_has_files) return;
  if (ev->type == STICKY_EV_FILES) {
    scan();
    load_current();
    g_api->request_redraw(STICKY_REDRAW_FULL);
    return;
  }
  if (ev->type == STICKY_EV_BUTTON) {
    g_msg = 0;
    if (ev->code == STICKY_BTN_DOWN) next_page();
    else if (ev->code == STICKY_BTN_UP) prev_page();
    else if (ev->code == STICKY_BTN_ACTION) reload();
    return;
  }
  if (ev->type == STICKY_EV_SWIPE) {
    g_msg = 0;
    sui_begin(g_api, ev);
    switch (sui_swipe_dir()) {
      case STICKY_SWIPE_LEFT:
        show_note(g_cur + 1, 0);
        break;
      case STICKY_SWIPE_RIGHT:
        show_note(g_cur - 1, 0);
        break;
      case STICKY_SWIPE_UP:
        next_page();
        break;
      case STICKY_SWIPE_DOWN:
        prev_page();
        break;
    }
    return;
  }
  if (ev->type == STICKY_EV_TAP) {
    sui_begin(g_api, ev);
    screen();
  }
}

static void notes_draw(void) {
  sui_begin(g_api, 0);
  g_api->clear();
  screen();
}

static const sticky_app_t g_app = {
    .api_version = STICKY_API_VERSION,
    .name = S_APP_NAME,
    .on_start = notes_start,
    .on_resume = notes_resume,
    .on_event = notes_event,
    .on_draw = notes_draw,
    .icon = kIcon,
};

STICKY_APP_ENTRY {
  g_api = api;
  if (api->version < 1 || api->size < offsetof(sticky_api_t, lang) + sizeof(api->lang)) return 0;
  g_has_files = api->size >= offsetof(sticky_api_t, file_rename) + sizeof(api->file_rename);
  return &g_app;
}
