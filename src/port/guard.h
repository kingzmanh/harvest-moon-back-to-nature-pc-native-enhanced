/* guard.c: what the other game says is looked at before it is believed. It may be another version, a damaged one or
 * one that somebody has changed: whatever it sends, numbers that choose from a list stay inside the list. */
#pragma once
#include "port.h"
typedef struct { int lo, hi; } span_t;
void guard_list(void *list, u32 each, int n, const span_t *first, int nfirst);     /* n records of whole numbers (the first ones, with their limits) and then floats */
void guard_floats(void *p, u32 bytes, float most);
int  guard_int(int v, int lo, int hi);
