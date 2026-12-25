"""Summarize the frames.csv files that demo.ps1 recorded.

"Shown" times are Tsuki's estimates from Windows' refresh statistics. They are
missing while G-Sync lets the screen follow the frames. "Handed over" is when the
frame went to Windows, which is as good as shown in that case."""
import csv, statistics as st, sys
from pathlib import Path

def summary(rows, seen):
    rows = [r for r in rows if r[seen]]
    pairs = [(b[seen] - a[seen], (b["rtp"] - a["rtp"]) * 100 / 9) for a, b in zip(rows, rows[1:]) if b["frame"] == a["frame"] + 1]
    if len(pairs) < 100: return "-".rjust(33)
    error = [s - want for s, want in pairs]
    delay = st.median((r[seen] - r["decoded_us"]) / 1000 for r in rows)
    return f"{len(rows):7}{100 * sum(abs(e) > 2000 for e in error) / len(error):8.1f}%{st.pstdev(error) / 1000:8.2f}{delay:9.2f}"

runs = Path(sys.argv[1] if len(sys.argv) > 1 else Path(__file__).parents[3] / "build/tsuki/runs")
head = f"{'frames':>7}{'uneven':>9}{'sd ms':>8}{'delay ms':>9}"
print(f"{'':22}{'shown':>33}   {'handed over':>33}\n{'run':22}{head}   {head}")
for log in sorted(runs.glob("*/session-*/frames.csv")):
    rows = [{k: int(v) if v.lstrip("-").isdigit() else v for k, v in r.items()} for r in csv.DictReader(log.open())][60:]
    rows = [r for r in rows if r["result"] == 0]
    print(f"{log.parts[-3]:22}{summary(rows, 'display_us')}   {summary(rows, 'submitted_us')}")
