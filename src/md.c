/* md.c - see md.h. */
#include "md.h"

static int is_space(char c) { return c == ' ' || c == '\t'; }
static int is_digit(char c) { return c >= '0' && c <= '9'; }
static int is_alnum(unsigned char c) {
  return is_digit((char)c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80;
}

/* Is s[i..e) a fence opener/closer ("```" or "~~~", at most 3 spaces in)? */
static int is_fence(const char* s, int i, int e) {
  int sp = 0;
  while (i < e && s[i] == ' ' && sp < 4) i++, sp++;
  if (sp > 3 || e - i < 3) return 0;
  const char c = s[i];
  return (c == '`' || c == '~') && s[i + 1] == c && s[i + 2] == c;
}

static int is_rule(const char* s, int i, int e) {
  char c = 0;
  int n = 0;
  for (; i < e; i++) {
    if (is_space(s[i])) continue;
    if (s[i] != '-' && s[i] != '*' && s[i] != '_') return 0;
    if (c && s[i] != c) return 0;
    c = s[i];
    n++;
  }
  return n >= 3;
}

/* Copies text into plain, removing inline markers. */
int md_inline(const char* s, int n, char* out, int cap) {
  int o = 0;
#define PUT(ch)                 \
  do {                          \
    if (o < cap) out[o] = (ch); \
    o++;                        \
  } while (0)
  for (int i = 0; i < n; i++) {
    const char c = s[i];
    if (c == '\\' && i + 1 < n && !is_alnum((unsigned char)s[i + 1]) && s[i + 1] != ' ') {
      PUT(s[++i]); /* escaped punctuation */
      continue;
    }
    if (c == '`') continue;
    if ((c == '*' || c == '_' || c == '~') && i + 1 < n && s[i + 1] == c) { /* ** __ ~~ */
      i++;
      continue;
    }
    if (c == '*' || c == '_') {
      /* single emphasis marker: only next to a word on one side and not inside a word */
      const int prev_word = i > 0 && is_alnum((unsigned char)s[i - 1]);
      const int next_word = i + 1 < n && is_alnum((unsigned char)s[i + 1]);
      if (prev_word != next_word && !(c == '_' && prev_word && next_word)) continue;
    }
    if (c == '!' && i + 1 < n && s[i + 1] == '[') continue; /* image: keep its alt text */
    if (c == '[') {
      /* [text](url) -> text */
      int close = -1;
      for (int j = i + 1; j < n; j++) {
        if (s[j] == ']') {
          close = j;
          break;
        }
      }
      if (close > 0 && close + 1 < n && s[close + 1] == '(') {
        int end = -1;
        for (int j = close + 2; j < n; j++) {
          if (s[j] == ')') {
            end = j;
            break;
          }
        }
        if (end > 0) {
          const int inner = md_inline(s + i + 1, close - i - 1, o < cap ? out + o : out, o < cap ? cap - o : 0);
          o += inner;
          i = end;
          continue;
        }
      }
    }
    PUT(c);
  }
#undef PUT
  return o < cap ? o : cap;
}

static void add_line(md_doc_t* d, int kind, int level, int raw, int raw_end, int box, int checked) {
  if (d->count >= MD_MAX_LINES) return;
  md_line_t* l = &d->lines[d->count++];
  l->numbered = 0;
  l->kind = (uint8_t)kind;
  l->level = (uint8_t)level;
  l->checked = (uint8_t)checked;
  l->box = (uint32_t)box;
  l->raw = (uint32_t)raw;
  l->raw_len = (uint16_t)(raw_end - raw);
  l->text = (uint32_t)d->plain_len;
  const int room = MD_MAX_TEXT - d->plain_len;
  int n;
  if (kind == MD_CODE) {
    n = raw_end - raw < room ? raw_end - raw : room;
    for (int i = 0; i < n; i++) d->plain[d->plain_len + i] = d->src[raw + i];
  } else {
    n = md_inline(d->src + raw, raw_end - raw, d->plain + d->plain_len, room);
  }
  if (n > 0xFFFF) n = 0xFFFF;
  /* never end inside a UTF-8 sequence after a cut */
  while (n > 0 && n == room && ((unsigned char)d->plain[d->plain_len + n - 1] & 0xC0) == 0x80) n--;
  l->text_len = (uint16_t)n;
  d->plain_len += n;
}

static void parse_line(md_doc_t* d, int s, int e) {
  const char* t = d->src;
  /* trim the end (also a CR) */
  while (e > s && (is_space(t[e - 1]) || t[e - 1] == '\r')) e--;
  int i = s, indent = 0;
  while (i < e && is_space(t[i])) indent += t[i] == '\t' ? 4 : 1, i++;
  if (i == e) return add_line(d, MD_BLANK, 0, i, i, 0, 0);

  /* heading */
  if (t[i] == '#') {
    int lv = 0;
    while (i + lv < e && t[i + lv] == '#') lv++;
    if (lv <= 6 && (i + lv == e || is_space(t[i + lv]))) {
      int c = i + lv;
      while (c < e && is_space(t[c])) c++;
      int ce = e; /* closing #s */
      while (ce > c && t[ce - 1] == '#') ce--;
      if (ce < e && ce > c && !is_space(t[ce - 1])) ce = e;
      while (ce > c && is_space(t[ce - 1])) ce--;
      return add_line(d, MD_HEADING, lv, c, ce, 0, 0);
    }
  }
  if (is_rule(t, i, e)) return add_line(d, MD_RULE, 0, i, i, 0, 0);
  if (t[i] == '>') {
    int c = i + 1;
    while (c < e && (t[c] == '>' || is_space(t[c]))) c++;
    return add_line(d, MD_QUOTE, 0, c, e, 0, 0);
  }

  /* list item */
  const int level = indent / 2 > 8 ? 8 : indent / 2;
  int c = -1, numbered_start = -1;
  if ((t[i] == '-' || t[i] == '*' || t[i] == '+') && i + 1 < e && is_space(t[i + 1])) {
    c = i + 2;
  } else if (is_digit(t[i])) {
    int j = i;
    while (j < e && is_digit(t[j]) && j - i < 9) j++;
    if (j < e && (t[j] == '.' || t[j] == ')') && j + 1 < e && is_space(t[j + 1])) {
      c = j + 2;
      numbered_start = i;
    }
  }
  if (c >= 0) {
    while (c < e && is_space(t[c])) c++;
    if (numbered_start < 0 && c + 2 < e && t[c] == '[' && t[c + 2] == ']' &&
        (t[c + 1] == ' ' || t[c + 1] == 'x' || t[c + 1] == 'X') && (c + 3 == e || is_space(t[c + 3]))) {
      const int box = c + 1;
      int body = c + 3;
      while (body < e && is_space(t[body])) body++;
      return add_line(d, MD_TASK, level, body, e, box, t[box] != ' ');
    }
    /* numbered items keep "1." in their text */
    add_line(d, MD_BULLET, level, numbered_start >= 0 ? numbered_start : c, e, 0, 0);
    if (numbered_start >= 0 && d->count > 0) d->lines[d->count - 1].numbered = 1;
    return;
  }
  return add_line(d, MD_TEXT, 0, i, e, 0, 0);
}

void md_parse(md_doc_t* d, const char* src, int len) {
  d->src = src;
  d->src_len = len;
  d->plain_len = 0;
  d->count = 0;
  int fence = 0;
  for (int s = 0; s < len && d->count < MD_MAX_LINES;) {
    int e = s;
    while (e < len && src[e] != '\n') e++;
    if (is_fence(src, s, e)) {
      fence = !fence;
    } else if (fence) {
      int ce = e;
      if (ce > s && src[ce - 1] == '\r') ce--;
      add_line(d, MD_CODE, 0, s, ce, 0, 0);
    } else {
      parse_line(d, s, e);
    }
    s = e + 1;
  }
  /* drop trailing blank lines */
  while (d->count > 0 && d->lines[d->count - 1].kind == MD_BLANK) d->count--;
}

static int same_raw(const md_doc_t* d, const md_line_t* l, const char* content, int n) {
  if (l->raw_len != n) return 0;
  for (int i = 0; i < n; i++)
    if (d->src[l->raw + i] != content[i]) return 0;
  return 1;
}

int md_find_task(const md_doc_t* d, const char* content, int n, int nth) {
  for (int i = 0; i < d->count; i++) {
    const md_line_t* l = &d->lines[i];
    if (l->kind == MD_TASK && same_raw(d, l, content, n) && nth-- == 0) return i;
  }
  return -1;
}

int md_task_occurrence(const md_doc_t* d, int i) {
  const md_line_t* target = &d->lines[i];
  int n = 0;
  for (int j = 0; j < i; j++) {
    const md_line_t* l = &d->lines[j];
    if (l->kind == MD_TASK && same_raw(d, l, d->src + target->raw, target->raw_len)) n++;
  }
  return n;
}

/* ---- layout ---- */

int32_t md_text_x(const md_layout_t* l, const md_line_t* line) {
  switch (line->kind) {
    case MD_BULLET:
    case MD_TASK:
      return line->level * l->indent_step + l->marker_w;
    case MD_QUOTE:
    case MD_CODE:
      return l->indent_step;
    default:
      return 0;
  }
}

static int utf8_next(const char* s, int i, int n) {
  i++;
  while (i < n && ((unsigned char)s[i] & 0xC0) == 0x80) i++;
  return i;
}

int md_wrap(const md_doc_t* d, const md_layout_t* l, md_row_t* rows, int max) {
  int count = 0;
  for (int li = 0; li < d->count && count < max; li++) {
    const md_line_t* line = &d->lines[li];
    const char* t = d->plain + line->text;
    const int n = line->text_len;
    const int32_t w = l->line_w - md_text_x(l, line);
    int start = 0, first = 1;
    if (n == 0 || line->kind == MD_RULE || line->kind == MD_BLANK) {
      rows[count++] = (md_row_t){(uint16_t)li, line->text, 0, 1};
      continue;
    }
    while (start < n && count < max) {
      /* longest prefix that fits, preferring a break after a space */
      int fit = start, last_space = -1, i = start;
      while (i < n) {
        const int next = utf8_next(t, i, n);
        if (l->width(l->ctx, t + start, next - start, line->kind) > w) break;
        if (t[i] == ' ') last_space = next;
        fit = next;
        i = next;
      }
      int end;
      if (fit >= n) end = n;
      else if (t[i] == ' ') end = i; /* the row ends right before a space */
      else if (last_space > start) end = last_space;
      else end = fit > start ? fit : utf8_next(t, start, n); /* one long word: hard break */
      int len = end - start;
      while (len > 0 && t[start + len - 1] == ' ') len--; /* no trailing spaces on a row */
      rows[count++] = (md_row_t){(uint16_t)li, line->text + (uint32_t)start, (uint16_t)len, (uint8_t)first};
      first = 0;
      start = end;
      while (start < n && t[start] == ' ') start++;
    }
  }
  return count;
}
