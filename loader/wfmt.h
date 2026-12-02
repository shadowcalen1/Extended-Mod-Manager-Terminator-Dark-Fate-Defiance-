/* wfmt.h - wide-string formatting that always ends the text (audit 1 Dec, item 4). Windows' _snwprintf leaves the
   buffer unterminated when the text doesn't fit; wfmt cuts it and ends it instead, and says whether it fitted, so a
   path that doesn't fit can be refused rather than used cut short. Used by the loader, the crash notice, the core's
   ui.c and the setup. */
#ifndef TDFMM_WFMT_H
#define TDFMM_WFMT_H
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <wchar.h>
/* 1 if the whole text fitted in n characters (with its end), 0 if it was cut (still ended) */
static inline int wfmt(wchar_t *out, size_t n, const wchar_t *fmt, ...) {
  if (!n) return 0;
  va_list ap;
  va_start(ap, fmt);
  int k = _vsnwprintf(out, n, fmt, ap);
  va_end(ap);
  if (k < 0 || (size_t)k >= n) { out[n - 1] = 0; return 0; }
  return 1;
}
#endif
