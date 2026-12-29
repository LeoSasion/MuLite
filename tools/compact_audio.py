"""Deterministic FLAC export for the shipped mono/stereo PCM effects (RFC 9639)."""
from hashlib import md5
from io import BytesIO
from struct import pack, unpack
import tomllib
import wave


BLOCK = 1024


def crc_table(width, polynomial):
    table = []
    top = 1 << width
    for i in range(256):
        value = i << (width - 8)
        for _ in range(8):
            value <<= 1
            if value & top:
                value ^= top | polynomial
        table.append(value)
    return table


CRC8 = crc_table(8, 0x07)
CRC16 = crc_table(16, 0x8005)


def subframe(samples, width):
    """Choose fixed prediction order 0..2 and encode one Rice partition."""
    mask = (1 << width) - 1
    if samples.count(samples[0]) == len(samples):
        return '00000000' + format(samples[0] & mask, f'0{width}b')
    candidates = [samples]
    for _ in range(2):
        prev = candidates[-1]
        candidates.append([b - a for a, b in zip(prev, prev[1:])])
    order = min(range(min(3, len(samples))), key=lambda i: sum(map(abs, candidates[i])))
    warmup = ''.join(format(s & mask, f'0{width}b') for s in samples[:order])
    residual = [(v << 1) ^ (v >> 31) for v in candidates[order]]
    k = max(0, min(14, (sum(residual) // len(residual)).bit_length() - 1))
    base = 1 << k
    codes = ''.join(format(base | (v & (base - 1)), 'b').rjust(k + 1 + (v >> k), '0')
                    for v in residual)
    return f'{16 + order * 2:08b}' + warmup + f'{k:010b}' + codes


def frame(index, left, right):
    # For correlated stereo store left and the signed difference instead.
    side = [a - b for a, b in zip(left, right)]
    paired = bool(right) and sum(map(abs, side)) < sum(map(abs, right))
    layout = 8 if paired else int(bool(right))
    block = subframe(left, 16)
    if right:
        block += subframe(side, 17) if paired else subframe(right, 16)
    block += '0' * (-len(block) % 8)
    # Fixed blocking strategy, explicit frame length, remaining fields from STREAMINFO.
    header = bytes([0xff, 0xf8, 0x70, layout << 4]) + chr(index).encode() + pack('>H', len(left) - 1)
    crc = 0
    for value in header:
        crc = CRC8[crc ^ value]
    data = header + bytes([crc]) + int(block, 2).to_bytes(len(block) // 8, 'big')
    crc = 0
    for value in data:
        crc = ((crc << 8) & 0xffff) ^ CRC16[(crc >> 8) ^ value]
    return data + pack('>H', crc)


def riff_metadata(raw):
    """Preserve RIFF headers and foreign chunks (including credits) as FLAC APPLICATION blocks."""
    chunks = [raw[:12]]
    pos = 12
    while pos < len(raw):
        header = raw[pos:pos + 8]
        length = int.from_bytes(header[4:], 'little')
        end = pos + 8 + length + (length & 1)
        if end > len(raw):
            raise ValueError("Truncated RIFF chunk")
        chunks.append(header if header[:4] == b'data' else raw[pos:end])
        pos = end
    result = bytearray()
    for i, chunk in enumerate(chunks):
        kind = 0x82 if i == len(chunks) - 1 else 0x02
        result += pack('>I', (kind << 24) | (4 + len(chunk))) + b'riff' + chunk
    return result


def encode(path):
    raw = path.read_bytes()
    with wave.open(BytesIO(raw), 'rb') as src:
        n, size, rate, count = src.getparams()[:4]
        pcm = src.readframes(count)
    if n not in (1, 2) or size != 2 or len(pcm) != count * n * size:
        raise ValueError(f'Unsupported or truncated PCM {path}')
    info = (rate << 44) | ((n - 1) << 41) | (15 << 36) | count
    stream = bytearray(b'fLaC\x00\x00\x00\x22')
    stream += pack('>HH6xQ', BLOCK, BLOCK, info) + md5(pcm, usedforsecurity=False).digest()
    stream += riff_metadata(raw)
    step = BLOCK * n * size
    for i in range(0, len(pcm), step):
        buf = pcm[i:i + step]
        values = unpack(f'<{len(buf)//size}h', buf)
        stream += frame(i // step, values[::n], values[1::2] if n == 2 else ())
    return stream


def compact_audio(sound_dir):
    """Convert only the effects named in the installed table. Keep inputs for verification."""
    sounds = tomllib.loads((sound_dir / 'sounds.toml').read_text('utf-8-sig'))['sound']
    # Keep unsigned 8-bit clips as WAV. The two miniaudio codecs normalize them differently.
    names = {row[0] for row in sounds.values()}
    for path in sound_dir.glob('*/*.wav'):
        target = path.with_suffix('.flac')
        if target.name in names:
            target.write_bytes(encode(path))
