# TEEpy Blobs PS3

A glowing merge game for the PlayStation 3: drop jelly blobs with faces into a neon cup - two equal blobs that
touch merge into the next, bigger one. 1920x1080 at 60 frames a second, made with PSL1GHT and Tiny3D.
Homebrew for PS3HEN and CFW.

More from TEE: [linktr.ee/theersysending](https://linktr.ee/theersysending)

<p align="center">
  <img src="docs/screenshots/endless.jpg" width="49%" alt="Endless mode">
  <img src="docs/screenshots/title.jpg" width="49%" alt="Title screen">
</p>
<p align="center">
  <img src="docs/screenshots/nolimit.jpg" width="49%" alt="No Limit: build up to the top">
  <img src="docs/screenshots/difficulty.jpg" width="49%" alt="Difficulty">
</p>
<p align="center">
  <img src="docs/screenshots/levels.jpg" width="49%" alt="Level mode">
  <img src="docs/screenshots/splash.jpg" width="49%" alt="Start screen">
</p>
<p align="center"><img src="docs/jelly.gif" alt="Jelly physics" width="380"></p>

**Status: 1.0.0, free to play.** Runs on a real PS3 (TEE's console) and in RPCS3. Download it from the
[releases](https://github.com/TheErsysEnding/TEEpy-Blobs-PS3/releases).

---

## What it does

- **Jelly physics.** Blobs land softly, squash flat and bounce out a little, wobble when something falls on them and
  are pressed flat at the bottom of a pile. Small blobs hop, big ones land with a thud.
- **Glow.** Neon cup, glowing blobs, sparkles, shock waves, a starry background - all on the RSX with additive
  blending, at 60 frames a second.
- **11 stages** from a small cyan blob to the rainbow. Two rainbows make a MEGA blast.
- **Endless mode in four difficulties**, each with its own record:
  - *Easy* - a wide cup and smaller blobs
  - *Normal* - the classic cup
  - *Narrow* - narrow and low, for pros
  - *No Limit* - no red line: build all the way up; you only lose when a blob falls out of the picture
- **Level mode:** 10 levels with goals and up to three stars - narrow cup, moon gravity, bumpers, a tilted cup, a
  race against the clock, a limited number of blobs and more.
- **Power-ups:** Swap (current and next blob), Zap (the two smallest kinds vanish), Quake (shakes everything up).
  Big blobs earn new ones.
- **Save and continue.** "Save & Quit" in the pause menu, plus an automatic save every 20 seconds and when the game
  is closed from the XMB. "Continue" on the title screen picks the game up exactly where it was.
- **Music and sounds without instruments.** Everything you hear is sung by synthetic voices (a cappella, generated
  by `tools/make_audio.py`) - no instruments, no samples, no recordings by anyone else.
- **12 languages:** Deutsch, English, Español, Français, Italiano, Português, Polski, Türkçe, Nederlands, Svenska,
  Русский, Українська - chosen at the first start (the console's language is preselected) and kept; Settings >
  Language changes it.
- Vibration, screen shake, separate music and sound volumes.

## Controls

| Where | Buttons |
| --- | --- |
| Game | Left stick / D-pad: aim, X: drop, Square: Swap, Triangle: Zap, R1 (or L1): Quake, START: pause |
| Menus | D-pad / left stick: move, X: select, Circle: back |
| Start screen | X: continue (it also goes on by itself after 12 seconds) |
| Anywhere | Hold SELECT: frame time and counters |

## Installing

Download `TEEpy-Blobs-PS3-v1.0.0.pkg` from the [releases](https://github.com/TheErsysEnding/TEEpy-Blobs-PS3/releases)
and install it with Package Manager > Install Package Files (from a USB stick or from `/dev_hdd0/packages`). This is
the package that was tested on a real console. `TEEpy-Blobs-PS3-v1.0.0-finalized.pkg` is the same game as a
finalized (retail-style) package for firmware that does not take the first one; it has not been tested on a console
yet. The game appears as "TEEpy Blobs" (TEEB00001); its records and saved games live in its USRDIR (`save.dat`,
`endless.sav`, `level.sav`). A build of your own (see below) gives `teepy-blobs.pkg` and `teepy-blobs.gnpdrm.pkg`.

## Building

You need the PS3 toolchain with PSL1GHT (ps3toolchain), Tiny3D and Python 3 with Pillow and numpy.

```sh
export PS3DEV=/usr/local/ps3dev PSL1GHT=/usr/local/ps3dev PORTLIBS=$PS3DEV/portlibs/ppu
export PATH=$PATH:$PS3DEV/bin:$PS3DEV/ppu/bin

# Tiny3D with double-buffered vertices and a 1 MB command buffer (without it parts of the picture go missing)
git clone https://github.com/wargio/tiny3d
python3 tools/tiny3d-patch.py tiny3d/lib/source
make -C tiny3d/lib && make -C tiny3d/lib install

make pkg              # teepy-blobs.pkg and teepy-blobs.gnpdrm.pkg
make assets           # only after changing graphics, texts, music or sounds (tools/make_assets.py, make_audio.py)
```

Texts live in `tools/strings.py` (one line per language); `make assets` turns them into `source/lang_gen.h` and
puts every character they use into the font.

### Tests

- `tests/sim_test.c` plays the physics with a bot on a PC (every level and difficulty, checks for blobs leaving the
  cup, overlaps and NaN); `tests/save_test.c` saves a running game, loads it and checks that both play on bit for bit
  the same. Build with `gcc -O2 -std=c99 -Isource tests/sim_test.c source/game.c -lm`.
- `make AUTOTEST=165 pkg` builds TEEB00090, a bot that walks through every screen, plays, saves and continues, and
  writes screenshots (`shot_*.ppm`) and frame times to the TTY. `tools/rpcs3-test.ps1 -Rpcs3 <folder>` runs it in
  RPCS3 (Windows) and collects the results; RPCS3 needs "Write Color Buffers" for TEEB00090 for the screenshots.

## Support

TEEpy Blobs is free and open source. If you like it, you can support it here:

<p><a href="https://bero-host.de/spenden/x8atfjdyolqr"><img src="docs/donate-qr.png" width="180" alt="Donate QR code"></a></p>

**[bero-host.de/spenden/x8atfjdyolqr](https://bero-host.de/spenden/x8atfjdyolqr)** - more from TEE:
**[linktr.ee/theersysending](https://linktr.ee/theersysending)**. The start screen of the game shows both as QR codes.

## License

GPL-3.0 - see [LICENSE](LICENSE). You may use, change and share TEEpy Blobs, but whoever distributes it or a work
based on it must publish the complete source code under the GPL-3.0 as well. Third-party parts (PSL1GHT, Tiny3D,
the Ubuntu font) are listed in [NOTICE](NOTICE).

"PlayStation" and "PS3" are trademarks of Sony Interactive Entertainment. TEEpy Blobs is a fan-made homebrew game and
is not affiliated with or endorsed by Sony.
