# Blender (headless): writes vise_stance_scan.png, 8 x 256: 60 dark lines on transparency, drawn
# stretched over the app's upper screen as one piece (0.3.8).
# usage: blender -b --factory-startup --python scanlines.py -- <out.png>
import bpy, sys, numpy as np
out = sys.argv[sys.argv.index("--") + 1:][0]
W, H, N = 8, 240, 60
px = np.zeros((H, W, 4), np.float32)
for i in range(N):
    y = i * (H // N)
    px[y + 2, :, 3] = 0.5
    px[y + 3, :, 3] = 0.25
img = bpy.data.images.new("scan", W, H, alpha=True)
img.pixels.foreach_set(np.flipud(px).ravel())
img.filepath_raw = out; img.file_format = "PNG"; img.save()
