# NanoJava 3D launcher

Extract to the root of the SD card. Put JARs in `/3ds/NanoJavaM3G/Games/`
and launch NanoJava 3D from the Homebrew Launcher.

- **Up / Down** selects a JAR. The upper screen shows its embedded PNG icon
  or leaves the icon area blank. The lower screen shows the title, filename, and canvas size.
- **A** launches using the displayed size.
- **X** opens the resolution menu with Auto, common presets and Custom.
  Custom opens the system keyboard for a size such as `176x208`. Width
  and height each accept 32–1024 pixels. The selected size is saved for
  that filename in `/3ds/NanoJavaM3G/Config/`. Large canvases can still be limited
  by the individual game's memory requirements.
- **Y** opens Game Config. Choose Auto from the X menu to restore automatic resolution. Auto uses supported resolution
  metadata or the known Asphalt 4 C3 filename profile, with 240×320 as the
  fallback. Launch with A after changing the setting.
- **B** exits the library. Hold the on-screen Exit button for three seconds to return from a game.
  Exiting a game returns to the picker with that game selected.

Scaled mode fits frames proportionally to the upper screen.
Unscaled mode centers the visible part at native size. Dragon Crystal's existing
controls and save directories are recognized under the usual two filenames.
Its centered 240×240 crop applies when its canvas is 240×320. The in-game lower screen has a Game Config touch target.

On New 3DS XL, verify that C3 defaults to 320×240 and N86 defaults to 240×320
using their supplied filenames. Change one size, relaunch NanoJava, and
check that it remembered the edit without changing the other game's size.
Then use Y to restore Auto.

The optional `/3ds/NanoJavaM3G/soundfont.sf2` bank and synthesized fallback
are supported. Hold Y while starting NanoJava to force the built-in synth
for that session. Hold R while starting NanoJava to compare baseline CPU
speed on New 3DS. MP3, WAV, MIDI, and AMR-NB support are included. The 3DS
build links the OpenCORE-AMR 0.1.6 decoder. Test Sonic Runners Adventure in
a level and listen for effects alongside the MIDI music. AMR-WB is outside
the scope of this probe.

## Build

Install devkitPro's 3DS tools, then put JDK 8 on PATH. From the source root:

```sh
export DEVKITPRO=/opt/devkitpro
make -C platform/3ds -j4
```

The output is `build/3ds/NanoJava.3dsx`.

## Launcher and in-game controls

Tap a filename or use the D-pad. A starts the selected JAR. Tap Resolution
or press X for Auto, presets, or Custom. Tap Game Config or press Y for
per-game gain and mappings. A saves changes and B cancels. In Game Config,
scroll down past Select for the D-pad mappings. Gain goes to 300%.

During a game, the lower screen shows the touch keypad. Tap the left-side
Show/Hide button to toggle the phone keys. Game Config pauses emulation
and audio while its menu is open and dims the game screen. Hold the exit
arrow for three seconds to return to the library. Slide off it to cancel.
Use the display button to switch between fit and 1:1. In 1:1, the arrows
pan vertically when the canvas is taller than the upper screen.

## Updated folder layout and Sonic Racing check

The launcher creates Games and Config under /3ds/NanoJavaM3G/ as needed.
It also recognizes legacy JARs and CFG files in the NanoJava root. For new
settings, it writes to Config. Moving a JAR with the same filename preserves
its save directory. Keep save directories and soundfont.sf2 in their current
locations.

On New 3DS the Java heap is now 16 MiB. Original 3DS uses 8 MiB. An uncaught
Java OutOfMemoryError ends the session with a message. Repeat the Sonic
Racing Time Trial menu sequence and check probe.log if it still fails.
The log contains entries for multiple games until the app is relaunched.

## Sonic Racing text-buffer fix

Menu redraws in Sonic Racing exposed a NanoJava StringBuffer bug: the
first mutation after toString() doubled the internal array even when
it fit. This build preserves capacity on copy-on-write and grows only
when the edit needs more space. It also keeps the allocation and
Java call-site diagnostics for any further OutOfMemoryError.

Replace NanoJava.3dsx, enter Time Attack, and scroll through track select
as before. Exit to the picker and retain probe.log if the issue persists.
