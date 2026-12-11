"""Compile the Blue Reef art to the HoloCubic Realistic TF theme format."""

import argparse
from pathlib import Path
import struct

from PIL import Image, ImageDraw, ImageFilter

SIDE = 120
REEF_SIZE = (117, 118)
REEF_OFFSET = (4, 0)
ASSET_DIR = Path(__file__).resolve().parent


def compose_scene():
    with Image.open(ASSET_DIR / "water.png") as source:
        water = source.convert("RGB").resize((SIDE, SIDE), Image.Resampling.LANCZOS)
    with Image.open(ASSET_DIR / "reef.png") as source:
        reef = source.convert("RGBA").resize(REEF_SIZE, Image.Resampling.LANCZOS)

    layer = Image.new("RGBA", (SIDE, SIDE))
    layer.alpha_composite(reef, REEF_OFFSET)
    alpha = layer.getchannel("A").point([0] * 12 + list(range(12, 256)))
    layer.putalpha(alpha)

    # Sand under the reef is shaded without adding to the occlusion mask.
    shadow = Image.new("L", water.size)
    ImageDraw.Draw(shadow).ellipse((7, 105, 111, 115), fill=118)
    water.paste((4, 4, 22), mask=shadow.filter(ImageFilter.GaussianBlur(2)))
    water.paste(layer, mask=alpha)
    return water, alpha


def rgb565_le(image):
    frame = bytearray()
    pixel = struct.Struct("<H")
    data = image.tobytes()
    for offset in range(0, len(data), 3):
        red, green, blue = data[offset:offset + 3]
        red5 = (red * 31 + 127) // 255
        green6 = (green * 63 + 127) // 255
        blue5 = (blue * 31 + 127) // 255
        frame.extend(pixel.pack((red5 << 11) | (green6 << 5) | blue5))
    return frame


def rock_mask(alpha):
    mask = bytearray(SIDE * SIDE // 8)
    for index, coverage in enumerate(alpha.tobytes()):
        if coverage >= 128:
            mask[index // 8] |= 1 << (index % 8)
    return mask


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="TF theme folder")
    args = parser.parse_args()

    water, alpha = compose_scene()
    pixels = rgb565_le(water)
    mask = rock_mask(alpha)
    args.output.mkdir(parents=True, exist_ok=True)
    (args.output / "water.rgb565").write_bytes(pixels)
    (args.output / "rock.mask").write_bytes(mask)


if __name__ == "__main__":
    main()
