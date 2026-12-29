#!/usr/bin/env python3
"""Recompute the figures quoted in the README from data.csv (time_s, current_mA).

Usage: python3 analyze.py [data.csv]
Standard library only.
"""
import csv
import sys

THRESHOLD_MA = 1.0   # above this the MCU is awake
MIN_SAMPLES = 50     # ignore shorter runs (edges crossing the threshold)


def load(path):
    with open(path, newline="") as f:
        rows = csv.reader(f)
        next(rows)
        data = [(float(t), float(i)) for t, i in rows]
    return [t for t, _ in data], [i for _, i in data]


def segments(t, i):
    """Runs of consecutive samples on one side of the threshold: (awake, start, end, mean)."""
    out, start = [], 0
    for k in range(1, len(t) + 1):
        if k == len(t) or (i[k] > THRESHOLD_MA) != (i[k - 1] > THRESHOLD_MA):
            if k - start >= MIN_SAMPLES:
                out.append((i[start] > THRESHOLD_MA, t[start], t[min(k, len(t) - 1)], sum(i[start:k]) / (k - start)))
            start = k
    return out


def main():
    t, i = load(sys.argv[1] if len(sys.argv) > 1 else "data.csv")
    print(f"samples {len(t)}, span {t[-1]:.3f} s, min {min(i):.4f} mA, max {max(i):.4f} mA, mean {sum(i) / len(i):.4f} mA")
    segs = segments(t, i)
    for awake, a, b, mean in segs:
        print(f"{'awake' if awake else 'sleep'}  {a:7.3f} -> {b:7.3f} s  ({b - a:.3f} s)  mean {mean:.4f} mA")

    awake = [s for s in segs if s[0]]
    if len(awake) < 2:
        return
    period = awake[1][1] - awake[0][1]
    t_on = sum(b - a for _, a, b, _ in awake) / len(awake)
    i_on = sum(m for *_, m in awake) / len(awake)
    asleep = sorted(x for x in i if x <= THRESHOLD_MA)
    i_off = asleep[len(asleep) // 2]
    q_on, q_off = t_on * i_on, (period - t_on) * i_off
    print(f"\none cycle: {period:.3f} s = {t_on:.3f} s awake at {i_on:.3f} mA + {period - t_on:.3f} s asleep at {i_off * 1000:.1f} uA")
    print(f"cycle mean {(q_on + q_off) / period:.3f} mA, awake share of charge {q_on / (q_on + q_off):.1%}")
    print("\nmean current if the display were updated less often (calculated, not measured):")
    for every in (30, 60, 300, 600):
        q = q_on + (every - t_on) * i_off
        print(f"  every {every:>3} s: {q / every:.3f} mA (sleep share {(every - t_on) * i_off / q:.0%})")


if __name__ == "__main__":
    main()
