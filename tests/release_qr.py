"""Decode the actual rendered QR at each supported resolution using libzbar."""
from ctypes import CDLL, c_char_p, c_int, c_uint, c_ulong, c_void_p
from ctypes.util import find_library
from io import BytesIO
import os
from pathlib import Path
import subprocess

from PIL import Image

lib = CDLL(find_library("zbar") or "libzbar.so.0")


def bind(name, result, *args):
    function = getattr(lib, "zbar_" + name)
    function.argtypes, function.restype = args, result
    return function


ptr = c_void_p
scan_new = bind("image_scanner_create", ptr)
scan_free = bind("image_scanner_destroy", None, ptr)
image_new = bind("image_create", ptr)
image_free = bind("image_destroy", None, ptr)
set_format = bind("image_set_format", None, ptr, c_ulong)
set_size = bind("image_set_size", None, ptr, c_uint, c_uint)
set_data = bind("image_set_data", None, ptr, c_char_p, c_ulong, ptr)
scan = bind("scan_image", c_int, ptr, ptr)
first = bind("image_first_symbol", ptr, ptr)
decode = bind("symbol_get_data", c_char_p, ptr)


def verify(screen, size):
    ppm = subprocess.check_output(["build/screen", screen], env=dict(os.environ, NB_SCREEN=size))
    frame = Image.open(BytesIO(ppm)).convert("L")
    raw = frame.tobytes()
    scanner, image = scan_new(), image_new()
    try:
        assert scanner and image
        set_format(image, int.from_bytes(b"Y800", "little"))
        set_size(image, *frame.size)
        set_data(image, raw, len(raw), None)
        assert scan(scanner, image) == 1, (screen, size)
        assert decode(first(image)) == expected.encode(), (screen, size)
    finally:
        if image:
            image_free(image)
        if scanner:
            scan_free(scanner)


expected = "https://github.com/prastegar/netblocker/releases/tag/v" + Path("VERSION").read_text().strip()
for resolution in ("1280x720", "1920x1080", "3840x2160"):
    for scene in ("waiting", "mismatch"):
        verify(scene, resolution)
    print("PASS versioned QR", resolution)
