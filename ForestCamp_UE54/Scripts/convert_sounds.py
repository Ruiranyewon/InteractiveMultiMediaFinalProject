"""Convert ForestCamp source WAVs to 48 kHz / 16-bit PCM for Unreal import.

usage: python convert_sounds.py <source_dir> <out_dir>
- Ambience loops (A*) get a 2 s equal-power crossfade so the loop seam is smooth.
- The campfire loop (A5) is downmixed to mono for 3D spatialization.
- Prints RMS/peak per file (dBFS) to help balance default volumes.
"""
import array, audioop, glob, math, os, struct, sys

TARGET_RATE = 48000
LOOPS = {"A1", "A2", "A4", "A5", "A6", "A7"}
MONO = {"A5"}
CROSSFADE_SECONDS = 2.0


def read_wav(path):
    with open(path, "rb") as f:
        if f.read(4) != b"RIFF":
            raise ValueError("not RIFF")
        f.read(4)
        if f.read(4) != b"WAVE":
            raise ValueError("not WAVE")
        fmt = data = None
        while True:
            head = f.read(8)
            if len(head) < 8:
                break
            cid, size = head[:4], struct.unpack("<I", head[4:])[0]
            if cid == b"fmt ":
                raw = f.read(size)
                tag, ch, rate, _, _, bits = struct.unpack("<HHIIHH", raw[:16])
                if tag == 0xFFFE:
                    tag = struct.unpack("<H", raw[24:26])[0]
                fmt = (tag, ch, rate, bits)
            elif cid == b"data":
                data = f.read(size)
            else:
                f.seek(size, 1)
            if size % 2:
                f.seek(1, 1)
    if fmt is None or data is None:
        raise ValueError("missing fmt/data")
    return fmt, data


def to_pcm16(fmt, data):
    tag, ch, rate, bits = fmt
    width = bits // 8
    if tag == 3 and bits == 32:  # float32 -> int16
        floats = array.array("f", data)
        data = array.array("h", (max(-32768, min(32767, int(v * 32767))) for v in floats)).tobytes()
    elif tag == 1:
        data = data[: len(data) - len(data) % (width * ch)]
        if width != 2:
            data = audioop.lin2lin(data, width, 2)
    else:
        raise ValueError(f"unsupported format tag {tag}/{bits}bit")
    if rate != TARGET_RATE:
        data, _ = audioop.ratecv(data, 2, ch, rate, TARGET_RATE, None)
    return ch, data


def crossfade_loop(samples, ch, seconds):
    n = int(seconds * TARGET_RATE) * ch
    if len(samples) < 4 * n:
        return samples
    tail_start = len(samples) - n
    out = array.array("h", samples[n:tail_start])
    blend = array.array("h", bytes(2 * n))
    frames = n // ch
    for i in range(frames):
        t = i / frames
        wh, wt = math.sin(t * math.pi / 2), math.cos(t * math.pi / 2)
        for c in range(ch):
            k = i * ch + c
            v = samples[tail_start + k] * wt + samples[k] * wh
            blend[k] = max(-32768, min(32767, int(v)))
    return blend + out


def write_wav(path, ch, data):
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVE")
        f.write(b"fmt " + struct.pack("<IHHIIHH", 16, 1, ch, TARGET_RATE, TARGET_RATE * ch * 2, ch * 2, 16))
        f.write(b"data" + struct.pack("<I", len(data)) + data)


def db(v):
    return 20 * math.log10(max(v, 1) / 32768)


def main(src, out):
    os.makedirs(out, exist_ok=True)
    for path in sorted(glob.glob(os.path.join(src, "*.wav"))):
        name = os.path.basename(path)
        key = name.split("_")[0]
        fmt, data = read_wav(path)
        ch, pcm = to_pcm16(fmt, data)
        if key in MONO and ch == 2:
            pcm, ch = audioop.tomono(pcm, 2, 0.5, 0.5), 1
        if key in LOOPS:
            pcm = crossfade_loop(array.array("h", pcm), ch, CROSSFADE_SECONDS).tobytes()
        # Normalize toward a common loudness so the C++ mix volumes mean the same thing for every file.
        target, ceiling = (-32.0, -3.0) if key in LOOPS else (-26.0, -1.0)
        rms, peak = db(audioop.rms(pcm, 2)), db(audioop.max(pcm, 2))
        gain = min(target - rms, ceiling - peak)
        pcm = audioop.mul(pcm, 2, 10 ** (gain / 20))
        write_wav(os.path.join(out, name), ch, pcm)
        print(f"{name:32} ch={ch} dur={len(pcm)/(2*ch*TARGET_RATE):6.1f}s gain={gain:+5.1f}dB rms={db(audioop.rms(pcm,2)):6.1f}dB peak={db(audioop.max(pcm,2)):6.1f}dB")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
