"""Generate a compressed JSR-184 Appearance fixture with layer 7 and user ID 42."""
import struct
import sys
import zlib
from pathlib import Path

def word(n):
    return struct.pack("<I", n)

def section(data, compressed):
    payload = zlib.compress(data) if compressed else data
    section_data = bytes([compressed]) + word(13 + len(payload)) + word(len(data)) + payload
    return section_data + word(zlib.adler32(section_data))

identifier = bytes.fromhex("ab4a5352313834bb0d0a1a0a")
appearance = word(42) + word(0) + word(0) + bytes([7]) + word(0) * 5
model = section(bytes([3]) + word(len(appearance)) + appearance, 1)
header_payload_size = 12
file_size = len(identifier) + 13 + 5 + header_payload_size + len(model)
header = bytes([1, 0, 0]) + word(file_size) + word(file_size) + bytes([0])
fixture = identifier + section(bytes([0]) + word(len(header)) + header, 0) + model
assert len(fixture) == file_size
values = ", ".join(str(x if x < 128 else x - 256) for x in fixture)
Path(sys.argv[1]).write_text(
    "final class CompressedFixture {\n"
    "    static byte[] bytes() {\n"
    "        return new byte[] {" + values + "};\n"
    "    }\n"
    "}\n"
)
