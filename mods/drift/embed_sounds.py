"""Embed the original mono effects at the race mixer's native sample rate."""
from pathlib import Path
import struct
import wave

with Path("build/sounds.h").open("w", encoding="ascii") as header:
    for name in ("carve", "boost"):
        with wave.open(f"sounds/{name}.wav", "rb") as source:
            if (source.getnchannels(), source.getsampwidth(), source.getframerate()) != (1, 2, 22050):
                raise ValueError(f"{name} must be mono 16-bit PCM at 22050 Hz")
            samples = source.readframes(source.getnframes())
        header.write(f"static const s16 {name}Samples[] = {{\n")
        for offset in range(0, len(samples), 32):
            row = struct.iter_unpack("<h", samples[offset:offset + 32])
            header.write("    " + ", ".join(str(value) for value, in row) + ",\n")
        header.write("};\n")
