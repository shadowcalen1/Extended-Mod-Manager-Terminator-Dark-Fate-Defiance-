"""make_notice.py <game folder> <out folder>: the mod manager's notice kit (📄5.3a §5): the game's current main-menu
layout (scripts/ui/MainMenuCorner.txt, the winning copy across the paks) with one image widget, tdfmm_required_notice,
inserted after the Logo widget, and its picture. Every mod with code ships these two files unchanged; identical copies
replace each other harmlessly. Without the mod manager the banner tells the player the mod isn't running; with it, the
manager's merge drops the widget. Rebuild after any game patch that changes MainMenuCorner.txt."""
import os, sys, subprocess, struct, hashlib
from PIL import Image, ImageDraw, ImageFont
game, out = sys.argv[1], sys.argv[2]
PW = "oKoo$]bnGTKJLMNBA9A"
paks = sorted(f for f in os.listdir(game) if f.endswith(".pak") and (f == "basis.pak" or f.startswith("patch_")))
paks = ["basis.pak"] + [p for p in paks if p != "basis.pak"]
src = None
for p in paks:   # later paks win
    r = subprocess.run(["unzip", "-p", "-P", PW, os.path.join(game, p), "scripts/ui/MainMenuCorner.txt"], capture_output=True)
    if r.returncode == 0 and r.stdout: src = (p, r.stdout)
pak, text = src
nl = b"\r\n" if b"\r\n" in text else b"\n"
lines = text.split(nl)
i = next(k for k, l in enumerate(lines) if l.startswith(b"BackButton\t"))
W, H, X, Y = 820, 100, 91, 790
block = [f"tdfmm_required_notice\twidget\t {X}, {Y}, {X + W}, {Y + H}\t\t\t\t".encode()] + [b"\t\t\t\t\t" + p.encode() for p in (
    "tooltip_type\tsimple", "enabled\ttrue", "scaled\tnone", "image_type\tnormal", "indent_tb\tindent_top 0 indent_bottom 0",
    "indent_lr\tindent_left 0 indent_right 0", "is_interactable\tfalse", "image\ttdfmm\\required_notice.dds")]
lines[i:i] = block
ui = os.path.join(out, "basis", "scripts", "ui"); os.makedirs(ui, exist_ok=True)
open(os.path.join(ui, "MainMenuCorner.txt"), "wb").write(nl.join(lines))
# the banner picture (uncompressed 32-bit DDS, like the game's mod icons)
img = Image.new("RGBA", (W, H), (14, 18, 20, 225)); d = ImageDraw.Draw(img)
d.rectangle([0, 0, W - 1, H - 1], outline=(214, 150, 40, 255), width=3)
big = ImageFont.truetype("/usr/share/fonts/truetype/lato/Lato-Bold.ttf", 26)
small = ImageFont.truetype("/usr/share/fonts/truetype/lato/Lato-Medium.ttf", 19)
d.text((22, 14), "A mod you enabled needs the TDFD Extended Mod Manager", font=big, fill=(240, 180, 60, 255))
d.text((22, 52), "It isn't installed or isn't enabled, so that mod is not running.", font=small, fill=(225, 230, 230, 255))
d.text((22, 74), "See that mod's description in MODS for how to install it.", font=small, fill=(180, 190, 190, 255))
pic = os.path.join(out, "basis", "textures", "ui", "pictures", "tdfmm"); os.makedirs(pic, exist_ok=True)
hdr = struct.pack("<4s7I44x8I5I", b"DDS ", 124, 0x100F, H, W, W * 4, 0, 1, 32, 0x41, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000, 0x1000, 0, 0, 0, 0)
r, g, b, a = img.split(); open(os.path.join(pic, "required_notice.dds"), "wb").write(hdr + Image.merge("RGBA", (b, g, r, a)).tobytes())
img.save(os.path.join(out, "required_notice_preview.png"))
open(os.path.join(out, "NOTICE_KIT.txt"), "w").write(
    f"Mod manager notice kit, built from {pak} (MainMenuCorner.txt md5 {hashlib.md5(text).hexdigest()}).\n"
    "Copy the basis folder into your mod unchanged. The loader only runs code from mods that carry it.\n")
print("from", pak, "| widget inserted before line", i + 1, "| out", out)
