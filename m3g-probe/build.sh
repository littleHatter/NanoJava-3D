#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/m3g-lib build/m3g-smoke
make classlib host
cp build/classlib.jar build/m3g-classlib.jar
mapfile -t java_sources < <(find m3g-probe/src -name '*.java' | sort)
javac -source 7 -target 7 -bootclasspath build/classlib.jar -d build/m3g-lib "${java_sources[@]}"
jar uf build/m3g-classlib.jar -C build/m3g-lib javax -C build/m3g-lib java -C build/m3g-lib com
python3 m3g-probe/fixture.py build/m3g-smoke/CompressedFixture.java
javac -source 7 -target 7 -bootclasspath build/m3g-classlib.jar -d build/m3g-smoke \
    m3g-probe/{TransformProbe,RasterProbe,SmokeMidlet}.java build/m3g-smoke/CompressedFixture.java
build/host/nanojava --classlib build/m3g-classlib.jar --trace-exceptions -cp build/m3g-smoke -main SmokeMidlet
cat > build/m3g-smoke/manifest.mf <<'MANIFEST'
Manifest-Version: 1.0
MIDlet-Name: NanoJava M3G Smoke Test
MIDlet-Version: 1.0.0
MIDlet-Vendor: NanoJava Probe
MIDlet-1: NanoJava M3G Smoke Test,,SmokeMidlet
MicroEdition-Profile: MIDP-2.0
MicroEdition-Configuration: CLDC-1.1

MANIFEST
jar cfm build/M3GSmoke.jar build/m3g-smoke/manifest.mf -C build/m3g-smoke .
if [[ ${1:-} == --3ds ]]; then
    make -C platform/3ds CLASSLIB="$PWD/build/m3g-classlib.jar"
fi
