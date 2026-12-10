/* types_json.h - C interface of types_json.cpp (the load-type files, for ui.c). Modes: 0 merge, 1 append, 2 replace. */
#ifndef TDFMM_TYPES_JSON_H
#define TDFMM_TYPES_JSON_H
#include <stddef.h>
#include <wchar.h>
#ifdef __cplusplus
extern "C" {
#endif
int tj_mode_index(const char *key);   /* "merge" -> 0 ...; -1 if none */
const char *tj_mode_key(int mode);    /* 0 -> "merge" ... */
/* <user>\mods\tdfmm.json: fn for each folder with a valid mode; the count, -1 if there's no file, -2 if it isn't a
   JSON object */
int tj_load(const wchar_t *path, void (*fn)(void *ctx, const char *folder, int mode), void *ctx);
/* sets one folder's mode, keeping everything else in the file (written safely). 1 saved; 2 saved, the old file wasn't
   a JSON object and was kept as tdfmm.json.bad; 0 failed */
int tj_save(const wchar_t *path, const char *folder, int mode);
/* the author's default from the mod's mod.json "tdfmm" block (mods\<folder>, else the Workshop folder); -1 if none */
int tj_author_mode(const wchar_t *game_dir, const char *folder);
int tj_mod_name(const wchar_t *game_dir, const char *folder, char *out, size_t n);   /* mod.json "name"; 0 if none */
/* mods.json's folder names into out, NUL-separated, a second NUL at the end; the count */
int tj_folders(const wchar_t *mods_json, char *out, size_t n);

/* ---- the advanced mode (0.3, 📄5.3m). Load types by index: 0 merge, 1 append (Add only), 2 replace, 3 off,
   4 add_new (Add new items). Presets: -1 none, 0 mod_default, 1 new_content_only, 2 replace_all. Classes: the 12 the
   menu shows, in its order (TJ_CLASSES). Per class -1 = not set (from the preset, else the mod's load type). */
#define TJ_CLASSES 12
#define TJ_MODES 6   /* merge, append, replace, off, add_new, combine */
const char *tj_class_id(int i);
const char *tj_class_name(int i);
/* slot links (📄5.3n): add suggested lines to the mod's EMM Files\\slot_types.txt; a sentence for the player in msg;
   the lines added, or -1 */
int tj_suggest_slots(const wchar_t *game_dir, const char *folder, char *msg, int n);
int tj_class_off_adds(int i);                       /* icons, music, extras: Off keeps the new files, shown as Add only */
int tj_class_modes(int i, int *out, int n);          /* the load types class i can take, its default first; count */
int tj_effective(int cls, int preset, int base_mode); /* what class cls gets with no class setting */
const char *tj_preset_key(int p);
/* how many files of each class a mod has (mods\<folder>, else the Workshop folder); -1 if not found */
int tj_mod_class_counts(const wchar_t *game_dir, const char *folder, int *counts);   /* counts[TJ_CLASSES + 1]: the last is Others */
/* every folder's advanced settings: fn(folder, preset, classes[TJ_CLASSES], allow_remove: -1 unset, 0, 1) */
/* Run in (📄5.3m §3): the modes a mod doesn't run in, a bit each: 1 base (Campaign, with skirmish), 2 Resistance
   (Uprising), 4 Legion, 8 Canada; saved as "off_in": ["legion", ...] */
#define TJ_RUN 4
const char *tj_run_key(int i);    /* base, resistance, legion, canada */
const char *tj_run_name(int i);   /* Campaign, Uprising, Legion, Canada */
/* the mod's own custom setup, kept while a preset or load type is picked so Custom can bring it back (user, 5 Dec):
   "custom": {"mode": ..., "preset": ..., "classes": {...}}; c_classes NULL = none kept */
typedef struct { int has, preset, mode, classes[TJ_CLASSES]; } tj_custom;
int tj_load_adv(const wchar_t *path, void (*fn)(void *ctx, const char *folder, int preset, const int *classes, int allow_remove, int off, const tj_custom *c), void *ctx);
/* sets one folder's preset, classes and allow_remove (unset ones removed), keeping everything else; as tj_save */
int tj_save_adv(const wchar_t *path, const char *folder, int preset, const int *classes, int allow_remove, int off, const tj_custom *c);
#ifdef __cplusplus
}
#endif
#endif
