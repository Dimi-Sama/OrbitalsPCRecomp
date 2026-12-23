"""Replay NXRT_VK_USE_TRACE to count candidate small bindings and exact-key conflicts.
No pool, generation, dirty or submission data is present, so this is not a hit-rate predictor.
"""
import argparse
import struct
from pathlib import Path


def summarize(path):
    entry = struct.Struct('<QQ')
    slots = [None] * 8192
    calls = small = cross = miss = small_miss = cross_miss = 0
    with path.open('rb') as f:
        while chunk := f.read(65536 * entry.size):
            for addr, length in entry.iter_unpack(chunk):
                calls += 1
                index = ((addr >> 4) * 0x9E3779B97F4A7C15 ^ length * 0x85EBCA6B) >> 32 & 8191
                key = (addr, length)
                conflict = slots[index] != key
                slots[index] = key
                miss += conflict
                if 0 < length <= 4096:
                    small += 1
                    small_miss += conflict
                    if (addr & 4095) + length > 4096:
                        cross += 1
                        cross_miss += conflict
    return {'calls': calls, 'cold_or_conflict': miss, 'small': small, 'small_misses': small_miss,
            'small_crossing_page': cross, 'crossing_misses': cross_miss}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('trace', type=Path)
    print(summarize(parser.parse_args().trace))
