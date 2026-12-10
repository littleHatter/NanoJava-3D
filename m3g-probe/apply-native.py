"""Install private native hooks in a disposable NanoJava source copy."""
import sys
from pathlib import Path

path = Path(sys.argv[1]) / "src/vm/natives_lang.c"
source = path.read_text()
marker = "static const NativeEntry lang_natives[] = {"
assert source.count(marker) == 1 and "static int M3G_copy" not in source
overlay = Path(__file__).with_name("native-overlay.c").read_text()
entries = """
    {"javax/microedition/m3g/ProbeSupport", "copy", "(Ljavax/microedition/m3g/Object3D;)Ljavax/microedition/m3g/Object3D;", M3G_copy},
    {"javax/microedition/m3g/ProbeSupport", "pow", "(DD)D", M3G_pow},
    {"javax/microedition/m3g/ProbeSupport", "inflate", "([B[B)I", M3G_inflate},"""
source = source.replace(marker, overlay + "\n" + marker + entries)
source = source.replace('#include "../pal/pal.h"', '#include "../pal/pal.h"\n#include "../util/inflate.h"')
path.write_text(source)
