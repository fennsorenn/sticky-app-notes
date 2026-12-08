/* Host-side unit tests for md.c (make test). */
#include <stdio.h>
#include <string.h>

#include "../src/md.h"

static int failures;
#define CHECK(cond)                                          \
  do {                                                       \
    if (!(cond)) {                                           \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                            \
    }                                                        \
  } while (0)

static md_doc_t D; /* large, keep off the stack */

static void parse(const char* s) { md_parse(&D, s, (int)strlen(s)); }
static int text_is(int i, const char* want) {
  const md_line_t* l = &D.lines[i];
  return (int)strlen(want) == l->text_len && memcmp(D.plain + l->text, want, l->text_len) == 0;
}

static void test_kinds(void) {
  parse("# Title\nplain\n- bullet\n  * nested\n1. first\n- [ ] open\n- [x] done\n> quote\n---\n\n## Sub ##\n");
  CHECK(D.count == 11);
  CHECK(D.lines[0].kind == MD_HEADING && D.lines[0].level == 1 && text_is(0, "Title"));
  CHECK(D.lines[1].kind == MD_TEXT && text_is(1, "plain"));
  CHECK(D.lines[2].kind == MD_BULLET && D.lines[2].level == 0 && text_is(2, "bullet"));
  CHECK(D.lines[3].kind == MD_BULLET && D.lines[3].level == 1 && text_is(3, "nested"));
  CHECK(D.lines[4].kind == MD_BULLET && D.lines[4].numbered && text_is(4, "1. first"));
  CHECK(!D.lines[2].numbered);
  CHECK(D.lines[5].kind == MD_TASK && !D.lines[5].checked && text_is(5, "open"));
  CHECK(D.lines[6].kind == MD_TASK && D.lines[6].checked && text_is(6, "done"));
  CHECK(D.lines[7].kind == MD_QUOTE && text_is(7, "quote"));
  CHECK(D.lines[8].kind == MD_RULE);
  CHECK(D.lines[9].kind == MD_BLANK);
  CHECK(D.lines[10].kind == MD_HEADING && D.lines[10].level == 2 && text_is(10, "Sub"));
}

static void test_task_box_offset(void) {
  const char* s = "intro\n  - [ ] Milch\r\n- [X] Brot";
  parse(s);
  CHECK(D.count == 3);
  CHECK(D.lines[1].kind == MD_TASK && D.lines[1].level == 1 && s[D.lines[1].box] == ' ');
  CHECK(text_is(1, "Milch")); /* CR trimmed */
  CHECK(D.lines[2].checked && s[D.lines[2].box] == 'X');
  /* not tasks: no space after the box, numbered item with a box */
  parse("- [ ]x\n1. [ ] a\n-[ ] b");
  CHECK(D.lines[0].kind == MD_BULLET && D.lines[1].kind == MD_BULLET && D.lines[2].kind == MD_TEXT);
}

static void test_inline(void) {
  parse("**bold** and *em* and _em_ and `code`\n[link](http://x) ![img](y.png)\nsnake_case_name 2*3*4 \\*star\\*\n~~gone~~ kept");
  CHECK(text_is(0, "bold and em and em and code"));
  CHECK(text_is(1, "link img"));
  CHECK(text_is(2, "snake_case_name 2*3*4 *star*"));
  CHECK(text_is(3, "gone kept"));
}

static void test_fence_and_trailing_blanks(void) {
  parse("a\n```\n# not a heading\n  - [ ] not a task\n```\nb\n\n\n");
  CHECK(D.count == 4);
  CHECK(D.lines[1].kind == MD_CODE && text_is(1, "# not a heading"));
  CHECK(D.lines[2].kind == MD_CODE && text_is(2, "  - [ ] not a task"));
  CHECK(D.lines[3].kind == MD_TEXT && text_is(3, "b")); /* trailing blanks dropped */
}

static void test_find_task(void) {
  const char* s = "- [ ] Milch\n- [x] Brot\n- [ ] Milch\n- [ ] Käse";
  parse(s);
  CHECK(md_task_occurrence(&D, 0) == 0);
  CHECK(md_task_occurrence(&D, 2) == 1);
  CHECK(md_find_task(&D, "Milch", 5, 0) == 0);
  CHECK(md_find_task(&D, "Milch", 5, 1) == 2);
  CHECK(md_find_task(&D, "Milch", 5, 2) == -1);
  CHECK(md_find_task(&D, "Käse", (int)strlen("Käse"), 0) == 3);
  CHECK(md_find_task(&D, "Brot", 4, 0) == 1);
}

/* fixed 10 px per byte, headings 20 */
static int32_t width(void* ctx, const char* t, int n, int kind) {
  (void)ctx, (void)t;
  return n * (kind == MD_HEADING ? 20 : 10);
}

static md_row_t R[200];

static int row_is(int r, const char* want) {
  return (int)strlen(want) == R[r].len && memcmp(D.plain + R[r].start, want, R[r].len) == 0;
}

static void test_wrap(void) {
  md_layout_t L = {width, 0, 100, 20, 30};
  parse("aaa bbb ccc ddd\n- [ ] one two three\nxxxxxxxxxxxxxxx\n\n# Hi you");
  const int n = md_wrap(&D, &L, R, 200);
  /* "aaa bbb" = 70 px, + " ccc" = 110 > 100 */
  CHECK(row_is(0, "aaa bbb") && R[0].first && R[0].line == 0);
  CHECK(row_is(1, "ccc ddd") && !R[1].first);
  /* task text starts at 30 px: 70 px of room */
  CHECK(md_text_x(&L, &D.lines[1]) == 30);
  CHECK(row_is(2, "one two") && R[2].first && R[2].line == 1);
  CHECK(row_is(3, "three"));
  /* a word longer than a row breaks hard */
  CHECK(row_is(4, "xxxxxxxxxx") && row_is(5, "xxxxx"));
  CHECK(R[6].len == 0 && R[6].line == 3); /* the blank line keeps a row */
  CHECK(row_is(7, "Hi") && row_is(8, "you")); /* headings measure wider */
  CHECK(n == 9);
}

static void test_utf8_wrap(void) {
  md_layout_t L = {width, 0, 40, 20, 30};
  parse("ääää"); /* 8 bytes = 80 px: must split between characters */
  const int n = md_wrap(&D, &L, R, 200);
  CHECK(n == 2 && row_is(0, "ää") && row_is(1, "ää"));
}

int main(void) {
  test_kinds();
  test_task_box_offset();
  test_inline();
  test_fence_and_trailing_blanks();
  test_find_task();
  test_wrap();
  test_utf8_wrap();
  if (failures) {
    printf("md: %d failure(s)\n", failures);
    return 1;
  }
  printf("md: all tests passed\n");
  return 0;
}
