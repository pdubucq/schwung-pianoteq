# Activating your Pianoteq licence on the Move

Pianoteq is activated per device, so a licence has to be activated on the Move
itself. The Move has no screen, but the licensed Linux version has an
`--activate` command-line option (confirmed by Modartt support), and the key
ends up in Pianoteq's settings file, `Pianoteq93.prefs`.

The tools here run the licensed **standalone** Pianoteq headless on the Move,
pointed at the settings folder the Schwung module uses:

```
/data/UserData/pianoteq/config/Modartt/Pianoteq93.prefs
```

so the module's Pianoteq finds the key. You type the serial number yourself, on
the Move (it is not shown while you type); it is never stored in a script.

The trial needs none of this - it plays in demo mode without activation. This
is for after you have bought Pianoteq. It assumes the module is already set up
as described in [README.md](README.md).

Run the commands from this repository, where your SSH key for the Move works
(on Windows: Git Bash; `deploy.sh` uses WSL's Docker by itself). Set the Move's
address once:

```bash
export DEVICE=ableton@move.local   # or ableton@<your Move's IP address>
```

## 1. Download the licensed version

Download the **Linux** version from your Modartt user area (it is a separate
download from the trial) and unpack it, so that you have a folder containing
`arm-64bit/` and `x86-64bit/`. Below it is called `"<Pianoteq folder>"`.

## 2. Make sure no Pianoteq is loaded on the Move

**This matters.** A Pianoteq that is loaded in a Schwung slot rewrites the
settings file when the Move powers off, from what it read at startup (without a
key), and would erase the new activation.

1. On the Move, switch to a set that has **no** Pianoteq in any slot.
2. Power the Move off and on, and stay on that set.

## 3. Install the licensed plugin and prepare the activation

```bash
tools/install_pianoteq.sh "<Pianoteq folder>"
tools/activation/deploy.sh "<Pianoteq folder>"
```

`install_pianoteq.sh` replaces the trial plugin on the Move with the licensed
one (`/data/UserData/pianoteq/pianoteq.lv2`).

`deploy.sh` builds the helper libraries the standalone needs on the Move (a real
network library for talking to Modartt's server, and inert stand-ins for the
graphics libraries a headless run never uses), and copies them, the ARM
standalone and the activation script to `/data/UserData/pianoteq/activation/`.
The first run downloads Debian packages and the curl source (checksum-pinned)
and takes a few minutes.

## 4. Activate

```bash
ssh -t $DEVICE sh /data/UserData/pianoteq/activation/activate.sh
```

The script:

1. checks that this standalone has `--activate` (the trial has not) and shows
   Pianoteq's own description of the option;
2. asks you to confirm that no Pianoteq is loaded (step 2) - type `yes`;
3. checks that the Move can reach modartt.com;
4. asks for a **device name** (default `Move`, up to 16 characters; this is how
   the Move will be listed with Modartt) and your **serial number** (from your
   order email; mind `0` vs `O`);
5. backs up the settings file (`Pianoteq93.prefs.before-activation-<time>`);
6. activates, then quits Pianoteq cleanly so it writes the key;
7. starts Pianoteq once more and asks it for its activation status. It ends
   with **SUCCESS** only if Pianoteq reports an activated licence, and prints
   the instrument packs it covers (`"addons"`); otherwise it prints Pianoteq's
   own message.

## 5. Refresh the preset table

Export the presets again with the licensed version, keeping only the packs your
licence covers - the `"addons"` from step 4, for example
`["Electric","Steinway B",""]`. See [README.md](README.md), step 4:

```bash
PACKS="Electric,Steinway B" tools/export_presets.sh "<Pianoteq folder>" presets.tsv
tools/install_pianoteq.sh "<Pianoteq folder>" presets.tsv
```

## 6. Use it

1. Switch to your Pianoteq set (or load Pianoteq into a slot).
2. Wait until Status (Setup page) shows Ready.
3. Play across the whole keyboard: the demo silences some notes, the licensed
   version does not.

## 7. Clean up

Once everything works, the activation files are no longer needed:

```bash
ssh $DEVICE rm -rf /data/UserData/pianoteq/activation
```

Keep `/data/UserData/pianoteq/config/` - it holds the licence.

## Troubleshooting

- **"this standalone has no --activate option"** - the folder is still the
  trial. Use the licensed download in step 3.
- **"You have not yet selected the default instruments ... transferred to the
  User Area"**, then "not activated ... Not Key File found" - the first
  activation of a licence needs the instruments it includes to be chosen
  first. The device already shows up as registered in your Modartt user area,
  but no key was sent. Choose your default instruments in the user area, then
  run step 4 again with the **same device name**.
- **"cannot reach https://www.modartt.com"** - the Move is offline. Check its
  network connection.
- **"not activated"** with another message - read Pianoteq's output printed by
  the script (also in `/data/UserData/pianoteq/activation/activation.log`). A
  wrong serial or a licence already used on its maximum number of devices shows
  up there. Nothing else was changed; the backed-up settings file is next to the
  original.
- **Activated, but the module still plays in demo mode** - a Pianoteq was
  probably still loaded during step 4 and overwrote the settings at power-off.
  Repeat steps 2 and 4.

## Good to know

- The activation is tied to this Move. Before resetting or replacing the Move,
  check with Modartt (or in your user area) how to release the activation, so
  it does not keep counting against your licence.
- The settings file name contains the Pianoteq version (`Pianoteq93` for 9.3).
  After updating Pianoteq, check that the licence carried over; if not, run
  steps 2-4 again with the new version.
- The trial plugin and the licensed one must not be mixed: always install the
  plugin and run the activation from the same download.
