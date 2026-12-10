Azahar headless 3DS smoke runner

The runner was tested with the Linux x86-64 Azahar 2127.1 Libretro core.
Download the core from the Azahar release page and extract its
azahar_libretro.so beside run.py. Python 3 and Pillow are required.

Place the built M3GSmoke.jar in the runner's emulated SD card:
userdata/Azahar/sdmc/3ds/NanoJavaM3G/Games/M3GSmoke.jar

Run from the source tree:
python3 m3g-probe/emulation/run.py build/3ds/NanoJava.3dsx 390

The runner uses Azahar's New 3DS model and software graphics backend.
Its default input presses A to select the first JAR. NJ_BUTTONS can
override this with comma-separated frame:Libretro-button pairs.
It writes screen.png beside the script. The launcher log is at
userdata/Azahar/sdmc/3ds/NanoJavaM3G/probe.log within that same folder.

The renderer emulates GPU commands in software. Host timings should
not be used as New 3DS performance measurements. NDSP was unavailable
in the tested setup, so audio output needs a console check.

Undercover scripted tutorial check:
python3 m3g-probe/emulation/undercover_probe.py build/3ds/NanoJava.3dsx path/to/Undercover.jar path/to/new-run-dir

Set NJ_AZAHAR_CORE to an absolute .so path if the core is elsewhere.
The check provisions an isolated SD card with the supplied JAR, enables
GPU Mode through Config, starts the tutorial, and requires GPU passes,
omitted draws and queue profile output. Use --resolution WIDTHxHEIGHT
to exercise a specific canvas size.
It saves screenshots and logs for manual scene inspection. It does not
certify game correctness or run performance on physical hardware.
