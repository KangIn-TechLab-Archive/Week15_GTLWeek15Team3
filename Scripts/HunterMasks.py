"""Bake local-only linear alpha masks for HunterAssets.exe --hunter-assets masks."""
import json
import sys
from pathlib import Path
from PIL import Image

root = Path(sys.argv[1])
out = Path("GTLWeek15Team3Game/Saved/HunterReview/Masks")
out.mkdir(parents=True, exist_ok=True)
paths = json.loads((root / "handoff5/particles.json").read_text(encoding="utf8"))["textures"]
for name in ("blade", "needle", "core", "star", "glow"):
    alpha = Image.open(root / paths[name]).getchannel("A")
    w, h = alpha.size
    px = alpha.load()
    for y in range(h):
        for x in range(w):
            u, v = x/(w-1), y/(h-1)
            edge = min(v, 1-v) if name=="blade" else min(u, 1-u, v, 1-v)
            t = min(1, edge*24)
            if name=="glow":
                t = min(t, max(0, (.82-((2*u-1)**2+(2*v-1)**2)**.5)*2.1))
            px[x,y] = round(px[x,y]*t*t*(3-2*t))
    im = Image.new("RGBA", alpha.size, "white")
    peak = alpha.getextrema()[1]
    # A warm rim keeps pale flashes legible over clipped white terrain.
    for y in range(h):
        for x in range(w):
            a = px[x,y] / peak
            rim = (57,115,197) if name=="blade" else (238,94,28)
            white = min(1, max(0, (a-.35)/.50))
            rgb = tuple(round(c+(255-c)*white) for c in rim)
            im.putpixel((x,y), (*rgb, round(255*min(1, a**.80 * 1.32))))
    dest = out / (("glowSoft" if name=="glow" else name)+"Ink.png")
    if not dest.exists():
        im.save(dest)
    print(name, alpha.getextrema())
