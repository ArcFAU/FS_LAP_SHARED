"""Why is a driven lap faster than the LTS lap? Splits the gap into the driver's line and the grip used.

    python tools\\logs\\lap_gap.py <lap_NN.run.json or .run.json.gz>

A point mass drives the track's centreline and the driver's own line with several grip limits. The ADTM's limits come
from data\\logs\\sim_accel_stock.csv (write it with: python tools\\logs\\validate.py). FSG only: the LTS numbers are FSG's.
"""
import csv
import gzip
import json
import pathlib
import sys

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[2]
V = np.arange(0, 50, 0.1)   # m/s, the grid of the grip limits
LTS_AY, SKIDPAD_AY = 13.9, 16.6   # m/s2: the most the stored LTS lap corners with; the car on the skidpad (README, finding 3)
LOG_BRAKE = 12.0   # m/s2: the car's hard braking in the logs (README, finding 5)
TOP = 118.5 / 3.6   # the ADTM's top speed


def line_curvature(x, y, sigma=2.5):
    """Curvature of a closed line every 0.5 m, smoothed over sigma metres."""
    x, y = np.append(x, x[0]), np.append(y, y[0])
    s = np.append(0, np.cumsum(np.hypot(np.diff(x), np.diff(y))))
    q = np.linspace(0, s[-1], int(s[-1] * 2), endpoint=False)
    w = 2 * np.pi * np.fft.fftfreq(len(q), q[1])
    z = np.fft.fft(np.interp(q, s, x) + 1j * np.interp(q, s, y)) * np.exp(-0.5 * (w * sigma) ** 2)
    d1, d2 = np.fft.ifft(1j * w * z), np.fft.ifft(-w ** 2 * z)
    return np.abs((np.conj(d1) * d2).imag) / np.abs(d1) ** 3, q[1]


def adtm_limits():
    """Cornering, acceleration and braking limits against speed."""
    with open(ROOT / "data" / "logs" / "sim_accel_stock.csv") as f:
        rows = list(csv.DictReader(f))
    pick = lambda prefix: np.array([[float(r[k]) for k in ("v", "ax", "ay")] for r in rows if r["run"].startswith(prefix)])
    circles, straight = pick("adtm_circle"), np.array([[float(r[k]) for k in ("v", "ax")] for r in rows if r["run"] == "adtm"])
    at = np.arange(30, 101, 10) / 3.6
    lateral = [np.percentile(np.abs(circles[np.abs(circles[:, 0] - v) < 0.8, 2]), 99) for v in at]
    mean = lambda part: np.interp(V, at, [part[np.abs(part[:, 0] - v) < 1.5, 1].mean() for v in at])
    return np.polyval(np.polyfit(at ** 2, lateral, 1), V ** 2), mean(straight[straight[:, 1] > 0]), -mean(straight[straight[:, 1] < -3])


def lap_time(curvature, step, ay, accel, brake):
    """The flying lap of a point mass whose tyres share cornering with braking and accelerating (a friction ellipse)."""
    corner = np.array([V[np.nonzero(V ** 2 * k <= ay)[0][-1]] for k in curvature])
    v = np.minimum(corner, TOP)
    n = len(v)
    left = lambda i: np.sqrt(max(0.0, 1 - (v[i] ** 2 * curvature[i] / np.interp(v[i], V, ay)) ** 2))
    for _ in range(2):   # twice round: the lap starts at its own finishing speed
        for i in range(n):
            j = (i + 1) % n
            v[j] = min(v[j], np.sqrt(v[i] ** 2 + 2 * step * np.interp(v[i], V, accel) * left(i)))
        for i in range(n - 1, -1, -1):
            j = (i + 1) % n
            v[i] = min(v[i], np.sqrt(v[j] ** 2 + 2 * step * np.interp(v[j], V, brake) * left(j)))
    return (step / v).sum()


def main(path):
    path = pathlib.Path(path)
    run = json.loads((gzip.open if path.suffix == ".gz" else open)(path, "rb").read().decode("utf-8-sig"))
    if "FSG" not in run["track"]["name"]:
        sys.exit(f"{run['track']['name']}: only FSG laps can be compared")
    lap, channels = run["lap"], run["fslap"]["channels"]
    s = np.arange(0, run["track"]["length_m"], 0.5)
    lines = {"centreline": (np.abs(np.interp(s, lap["distance_m"], lap["curvature_1pm"])), 0.5),
             "driver's line": line_curvature(np.array(channels["x_m"]), np.array(channels["y_m"]))}
    ay, accel, brake = adtm_limits()
    flat = lambda a: np.full_like(V, a)
    cases = [(f"cornering {LTS_AY} (the LTS lap's)", flat(LTS_AY), brake), (f"cornering {SKIDPAD_AY} (car, skidpad)", flat(SKIDPAD_AY), brake),
             (f"  and braking {LOG_BRAKE:g} (car's logs)", flat(SKIDPAD_AY), flat(LOG_BRAKE)), ("the ADTM's own limits", ay, brake)]
    print(f"driven {run['summary']['lapTime_s']:.2f} s")
    print(f"{'limits, m/s2':36}" + "".join(f"{n:>15}" for n in lines))
    for name, a, b in cases:
        print(f"{name:36}" + "".join(f"{lap_time(*line, a, accel, b):13.1f} s" for line in lines.values()))


if __name__ == "__main__":
    # self-check: a 20 m circle at 10 m/s2 is driven at sqrt(200) m/s
    k, h = line_curvature(20 * np.cos(np.linspace(0, 2 * np.pi, 400, endpoint=False)), 20 * np.sin(np.linspace(0, 2 * np.pi, 400, endpoint=False)), 0.5)
    assert abs(lap_time(k, h, np.full_like(V, 10), np.full_like(V, 5), np.full_like(V, 5)) - 2 * np.pi * 20 / 200 ** 0.5) < 0.1
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
