"""Compile Java item texture schedules for PHM2. No files are extracted.

bake_texture returns PNG bytes and a per-batch schedule. Only the two
interpolated water strips need preprocessing in the supplied pack.
"""
from dataclasses import dataclass
import json
import struct
from zipfile import ZipFile
import zlib

_MAX_STEPS = 256
_MAX_SIDE = 8192
_MAX_BYTES = 8 << 20
_MAGIC = b"\x89PNG\r\n\x1a\n"


def _integer(value, low, high):
    if type(value) is not int or not low <= value <= high:
        raise ValueError(f"Invalid animation value {value!r}")
    return value


@dataclass(frozen=True)
class Animation:
    columns: int = 1
    rows: int = 1
    frames: tuple[tuple[int, int], ...] = ()
    interpolate: bool = False

    def pack(self) -> bytes:
        if not self.frames:
            return bytes(2)
        header = struct.pack("<4H", len(self.frames), self.columns, self.rows, self.interpolate)
        return header + b"".join(struct.pack("<HH", index, ticks) for index, ticks in self.frames)


def _size(header):
    if len(header) < 29 or header[:16] != _MAGIC + b"\0\0\0\rIHDR":
        raise ValueError("Invalid PNG header")
    return tuple(_integer(x, 1, _MAX_SIDE) for x in struct.unpack_from(">II", header, 16))


def animation(z: ZipFile, name: str) -> Animation:
    """Read only the metadata and PNG header. Durations are 20 Hz ticks."""
    try:
        info = z.getinfo(name + ".mcmeta")
    except KeyError:
        return Animation()
    if info.file_size > 65536:
        raise ValueError("Oversized animation metadata")
    spec = json.loads(z.read(info)).get("animation")
    if spec is None:
        return Animation()
    if not isinstance(spec, dict):
        raise ValueError("Invalid animation section")
    with z.open(name) as stream:
        w, h = _size(stream.read(29))
    side = min(w, h)
    width = _integer(spec.get("width", w if "height" in spec else side), 1, w)
    height = _integer(spec.get("height", h if "width" in spec else side), 1, h)
    if w % width or h % height:
        raise ValueError(f"Frame does not divide {name}")
    columns, rows = w // width, h // height
    cells = _integer(columns * rows, 1, _MAX_STEPS)
    # Java's integer codec reads Number.intValue(). The lingering potion's
    # smoke strip declares 1.2, i.e. one game tick per frame.
    duration = spec.get("frametime", 1)
    if type(duration) is float and 1 <= duration < 65536:
        duration = int(duration)
    duration = _integer(duration, 1, 65535)
    interpolate = spec.get("interpolate", False)
    entries = spec.get("frames", [])
    if type(interpolate) is not bool or not isinstance(entries, list) or len(entries) > _MAX_STEPS:
        raise ValueError("Invalid animation sequence")
    frames = []
    for entry in entries or range(cells):
        index, ticks = entry, duration
        if isinstance(entry, dict):
            index = entry["index"]
            ticks = _integer(entry.get("time", duration), 1, 65535)
        _integer(index, 0, 65535)
        # Java discards references outside the grid. The supplied pufferfish
        # requests a blink but its PNG contains only the first frame.
        if index < cells:
            frames.append((index, ticks))
    if not frames:
        raise ValueError("Animation has no valid frames")
    if cells == 1:
        return Animation()
    return Animation(columns, rows, tuple(frames), interpolate)


def pack_frames(z: ZipFile, name: str) -> bytes:
    """Return the original strip's PHM2 schedule when keeping its PNG unchanged."""
    return animation(z, name).pack()


def _rgba_rows(raw, w, h, *, rgb=False):
    # A small bounded RGBA8 reader for interpolated strips. All other PNGs
    # pass through byte for byte. No dependency on an external image codec.
    channels = 3 if rgb else 4
    size = h * (channels*w + 1)
    if raw[24:29] != bytes((8,2 if rgb else 6,0,0,0)) or size > _MAX_BYTES:
        raise ValueError("Interpolation requires a bounded, noninterlaced RGBA8 sheet")
    src = bytearray()
    pos = 8
    while pos + 12 <= len(raw):
        n, kind = struct.unpack_from(">I4s", raw, pos)
        end = pos + 8 + n
        if end + 4 > len(raw) or zlib.crc32(raw[pos+4:end]) != struct.unpack_from(">I", raw, end)[0]:
            raise ValueError("Invalid PNG chunk")
        if kind == b"IDAT":
            src.extend(raw[pos+8:end])
        if kind == b"IEND":
            break
        pos = end + 4
    stream = zlib.decompressobj()
    decoded = stream.decompress(src, size + 1)
    if not stream.eof or len(decoded) != size:
        raise ValueError("Invalid PNG scanline length")
    stride = w*channels + 1
    prior = bytes(stride-1)
    for i in range(0, size, stride):
        mode = _integer(decoded[i], 0, 4)
        row = bytearray(decoded[i+1:i+stride])
        for j, value in enumerate(row):
            a, b, c = (row[j-channels] if j >= channels else 0), prior[j], (prior[j-channels] if j >= channels else 0)
            if mode == 4:
                p = a+b-c
                predictor = min((a,b,c), key=lambda x: abs(p-x))
            else:
                predictor = (0, a, b, (a+b)//2)[mode]
            row[j] = (value + predictor) & 255
        if rgb:
            rgba = bytearray(b"\xff" * (w*4))
            for channel in range(3):
                rgba[channel::4] = row[channel::3]
            yield bytes(rgba)
        else:
            yield bytes(row)
        prior = row


def _chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))


def bake_texture(z: ZipFile, name: str) -> tuple[bytes, bytes]:
    """Keep UV animation in a single texture. Expand Java's interpolated
    steps once at export so the renderer still needs only one texture sample.
    """
    plan = animation(z, name)
    if z.getinfo(name).file_size > _MAX_BYTES:
        raise ValueError("Oversized item texture")
    raw = z.read(name)
    if not plan.interpolate:
        return raw, plan.pack()
    width, height = _size(raw)
    if plan.columns != 1:
        raise ValueError("Baking interpolation requires a vertical strip")
    count = _integer(sum(t for _, t in plan.frames), 1, _MAX_STEPS)
    rows = height // plan.rows
    new_height = _integer(count * rows, 1, _MAX_SIDE)
    if new_height * (width*4 + 1) > _MAX_BYTES:
        raise ValueError("Interpolated texture exceeds export budget")
    source = list(_rgba_rows(raw, width, height))
    out = bytearray()
    for i, (frame, duration) in enumerate(plan.frames):
        following = plan.frames[(i+1) % len(plan.frames)][0]
        for t in range(duration):
            for y in range(rows):
                first = source[frame*rows+y]
                last = source[following*rows+y]
                out.append(0)
                # Java's sprite shader mixes channels at subFrame / frameTime.
                out.extend((a*(duration-t) + b*t + duration//2)//duration
                           for a, b in zip(first, last, strict=True))
    header = struct.pack(">II", width, new_height) + raw[24:29]
    png = _MAGIC + _chunk(b"IHDR", header) + _chunk(b"IDAT", zlib.compress(out)) + _chunk(b"IEND", b"")
    return png, Animation(1, count, tuple((i, 1) for i in range(count))).pack()
