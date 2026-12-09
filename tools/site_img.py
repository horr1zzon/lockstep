# Встраивает снимки для сайта в worker_test.js: python3 tools/site_img.py <папка с .webp и ov_meta.json>
import sys, os, glob, json, base64
d = sys.argv[1]
p = os.path.join(os.path.dirname(__file__), "..", "worker_test.js")
s = open(p, encoding="utf-8").read()
a = s.index("// ==== SITE_IMG:"); b = s.index("// ==== SITE_IMG end\n") + len("// ==== SITE_IMG end\n")
imgs = {os.path.basename(f)[:-5]: base64.b64encode(open(f, "rb").read()).decode() for f in sorted(glob.glob(os.path.join(d, "*.webp")))}
meta = open(os.path.join(d, "ov_meta.json")).read().strip()
block = ("// ==== SITE_IMG: снимки настоящих окон программы (сборка -DSITE_SHOTS, см. src/site_shots.inc), webp в base64\n"
         "const SITE_OVMETA = " + json.dumps(meta) + ";\nconst SITE_IMG = " + json.dumps(imgs) + ";\n// ==== SITE_IMG end\n")
open(p, "w", encoding="utf-8").write(s[:a] + block + s[b:])
print(len(imgs), "картинок")
