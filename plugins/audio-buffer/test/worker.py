"""worker.py TSUKI_FOLDER: runs Tsuki's own audio worker with this plugin on the
default sound device. Every packet is marked lost, so Tsuki's decoder makes
silence and nothing is heard. Some packets are held back to force a gap."""
import os, struct, subprocess, sys, time
from pathlib import Path

tsuki = Path(sys.argv[1]).resolve()
p = subprocess.Popen([str(tsuki / "tsuki.exe"), "--local-audio-worker", "2"], cwd=tsuki,
                     stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
assert p.stdout.read(1) == b"\3", "the worker did not load a plugin that reports its clock and buffer"
p.stdin.write(struct.pack("<HIQI", 0xfffb, 48000, 3, 240) + bytes([2, 1, 1, 0, 1]))  # 5 ms stereo packets
reports, buffers, start, held = [], [], time.perf_counter(), 0
for i in range(1000):
    due = start + i * .005 + held
    while time.perf_counter() < due: time.sleep(.0005)
    if i == 500: time.sleep(.1); held = .1
    p.stdin.write(struct.pack("<H", 0)); p.stdin.flush()
    position, at, rate, gaps = struct.unpack("<QQII14x", p.stdout.read(38))
    reports.append((position, at, rate, gaps))
    buffers.append(struct.unpack("<7I", p.stdout.read(28))) # sequence, buffered, target, interval, request (all in us), underruns, refused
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
told = [b for b in buffers[100:480] if b[0]]
print(f"{len(told)} of 380 reports about the buffer, {min(b[1] for b in told) / 1000:.0f} to {max(b[1] for b in told) / 1000:.0f} ms full, target {told[-1][2] / 1000:.0f} ms, asked for {told[-1][4] / 1000:.0f} ms at a time, {buffers[-1][5]} breaks")
assert len(told) > 300 and all(0 < b[1] < 200000 and 5000 <= b[2] <= 100000 and b[4] for b in told)
