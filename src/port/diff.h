/* diff.h: see diff.c */
#pragma once
#include "link.h"
void diff_new(void); const u8 *diff_make(int type, const u8 *p, u32 n, u32 *to); void diff_seen(int type, const u8 *p, u32 n); const u8 *diff_read(const u8 *p, u32 n, int *type, u32 *full);
