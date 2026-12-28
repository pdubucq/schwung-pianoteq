****# schwung-pianoteq — Pianoteq on the Ableton Move

A [Schwung](https://github.com/charlesvestal/schwung) sound-generator module
that plays **your own copy of [Pianoteq](https://www.modartt.com/pianoteq)**
on the Ableton Move. Pianoteq's Linux ARM plugin runs inside the Move,
headless: presets, the main sound parameters, effect switches, the amp and
velocity curves are on the Move's knobs.

> **Pianoteq is not included.** It is commercial software by Modartt. This
> repository contains only the Schwung module that hosts it and the tools to
> set it up. You need a Pianoteq download from modartt.com: the free trial
> (plays in demo mode, some notes silent) or a licence. This project is not
> affiliated with or endorsed by Modartt.

## Controls

```
 Instrument   list of instruments; choosing one opens its presets
 Preset       the chosen instrument's presets; turning through them loads each one
 Velocity     list of your velocity curves
 Character    Dynamics  Condition  Rev Mix  Rev Tone  Rev LowCut  Rev Time  Delay Mix
              FX 1  FX 2  FX 3          (switches)
              FX 1 Type  FX 2 Type  FX 3 Type   (what the preset put in each slot)
 Amp          Amp  Drive  Bass  Mid  Treble  Amp Mix     (only with a "Combo" amp)
 Strike       hammer, strike point and pickup voicing
 Mics         Width  Mic 1 Pan  Mic 2-4 on/off
 Setup        Gain  Buffer  Std Licence  Status  Xruns
```

- **Preset** - *Instrument* lists the instruments in your preset table;
  choosing one opens its presets, and turning through them loads each one.
- **Character** - values are Pianoteq's own 0..1 scale shown as 0-100. A knob
  starts at the current preset's value and is reset by choosing another preset.
  *Condition* goes from mint to worn. *Delay Mix* drives whichever effect slot
  holds the preset's delay (and switches it on); presets without a delay ignore it.
- **Character, page 2** - Pianoteq has three effect slots, filled by each preset (delay,
  EQ, compressor, tremolo, chorus, amp, ...). The plugin can switch them but not
  choose what they hold, so this page switches them and shows what each holds.
  For a different effect, switch Pianoteq's off and add a Schwung audio effect
  after the module.
- **Amp** - only shown when the preset has Pianoteq's *Combo* amp in a slot.
- **Velocity** - applies one of your keyboard's calibrated velocity curves; see
  [Velocity curves](#velocity-curves).
- **Setup** - *Gain*: output level (default -6 dB; Pianoteq can peak above full
  scale). *Buffer*: blocks Pianoteq renders ahead, 2 by default (about 6 ms);
  raise it if you hear crackles. *Status*: Loading (about 10 s on first load),
  Ready, Not found or Error. *Xruns*: blocks that came too late.

Turned knobs, switches, the velocity curve and the preset are saved with the
Schwung slot.

## Setup

You need:

- A POSIX-compliant / Unix-like shell environment capable of running .sh scripts with ssh installed (e.g., Linux/macOS terminal, WSL, or Git Bash on Windows)
- an Ableton Move running [Schwung](https://github.com/charlesvestal/schwung),
  with SSH access (`ssh ableton@move.local`);
- **Pianoteq for Linux** from [modartt.com](https://www.modartt.com/pianoteq):
  - trial: the "Linux" trial download on the Pianoteq page;
  - licensed: the "Linux" archive in your Modartt user area (a separate download
    from the trial).

  Unpack it and put the folder in **`pianoteq_binaries/`** at the root of this
  repository (gitignored, so your copy is never committed). Either rename the
  unpacked folder to `pianoteq_binaries`, or drop it in as is - the scripts find
  it one level down. It holds `arm-64bit/` (used on the Move) and `x86-64bit/`
  (used on your computer to build the preset table and run the tests).

  Every script below finds it there by default. Pass an explicit path (or set
  `PIANOTEQ_DIR`) only if you keep the download somewhere else.

### 1. Build from Source

If you don't want to build from source, skip to step 2. If you do, you need additionally:
- a computer with **Docker** - on Windows, Docker in **WSL** (the scripts find
  it from Git Bash by themselves)


Set your Move's address once (all scripts use it):

```bash
export DEVICE=ableton@move.local   # or ableton@<your Move's IP address>
```

```bash
./scripts/build.sh
./scripts/install.sh
```

The second command installs the module on source, so after that proceed with step 3.

### 2. Install without build

Take `pianoteq-module.tar.gz` from the
[releases](https://github.com/pdubucq/schwung-pianoteq/releases) and unpack it to
`/data/UserData/schwung/modules/sound_generators/` on the Move.

Set your Move's address once (all scripts use it):

```bash
export DEVICE=ableton@move.local   # or ableton@<your Move's IP address>
```


### 3. Put Pianoteq on the Move

```bash
tools/install_pianoteq.sh
```

With no arguments this uses `pianoteq_binaries/` and, when there is one,
`presets.tsv` from the repository root. This copies `arm-64bit/Pianoteq 9.lv2`
to `/data/UserData/pianoteq/pianoteq.lv2` on the Move. (By hand: copy that
folder there, renamed to `pianoteq.lv2` - any `*.lv2` folder in
`/data/UserData/pianoteq/` is found.)

### 4. Build the preset table

The plugin cannot list or report its presets, so the table is built once on
your computer from the x86-64 standalone in your download. In **WSL** on Windows
(it needs Docker and Python 3), or any Linux/macOS shell:

```bash
tools/export_presets.sh                 # pianoteq_binaries/ -> presets.tsv
# licensed: keep only your instrument packs (see LICENSE_ACTIVATION.md);
# the names are the export's bundle names, one factory-presets-<pack>.lv2 per pack
PACKS="Electric,Steinway B" tools/export_presets.sh
```

Then install it (from where SSH works):

```bash
tools/install_pianoteq.sh               # also uploads presets.tsv
```

It takes about three minutes and writes one line per preset: instrument, name,
the preset itself, and its starting values for the knobs. `JOBS` (default 8)
sets how many parameter dumps run in parallel.

#### Your own presets

Presets you save in desktop Pianoteq (its *My Presets* folder) can be part of
the table:

1. Copy their `.fxp` files into `custom_presets/` in this repository. A preset is
   matched by name: the filename without `.fxp` must equal the preset name
   (case doesn't matter). The export feeds the files to the headless Pianoteq
   itself, so they don't need to be in your download's preset folder.
2. Run the export as above. Matching presets appear under the instrument
   **Custom Presets** (at the end of the instrument list); `PACKS` filters
   factory packs only and never drops them.

After adding or changing presets, refresh just that group - it skips the
factory parameter dumps, so it is much faster than a full export:

```bash
tools/export_presets.sh --custom-only
```

It rewrites only the Custom Presets lines and leaves the factory lines as they
are. It needs an existing `presets.tsv` (run the full export first), and leaves
the table untouched when no `.fxp` file matches a preset in the export.

### 5. Play

Load **Pianoteq** into a Schwung slot. The first load takes about 10 seconds
(Status shows Loading); after that, switching away and back is instant.

### 6. Licensed version: activate

The trial needs no activation. After buying Pianoteq, follow
[LICENSE_ACTIVATION.md](LICENSE_ACTIVATION.md) - activation runs on the Move,
over SSH, with a script that asks for your serial number.

### On the Move

```
/data/UserData/pianoteq/
  pianoteq.lv2/        Pianoteq's ARM LV2 plugin (from your download)
  presets.tsv          the preset table (step 4)
  velocity/*.txt       your velocity curves (optional)
  config/  data/       Pianoteq's own settings and licence (created by Pianoteq)
/data/UserData/schwung/modules/sound_generators/pianoteq/
  dsp.so  module.json  help.json  lib/   the module (step 1)
```

## Velocity curves

Desktop Pianoteq can calibrate the velocity response to your keyboard
(*Keyboard calibration assistant* in the velocity settings). To use such a
curve on the Move:

1. Save it as a text file, for example `MyKeyboard.txt`, holding Pianoteq's
   curve in one of these forms:

   ```
   <noteon x="0, 0.3, 0.7, 1" y="0, 0.15, 0.6, 1"/>
   <noteoff x="0, 1" y="1, 1"/>                      (optional)
   <sustain x="0, 0.2, 0.75, 1" y="0, 0, 1, 1"/>     (optional)
   ```

   (the format Pianoteq keeps in its settings file, `Pianoteq93.prefs`, under
   `global_velocity_curves`) or simply two lines of numbers - input velocities,
   then output velocities, 0..1 or 0..127 - taken as the note-on curve:

   ```
   0 40 90 127
   0 25 80 127
   ```

2. Copy it to `/data/UserData/pianoteq/velocity/` on the Move - with `scp`, or
   with the file browser of Schwung's web manager (`http://move.local:7700`).
3. Reload the Pianoteq slot (curves are read when it loads) and pick the curve
   under **Velocity Curve**. *Off* plays velocities unchanged.

The module applies the curve to the MIDI it passes to Pianoteq (note-on
velocity; note-off velocity and sustain pedal if the file has those curves),
linearly between the points.

## Performance

Pianoteq runs at its own reduced internal rate (22050 Hz) and up to 48 voices on
the Move, with multi-core rendering. Normal playing is fine; very dense playing
with the sustain pedal held can exceed the CPU and crackle. Raising *Buffer*
helps a little; *Xruns* counts the blocks that came too late.

## Development

```bash
./scripts/test.sh                 # contract check: module.json vs the plugin;
                                  # + full test against the x86-64 Pianoteq when
                                  # pianoteq_binaries/ and presets.tsv are there
./scripts/build.sh                # cross-build for the Move into dist/
./scripts/install.sh              # copy to the Move
./scripts/release.sh 0.5.0        # GitHub release (needs gh)
```

The full test's audio-level checks need a Pianoteq that makes sound: an
activated copy, or the trial download (its 8 silenced notes don't include
middle C, the note the test plays). With an unactivated licensed copy in Docker
they are reported as SKIP with a note; every other check - presets, knobs,
switches, state round-trip, reloads - still runs and still gates.

`tests/host_test.c` loads the module the way Schwung's chain host does and
drives it against a real Pianoteq: presets, knobs (checked by ear - Condition
must change the sound), effect switches, the amp, velocity curves, saved state,
unloading and reloading, and exit. Use the **trial** download for the full test:
a licensed build that is not activated on the test machine plays silence.

`./scripts/test.sh --fix` rewrites `module.json`'s copy of the knob layout from
what the plugin serves (see below).

## How it works

- **Not on the audio thread.** Pianoteq takes 1-4 ms per 128-frame block on the
  Move, against about 2.4 ms of slack shared by everything on Schwung's audio
  callback. It runs on its own worker thread pinned to cores 0-2, rendering
  *Buffer* blocks ahead; `render_block` only copies a finished block out.
- **Loading** (about 10 s) happens on that worker; the slot renders silence
  until Status is Ready.
- **Instances are never torn down.** Deactivating and cleaning up a Pianoteq
  instance inside Move corrupted the heap, so a removed module hands its
  Pianoteq back to a pool and the next load reuses it (which is also why
  reloading is instant). At exit, the pooled instances are cleaned up before
  Pianoteq's own destructors run. The LV2 features and every buffer Pianoteq
  points at live for the whole process, and `dsp.so` is linked `-z nodelete`.
- **Missing libraries.** The plugin links libcurl, freetype and fontconfig (for
  its GUI and online features), which the Move does not have; `lib/` holds inert
  stand-ins, since a headless host never calls them.
- **Settings.** Move runs with `HOME=/`, where Pianoteq cannot create its
  settings folder; the module points `XDG_CONFIG_HOME` / `XDG_DATA_HOME` at
  `/data/UserData/pianoteq/` so settings and the licence persist.
- **Presets** are Pianoteq's own presets - the factory ones and yours from
  `custom_presets/` - exported by its standalone as LV2 presets and restored
  through the plugin's state interface.
- **Parameters** go to Pianoteq as LV2 `patch:Set` messages. Pianoteq applies
  them asynchronously and cannot report them, hence the knob values recorded
  per preset, and turned knobs are re-sent a few times after each preset load.
- **The knob layout** (`ui_hierarchy`) of a synth is asked of the plugin by
  Schwung's chain host, so it lives in `src/pianoteq/pianoteq_plugin.c`;
  `module.json` carries a copy for the chain host's parameter table, kept in
  step by `scripts/test.sh`.

[PIANOTEQ_PARAMETERS.md](PIANOTEQ_PARAMETERS.md) lists all 215 parameters the
plugin accepts and which ones Pianoteq Stage lets you change.

The **Strike** and **Mics** pages expose sixteen of them. Pianoteq Stage locks
ten of those, so they show only while **Setup → Std Licence** is On (the
default): turn it Off on a Stage licence and the page says "Standard only" in
their place. The other six (Damper Noise,
Width, Mic 1 Pan, Mic 2–4) work on Stage and are always shown.

## Layout

```
src/pianoteq/        the module
  pianoteq_plugin.c    worker, pool, presets, knobs, velocity curves, plugin API
  stubs.c              inert libcurl / freetype / fontconfig
  module.json / help.json
src/host/plugin_api_v1.h   copy of Schwung's; test.sh checks it has not drifted
tests/               host_test.c (contract + behaviour), check_contract.py
scripts/             build, install, test, release; in-docker/ runs inside Docker
custom_presets/          your own .fxp presets (included as "Custom Presets")
tools/               export_presets.sh + make_presets.py (preset table),
                     install_pianoteq.sh, activation/ (licence activation)
```

## Licence

MIT - see [LICENSE](LICENSE). Third-party components are listed in
[THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md). Pianoteq is © Modartt and is
not part of this repository; using it requires accepting Modartt's licence.
