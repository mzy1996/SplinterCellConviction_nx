# Splinter Cell: Conviction (SCHP) — game-data format report

Scope: `gameloft\games\SCHP\` as shipped on the SD card, plus the engine `work\apk\lib\armeabi-v7a\libschp.so`
(ARM32, 4,371,571 bytes). Everything below was established by decoding the actual bytes; the tooling used is
listed in §12 so each claim can be re-run. Claims that are inferred rather than proved are marked
**UNCERTAIN**.

---

## 0. Executive summary

| Question | Answer |
|---|---|
| `.pack` container | Plain **ZIP** archives (local header `PK\x03\x04`, EOCD present). 11 of 12 packs use **method 0 (stored)**; only `strings.pack` uses **method 8 (deflate)**. 3,840 entries, 415,943,072 B uncompressed. Read with Python `zipfile` / the engine's Irrlicht `CZipReader`. |
| Texture container(s) | **Two**, distinguished by the first 8 bytes: (a) plain **TGA** `image_type=2` uncompressed, 24 bpp BGR / 32 bpp BGRA, with an **18-byte header + 26-byte TGA 2.0 footer** (= the "44 bytes"); (b) **`BTEXpvr`** wrapper containing **PVRTC 4 bpp** data (`"PVR!"` + version 1). 481 plain TGAs + 589 BTEXpvr across all packs. |
| Where pixels start | Offset **18** for plain TGA. The extra 26 bytes are at the **end** of the entry (`TRUEVISION-XFILE.\0`) and are ignored by the loader. |
| `igp/` | Gameloft **IGP** = in-game cross-promotion / "more games" module. `IGPConfig` = 12 game records, `igpdata` = title+version+8 language codes, `textures` = index + 104 `.IGP` blobs (13 codes × 8 languages) that are PNGs, `window` = 27 length-prefixed PNGs, `strings.bar` = 8-language UTF-16 string tables, `*_image.mp3` are **PNG images** (`.mp3` is a disguise baked into the engine as `%s/%s_image.mp3`), `*.bsprite` = sprite-frame tables. |
| Sound | 681 real **Ogg Vorbis** files `raw_000.ogg` … `raw_680.ogg`, 44.1 kHz mostly stereo/mono, 3.7 KB – 1.37 MB, 0.046 s – 160 s. Name is built by the **Java/dex** side as `…/data/sound/` + `raw_` + index + `.ogg`. |
| Video | `logo.mp4`: 854×480, **MPEG-4 Part 2 (`mp4v`)**, 30.000 fps, 7.333 s, + AAC audio. `SC5_intro_854.mp4`: 854×480, **MPEG-4 Part 2 (`mp4v`)**, 25.000 fps, 115.080 s. |
| `_settings.dat` | **Binary, not INI** (105 B) — version `1020`, three `1` flags, language `1`, two `1.0f` volumes, then small int/bool fields. `_save.dat` is 4 zero bytes. |
| Paths the engine opens | `/sdcard/gameloft/games/SCHP/data` + `%s.pack`, `%s_%s.bin/.off`, `%s_map.bin`, `level_0%d.irr`, `menu_%d.irr`, `%04d_camanim.ica`, `level_0%d.rlm/.bmap`, `collmap_bin\collmap_0%d[_loadon1g].xml`, `intro/*.mp4`, `%s/%s_sprite.bsprite`, `%s/%s_image.mp3`, `%s_%s_%s.IGP`, `%s/igpdata`, `strings.bar`, `IGPConfig`, `FontMapping_{JP,KR}.map`, `_settings.dat`, `_save.dat`, `_loadout.dat`, `../androidTrophy.dat` — full list in §8. |

---

## 1. The `.pack` format — census

### 1.1 The container

All twelve `data\*.pack` files start with a ZIP local file header and end with a ZIP end-of-central-directory
record. `strings.pack` head / tail:

```
strings.pack  size=312068 (0x4c304)
00000000  50 4b 03 04 14 00 00 00 08 00 ce 89 78 3e ea db  |PK..........x>..|
00000010  a4 e7 31 07 00 00 18 0a 00 00 21 00 00 00 6c 6f  |..1.......!...lo|
00000020  63 61 74 69 6f 6e 5f 30 31 5f 6d 61 6c 74 61 5f  |cation_01_malta_|
00000030  6c 65 76 65 6c 5f 30 31 5f 43 48 2e 62 69 6e 65  |level_01_CH.bine|   <- 0x3f = 'e' is the first deflate byte
...
0004c2ee  50 4b 05 06 00 00 00 00 dd 00 dd 00 d5 48 00 00  |PK...........H..|
0004c2fc  19 7a 04 00 00 00                                 |.z....|
EOCD @0x4c2ee: entries=221/221 cdsize=18645 cdoff=0x47a19 commentlen=0
```

Local header = the normal PKZIP 2.0 structure: `sig(4) ver(2)=20 flags(2)=0 method(2) time(2) date(2)
crc32(4) csize(4) usize(4) namelen(2) extralen(2) name`, then the data.
Entries are addressed **by name**, exactly as a ZIP: the engine keeps a `std::map<name,…>` in its
`CZipReader` and seeks to `dataoffset + local-header size`, so an entry's file offset is
`local_header_offset + 30 + namelen + extralen`. Names are **case-sensitive, forward-slash separated**,
relative to the archive root (`meshes_bin/arrow.bdae`).

`python -m zipfile -t` / `zipfile.ZipFile.testzip()` returns `None` for every pack: **all CRCs verify**, no
encryption, no extra fields, no comments, no ZIP64.

### 1.2 Per-pack census

| pack | entries | method | uncompressed | archive | extensions (files/bytes) | top-level dirs |
|---|---|---|---|---|---|---|
| `strings.pack` | 221 | 8 (deflate) | 838,914 | 312,068 | bin 117, off 104 | (root) |
| `editor.pack` | 25 | 0 | 336,228 | 339,568 | bdae 15, tga 10 | `meshes_bin` 15, `textures_bin` 10 |
| `particles.pack` | 41 | 0 | 2,297,962 | 2,303,384 | tga 40, xml 1 | `textures_bin` 40, root 1 |
| `entities.pack` | 416 | 0 | 39,053,715 | 39,112,659 | bdae 244, tga 172 | `meshes_bin` 244, `textures_bin` 172 |
| `location_01_malta.pack` | 562 | 0 | 43,061,790 | 43,144,332 | cff 291, bdae 145, tga 115, xml 5, irr 2, rlm 2, bmap 2 | `cinematics` 291, `meshes_bin` 145, `textures_bin` 115, `collmap_bin` 5, `lightmap_bin` 4, root 2 |
| `location_02_malta_museum.pack` | 211 | 0 | 18,752,333 | 18,782,807 | cff 123, bdae 48, tga 35, xml 2, irr 1, rlm 1, bmap 1 | `cinematics` 123, `meshes_bin` 48, `textures_bin` 35, `collmap_bin` 2, `lightmap_bin` 2, root 1 |
| `location_03_airfield.pack` | 589 | 0 | 49,487,779 | 49,573,167 | cff 312, tga 157, bdae 104, xml 5, irr 3, rlm 3, bmap 3, ica 2 | `cinematics` 312, `textures_bin` 157, `meshes_bin` 104, `collmap_bin` 5, `lightmap_bin` 6, `camanims` 2, root 3 |
| `location_04_windowless_building.pack` | 898 | 0 | 68,619,755 | 68,748,617 | cff 511, tga 227, bdae 141, xml 6, irr 4, rlm 4, bmap 4, ica 1 | `cinematics` 511, `textures_bin` 227, `meshes_bin` 141, `lightmap_bin` 8, `collmap_bin` 6, `camanims` 1, root 4 |
| `location_05_boat_level.pack` | 298 | 0 | 18,416,758 | 18,459,084 | cff 156, bdae 87, tga 46, ica 4, xml 2, irr 1, rlm 1, bmap 1 | `cinematics` 156, `meshes_bin` 87, `textures_bin` 46, `camanims` 4, `collmap_bin` 2, `lightmap_bin` 2, root 1 |
| `location_06_Whitehouse_interior.pack` | 247 | 0 | 21,072,965 | 21,109,141 | cff 117, bdae 77, tga 47, ica 2, xml 1, irr 1, rlm 1, bmap 1 | `cinematics` 117, `meshes_bin` 77, `textures_bin` 47, `camanims` 2, `lightmap_bin` 2, `collmap_bin` 1, root 1 |
| `menus.pack` | 239 | 0 | 59,292,626 | 59,325,228 | tga 174, bdae 52, ica 5, irr 5, cff 1, xml 1, bin 1 | `textures_bin` 174, `meshes_bin` 52, `camanims` 5, root 5 (`menu_1..5.irr`), `cinematics`, `collmap_bin`, `loadOut` |
| `sprites.pack` | 93 | 0 | 94,712,247 | 94,723,673 | tga 47, bsprite 46 | (root) |

Totals: **3,840 entries**, 415,943,072 B (≈396.6 MiB) of payload; the archives are 415,933,728 B, i.e. payload
+ ZIP overhead − the 526 KB `strings.pack` saves by deflating.

**Every extension present, with its role:**

| ext | count | what it is |
|---|---|---|
| `.bdae` | 913 | mesh/animation binary, magic `BRES` (§9.1) |
| `.tga` | 1,070 | 481 plain TGA (**§2.1**) + 589 `BTEXpvr`/**PVRTC** (**§2.2**) |
| `.cff` | 1,511 | **UTF-16LE XML** cinematic/cut-scene scripts (`FF FE` BOM, `<?xml version="1.0"?>`) |
| `.bin` | 118 | 117 in `strings.pack` (UTF-16LE localisation, §10.1) + `loadOut/weaponLoadout.bin` (u32 array) |
| `.off` | 104 | string start-offset tables, `u16 count + count × u16` (§10.1) |
| `.bsprite` | 46 | sprite-frame tables (§4) |
| `.xml` | 22 | 1 real XML (`particles/effects.xml`, UTF-16LE) + 21 **binary** `collmap_bin/*.xml` (u32 arrays, §9.5) |
| `.irr` | 17 | **UTF-16LE XML** Irrlicht scene/menu descriptions (`<irr_scene>`), `menu_%d.irr`, `level_0%d.irr` |
| `.ica` | 14 | camera-animation binary, magic `ICAB` (§9.4) |
| `.rlm` | 12 | lightmap, magic `RLEM` (§9.3) |
| `.bmap` | 12 | 16-byte level-bounds record (4 × s32) |

Nothing else exists in the packs: there are no DDS, PVR, KTX, PNG, JPG, MP3, OGG or ZIP payloads.

---

## 2. Textures — the "44 bytes", and the PVRTC half of the data set

### 2.1 Plain TGA: 18-byte header, pixels at offset 18, 26-byte TGA-2.0 footer

The extra bytes are a **stock TGA 2.0 footer at the end of the entry**, not a header. Proof, 24 bpp example
`particles.pack!textures_bin/00902_spark.tga` (3,116 B) and 32 bpp example
`particles.pack!textures_bin/blood_1.tga` (16,428 B):

```
00902_spark.tga size=3116   (32x32, 24bpp)
00000000  00 00 02 00 00 00 00 00 00 00 00 00 20 00 20 00  |............ . .|   idlen=0 cmaptype=0 type=2
00000010  18 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|   bpp=0x18 descriptor=0
pixel data starts @18, len=3072, ends @3090; file size 3116; extra after pixels = 26
00000c12  00 00 00 00 00 00 00 00 54 52 55 45 56 49 53 49  |........TRUEVISI|
00000c22  4f 4e 2d 58 46 49 4c 45 2e 00                    |ON-XFILE..|

blood_1.tga size=16428     (64x64, 32bpp)
00000000  00 00 02 00 00 00 00 00 00 00 00 00 40 00 40 00  |............@.@|
00000010  20 08 09 32 7f 00 0b 35 86 00 0c 34 82 00 0c 38  | ..2...5...4...8|   bpp=0x20 desc=0x08; pixels start here
00004012  00 00 00 00 00 00 00 00 54 52 55 45 56 49 53 49  |........TRUEVISI|
00004022  4f 4e 2d 58 46 49 4c 45 2e 00                    |ON-XFILE..|
```

Exact layout (`STGAHeader`, 18 bytes, little-endian):

| off | size | field | observed |
|---|---|---|---|
| 0x00 | 1 | id length | 0 |
| 0x01 | 1 | colour-map type | 0 |
| 0x02 | 1 | image type | **2** (uncompressed true-colour); 10 (RLE) in 2 entries |
| 0x03 | 5 | colour-map spec | 0 |
| 0x08 | 2 | x origin | 0 |
| 0x0a | 2 | y origin | 0 |
| 0x0c | 2 | width | 8…2048 |
| 0x0e | 2 | height | 8…1024 |
| 0x10 | 1 | bits per pixel | **24** (315 entries) or **32** (166 entries) |
| 0x11 | 1 | descriptor | `0x00` (24 bpp) / `0x08` (32 bpp) → **bottom-left origin** (bit 5 = 0), alpha bits = 8 for 32 bpp |
| 0x12 | w·h·bpp/8 | pixel data | BGR (24) or **BGRA** (32), bottom-up, 4-byte-aligned rows |
| +w·h·bpp/8 | 26 | **TGA 2.0 footer** | `u32 ext-area offset = 0`, `u32 dev-area offset = 0`, `"TRUEVISION-XFILE.\0"` |

So for every entry: `file_size == 18 + w*h*(bpp/8) + 26`. **469 of the 481** plain TGAs carry the footer and
match that formula exactly; the other 12 (§2.3) end immediately after the pixel block
(`file_size == 18 + w*h*(bpp/8)`), which the loader tolerates. The lead's examples all decode:
`buttons_interface.tga` 8,388,652 = 2048·1024·4 + 44; `font_3D.tga` 524,332 = 1024·128·4 + 44;
`00902_spark.tga` 3,116 = 32·32·3 + 44; `Damage_screen_PVRTC.tga` 1,048,620 = 1024·256·4 + 44.

Descriptor census over the 481 plain TGAs: `(24 bpp, desc 0x00)` × 314, `(32 bpp, desc 0x08)` × 165,
`(24 bpp, desc 0x20)` × **1** (`entities.pack!textures_bin/barrel.tga` — bit 5 set ⇒ **top-left origin**, the
only top-down texture in the data set), `(32 bpp, desc 0x00)` × **1**
(`sprites.pack!logo_main_menu_PVRTC.tga` — BGRA bytes but the header declares 0 alpha bits).

**PVRTC-named files are plain TGA in this build.** `Damage_screen_PVRTC.tga`, `iphone_Menu_buttons_PVRTC.tga`,
`font_3D_ch_SPACE_PVRTC.tga`, `loading_*_PVRTC.tga` … all begin `00 00 02 00` and are byte-for-byte
`18 + w·h·bpp/8 + 26`. The `_PVRTC` part is an art-pipeline name only; the engine also knows the suffixes
`_pvrtc4.tga` and `_nopvr.tga` (`.rodata` 0x2a5489 / 0x2a5494) for builds that really carry PVRTC.

**What `glTexImage2D` would get** (from the engine's own image path — Irrlicht `CImageLoaderTGA` hands the
texture system an `ECF_A8R8G8B8` image, i.e. 32-bit RGBA in memory):

```
glTexImage2D(GL_TEXTURE_2D, level, internalformat, w, h, 0, format, GL_UNSIGNED_BYTE, pixels)
   24 bpp source → internalformat = GL_RGB  (or GL_RGBA), format = GL_RGB,  type = GL_UNSIGNED_BYTE
   32 bpp source → internalformat = GL_RGBA,                format = GL_RGBA, type = GL_UNSIGNED_BYTE
   w,h from header 0x0c/0x0e; rows are bottom-up ⇒ either flip on load or flip texcoords
```
`libschp.so` imports `glTexImage2D`, `glTexSubImage2D`, `glCopyTexImage2D` and `glCompressedTexImage2D`
(PLT 0x8a122). `GL_EXT_texture_format_BGRA8888` is in the engine's extension-name table (`.rodata`
0x2a4f73), so an in-place `GL_BGRA` upload is also possible — **UNCERTAIN** which of the two the uploader
picks at run time; both are equivalent for the port (BGRA byte order is exactly what the file holds).

### 2.2 `BTEXpvr` — PVRTC 4 bpp textures inside the location packs (the other 589 `.tga` entries)

**All 589 non-TGA texture entries live in the six `location_*.pack` files** and start with `BTEXpvr\0`:

```
location_01_malta.pack!textures_bin/LM_2.tga   size=131132
00000000  42 54 45 58 70 76 72 00 34 00 00 00 00 02 00 00  |BTEXpvr.4.......|
00000010  00 02 00 00 00 00 00 00 19 02 00 00 00 00 02 00  |................|
00000020  04 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
00000030  00 00 00 00 50 56 52 21 01 00 00 00 00 00 00 40  |....PVR!.......@|
```

Decoded header (identical for **all 589** entries, `off` always 52):

| off | type | value | meaning |
|---|---|---|---|
| 0x00 | char[8] | `"BTEXpvr\0"` | container magic (BTEX = "binary texture") |
| 0x08 | u32 | **52** | offset of the `PVR!` block (always 52) |
| 0x0c | u32 | e.g. 512 | **width** |
| 0x10 | u32 | e.g. 512 | **height** |
| 0x14 | u32 | 0 | flags/reserved (always 0) |
| 0x18 | u32 | **0x219** (487×) or **0x8219** (102×) | pixel-format flags |
| 0x1c | u32 | **w·h/2** | payload size (4 bpp) — exact for all 589 |
| 0x20 | u32 | **4** | bits per pixel |
| 0x24 | u32[4] | 0 | reserved |
| 0x34 | char[4] | `"PVR!"` | PowerVR block magic |
| 0x38 | u32 | **1** | PVR block version (constant) |
| 0x3c | bytes | `w·h/2` | **PVRTC 4 bpp** compressed data |

`file_size == 60 + w·h/2` for every entry (no exceptions, no mip levels, no padding). Sizes seen:
8×8, 32×32, 64×64, 128×128, 256×256, 512×512, 1024×1024.

Format proof:
* `payload_size / (w·h) == 0.500` exactly ⇒ **4 bits per pixel** ⇒ PVRTC‑4bpp (PVRTC‑2bpp would be 0.25).
* the `bpp` field says 4, the `PVR!` tag and version are constant, and the size formula holds for all 589.
* The two flag values correlate with alpha: **0x8219** appears on the `*_Alpha*`, `*_alpha_trims*`,
  `malta_02_effect_cutscene*` and `balarii` textures (102 entries), **0x219** on lightmaps (`LM_*`,
  `*_lightingmap`, `Malta-Tiles`, `*_aditiv`) — so bit `0x8000` = "transparent/alpha PVRTC", the rest is
  PVRTC‑4bpp + (probably) "not twiddled". **UNCERTAIN** on the exact bit meanings; the *format* is not in
  doubt, the flag semantics are.
* The engine has a software decoder: symbol `_Z15PVRTCDecompressPKviiiPh` =
  `PVRTCDecompress(char const*, int, int, int, unsigned char*)` at `.text` — i.e. it expands PVRTC to RGBA
  itself instead of relying on the GPU, and it also imports `glCompressedTexImage2D` and has the strings
  `"ATC Texture"`, `"ATCA Texture"`, `"PVR!"`, `"glCompressedTexImage2D failed possibly because the texture is
  not square"`, `"Unsupported texture format"` in `.rodata` 0x2a5164‑0x2a52ab.

**Port consequence:** the Switch has no PVRTC decoder, so these 589 textures must be decoded in software
(re-use `PVRTCDecompress` semantics, or convert offline to BC1/BC3/RGBA). For `0x219` (opaque) upload PVRTC's
RGB; for `0x8219` use the RGBA variant. The fourcc set the engine understands is **`PVR!` + `ATCA`/`ATC `
+ `ETC1`** — all present as byte strings in `.rodata`/`.text` (`ATCA` at 0x2a5170 and 0x20fb9c, `ATC ` at
0x2a5164, `ETC1` at 0x2a4b3c) — plus plain TGA. **No `DDS `/`DXT1`/`DXT5` bytes exist anywhere in
`libschp.so`**, so this build most likely does not read DDS (caveat: a 4-byte magic compared as an immediate
would not appear as contiguous ASCII in the code, so this is strong evidence, not proof).

### 2.3 Texture census and oddities

| kind | entries | notes |
|---|---|---|
| TGA type 2, 32 bpp, with footer | 165 | 32 bpp BGRA |
| TGA type 2, 24 bpp, with footer | 304 | 24 bpp BGR |
| TGA type 2, 24 bpp, **no footer** | 9 | `entities.pack` (barrel, box, m2hb, zulfiqar…), `sprites.pack!gameloft.tga` |
| TGA type 2, 32 bpp, no footer | 1 | `sprites.pack!logo_main_menu_PVRTC.tga` |
| TGA **type 10 (RLE)**, 24 bpp, no footer | 2 | `entities.pack!textures_bin/zulfiqar.tga` (320,790 B), `zulfiqar_tracks.tga` |
| `BTEXpvr` PVRTC 4 bpp | 589 | all in `location_*.pack` |

The 12 footer-less entries are still valid TGAs — the 26-byte trailer is optional and the loader stops after
the pixel block. The 2 RLE entries exercise `CImageLoaderTGA::loadCompressedImage` (symbol present in
`.rodata`), so a port must implement TGA RLE for 2 files. Two entries need special-casing: `barrel.tga`
(descriptor `0x20`, **top-left origin** — flip it) and `logo_main_menu_PVRTC.tga` (32 bpp with descriptor
`0x00`, i.e. 4-byte texels but "0 alpha bits" — treat as BGRA anyway).

---

## 3. The `igp/` folder — the Gameloft IGP ("more games") module

`IGP` is the in-game promotion/store screen: `libschp.so` exports `cIGP`, `IGPAD` (`IGP_init`, `IGP_draw`,
`IGP_enter`, `IGP_touchPressed`…), `IGPGame` (`GetName`, `GetPrice`, `GetIcon`, `GetScreenshot`, `GetURLE`,
`hasDemo`, `OpenVideoLink`) and `ASpriteIGP`. The folder holds its assets. **`*.mp3` are not audio: every one
is a PNG.**

| file | size | first 16 bytes | what it is |
|---|---|---|---|
| `textures` | 10,150,386 | `68 00 00 00 4d 43 48 50 5f 46 52 2e 49 47 50 00` | **index + 104 `.IGP` blobs** (§3.1) |
| `window` | 55,489 | `fd 01 00 00 89 50 4e 47 0d 0a 1a 0a 00 00 00 0d` | **27 length-prefixed PNGs** (§3.2) |
| `image.mp3` | 31,579 | `89 50 4e 47 0d 0a 1a 0a …` | PNG 210×548 (`IHDR 00 00 00 d2 00 00 02 24 08 06`) |
| `font_hud_image.mp3` | 58,832 | `89 50 4e 47 …` | PNG 255×100 (HUD font atlas) |
| `font_hud_jp_image.mp3` | 23,109 | `89 50 4e 47 …` | PNG 606×472 |
| `font_hud_kr_image.mp3` | 24,183 | `89 50 4e 47 …` | PNG 169×408 |
| `font_info_image.mp3` | 10,382 | `89 50 4e 47 …` | PNG 256×256 |
| `font_info_jp_image.mp3` | 29,707 | `89 50 4e 47 …` | PNG 726×497 |
| `font_info_kr_image.mp3` | 33,507 | `89 50 4e 47 …` | PNG 210×506 |
| `font_title_image.mp3` | 17,896 | `89 50 4e 47 …` | PNG 512×256 |
| `font_title_jp_image.mp3` | 72,695 | `89 50 4e 47 …` | PNG 1406×753 |
| `font_title_kr_image.mp3` | 44,813 | `89 50 4e 47 …` | PNG 274×668 |
| `igp_hud_image.mp3` | 96,475 | `89 50 4e 47 …` | PNG 1024×1024 (HUD atlas) |
| `sub_title_image.mp3` | 11,063 | `89 50 4e 47 …` | PNG 256×256 |
| `sub_title_jp_image.mp3` | 36,758 | `89 50 4e 47 …` | PNG 846×534 |
| `sub_title_kr_image.mp3` | 31,579 | `89 50 4e 47 …` | PNG 210×548 (identical content to `image.mp3`) |
| `strings.bar` | 14,418 | `10 00 00 00 00 00 3c 06 00 00 a4 06 00 00 5a 0e` | **8-language UTF-16 string tables** (§3.3) |
| `IGPConfig` | 994 | `76 31 2e 34 2e 30 0c 00 00 00 41 35 48 44 58 58` | `"v1.4.0"`, u32 count=12, 12 × 82-byte game records (§3.4) |
| `igpdata` | 28 | `53 43 48 50 00 31 2e 34 2e 30 00 08 45 4e 46 52` | `"SCHP\0" "1.4.0\0" 08 "ENFRDESPITJPKRBR"` (§3.5) |
| `demodata` | 4 | `00 00 00 00` | single u32 = 0 — demo-mode flag/counter, read as int (§3.5) |
| `*.bsprite` | 1,801–21,785 | `11 39 00 00 00 …`, `11 b7 04 00 00 …` | sprite-frame tables for the `*_image.mp3` atlases (§4) |
| `FontMapping_JP.map` | 2,582 | `ff fe 20 00 21 00 22 00 24 00 26 00 27 00 28 00` | **UTF-16LE list of Unicode codepoints** (BOM `FF FE`) — glyph index → codepoint |
| `FontMapping_KR.map` | 1,216 | `ff fe 20 00 21 00 22 00 27 00 28 00 29 00 2a 00` | idem, Korean subset |

The `.mp3` extension is deliberate and baked into the engine:
`.rodata` 0x2b01ed `"%s/%s_image.mp3"` and 0x2b01d8 `"%s/%s_sprite.bsprite"` — i.e. for a sprite name `<n>`
the engine loads `<dir>/<n>_image.mp3` (the atlas, a PNG) plus `<dir>/<n>_sprite.bsprite` (the frame table).
The `.mp3` suffix appears to exist only to disguise image data from asset scanners. `strings.bar` is loaded
by name (`.rodata` 0x2a: `"strings.bar"`), as are `"IGPConfig"` and `"%s/igpdata"`.

### 3.1 `igp/textures` — index of 104 `.IGP` blobs

```
00000000  68 00 00 00 4d 43 48 50 5f 46 52 2e 49 47 50 00  |h...MCHP_FR.IGP.|
00000010  00 00 00 bc 07 00 00 52 46 48 50 5f 44 45 2e 49  |.......RFHP_DE.I|
00000020  47 50 00 00 00 00 2e ec 05 00 55 4e 48 50 5f 53  |GP........UNHP_S|
00000030  50 2e 49 47 50 00 00 00 00 94 38 0c 00 55 4e 48  |P.IGP.....8..UNH|
```
* 0x00 `u32` = **104** (record count). Header = 4 + 104·19 = **1,980** bytes.
* record (19 B): `char name[11]` (e.g. `"MCHP_FR.IGP"`, no NUL), `u32 flags = 0`, `u32 file_offset`.
  First record: `MCHP_FR.IGP`, flags 0, offset **1,980**; last record `RFHP_KR.IGP` offset 10,149,201,
  file ends exactly at 10,150,386 — so the offsets are absolute file positions and each blob's size is the
  next offset minus its own.
* The 104 names are the cross product of **13 codes** {`SCHP`, `A5HD`, `ACHP`, `AVHP`, `DHHP`, `GAHP`,
  `HSHP`, `HXHP`, `LGHP`, `MCHP`, `NOHP`, `RFHP`, `UNHP`} × **8 languages** {`EN`,`FR`,`DE`,`SP`,`IT`,`JP`,
  `KR`,`BR`}. `MCHP_FR`… are other Gameloft titles (the "more games" catalogue), `SCHP_*` is this game.
* blob contents: the first byte acts as a type tag.
  * tag `0x00` → the rest is a **complete PNG file**. Example: blob 0 at 1,980 (386,162 B) =
    `00 | b3 86 01 00 | 89 50 4e 47 0d 0a 1a 0a … 49 45 4e 44 ae 42 60 82`; the embedded PNG is 386,157 B
    and terminates with a correct `IEND`+CRC. The 4 bytes after the tag are **not** a CRC-32 or Adler-32 of
    the PNG (checked) and not its length — **UNCERTAIN** what they are (probably a hash/id).
  * tag `0x01` → not zlib at any offset (tested `wbits` 15/−15/31 over offsets 1…17); payload looks like an
    opaque binary `.IGP` (e.g. `A5HD_BR.IGP`, 2,271 B, starts `01 f1 95 1b 00 01 c9 05 1d 00 18 00`).
    **UNCERTAIN / not decoded** — irrelevant for the port (advertisement data).

### 3.2 `igp/window` — 27 PNGs, `u32 length` prefix

```
00000000  fd 01 00 00 89 50 4e 47 0d 0a 1a 0a 00 00 00 0d  |.....PNG........|
```
Repeat: `u32 len; u8 png[len]` — 27 records, parsed to exactly 55,489 B. Sizes/dimensions:
12×19, 103×51, 62×61, 103×51, 130×54, 320×480, 32×32, 35×31, 34×31, 43×30, 320×174, 320×480, 19×19,
19×19, 320×2, 116×111, 320×43, 67×54, 291×224, 32×30, 15×14, 15×14, 15×14, 64×64, 204×33, 135×174, 43×23.
These are UI window/frame bitmaps (the "IGP browser" dialogs; 320×480/320×174 are screenshot frames).

### 3.3 `igp/strings.bar`

```
00000000  10 00 00 00 00 00 3c 06 00 00 a4 06 00 00 5a 0e  |......<.......Z.|
00000010  00 00 c2 0e 00 00 f6 16 00 00 5e 17 00 00 dc 1f  |..........^.....|
```
* 0x00 `u32` = 16, 0x04 `u16` = 0 (pad), then pairs of `u32` offsets **relative to base 134**:
  (1596,1700), (3674,3778), (5878,5982), (8156,8260), (10062,10166), (11214,11318), (12300,12404),
  (14248, …) — 8 valid pairs = **8 languages**; the remaining `u32`s are already string data (the table is
  really 8 pairs, the `16` is a count of something else — **UNCERTAIN**).
* Each language block = `u16 offsets[]` (104 B = 52 u16 entries, relative to the block's second offset)
  followed by **UTF-16LE NUL-separated strings**:
  `4d 00 e1 00 73 00 …` = "Más ventas", "Para ti ", "Catálogo", "Novedades" … i.e. the IGP UI strings
  ("Best sellers", "For you", "Catalogue", "New").
* Content is the shop front-end text; not needed by the port unless the IGP screen is kept.

### 3.4 `igp/IGPConfig` — 12 game records

```
00000000  76 31 2e 34 2e 30 0c 00 00 00 41 35 48 44 58 58  |v1.4.0....A5HDXX|
00000010  58 58 01 00 00 00 00 00 00 00 01 00 00 00 00 00  |XX..............|
```
* 0x00 6 bytes `"v1.4.0"`; 0x06 `u32` = **12**; then 12 records of exactly **82 bytes**
  (`(994 − 10) / 12 = 82`).
* record: `char code[8]` (`"A5HDXXXX"`, `"DHHPXXXX"`, `"MCHPXXXX"`, `"RFHPXXXX"`, `"LGHPXXXX"`, `"HXHPXXXX"`,
  `"HSHPXXXX"`, `"NOHPXXXX"`, `"ACHPXXXX"`, `"UNHPXXXX"`, `"AVHPXXXX"`, `"GAHPXXXX"` — the same 4-letter
  codes as the `.IGP` file names, `XXXX` padding), then `u32 id` (1…12), `u32 ?` (0/3/2/1/4/2/0…), `u32 id`
  again for the first records, a few more `u32`s (mostly 0), and a 32-character field of ASCII `'0'`
  followed by two zero bytes. The `'0'` run is a fixed-width numeric string (probably a default value /
  priority).
* Purpose: the list of promoted games with per-game flags. Not needed by the port.

### 3.5 `igp/igpdata`, `igp/demodata`

```
igpdata  28 B: 53 43 48 50 00 | 31 2e 34 2e 30 00 | 08 | 45 4e 46 52 44 45 53 50 49 54 4a 50 4b 52 42 52
              "SCHP\0"          "1.4.0\0"       n=8  "ENFRDESPITJPKRBR"
demodata  4 B: 00 00 00 00
```
`igpdata` = game id, data version and the **8 language codes** in engine order (index 0 = EN, 1 = FR,
2 = DE, 3 = SP, 4 = IT, 5 = JP, 6 = KR, 7 = BR) — the same order used by `_settings.dat`'s language field
and by `strings.bar`/`FontMapping`. `demodata` = one `u32` = 0 (demo-mode flag).

---

## 4. `.bsprite` — sprite-frame tables

Two variants exist; both are little-endian tables of `u16` metrics that the engine wraps in
`CSprite`/`ASpriteIGP` (`CSprite::GetFrameRect(rect<int>&, int, int)`, `GetFrameWidth/Height(int)`,
`GetModuleWidth/Height(int)`, `GetFModuleOffsetX/Y(int)`, `SetClip`, `PaintFrame…`).

### 4.1 Pack variant (`sprites.pack`, 46 files) — magic `0x2000A9D1`

```
gameloft.bsprite (86 B)
00000000  d1 a9 00 20 02 00 04 00 02 00 00 00 00 00 00 00  |... ............|
00000010  00 00 00 00 00 00 00 00 00 00 00 00 00 00 20 03  |.............. .|
00000020  00 00 00 00 20 03 1b 00 e0 01 e0 01 00 00 01 00  |.... ...........|
00000030  00 00 01 00 00 00 00 00 00 00 00 00 1b 00 3b 03  |..............;.|
00000040  00 00 00 00 00 00 00 00 01 00 03 00 00 00 01 00  |................|
00000050  00 00 00 00 01 00                                |......|
```
* 0x00 `u32` magic `D1 A9 00 20` (0x2000A9D1), same in all 46 files.
* 0x04 `u16` N (frames/modules), 0x06 `u16` M, 0x08 `u16` …, 0x0a… header continues; the header is
  **32 bytes** and is padded with zeros in most files; it carries the atlas size hint (e.g. `0x0320` = 800,
  `0x01e0` = 480 in `gameloft.bsprite`/`loading_background.bsprite`).
* Body = N records. **Proved record size for the ten font sprites: 21 bytes**, because
  `file_size == 32 + 21·N` exactly for all of them:

  | file | size | N = u16@4 | 32 + 21·N |
  |---|---|---|---|
  | `font_3D.bsprite` | 2,783 | 131 | 2,783 ✓ |
  | `font_message.bsprite` | 2,783 | 131 | 2,783 ✓ |
  | `font_small.bsprite` | 2,720 | 128 | 2,720 ✓ |
  | `font_3D_ch_SPACE_PVRTC.bsprite` | 27,563 | 1,311 | 27,563 ✓ |
  | `font_message_ch.bsprite` | 27,563 | 1,311 | 27,563 ✓ |
  | `font_3D_kr_SPACE_PVRTC.bsprite` | 17,042 | 810 | 17,042 ✓ |
  | `font_message_kr.bsprite` | 17,042 | 810 | 17,042 ✓ |
  | `font_3D_jp_SPACE_PVRTC.bsprite` | 20,234 | 962 | 20,234 ✓ |
  | `font_message_jp.bsprite` | 20,360 | 968 | 20,360 ✓ |

  For the non-font sheets the formula does **not** hold (e.g. `buttons_interface` 10,566 B, N=254;
  `weapons_selection_PVRTC` 1,735 B, N=53; `rain` 74 B, N=4), so those bodies carry additional fields or a
  second section — **UNCERTAIN** beyond "N records of u16 metrics + a trailing block". The bodies contain
  `u16` pairs/triples that look like `(x, y, w, h)`, `(dx, dy)`, and in `weapons_selection_PVRTC.bsprite`
  and `mail_PVRTC.bsprite` there are runs of **UTF-16 characters** (`41 00 42 00 46 00 47 00 48 00` = "ABFGH";
  `16 00 2b 00 2c 00 … 35 00` — character ranges), i.e. per-glyph codepoint lists.

### 4.2 IGP variant (`igp/*.bsprite`) — different header

```
font_hud_sprite.bsprite (2777 B)
00000000  11 95 00 00 00 04 00 04 00 02 00 0b 00 00 00 0a  |................|
00000010  00 04 00 03 00 07 00 00 00 11 00 04 00 04 00 03  |................|
```
Header begins `0x11`, then a `u16` count (`0x0095` = 149, `0x04b7` = 1207, `0x025f` = 607 …), then small
`u16` dimension fields. The **body layout is proved by the disassembly** of
`ASpriteIGP::loadSprite_1_LoadFrames(__sFILE*)` at `0x292670` (ARM):

```
292684  add.w  r0, r0, #24          ; fread(this+24, 2, 1, f)   -> u16 nFrames
29268a  blx    fread
292694  ldr    r1, …                ; operator new[](nFrames*8)
292696  lsls   r0, r0, #3
2926a8  movs   r1, #8               ; fread(ptr, 8, nFrames, f)
2926ae  blx    fread
2926b2  add.w  r0, r4, #16          ; fread(this+16, 2, 1, f)   -> u16 nAnims
2926ba  blx    fread
2926c4  movs   r7, #12              ; operator new[](nAnims*12)
2926c8  mul.w  r0, r7, r0
...
```
⇒ after the header: **`u16 count; count × 8-byte frame records`**, then **`u16 count; count × 12-byte
animation records`** (parsed by `ASpriteIGP::loadSprite_2_LoadAnim`). The IGP files are glyph/metric tables
for the HUD/info/title/sub-title fonts; the port needs them only if it renders IGP text itself.

---

## 5. `_save.dat`, `_settings.dat`, `InsTime`, `androidTrophy.dat`

```
data\_save.dat    4 B : 00 00 00 00
data\_settings.dat 105 B:
  0  fc 03 00 00 01 01 01 00 01 00 00 00 00 00 00 80 |................|
 16  3f 00 00 80 3f 00 00 00 00 00 00 00 00 00 00 00 |?...?...........|
 32  00 00 00 00 00 01 00 00 00 00 00 01 00 00 00 00 |................|
 48  00 00 00 00 00 00 00 00 00 00 00 00 00 01 00 00 |................|
 64  00 00 00 01 00 00 00 00 00 00 00 00 00 00 00 00 |................|
 80  00 00 00 00 00 00 00 00 00 11 00 00 00 00 00 00 |................|
 96  00 00 00 00 00 00 00 00 00                      |........|
```
**`_settings.dat` is not text and not INI** — there is not one ASCII byte in it. Best-effort decode of a
*packed* (unaligned) structure:

| offset | bytes | reading |
|---|---|---|
| 0x00 | `fc 03 00 00` | **u32 1020** = settings format/version id (0x3FC) |
| 0x04 | `01 01 01 00` | 4 × u8: music on, sfx on, vibration on, ? off |
| 0x08 | `01 00 00 00` | u32 **language = 1** (index into `EN FR DE SP IT JP KR BR`) |
| 0x0c | `00` | u8 flag |
| 0x0d | `00 00 80 3f` | **f32 1.0** (music volume) |
| 0x11 | `00 00 80 3f` | **f32 1.0** (sfx volume) |
| 0x15 | … | 30+ bytes of small ints/bools: isolated `01` bytes at 0x25, 0x2a, 0x3d, 0x43 and `0x11` (=17) at 0x59 |

The floats are at **odd** offsets (13 and 17), so the writer emitted a packed struct without padding —
**UNCERTAIN** on every field after 0x15; the version/flag/language/volume part is solid (the two `3f 80 00 00`
… `00 00 80 3f` sequences are unambiguous 1.0f). A port can either parse these first 21 bytes and ignore the
rest, or keep the file opaque.

Other SD-card state files:

```
SCHP\InsTime            11 B ASCII: "1685554043/"   (a Unix timestamp + '/' — install/trial time stamp)
SCHP\androidTrophy.dat  88 B ASCII: "0\n1\n127\n127\n127\n..."  (achievement state: 0/1/127 per trophy)
SCHP\.nomedia            6 B ASCII: ".nomedia"
data\.nomedia            6 B, data\sound\.nomedia, data\intro\.nomedia — all ".nomedia"
```

---

## 6. Audio — `data\sound\raw_NNN.ogg`

**Real Ogg Vorbis.** Every file starts with `OggS` and the first page carries the Vorbis
identification header (`01 "vorbis"`):

```
raw_000.ogg (23,961 B)
page 0: "OggS" ver=0 type=2(BOS) granule=0 serial=0xb508e86c seq=0 crc nseg=1
body  : 01 76 6f 72 62 69 73  00 00 00 00  02  44 ac 00 00  b8 01 00 00 …
        ^  ^"vorbis"           ^ver=0      ^ch=2 ^rate=44100 (LE) ^br_max …
```

Parsed Vorbis id header (bytes 0…29 of the first packet):

| off | size | field |
|---|---|---|
| 0 | 1 | packet type = 1 |
| 1 | 6 | `"vorbis"` |
| 7 | 4 | vorbis version = 0 |
| 11 | 1 | **channels** |
| 12 | 4 | **sample rate** (LE) |
| 16 | 4·3 | bitrate max / nominal / min |
| 28 | 1 | blocksize (low nibble = 2⁸, high = 2¹¹) |

Duration = last page's granule ÷ sample rate.

Three examples:

| file | size | serial | ch | rate | nominal bitrate | pages | granule | duration |
|---|---|---|---|---|---|---|---|---|
| `raw_000.ogg` | 23,961 | 0xb508e86c | **2** | **44,100** | 64,000 | 7 | 121,792 | **2.762 s** |
| `raw_300.ogg` | 123,778 | 0xde0bbfda | **2** | **44,100** | 64,000 | 31 | 604,801 | **13.714 s** |
| `raw_680.ogg` | 90,989 | 0xbd460e8e | **1** | **44,100** | 64,000 | 23 | 481,233 | **10.912 s** |

Census over all **681** files (0 parse failures): sample rates 44,100 Hz × 622, 22,050 × 33, 24,000 × 12,
32,000 × 8, 48,000 × 3, 28,000 × 3; channels stereo × 201, mono × 480; size 3,797 B – 1,373,551 B
(median 23,928 B, mean 96,273 B, total 65,562,091 B); duration 0.046 s – 160.0 s (median 2.727 s).
Blocksizes 256/2048, nominal bitrate 64 kbps in the header. So it is a flat pool of ~681
effects/ambience/lines, not a music stream set.

**Numbering.** The **file names are built on the Java (dex) side**, not in `libschp.so` (the `.so` contains no
`raw_`, `.ogg` or `%03d` string — the `raw_` byte hits at 0x2a30b0 are inside `GL_ARB_draw_buffers`).
`work\dex_dump.txt` shows the generator:

```
const-string v1, "raw_00"      const-string v1, "raw_0"      const-string v1, "raw_"
const-string v1, ".ogg"        const-string v1, ".ogg"      const-string v1, ".ogg"
const-string v2, "/sdcard/gameloft/games/SCHP//data/sound/"
```

so the name is `…/data/sound/raw_` + a **3-digit zero-padded index** + `.ogg` (`raw_000` … `raw_680`).
The index is the sound id used by the game data (`$Sound` entity properties, `sfx_*` names in `.bdae`/scripts
map to indices through that table). On disk there are **681 `.ogg` files + `.nomedia` = 682 entries**, so the
task's "682 files" counts the `.nomedia`.

---

## 7. Intro videos

Box-level parse of both files (`ftyp` / `moov` / `mvhd` / `tkhd` / `mdhd` / `stts` / `stsd`):

``` 
logo.mp4 (1,206,941 B)
  ftyp major='mp42' minor=0 compat='mp42isom'
  mdat @24, mdat @1,062,640
  moov @1,203,414
    mvhd timescale=90000 duration=660000          -> 7.333 s
    trak 1: tkhd 854.00 x 480.00, mdhd timescale=90000 duration=660000
            stsd entry 'mp4v' (MPEG-4 Part 2 video), sample entry 854x480
            stts: 1 entry, count=220 delta=3000   -> 220/7.333 = 30.000 fps
    trak 2: mdhd timescale=48000 duration=345088  -> 7.189 s
            stsd entry 'mp4a' (AAC audio)
SC5_intro_854.mp4 (16,914,857 B)
  ftyp major='isom' minor=512 compat='mp41', free, mdat @28
  moov @16,850,196
    mvhd timescale=1000 duration=115080           -> 115.080 s
    trak 1: tkhd 866.14 x 480.00 (display aspect), mdhd timescale=25 duration=2877
            stsd entry 'mp4v', sample entry 854x480
            stts: 1 entry, count=2877 delta=1     -> 2877/25 = 115.08 s = 25.000 fps
```
| file | container | video codec | resolution | fps | duration | audio |
|---|---|---|---|---|---|---|
| `logo.mp4` | MP4 (`mp42`/`isom`) | **MPEG-4 Part 2 Visual** (`mp4v`, OTI 0x20) | **854 × 480** | **30.000** | 7.333 s | AAC (`mp4a`), 48 kHz, 7.189 s |
| `SC5_intro_854.mp4` | MP4 (`isom`/`mp41`) | **MPEG-4 Part 2 Visual** (`mp4v`, OTI 0x20) | **854 × 480** (display 866.14 × 480) | **25.000** | 115.080 s | none found in the parsed `moov` |

No `avcC` box exists in either file, i.e. **not H.264** — it is MPEG-4 ASP/SP (`mp4v`), which Android
decodes through `MediaPlayer`/`OMX`. The engine references the files by absolute SD-card path
(`sdcard/gameloft/games/SCHP/data/intro/logo.mp4` and `…/SC5_intro_854.mp4`), so the 854×480 landscape
resolution is the video size the renderer's video quad must be sized for (the GL surface itself is
800×480-class — see the `0x0320`/`0x01E0` hints in the `.bsprite` headers).

---

## 8. File-name / path references in `libschp.so` (what the port must make resolvable)

Extracted from `work\schp_strings.txt` (2,227 path-like candidates filtered down to 120 real literals; the
rest are instruction bytes). Grouped, with the `.rodata` offset of each:

**Base directory (the game's data root)**
```
0x29703c  /sdcard/gameloft/games/SCHP/data
0x2a6828  %s/%s                                   (generic dir/name join)
```

**Packs** — `%s.pack` is the only pattern; the concrete names appear as literals for the ones loaded by name:
```
0x297870  %s.pack
0x2a0359  menus.pack          0x2a1da7  entities.pack
0x2a1dd3  particles.pack      0x2a1e8e  sprites.pack
0x2a1eb8  strings.pack
(the six location_*.pack names are built as "%s.pack" from the level name)
```

**Level / scene / collision / lightmap files** (`%d` = level or menu number, 1-based)
```
0x2a0a28  %s_level_%02d                    (builds "location_01_malta_level_01" etc.)
0x2a0a1a  level_0%d.irr                    0x2a0364  menu_%d.irr
0x2a0d41  %04d_camanim.ica                 (camanims/0001_camanim.ica …)
0x2a2275  level_0%d.rlm
0x2a22ab  level_0%d.bmap
0x2a21e3  collmap_bin\collmap_0%d.xml      (note: BACKSLASH separators)
0x2a21be  collmap_bin\collmap_0%d_loadon1g.xml
0x2a0a36  effects.xml
```

**Localisation (`strings.pack`)**
```
0x2a204b  %s_%s.bin        (level name + language  ->  location_01_malta_level_01_EN.bin)
0x2a2067  %s_%s.off        (same, offset table)
0x2a2088  %s_map.bin       (…_map.bin, the id->string map)
```

**Settings / save state**
```
0x29705d  _settings.dat            0x297360  _save.dat
0x29777e  _loadout.dat             0x29778b  weaponLoadout.bin
0x29760c  ../androidTrophy.dat     (relative to the data dir => SCHP\androidTrophy.dat)
0x2ae678  %s_%s.save               (profile/slot save names)
```

**Textures / sprites** (loaded by name through the sprite manager)
```
0x297878  textures\nv_sphere_map.tga             (BACKSLASH)
0x297893  textures\nv_sphere_map_buildings.tga
0x2a5489  _nopvr.tga        0x2a5494  _pvrtc4.tga     (name suffixes tried by the texture loader)
+ the literal sprite/tga pairs for the UI:
  ubisoft.bsprite/.tga, logo_splash[_kr]_PVRTC, logo_main_menu[_kr]_PVRTC,
  buttons_interface, iphone_Menu_buttons_PVRTC (+ iphone_Menu_buttons_NOOPTI_PVRTC.tga),
  weapons_selection_PVRTC, lensflare_PVRTC, grenade_indicator, Damage_screen_PVRTC,
  mail_PVRTC, message_screen_PVRTC, mirror_PVRTC, korean_sprite, font_3D, font_message,
  font_message_{jp,kr,ch}, font_3D_{jp,kr,ch}_SPACE_PVRTC, SateliteIntro_{main,malta,Irak,
  washington,00_Effects}, loading_{lines,background,background_PVRTC,malta1,malta2,
  malta_museum,boatlevel,irak1,irak2,whitehouse,windowless1..4}
+ per-entity textures named in the .bdae/entity data (civilian_Coste.tga, sam_difuse.tga,
  sam_difuse_no_backpack.tga, sam_env_map_{light,shadow,darkness}.tga, …_flash.tga)
```

**IGP module (`igp/`)**
```
0x2a9738  %s/igpdata              0x2b01d8  %s/%s_sprite.bsprite
0x2b01ed  %s/%s_image.mp3         0x2a9982  %s_%s_%s.IGP
0x2ae7bb  %s/FontMapping_JP.map   0x2ae7d1  %s/FontMapping_KR.map
0x2ae8dc  strings.bar             0x2ae694  IGPConfig            0x2ae650  demodata
(HTTP fallbacks also exist: http://igpiphone.gameloft.com/IGPPackages/PALM/FREE/%s_icon.png,
 %s_gametitle_%s.txt, %s_gamedescription_%s.txt — only used when the local package is missing)
```

**Video**
```
0x2a0160  sdcard/gameloft/games/SCHP/data/intro/logo.mp4
0x2a0b32  sdcard/gameloft/games/SCHP/data/intro/SC5_intro_854.mp4
```

**Shared libraries the engine expects**
```
0x47786 libc.so   0x4778e libstdc++.so   0x4779b libm.so
0x477a3 libGLESv1_CM.so   0x477b3 libdl.so   0x477bc liblog.so   0xf5b31 libscc.so
```

Note the **backslashes** in `textures\nv_sphere_map.tga` and `collmap_bin\collmap_0%d.xml`: on Android those
must be normalised to `/` (the ZIP entry names inside the packs do use `/`).

---

## 9. Non-mesh payload formats (for completeness)

### 9.1 `.bdae` — mesh/animation, magic `BRES`
```
42 52 45 53 fe ff 00 00 20 00 00 00 9c 57 01 00
"B R E S"  0xfffe  0x0000  32          87964
magic      version pad     header size  file size (equals the entry's size)
```
`0x20` = 32 = header length, the u32 at 0x0c always equals the entry size (checked on `arrow.bdae` = 3,868
and all `entities.pack` meshes). Body = bone/mesh/animation blocks; names inside refer to `.tga` textures and
to `#MeshFile`/`#AnimationFile` entity properties. Not decoded further (outside this task's scope).

### 9.2 `.cff` and `.irr` — UTF-16LE XML
Both start `ff fe 3c 00 3f 00 78 00 6d 00 6c 00` = UTF-16LE BOM + `<?xml version="1.0"?>\r\n`.
`.irr` = Irrlicht scene description (`<irr_scene>`), `.cff` = cut-scene/cinematic script. **A port must decode
UTF-16LE XML** for 1,528 files.

### 9.3 `.rlm` — lightmap, magic `RLEM`
```
52 4c 45 4d 00 08 00 08 e1 76 07 00 00 00 00 00 | ff ff ff 00 fe fe fe 00 fc fc fc 00 …
"RLEM"      u16 2048  u16 2048  u32 489185  u32 0   payload
```
`level_01.rlm`: 498,413 B, payload after the 16-byte header = 498,397 B; `level_02.rlm`: 930,861 B, 930,845 B
after the header. Both are exactly **9,212 bytes longer than the u32 at 0x08** (489,185 and 921,633
respectively) — so the layout is `16-byte header + u32-sized block + a 9,212-byte block` (probably RLE
texel data + a second/mip block). The payload starts with repeating `ff ff ff 00`, `fe fe fe 00`, `fc fc fc 00`
= RGBA texels with alpha 0 (a lightmap). Dimensions read as 2048×2048 from `0x00080008`. **UNCERTAIN** on
the RLE codec and the second block.

### 9.4 `.ica` — camera animation, magic `ICAB`
```
49 43 41 42 02 00 00 00 01 00 07 50 2e c2 f5 5d …
"ICAB"      u32 count?   …
```
`camanims/0001_camanim.ica` … `0005_camanim.ica` are referenced as `%04d_camanim.ica`; the body is an array
of float key-frames (positions/rotations). Not decoded (camera paths only).

### 9.5 `collmap_bin/*.xml` — despite the extension, binary u32 arrays
```
0a 00 00 00 08 00 00 00 0a 00 00 00 04 00 00 00 03 00 00 00 01 00 00 00 …
```
(`menus.pack!collmap_bin/collmap_01.xml`, 424 B = 106 u32). A collision-map description in plain integers —
parse as `u32[]`, not as XML.

### 9.6 `loadOut/weaponLoadout.bin`
```
00 00 00 00 … 02 00 00 00 06 00 00 00 00 00 00 00 01 00 00 00 03 00 00 00 …
```
1,152 B = 288 u32: the default weapon/equipment loadout per slot (ids). `_loadout.dat` is its saved
counterpart (`%s_%s.save`).

---

## 10. ID tables

### 10.1 `strings.pack` — `X_<lang>.off` is the id → string table for `X_<lang>.bin`

`.bin` = `u32 0` then **UTF-16LE, NUL-terminated strings** (control bytes `0x02`/`0x04` inside the text are
inline markup, `\n` is 000A).
`.off` = `u16 count` then `count × u16` **byte offsets into the .bin**, and the **last offset equals the .bin
size** (terminator). Verified: `len(.off) == 2 + 2*count` for all 104 `.off` entries; e.g.
`location_01_malta_level_01_CH.off` = 114 B, count 56, offsets `4, 94, 120, 250, 288, 360, 494, 556, …,
2488, 2532, 2584`, with `.bin` = 2,584 B ⇒ 56 offsets = 55 string spans (54 non-empty when the `.bin` is
split on NUL, i.e. one slot is empty/markup-only).

Entry naming: `%s_%s.bin` with level name + language ⇒
`location_01_malta_level_01_{CH,DE,EN,FR,IT,JP,KR,SP}.bin` and `…_map.bin` (the string-id → text map), plus
`MAIN_{CH,DE,EN,FR,IT,JP,KR,SP}.bin` (global strings) and `MAIN_map.bin`.
So the *string id* used by the game code is simply the **index into the `.off` array**, and the same id is
used across all 8 languages because the arrays are parallel (`CH.off`/`DE.off`/… all have the same count for
a given level: 56, 56, 56, … but 108-byte tables for level_02).

### 10.2 `strings.pack` sample (20 entries, all method 8 = deflate)

| name | method | compressed | uncompressed | kind |
|---|---|---|---|---|
| `location_01_malta_level_01_CH.bin` | 8 | 1,841 | 2,584 | text |
| `location_01_malta_level_01_CH.off` | 8 | 129 | 114 | id table (56) |
| `location_01_malta_level_01_DE.bin` | 8 | 2,471 | 8,520 | text |
| `location_01_malta_level_01_DE.off` | 8 | 119 | 114 | id table |
| `location_01_malta_level_01_EN.bin` | 8 | 2,314 | 7,810 | text |
| `location_01_malta_level_01_EN.off` | 8 | 119 | 114 | id table |
| `location_01_malta_level_01_FR.bin` | 8 | 2,464 | 8,432 | text |
| `location_01_malta_level_01_FR.off` | 8 | 118 | 114 | id table |
| `location_01_malta_level_01_IT.bin` | 8 | 2,241 | 7,556 | text |
| `location_01_malta_level_01_IT.off` | 8 | 118 | 114 | id table |
| `location_01_malta_level_01_JP.bin` | 8 | 1,626 | 3,204 | text |
| `location_01_malta_level_01_JP.off` | 8 | 119 | 114 | id table |
| `location_01_malta_level_01_KR.bin` | 8 | 2,008 | 3,964 | text |
| `location_01_malta_level_01_KR.off` | 8 | 119 | 114 | id table |
| `location_01_malta_level_01_map.bin` | 8 | 257 | 2,286 | id→string map |
| `location_01_malta_level_01_SP.bin` | 8 | 2,305 | 7,502 | text |
| `location_01_malta_level_01_SP.off` | 8 | 119 | 114 | id table |
| `location_01_malta_level_02_CH.bin` | 8 | 1,585 | 2,214 | text |
| `location_01_malta_level_02_CH.off` | 8 | 120 | 108 | id table (53) |
| `location_01_malta_level_02_DE.bin` | 8 | 2,187 | 7,004 | text |

104 `.off` + 117 `.bin` = 221 entries; languages CH, DE, EN, FR, IT, JP, KR, SP + the `_map` variants.

### 10.3 `igp/FontMapping_{JP,KR}.map`
UTF-16LE (BOM `FF FE`) flat array of Unicode codepoints; the **glyph index in the font atlas = index in this
array**. `FontMapping_KR.map` is 1,216 B = 607 codepoints, `FontMapping_JP.map` 2,582 B = 1,291 codepoints.
(CJK fonts cannot use the codepoint directly as a glyph slot, hence this indirection; Latin texts use the
codepoint.)

### 10.4 Language table
`igp/igpdata` byte 10 = **8** and bytes 11…18 = `"ENFRDESPITJPKRBR"`; this is the canonical language order
used by `_settings.dat` (`u32 = 1` → EN-ish/FR depending on 0- or 1-based), by `strings.bar`, and by the
`*_<LANG>.bin` file suffix set.

---

## 11. Uncertainty / open items

1. **BTEX flags** (`0x219` vs `0x8219`): the *format* is proved (PVRTC 4 bpp, `PVR!`, version 1, `w*h/2`
   payload); which exact bits mean "alpha" / "twiddled" is inferred from name correlation only.
2. **`igp/textures` blob tag 1** (small `.IGP` blobs): not zlib, not PNG — undecoded.
3. **`igp/textures` 4-byte field after the tag** on PNG blobs: not CRC-32, not Adler-32, not a length.
4. **`_settings.dat` fields after offset 0x15** — packed struct, no documentation; only the header
   (version/flags/language) and the two 1.0f volumes are certain.
5. **`.bsprite` body layout** for non-font sheets: 21-byte records are *proved only for the ten font files*;
   the action-sheet variant has more per-frame data and is not decoded. The IGP variant's 8-byte frame +
   12-byte anim record sizes are proved from the ARM disassembly, but the individual field meanings are not.
6. **`.rlm`** RLE codec and the fixed 9,212-byte trailing block.
7. **`.bdae`/`.ica` internals** — not decoded here (mesh/animation work belongs to the renderer task).
8. Whether the texture uploader uses `GL_RGBA` or `GL_BGRA` (both are viable; the extension table lists
   `GL_EXT_texture_format_BGRA8888`).
9. `SC5_intro_854.mp4`'s audio: only one `trak` was parsed in the `moov` walk; if a second one exists below
   the printed box depth it was not reached — the video track is certain, audio is "none found".

---

## 12. Tools written for this analysis (`work\tools\`)

| tool | purpose |
|---|---|
| `hx.py <file> [off] [len]` | hex dump |
| `pack_probe.py <pack…>` | container sniffing (PK signatures, EOCD numbers) |
| `ziplist.py <pack> [--limit N] [--test]` | list entries + verify all CRCs |
| `pack.py list/hist/cat/raw` | list, extension histogram, extract, hex-dump one entry |
| `census.py <pack…>` | per-pack entry/method/extension/dir census + non-mesh listing |
| `packsurvey2.py`, `tga_probe.py` | header surveys |
| `tex_census.py <pack…>` | classifies every `.tga` as plain TGA (`type`, bpp, footer check) or `BTEXpvr` (w/h/flags/size/bpp) |
| `tga_census.py` | earlier all-TGA statistics (superseded by `tex_census.py`) |
| `igp_dump.py <dir>` | first-64-bytes + magic guess for every `igp/` file |
| `igp_parse3.py` | decodes `igp/textures` index (104 × 19-byte records) and `strings.bar` |
| `ogg.py <file…>` | hand-written Ogg page walker + Vorbis id header + duration from granule |
| `mp4info.py <file…>` | MP4 box walker (`ftyp/mvhd/tkhd/mdhd/stsd/stts/stsz`) |
| `findbytes.py <file> <pattern…>` | raw byte search (used on `libschp.so` for fourccs / `raw_` / `.ogg`) |
| `paths.py`, `paths2.py` | filter `schp_strings.txt` down to real path literals |

Reproduce any claim, e.g.:
```
python work\tools\tex_census.py "gameloft\games\SCHP\data\location_01_malta.pack"
python work\tools\tga_probe.py  "gameloft\games\SCHP\data\particles.pack" textures_bin/00902_spark.tga
python work\tools\ogg.py        "gameloft\games\SCHP\data\sound\raw_000.ogg"
python work\tools\mp4info.py    "gameloft\games\SCHP\data\intro\logo.mp4"
```
