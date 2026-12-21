"""Compare the two file drivers on the same list of inputs."""

from pathlib import Path
from statistics import median
from subprocess import run
import sys
from time import perf_counter


def timed(*args):
    start = perf_counter()
    run(args, check=True)
    return (perf_counter() - start) * 1000


directory = Path(sys.argv[1])
packed, restored = directory / "packed", directory / "restored"
results = {"ds": [], "lz4": []}
for i in range(10):
    for codec in (("ds", "lz4") if i % 2 else ("lz4", "ds")):
        exe = directory / codec
        enc = dec = size = 0
        for src in sys.argv[2:]:
            enc += timed(exe, "c", src, packed)
            dec += timed(exe, "d", packed, restored)
            if not i:
                run(["cmp", src, restored], check=True)
            size += packed.stat().st_size
        if i:
            results[codec].append((enc, dec, size))

for codec, rows in results.items():
    enc, dec, size = map(median, zip(*rows))
    print(f"{codec}: {size} bytes on disk, compress {enc:.1f} ms, decompress {dec:.1f} ms")
