# Markdown parser and layout (`src/md.c`, `src/md.h`)

Plain C without libc, so it builds into the app and into host tests (`test/test_md.c`,
`make test`, ASan/UBSan).

## Parsing (`md_parse`)

- One source line = one display line (a single newline is a line break).
- Line kinds (`MD_*`): blank, text, heading (`#`..`######`, level 1-6), bullet (`- * +` and
  numbered `1.` / `1)`, level = nesting), task (`- [ ]` / `- [x]`, `box` = source offset of the
  box character), quote (`>`), rule (`---` `***` `___`), code (inside ``` or ~~~ fences, shown
  as is).
- Inline markers (`**bold**`, `*em*`, `` `code` ``, `~~strike~~`, `[link](url)`, `\` escapes)
  are stripped by `md_inline`; the device draws one text style per line.
- Limits: `MD_MAX_LINES` (400) lines, `MD_MAX_TEXT` (48 KB) of display text; the rest is cut,
  not rejected.
- Display text goes into `doc->plain`; `md_line_t` keeps offsets into both source and plain.

## Task lookup

`md_task_occurrence(doc, i)` and `md_find_task(doc, content, n, nth)` identify a task by its
source text (without the box) plus its occurrence index among identical lines. The app uses
this to find the same task again after re-reading the file; the phone's merge
(`../companion` `notes/merge.js`) matches ticks the same way.

## Layout (`md_wrap`)

`md_layout_t` gives a width callback (per line kind), row width, indent per nesting level
and marker width. `md_wrap` word-wraps all lines into `md_row_t` rows (`first` marks the row
that draws the bullet/box); `md_text_x` gives a line's text x offset.

## Extending

New line kind: add an `MD_*` value, recognise it in `md_parse`, handle it in the app's
drawing code (`src/main.c`) and add a case to `test/test_md.c`.
