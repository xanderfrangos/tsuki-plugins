"""worker.py TSUKI_FOLDER: runs Tsuki's own audio worker with this plugin on the
default sound device. Every packet is marked lost, so Tsuki's decoder makes
silence and nothing is heard. Some packets are held back to force a gap."""
import os, struct, subprocess, sys, time
from pathlib import Path

tsuki = Path(sys.argv[1]).resolve()
p = subprocess.Popen([str(tsuki / "tsuki.exe"), "--local-audio-worker", "2"], cwd=tsuki,
                     env={**os.environ, "STREAMING_CORE_SANDBOX": "off"},  # Tsuki doesn't run plugins like this one in its sandbox
                     stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
assert p.stdout.read(1) == b"\2", "the worker did not load a plugin that reports its clock"
p.stdin.write(struct.pack("<HIQI", 0xfffb, 48000, 3, 240) + bytes([2, 1, 1, 0, 1]))  # 5 ms stereo packets
reports, start, held = [], time.perf_counter(), 0
for i in range(1000):
    due = start + i * .005 + held
    while time.perf_counter() < due: time.sleep(.0005)
    if i == 500: time.sleep(.1); held = .1
    p.stdin.write(struct.pack("<H", 0)); p.stdin.flush()
    position, at, rate, gaps = struct.unpack("<QQII14x", p.stdout.read(38))
    reports.append((position, at, rate, gaps))
p.stdin.write(struct.pack("<H", 0xfffe))  # mute
time.sleep(.05)
p.stdin.write(struct.pack("<H", 0xfffc)); p.stdin.flush()
submitted, = struct.unpack("<Q", p.stdout.read(8))
code = p.wait(5)
print("\n".join(l for l in p.stderr.read().decode().splitlines() if "[audio" in l))
known = [r for r in reports if r[1]]
first, last = known[20], known[480]
speed = (last[0] - first[0]) / 48000 / ((last[1] - first[1]) / 1e6)
print(f"exit {code}, {submitted} of 1000 packets accepted, clock runs at {speed:.4f} of real time, {known[-1][3]} breaks")
assert code == 0 and submitted == 1000 and abs(speed - 1) < .01 and 1 <= known[-1][3] <= 3
