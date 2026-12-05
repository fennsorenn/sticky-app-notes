# App (`src/main.c`)

Status: implemented, untested on device.

- Reads `/Notes/*.md` through the sdk file API, sorted naturally; the file name without `.md`
  is the title. Limit `MAX_NOTES` (50); larger files are cut (`SRC_CAP`, parser limits).
- Remembers the current note's name in kv key `cur`.
- Paginates the wrapped rows (paging, not scrolling).
- Input: swipe left/right = next/previous note (notes loop); UP/DOWN buttons or vertical
  swipes = page; tap on a task = toggle; Action button = reload.
- Toggle is read-modify-write: re-read the file, find the task by text + nth occurrence
  (`md_find_task`), flip the box byte, write the whole file (`file_write`). A newer phone
  version on the card is therefore not overwritten by a stale in-memory copy.
- `STICKY_EV_FILES` (phone changed files) triggers a rescan.
- UI strings: `src/strings.h` (language chosen at build time, `APP_LANG`).
