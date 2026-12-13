# dkgl32 (deko3d) for this engine: not usable

Checked dkgl32 v0.1.0 (release `dkgl32.zip`, upstream tag `v0.1.0`) against
what this game's engine imports. The answer is no, and it is not a matter of
configuration: the engine draws with the **GLES 1.1 fixed-function pipeline**,
and dkgl only implements **GLES 3.x**.

## Evidence

The port's engine imports come from `work/apk320/lib/armeabi/libschp.so`
(android 3.2.0); the ES 1.1 entry points it uses are the ones the port wraps in
`source/schp_gl.c`. `libdkgl.a` from the release, exported symbols (`nm -g`):

| entry point | in `libdkgl.a` |
| --- | --- |
| `glDrawArrays` | present |
| `glTexImage2D` | present |
| `glCompressedTexImage2D` | present |
| `glOrthox` / `glOrthof` | **missing** |
| `glMatrixMode` | **missing** |
| `glLoadIdentity` | **missing** |
| `glTexEnvi` | **missing** |
| `glLightfv` | **missing** |
| `glVertexPointer` / `glEnableClientState` | **missing** |
| `glColor4f` | **missing** |

469 exported symbols in total; none of the fixed-function ones are among them.
`dkgl_get_proc()` therefore answers NULL for exactly the calls this engine makes
on every frame, and the import table would bind them to nothing.

The runtime agrees in its own words: `runtime/source/gl_dkgl.c` is the same
*port-facing layer* as `gl_mesa.c` (EGL shims, `dcr_gl_lookup`, swap hooks), not
an ES 1 compatibility layer — it contains no `glOrthox`, `glMatrixMode`,
`glTexEnvi` or client-array implementation, and its header says dkgl is "OpenGL
ES 3.x and EGL 1.4 on deko3d".

The dkgl32 README is explicit about the same boundary: "OpenGL ES 3.x and EGL
1.4 written on top of deko3d … so a game that draws through Mesa can draw
through deko3d instead" — a game that draws *ES 3*, which this one does not.
It also calls itself experimental and Mesa "still the safe choice".

## What it would take

A GLES 1.1 fixed-function front end on top of dkgl's ES 3: the matrix stacks,
lighting (`glLightfv`, `glMaterialfv`, `GL_COLOR_MATERIAL`), texture
environments including the `GL_COMBINE` → `GL_MODULATE` rewriting this port
already has to do, client vertex/texcoord/color arrays and the `glDrawArrays`/
`glDrawElements` entry points built into a shader that uam compiles. That is a
renderer of its own, not a build flag; it would be more code than this port.

## Decision

Stay on Mesa (`PORT_GL` left at its default). The dkgl path in android32 v2
remains available for ports whose game is ES 2/ES 3 — this one is not.

The release artefacts stay in `work/dkgl32-v0.1.0/` if the question comes back;
nothing from it is linked or shipped.
