#!/usr/bin/env python3
"""Sega Rally 2 (PC) replay parser.

Reads a saved replay (REP_xxx.SR2 / <name>.SR2, written by Record.dll) or a demo
replay (BINDATA/*/*.REP, loaded by FUN_0041b720) and decodes the recorded input
channels frame by frame.

Format reverse-engineered from SEGA RALLY 2.exe (European):
  FUN_00444860  recorder setup: 5 channels
                  0 type 3  steering   (s8, -127..127)
                  1 type 3  brake      (u8, 0..127)
                  2 type 3  throttle   (u8, 0..127, held on >90% of frames)
                  3 type 1  buttons A  (bitmask, 1 bit per mapped button)
                  4 type 1  buttons B  (bitmask)
                Frames are fixed-step (~60 Hz): all channels decode to the same length.
  FUN_00444a50  playback: same channels re-bound to the same input fields
  FUN_00483570  container: u32 0, u32 n, n * (u32 type, u32 size), channel data
  FUN_00482e10 / FUN_00482eb0   type 1 codec: (value, count) runs, count 1..255
  FUN_00483100 / FUN_00483240   type 3 codec: delta runs
      0xc0, v        -> absolute value v (prev = 0, delta = v)
      b & 0x80, n    -> delta = sext6(b), repeated n frames
      b              -> delta = sext6(b), one frame
"""
import struct
import sys

CHANNELS = ['steer', 'brake', 'throttle', 'btnA', 'btnB']


def sext6(b):
    return (b | ~0x3f) if b & 0x40 else (b & 0x3f)


def decode_delta(data):
    out, prev, i = [], 0, 0
    while i < len(data):
        b = data[i]; i += 1
        if b == 0xc0:
            if i >= len(data):
                break
            prev, delta, n = 0, data[i], 1; i += 1
        elif b & 0x80:
            if i >= len(data):
                break
            delta, n = sext6(b), data[i]; i += 1
        else:
            delta, n = sext6(b), 1
        for _ in range(n):
            prev = (prev + delta) & 0xff
            out.append(prev)
    return out


def decode_rle(data):
    out = []
    for i in range(0, len(data) - 1, 2):
        out += [data[i]] * data[i + 1]
    return out


def find_container(d):
    """Locate the channel container: u32 0, u32 n, n*(type, size), data."""
    for off in range(0, len(d) - 8, 4):
        zero, n = struct.unpack_from('<2I', d, off)
        if zero != 0 or not 1 <= n <= 8:
            continue
        tab = struct.unpack_from('<%dI' % (2 * n), d, off + 8)
        types, sizes = tab[0::2], tab[1::2]
        end = off + 8 + 8 * n + sum(sizes)
        if all(t in (0, 1, 2, 3) for t in types) and end <= len(d) and len(d) - end < 64:
            return off, list(zip(types, sizes))
    raise ValueError('channel container not found')


def parse(path):
    d = open(path, 'rb').read()
    off, chans = find_container(d)
    pos = off + 8 + 8 * len(chans)
    streams = {}
    for i, (t, size) in enumerate(chans):
        raw = d[pos:pos + size]; pos += size
        name = CHANNELS[i] if i < len(CHANNELS) else 'ch%d' % i
        vals = decode_delta(raw) if t == 3 else decode_rle(raw)
        if name == 'steer':
            vals = [v - 256 if v > 127 else v for v in vals]
        streams[name] = vals
    # Replay block (FUN_0044f530): u32 size, 0x30 bytes race/car setup, 0x9c bytes, container
    blk = off - 0xd0
    info = {'file': path, 'size': len(d), 'container': off, 'channels': chans}
    if blk >= 0:
        info['block_size'] = struct.unpack_from('<I', d, blk)[0]
        info['setup'] = struct.unpack_from('<12I', d, blk + 4)
    if path.upper().endswith('.SR2') and blk == 0x100:
        info['header_frames?'] = struct.unpack_from('<I', d, 0)[0]
        info['payload_size'] = struct.unpack_from('<I', d, 0x48)[0]
        t = struct.unpack_from('<31I', d, 0x88)
        info['laps_ms'] = t[0:3]
        info['sectors_ms'] = [t[5 + 8 * k:13 + 8 * k] for k in range(3)]
        info['best_lap_ms'] = t[29]
    return info, streams


def main():
    for path in sys.argv[1:]:
        info, s = parse(path)
        for k, v in info.items():
            print('%-15s %s' % (k, v))
        lens = {k: len(v) for k, v in s.items()}
        print('%-15s %s' % ('frames', lens))
        n = min(lens.values())
        st = s['steer'][:n]
        print('%-15s min %d max %d' % ('steer', min(st), max(st)))
        for k in ('throttle', 'brake'):
            print('%-15s min %d max %d' % (k, min(s[k]), max(s[k])))
        for k in ('btnA', 'btnB'):
            print('%-15s values %s' % (k, sorted(set(s[k]))))
        print()


if __name__ == '__main__':
    main()
