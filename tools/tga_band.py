#!/usr/bin/env python3
"""Crop full-screen overlay art to the part that shows, and record where it sat.

The game keeps every plugin sprite in RAM for the whole session as 32-bit RGBA,
padded up to the next power of two on each side. A full-screen overlay whose
art fills only a band (the helmet's brow or chin piece) therefore costs a full
2048x2048 canvas, 16 MB, for pixels that are nearly all transparent. Cropped
to the band, the same pixels pad to 2048x512 or 2048x1024.

The crop changes no pixel. What it loses is where the band sat in its frame,
so this writes that into the TGA's own image-ID field, which every TGA reader
skips:

    frame WxH+X+Y      the band is the file's own size, at X,Y in a WxH frame

The plugin reads it back (core/tga_frame.h) and draws the band at that place
of the quad the full frame would have covered. Art without the field is a
full frame, so a player's own uncropped art keeps drawing as before.

Run it on the full-frame art, never on its own output (that has no
transparent margin left to find, and its field would be replaced by a
smaller frame):

    python3 tools/tga_band.py mxbmrp3_data/textures/helmet_upper_1.tga ...

Considered and not used: ImageMagick's -trim keeps the offset as a page
geometry, but its TGA writer does not store it, and the plugin would need a
second file per texture to carry it instead.
"""
import argparse
import sys

from PIL import Image

MARGIN = 2


def band(path):
    im = Image.open(path)
    frame_w, frame_h = im.size
    if im.info.get("id_section", b"").startswith(b"frame "):
        sys.exit(f"{path}: already cropped ({im.info['id_section'].decode()})")
    box = im.convert("RGBA").getchannel("A").getbbox()
    if box is None:
        sys.exit(f"{path}: fully transparent")
    # A transparent margin, kept where the frame has room: a filtered sample at
    # the band's edge then blends into clear, as it did in the full frame,
    # whatever the renderer does past the edge (clamp, wrap or its padding).
    x0, y0, x1, y1 = box
    x0, y0 = max(0, x0 - MARGIN), max(0, y0 - MARGIN)
    x1, y1 = min(frame_w, x1 + MARGIN), min(frame_h, y1 + MARGIN)
    out = im.crop((x0, y0, x1, y1))
    tag = f"frame {frame_w}x{frame_h}+{x0}+{y0}".encode("ascii")
    out.save(path, compression="tga_rle", id_section=tag)
    print(f"{path}: {frame_w}x{frame_h} -> {x1 - x0}x{y1 - y0} at {x0},{y0}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("files", nargs="+", help="full-frame .tga files, cropped in place")
    for path in ap.parse_args().files:
        band(path)


if __name__ == "__main__":
    main()
