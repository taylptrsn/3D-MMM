"""Compose per-benchmark contact sheets from visualizer PNGs.

Usage: python make_contact_sheets.py <visuals_root> [summary_csv]

<visuals_root>/MIV/benchmark<N>/ must contain clock_tree_visualizer.py
output (<bench>_manhattan_zeroskew_points_and_lines_z_<z>.png) and,
optionally, clustering_visualizer.py output
(dbscan_results_z_<z>_output_plot.png). For each benchmark a sheet is
written to <visuals_root>/contact_sheets/benchmark<N>_contact_sheet.png:
one row per tier, clock tree (Manhattan) left, clustering right.
If a summary CSV (see capture_benchmark_summary.py) is given, its
wirelength/skew/power values are annotated in the sheet header.
"""
import csv
import pathlib
import re
import sys

from PIL import Image, ImageDraw, ImageFont

CELL_W, CELL_H = 640, 480
HEADER_H = 44
LABEL_H = 22


def load_font(size):
    try:
        import matplotlib
        font_path = (pathlib.Path(matplotlib.__file__).parent / "mpl-data" /
                     "fonts" / "ttf" / "DejaVuSans.ttf")
        return ImageFont.truetype(str(font_path), size)
    except Exception:
        return ImageFont.load_default()


def fit_cell(img):
    img = img.copy()
    img.thumbnail((CELL_W, CELL_H), Image.LANCZOS)
    cell = Image.new("RGB", (CELL_W, CELL_H), "white")
    cell.paste(img, ((CELL_W - img.width) // 2, (CELL_H - img.height) // 2))
    return cell


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    root = pathlib.Path(sys.argv[1])
    metrics = {}
    if len(sys.argv) > 2:
        with open(sys.argv[2], newline="") as f:
            for row in csv.DictReader(f):
                metrics[row["benchmark"]] = row
    font = load_font(20)
    small = load_font(16)
    miv_root = root / "MIV"
    if not miv_root.is_dir():
        print(f"error: {miv_root} not found - run the visualizers first "
              "(clock_tree_visualizer.py writes into MIV/<benchmark>/)",
              file=sys.stderr)
        sys.exit(2)
    out_dir = root / "contact_sheets"
    out_dir.mkdir(parents=True, exist_ok=True)

    def bench_key(p):
        # Directories without digits (e.g. user-added folders under MIV/)
        # sort last instead of crashing the whole run.
        m = re.search(r"\d+", p.name)
        return (0, int(m.group())) if m else (1, p.name)

    bench_dirs = sorted([d for d in miv_root.iterdir() if d.is_dir()],
                        key=bench_key)
    for bench_dir in bench_dirs:
        name = bench_dir.name
        clocks = []
        for p in bench_dir.glob(
                f"{name}_manhattan_zeroskew_points_and_lines_z_*.png"):
            if re.search(r"_z_(\d+)\.png$", p.name):
                clocks.append(p)
        clocks.sort(key=lambda p: int(
            re.search(r"_z_(\d+)\.png$", p.name).group(1)))
        if not clocks:
            print(f"skip {name}: no clock-tree PNGs")
            continue
        rows = []
        for clock_png in clocks:
            z = re.search(r"_z_(\d+)\.png$", clock_png.name).group(1)
            cluster_png = bench_dir / f"dbscan_results_z_{z}_output_plot.png"
            left = fit_cell(Image.open(clock_png).convert("RGB"))
            right = (fit_cell(Image.open(cluster_png).convert("RGB"))
                     if cluster_png.exists() else
                     Image.new("RGB", (CELL_W, CELL_H), (240, 240, 240)))
            rows.append((z, left, right))
        width = CELL_W * 2 + 24
        height = HEADER_H + sum(LABEL_H + CELL_H for _ in rows) + 12
        sheet = Image.new("RGB", (width, height), "white")
        draw = ImageDraw.Draw(sheet)
        m = metrics.get(name, {})
        header = name
        if m:
            header += (f"  |  sinks={m.get('sinks','?')}  "
                       f"ZST wirelength={m.get('cluster_zst_wirelength','?')}  "
                       f"global skew={m.get('global_skew_ps','?')} ps  "
                       f"power={m.get('dynamic_power_w','?')} W")
        draw.text((12, 12), header, fill="black", font=font)
        y = HEADER_H
        for z, left, right in rows:
            draw.text((12, y + 2), f"tier z={z}: clock tree (Manhattan)",
                      fill="black", font=small)
            draw.text((CELL_W + 24, y + 2), f"tier z={z}: DBSCAN clusters",
                      fill="black", font=small)
            y += LABEL_H
            sheet.paste(left, (0, y))
            sheet.paste(right, (CELL_W + 24, y))
            y += CELL_H
        out = out_dir / f"{name}_contact_sheet.png"
        sheet.save(out)
        print(f"{name}: {len(rows)} tier(s) -> {out}")


if __name__ == "__main__":
    main()
