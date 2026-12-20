"""Summarize CPU loop timing. Vblank deltas are not presentation timestamps."""
import csv
import math
import sys


def summarize(stream):
    submit, swap, blanks = [], [], []
    affinity = None
    for line, row in enumerate(csv.DictReader(stream), 2):
        try:
            a, b, v, mask = (int(row[k]) for k in
                             ("submit_us", "swap_us", "vblanks", "affinity"))
        except (ValueError, KeyError, TypeError) as exc:
            raise ValueError(f"Invalid record on line {line}") from exc
        if min(a, b, v) < 0 or a + b == 0 or affinity not in (None, mask):
            raise ValueError(f"Inconsistent record on line {line}")
        affinity = mask
        submit.append(a)
        swap.append(b)
        blanks.append(v)
    n = len(submit)
    if not n or n > 3600:
        raise ValueError(f"Expected 1 to 3600 samples after warmup, got {n}")
    total = [a + b for a, b in zip(submit, swap)]
    result = dict(frames=n, complete=n == 3600, core3=affinity == 0x80000,
                  loop_hz=round(1e6 * n / sum(total), 3),
                  intervals_without_vblank=blanks.count(0),
                  intervals_over_one_vblank=sum(v > 1 for v in blanks),
                  extra_vblanks=sum(max(0, v - 1) for v in blanks))
    for name, series in (("submit", submit), ("swap", swap), ("total", total)):
        series.sort()
        result[name + "_us_p50_p95_p99_max"] = [
            series[math.ceil(p * n / 100) - 1] for p in (50, 95, 99, 100)]
    return result


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("Usage: python3 report.py frames.csv")
    try:
        with open(sys.argv[1], newline="") as stream:
            for key, value in summarize(stream).items():
                print(key, value)
    except (OSError, ValueError, csv.Error) as error:
        sys.exit(str(error))
