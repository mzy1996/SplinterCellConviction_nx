# Local changes to the vendored android32 runtime

`runtime/` is android32 v2.0.0 (upstream commit in `UPSTREAM_COMMIT`) with the
port's own fixes kept on top. They were not `source/` overrides: the port's
previous runtime tree carried them in place, and v2.0.0's upstream files are
identical to v1's for these files, so they are still needed.

Keep this list when updating the runtime. Each entry names what the patch does
and why this port needs it.

## source/so_util.c

The SD release of `libschp.so` is a repack whose dynamic relocations are not
what the upstream loader assumes:

* 16 KiB of executable slack after the last segment, reserved for trampolines
  that stand in for instructions the host CPU does not have (the family's
  earlier 1.0.0 engine needed one for ARM `SWP`); the 3.2.0 library has no
  `SWP`, but the reservation stays part of the shared loader patch.
* `STN_UNDEF` (symbol index 0) slots hold image-relative addresses, not
  imports: `R_ARM_ABS32` and `R_ARM_GLOB_DAT` add the load bias to them.
* A `R_ARM_GLOB_DAT`/`R_ARM_JUMP_SLOT` slot that already points inside the
  image is one of the module's own objects; it is kept instead of being
  resolved by name (the repack has such slots, e.g. for `cos`).
* Imported `R_ARM_ABS32`/`GOT` slots hold no addend: only the resolved symbol
  goes in, never `symbol + old value`.
* Unresolved symbols are logged once (up to 64), so a zeroed slot can be traced
  before it becomes a jump into a data section.

## source/jni_core.c

The 3.2.0 engine's JNI use, found during the bring-up:

* `jni_utf` accepts a plain C string the engine kept from an argument
  (`SCHP.nativeGetInfo` does this).
* `GetStringUTFChars` returns a non-jstring buffer unchanged instead of NULL.
* Every unimplemented `JNIEnv` slot answers 0 in r0/r1 and logs its index and
  name once, instead of a shared stub that cannot say which entry was called.
* The method table records slot names for those log lines.

## source/rt_audout.c, source/rt_audout.h

The engine stalls its frame for up to ~70 ms while loading. The queue is six
512-frame buffers (the same 64 ms of latency as upstream's three 1024-frame
ones) so a refill has six chances instead of three, and the first 10 ms after
an underrun are faded in so the recovery does not click.

## source/bionic_stdio.c

The first 40 `fopen`s are logged with the translated path and whether the file
was found. That is the line that says where a boot stopped when nothing else
was logged; it has no effect beyond debug.log.

## Deliberately not kept

The old tree also had a `dcr_path.c` block that mapped `/data/data/<pkg>/...`
for `GloftH085`, `GloftBPHP` and `GloftBPHM` (other Gameloft games) into the
data tree. This port's package is `com.gameloft.android.GAND.GloftSCHP`, which
the upstream mapping already covers, so the block was not carried over.
