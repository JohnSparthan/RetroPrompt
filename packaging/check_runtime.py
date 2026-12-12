"""Offline Windows package checks that precede the end-to-end relay self-test."""
from io import BytesIO
from pathlib import Path
import tempfile
import tkinter
import os

from PIL import Image, features
from images import prepare_image

base = Path(__file__).resolve().parents[1]
os.environ["TCL_LIBRARY"] = str(base/"runtime/lib/tcl8.6")
os.environ["TK_LIBRARY"] = str(base/"runtime/lib/tk8.6")
root = tkinter.Tk()
root.withdraw()
root.update_idletasks()
print("Tk", root.tk.call("package","provide","Tk"))
root.destroy()
if features.check("raqm") or features.check("freetype2"):
    raise RuntimeError("Unexpected Pillow font module")
with tempfile.TemporaryDirectory() as temp:
    for fmt in ("BMP","JPEG","PNG"):
        stream = BytesIO()
        Image.new("RGB",(7,5),"red").save(stream,fmt)
        out = prepare_image(stream.getvalue(),Path(temp))
        with Image.open(out) as converted:
            assert converted.format=="PNG" and converted.size==(7,5)
    stream = BytesIO()
    Image.new("RGBA",(1,1),(255,0,0,0)).save(stream,"PNG")
    with Image.open(prepare_image(stream.getvalue(),Path(temp))) as white:
        assert white.getpixel((0,0)) == (255,255,255)
print("OK: Tk, BMP/JPEG/PNG, transparency.")
