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
/* mods.json's folder names into out, NUL-separated, a second NUL at the end; the count */
int tj_folders(const wchar_t *mods_json, char *out, size_t n);
#ifdef __cplusplus
}
#endif
#endif
