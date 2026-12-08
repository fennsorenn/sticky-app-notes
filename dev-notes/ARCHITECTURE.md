# Architecture (app-notes)

Native app for the seed OS (`../os`), built against `../sdk` into a loadable ELF
(`make`, installed to an apps slot with `make install SLOT=2`). Shows Markdown notes from
`/Notes/*.md` on the SD card; the only edit on the device is ticking task items. Notes are
written and synced by the phone (`../companion` `notes/`) over the BLE file protocol.
Design: `../sdk/dev-notes/plans/notes-md.md` (supersedes the earlier to-do/shopping-list
design).

## Modules

| Module | Status | Notes |
|--------|--------|-------|
| Markdown parser + layout (`src/md.c/.h`) | implemented, host-tested | Line-based Markdown subset, inline markers stripped, word-wrap into rows. Plain C, no libc. See [modules/md.md](modules/md.md). |
| App (`src/main.c`) | implemented, untested on device | Note list, pagination, navigation, task toggle, `STICKY_EV_FILES` rescan. Uses the sdk file API (`file_*`) and `sticky_ui`. See [modules/app.md](modules/app.md). |
| Host tests (`make test`) | implemented | `test/test_md.c` (parser/layout); `test/test_notes_core.c` covers the old list core. |
| Old to-do list core (`src/notes_core.c/.h`) | superseded | Not built into the app any more (`SRCS` = `main.c md.c`); still has host tests. |
| Home icon (`src/icon.h`) | implemented | Branch `feature/app-icons`. Generated from Lucide `sticky-note` (license embedded) with `../sdk/tools/svg2icon.py`; regenerate to change it. App sets `.icon = kIcon` (sdk API v2; a v1 host rejects the app). |

## Dependencies

- Needs a host with the file API (`../sdk` `feature/files-api`, `../os` `feature/app-files`).
- Host-side mock renderer for previewing layout lives outside the repo:
  `../devtools/mock_notes.c`.
