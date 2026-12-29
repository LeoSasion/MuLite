"""Remove redundant Photoshop previews and known editor defaults from MU OZJ files."""
import hashlib
import re
import struct


_PHOTOSHOP = b"Photoshop 3.0\0"
_COMMENT = b"File written by Adobe Photoshop\xa8 5.0"
_UUID = re.compile(rb"[a-f0-9]{8}(?:-[a-f0-9]{4}){3}-[a-f0-9]{12}")

# The legacy XMP template contains only two document UUIDs and padding.
# Its digest covers every byte except the UUID values. Keep all other XMP,
# including the newer documents with rights and colour profile information.
_DOCUMENT_TEMPLATE = "025f3c4d9f0d31aa5864b64bd6277b75b3baa93e12a2582b67380f6ee672a345"


def _version(writer):
    reader = "Adobe Photoshop"
    return (struct.pack(">IBI", 1, 1, len(reader)) + reader.encode("utf-16-be")
            + struct.pack(">I", len(writer)) + writer.encode("utf-16-be") + struct.pack(">I", 1))


# Match both name (or its unnamed equivalent) and exact payload. In particular,
# preserve 8BIM colour settings, IPTC, copyright, URLs and custom resources.
_DEFAULTS = {
    1011: (b"Print Flags", {bytes(8), bytes(8) + b"\x01"}),
    1030: (b"JPEG Quality", {bytes.fromhex(value) for value in
                             ("00080000000101", "00080001000101", "00010000000101", "00080101000101")}),
    1032: (b"Guides", {struct.pack(">4I", 1, 576, 576, 0)}),
    1057: (b"Version compatibility info", {_version("Adobe Photoshop " + v) for v in ("6.0", "7.0", "CS6")}),
    10000: (b"Japanese Print Flags", {bytes.fromhex("00010000000000000002")}),
}


def _headers(jpeg):
    """Yield length-delimited segments up to the first scan. Never edit scan data."""
    if not jpeg.startswith(b"\xff\xd8") or not jpeg.endswith(b"\xff\xd9"):
        raise ValueError("Invalid OZJ JPEG signature")
    pos = 2
    while pos + 4 <= len(jpeg) - 2 and jpeg[pos] == 0xff:
        if jpeg[pos + 1] == 0xff:  # marker fill
            pos += 1
            continue
        tag = jpeg[pos + 1]
        end = pos + 2 + int.from_bytes(jpeg[pos + 2:pos + 4], "big")
        if tag == 0 or 0xd0 <= tag <= 0xd9 or not pos + 4 <= end <= len(jpeg) - 2:
            raise ValueError("Invalid OZJ JPEG segment length")
        yield pos, tag, end
        if tag == 0xda:
            return
        pos = end
    raise ValueError("Missing OZJ JPEG scan")


def _preview(data):
    """8BIM 1036. Only discard the small Photoshop-generated JPEG variant."""
    if len(data) < 28:
        return False
    fmt, width, height, stride, raw, size, depth, planes = struct.unpack_from(">6I2H", data)
    if not (0 < width <= 128 and 0 < height <= 128 and stride == ((3 * width + 3) & ~3)):
        return False
    jpeg = data[28:]
    if (fmt, raw, size, depth, planes) != (1, stride * height, len(jpeg), 24, 1):
        return False
    # A custom thumbnail may carry its own EXIF, copyright or other metadata.
    allowed = {
        0xe0: {b"JFIF\0\x01\x02\x01\0H\0H\0\0"},
        0xed: {b"Adobe_CM\0\x01", b"Adobe_CM\0\x02"},
        0xee: {b"Adobe\0d\x80\0\0\0\x01"},
        0xfe: {_COMMENT},
        0xdd: {struct.pack(">H", (width + 15) // 16)},
        0xda: {bytes.fromhex("03010002110311003f00")},
        0xc0: {b"\x08" + struct.pack(">HH", height, width) + b"\x03\x01\x22\0\x02\x11\x01\x03\x11\x01"},
    }
    # Identical quantization and Huffman tables in every stock thumbnail.
    tables = {
        0xdb: "a30936e2a247915e306e15ff12386426ef38221175e01091ae96cf78c5e2db00",
        0xc4: "b7a2e047394b75bb22c9472b472d52c24aadddee70c2d2855a6d3e214ac00c11",
    }
    try:
        headers = list(_headers(jpeg))
    except ValueError:
        return False  # A malformed preview must not prevent use of the main JPEG.
    for pos, tag, end in headers:
        value = jpeg[pos + 4:end]
        if tag in tables:
            if hashlib.sha256(value).hexdigest() != tables[tag]:
                return False
        elif value not in allowed.get(tag, ()):
            return False
    tags = bytes(tag for _, tag, _ in headers)
    if not re.fullmatch(rb"(?:\xe0(?:\xed|\xfe)?|\xed)\xee\xdb\xc0\xdd\xc4\xda", tags):
        return False
    scan = jpeg[headers[-1][2]:-2]
    return bool(scan) and not re.search(rb"\xff[^\x00\xd0-\xd7]", scan)


def _resources(block):
    """Retain unrecognised Photoshop blocks and padding verbatim."""
    pos = len(_PHOTOSHOP)
    kept = bytearray(_PHOTOSHOP)
    while pos < len(block):
        start = pos
        if block[pos:pos + 4] != b"8BIM" or pos + 7 > len(block):
            return block
        key, length = struct.unpack_from(">HB", block, pos + 4)
        name = block[pos + 7:pos + 7 + length]
        pos += 6 + ((length + 2) & ~1)  # padded Pascal string
        if pos + 4 > len(block):
            return block
        size = int.from_bytes(block[pos:pos + 4], "big")
        pos += 4
        end = pos + size
        if end + (size & 1) > len(block):
            return block
        value = block[pos:end]
        pos = end + (size & 1)
        if key in _DEFAULTS:
            label, values = _DEFAULTS[key]
            if name in (b"", label) and value in values:
                continue
        if key == 1036 and name in (b"", b"New Windows Thumbnail") and _preview(value):
            continue
        kept.extend(block[start:pos])
    return bytes(kept)


def compact_ozj(data: bytes) -> bytes:
    """Keep the original 24-byte OZJ prefix and all image coding bytes unchanged."""
    jpeg = data[24:]
    out = bytearray(data[:24])
    last = 0
    for pos, tag, end in _headers(jpeg):
        payload = jpeg[pos + 4:end]
        if tag == 0xed and payload.startswith(_PHOTOSHOP):
            reduced = _resources(payload)
            if reduced == payload:
                continue
            out.extend(jpeg[last:pos])
            if len(reduced) > len(_PHOTOSHOP):
                out.extend(b"\xff\xed" + struct.pack(">H", len(reduced) + 2) + reduced)
        elif ((tag == 0xfe and payload == _COMMENT) or
              (tag == 0xe1 and len(payload) == 4678 and
               hashlib.sha256(_UUID.sub(b"ID", payload)).hexdigest() == _DOCUMENT_TEMPLATE)):
            out.extend(jpeg[last:pos])
        else:
            continue
        last = end
    if not last:
        return data
    out.extend(jpeg[last:])
    return bytes(out)
