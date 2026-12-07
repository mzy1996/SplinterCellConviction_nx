Splinter Cell Conviction for Nintendo Switch -- version 0.0.1
=============================================================

What this folder is
-------------------

  SplinterCellConviction_nx.nro   the launcher: installs the 32-bit game program
                                  as its own HOME-menu icon and starts it
  Intro.mjpeg                     the intro movie (optional)

Everything else is yours to supply:

  <your game>.apk                 the Android 3.2.2 armeabi-v7a build; any file
                                  name, as long as it contains
                                  lib/armeabi-v7a/libschp.so (4371571 bytes)
  gameloft/games/SCHP/data/...    the game's data, about 420 MB, with the
                                  phone's own folder name

The full layout the port expects:

  sdmc:/switch/SplinterCellConviction_nx/
      SplinterCellConviction_nx.nro
      Intro.mjpeg
      <your game>.apk
      gameloft/games/SCHP/
          data/entities.pack  data/sprites.pack  data/menus.pack
          data/strings.pack   data/particles.pack  data/editor.pack
          data/location_01_malta.pack  ...  data/location_06_Whitehouse_interior.pack
          data/sound/raw_000.ogg ... raw_680.ogg
          data/igp/  data/intro/  data/_save.dat  data/_settings.dat

How to start
------------

Start SplinterCellConviction_nx.nro from the Homebrew Menu. The first start
installs the game program as a HOME-menu icon (an Atmosphère ExeFS override)
and starts it; after that, use the icon.

The game comes up in Simplified Chinese (the game's own text set). To change
it, edit config.ini next to the NRO: [game] language = ch, en, fr, de, es, it,
jp, kr or auto.

If the picture is right but a button does nothing, the on-screen control it
stands for is somewhere else on the HUD: every position is in config.ini under
[controls], and [debug] show_buttons = true draws a cross where each touch
lands. Nothing there needs a rebuild.

Notes
-----

* This package contains no game code and no game assets. The engine, the data
  and the intro video are the player's own.
* If the game does not start, debug.log next to the NRO says how far it got;
  docs/PORT_STATUS.md (in the repository) lists what to look for.
