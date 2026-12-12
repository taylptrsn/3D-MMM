"""Run mmm over every TestCases/benchmark*.txt and write a CSV summary.

Usage: python capture_benchmark_summary.py <path-to-mmm.exe> <output.csv>

Each benchmark runs in a fresh temp directory; the CSV records sinks,
ideal/cluster wirelength, global skew, MIVs per tier, TSV segments,
buffer count and total dynamic power parsed from the binary's stdout.
Used to diff behavior across algorithm changes (see TODO.md sections 3/7).
"""
import csv
import pathlib
import re
import subprocess
import sys
import tempfile


def parse(stdout, name):
    def find(pat, cast=str):
        m = re.search(pat, stdout)
        return cast(m.group(1)) if m else ""

    sinks = find(r"Global sinks checked: (\d+)", int)
    return {
        "benchmark": name,
        "sinks": sinks,
        "ideal_wirelength": find(r"Ideal Wirelength Sum = (-?\d+)", int),
        "cluster_zst_wirelength": find(r"Cluster ZST total = (-?\d+)", int),
        "global_skew_ps": find(r"Global skew \(max-min\) = ([\d.eE+-]+)"),
        "mivs_per_tier": find(r"MIVs per tier \(limit \d+\):([^\n]*)").strip(),
        "tsv_segments": find(r"Total TSV segments: (\d+)", int),
        "buffers": find(r"Total buffers: (\d+)", int),
        "dynamic_power_w": find(r"Total dynamic power = ([\d.eE+-]+)"),
    }


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(2)
    exe = pathlib.Path(sys.argv[1]).resolve()
    out_csv = pathlib.Path(sys.argv[2])
    repo = pathlib.Path(__file__).resolve().parent.parent
    cases = sorted(
        (repo / "TestCases").glob("benchmark*.txt"),
        key=lambda p: int(re.search(r"\d+", p.stem).group()),
    )
    rows = []
    for case in cases:
        with tempfile.TemporaryDirectory() as td:
            r = subprocess.run(
                [str(exe), str(case.resolve())],
                cwd=td, capture_output=True, text=True, timeout=300,
            )
        if r.returncode != 0:
            print(f"FAIL {case.name}: exit {r.returncode}")
            sys.exit(1)
        row = parse(r.stdout, case.stem)
        rows.append(row)
        print(f"{case.name}: sinks={row['sinks']} "
              f"zst={row['cluster_zst_wirelength']} "
              f"skew={row['global_skew_ps']} "
              f"power={row['dynamic_power_w']}")
    out_csv.parent.mkdir(parents=True, exist_ok=True)
    with out_csv.open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        writer.writeheader()
        writer.writerows(rows)
    print(f"Wrote {len(rows)} rows to {out_csv}")


if __name__ == "__main__":
    main()
