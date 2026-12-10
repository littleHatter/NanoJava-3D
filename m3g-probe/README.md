# NanoJava 3DS M3G feasibility probe

Build from this source tree with JDK 8, a C compiler, Make and Python 3.

```sh
bash m3g-probe/build.sh
```

The script compiles the Java 7 M3G classes against NanoJava's own class library, builds the native desktop VM, runs the synthetic acceptance checks, and writes `build/M3GSmoke.jar`. For the 3DS build, install devkitARM and libctru, put the JDK 8 tools in PATH, set DEVKITPRO, and run `bash m3g-probe/build.sh --3ds`. The application is `build/3ds/NanoJava.3dsx`. Install it under `/3ds/NanoJavaM3G/` alongside the `Games/M3GSmoke.jar` path.

To run the smoke test through the desktop MIDlet launcher, run the following from this source tree.

```sh
build/host/nanojava --classlib build/m3g-classlib.jar --run-ms 1000 build/M3GSmoke.jar
```

The M3G donor is FreeJ2ME-Plus revision `ede47c924bcc9e2c31a307062db67adeef4bb2d5`, under GPL version 3 or later. Modified sources and the GPL text are included. Original notices remain in the source files. The donor remains available at https://github.com/TASEmulators/freej2me-plus/tree/ede47c924bcc9e2c31a307062db67adeef4bb2d5. NanoJava derives from upstream revision `12e4f9bcd8dd898ae84a9d9bc16680d40b0a2784` and the 3DS touch keypad baseline. See their respective license notices.

The probe retains NanoJava's existing MIDP renderer and converts between its packed surface and a reusable M3G color buffer. It uses the existing native inflater and adds scoped native hooks for object duplication and floating-point power. The 3DS configuration uses the baseline 16 MiB New 3DS or 8 MiB Original 3DS Java heaps. Mipmapping is disabled in this probe to lower heap pressure. Full M3G conformance and Original 3DS performance remain unverified.

The game GPU probe additionally links Citro3D and assembles its shader
with Picasso. The workspace revisions are Citro3D
`9f21cf7b380ce6f9e01a0420f19f0763e5443ca7` and Picasso
`d522455ea59cd5cb9219c699b93eb7750039233c`.
Run the existing `m3g-probe/build.sh --3ds` build command with both
tools installed. M3G-Config.txt covers the current on-console A/B run.
