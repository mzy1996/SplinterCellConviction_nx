/* schp_libc.c -- the two bionic answers the runtime's tables do not cover for
 * this engine.
 *
 * fgetpos/fsetpos: bionic's fpos_t is a 64-bit offset, newlib's is a struct,
 * so the engine's calls cannot be bound straight to newlib's (the same shim
 * MC2BP_NX and the other Gameloft ports carry).
 * MIT.
 */
#include <stdio.h>

int b_fgetpos(void *fp, long long *pos) {
  const long p = ftell((FILE *)fp);
  if (p < 0)
    return -1;
  if (pos)
    *pos = p;
  return 0;
}

int b_fsetpos(void *fp, const long long *pos) {
  if (!pos)
    return -1;
  return fseek((FILE *)fp, (long)*pos, SEEK_SET);
}
