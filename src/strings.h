/* UI strings, language chosen at build time (make APP_LANG=de|en). */
#ifndef NOTES_STRINGS_H
#define NOTES_STRINGS_H

#ifdef APP_LANG_DE
#define S_APP_NAME "Notizen"
#define S_NO_NOTES "Noch keine Notizen"
#define S_NO_NOTES_HINT "Lege Notizen auf dem Handy an und tippe dort auf Sync."
#define S_NO_STORAGE "SD-Karte nicht lesbar"
#define S_PAGE "Seite"
#define S_TOO_BIG "Notiz zu groß: Abhaken hier nicht möglich"
#define S_NEED_OS "Dieses System ist zu alt für die Notizen-App."
#else
#define S_APP_NAME "Notes"
#define S_NO_NOTES "No notes yet"
#define S_NO_NOTES_HINT "Create notes on your phone and tap Sync there."
#define S_NO_STORAGE "Cannot read the SD card"
#define S_PAGE "Page"
#define S_TOO_BIG "Note too large: cannot tick items here"
#define S_NEED_OS "This system is too old for the notes app."
#endif

#endif
