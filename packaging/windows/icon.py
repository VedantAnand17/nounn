"""Rasterize the rounded rectangles in branding/app-icon.svg into a PNG-backed ICO."""

import struct
import xml.etree.ElementTree as ET
import zlib
from pathlib import Path


def chunk(kind, data):
    checksum = zlib.crc32(kind + data)
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", checksum)


def png(rects, size):
    # Four samples along each axis preserve the radius on the small taskbar sizes.
    def color(x, y):
        for left, top, right, bottom, radius, rgb in rects:
            dx = max(left + radius - x, x - right + radius, 0)
            dy = max(top + radius - y, y - bottom + radius, 0)
            if dx * dx + dy * dy <= radius * radius:
                return rgb
        return None

    data = bytearray()
    step = 64 / (size * 4)
    for row in range(size):
        data.append(0)
        for col in range(size):
            samples = [
                value
                for y in range(row * 4, row * 4 + 4)
                for x in range(col * 4, col * 4 + 4)
                if (value := color((x + 0.5) * step, (y + 0.5) * step))
            ]
            if samples:
                data.extend(round(sum(c) / len(samples)) for c in zip(*samples))
                data.append(round(len(samples) * 255 / 16))
            else:
                data.extend(bytes(4))
    header = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", header)
        + chunk(b"IDAT", zlib.compress(data, 9))
        + chunk(b"IEND", b"")
    )


def icon(svg):
    root = ET.parse(svg).getroot()
    if root.get("viewBox") != "0 0 64 64":
        raise ValueError("unsupported app icon viewBox")
    rects = []
    for node in root:
        if node.tag.endswith("}title"):
            continue
        if not node.tag.endswith("}rect"):
            raise ValueError(f"unsupported icon element {node.tag}")
        x, y, w, h, r = (
            float(node.attrib[k]) for k in ("x", "y", "width", "height", "rx")
        )
        rects.append((x, y, x + w, y + h, r, bytes.fromhex(node.attrib["fill"][1:])))
    rects.reverse()
    sizes = (16, 32, 48, 256)
    directory = bytearray(struct.pack("<HHH", 0, 1, len(sizes)))
    images = bytearray()
    for size in sizes:
        image = png(rects, size)
        offset = 6 + len(sizes) * 16 + len(images)
        directory.extend(
            struct.pack(
                "<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(image), offset
            )
        )
        images.extend(image)
    return bytes(directory + images)


if __name__ == "__main__":
    Path("nounn.ico").write_bytes(
        icon(Path(__file__).resolve().parents[2] / "branding/app-icon.svg")
    )
