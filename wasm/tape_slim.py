#!/usr/bin/env python3
"""Cut a real race tape down to what the browser build's page can carry.

    python3 wasm/tape_slim.py <in.tape> <out.tape> [--from S] [--to S] [--rate HZ]

A tape recorded in game (EventRecorder, `[Recorder] enabled=1`) holds every
Draw and a track-position sample per frame: at the game's few hundred frames a
second, a 20-minute session is ~120 MB, too much for a page. Replayed in a
browser at 60 frames a second, only the newest sample before each frame is
ever seen, so this keeps:

  - every event that builds state (session, entries, laps, splits, penalties,
    the centerline), including those before --from, which move to time 0 so a
    cut starting mid-session still knows the riders and the track;
  - the sampled streams (positions, vehicle data, the player's telemetry, the
    classification) thinned to --rate per second (default 60), plus the
    newest of each just before --from;
  - no Draw events (the page draws once per browser frame).

Times are shifted so --from is 0. The file stays a tape the harness and the
plugin's replay read as any other. Real tapes carry other riders' online
names: a slimmed one is for private pages only, never the repo or a public page.
"""

import argparse
import pathlib
import struct
import sys

FILE_HEADER = struct.Struct("<8sIIQQI32s4x")  # tape::FileHeader (72 bytes, as MSVC lays it out)
EVENT_HEADER = struct.Struct("<IIQ")  # tape::EventHeader

DRAW = 13
SAMPLED = {11, 24, 25, 27}  # RunTelemetry, RaceClassification, RaceTrackPosition, RaceVehicleData


def read_events(data: bytes):
    off = FILE_HEADER.size
    while off + EVENT_HEADER.size <= len(data):
        kind, size, us = EVENT_HEADER.unpack_from(data, off)
        off += EVENT_HEADER.size
        if off + size > len(data):
            break
        yield kind, us, data[off : off + size]
        off += size


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("src", type=pathlib.Path)
    ap.add_argument("dst", type=pathlib.Path)
    ap.add_argument("--from", dest="start", type=float, default=0.0, help="seconds into the tape")
    ap.add_argument("--to", dest="end", type=float, default=float("inf"), help="seconds into the tape")
    ap.add_argument("--rate", type=float, default=60.0, help="samples per second kept per stream")
    args = ap.parse_args()

    data = args.src.read_bytes()
    magic, version, _, start_us, _, flags, reserved = FILE_HEADER.unpack_from(data, 0)
    if not magic.startswith(b"MXBHREC"):
        print(f"{args.src}: not a tape", file=sys.stderr)
        return 1
    from_us, to_us = int(args.start * 1e6), args.end * 1e6
    step_us = 1e6 / args.rate

    out, before, last_kept = [], {}, {}
    for kind, us, payload in read_events(data):
        if us > to_us:
            break
        if kind == DRAW:
            continue
        if us < from_us:
            if kind in SAMPLED:
                before[kind] = payload  # only the newest one before the cut matters
            else:
                out.append((kind, 0, payload))
            continue
        if before:  # the cut: the newest sample of each stream, then the window
            out.extend((k, 0, p) for k, p in before.items())
            before = {}
        if kind in SAMPLED:
            if us - last_kept.get(kind, -step_us) < step_us:
                continue
            last_kept[kind] = us
        out.append((kind, us - from_us, payload))

    end_us = out[-1][1] if out else 0
    chunks = [FILE_HEADER.pack(magic, version, len(out), start_us + from_us, start_us + from_us + end_us, flags, reserved)]
    chunks += [EVENT_HEADER.pack(k, len(p), us) + p for k, us, p in out]
    blob = b"".join(chunks)
    args.dst.write_bytes(blob)
    print(f"{args.dst}: {len(out)} events, {end_us / 1e6:.0f} s, {len(blob) >> 20} MB (from {len(data) >> 20} MB)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
