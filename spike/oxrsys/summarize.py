# (c) Clayground Contributors - MIT License, see "LICENSE" file
# Throwaway (#698): what one run through OXRSys showed, from the app's log
# and the OXRSys status samples run.sh kept. Usage: summarize.py LOG JSONL
import json
import re
import statistics
import sys


def median_p95(values):
    values = sorted(values)
    if not values:
        return None
    p95 = values[min(len(values) - 1, int(round(0.95 * (len(values) - 1))))]
    return statistics.median(values), p95


def main(log_path, jsonl_path):
    with open(log_path, errors="replace") as f:
        log = f.read().splitlines()

    fps = [int(m.group(1)) for line in log
           if (m := re.search(r"xrspike: fps (\d+)", line))]
    buttons = sorted({m.group(1) for line in log
                      if (m := re.search(r"xrspike: buttons \[([^\]]*)\]", line)) and m.group(1)})
    problems = [line for line in log
                if re.search(r"failed|error|warning", line, re.I)
                and "xrspike: fps" not in line]

    print("app log:", log_path)
    if fps:
        steady = fps[2:] or fps   # the first seconds include start-up
        mp = median_p95(steady)
        print(f"  frame rate seen by the app: median {mp[0]}, lowest {min(steady)}, "
              f"highest {max(steady)} ({len(steady)} one-second samples)")
    else:
        print("  frame rate seen by the app: not printed (only xr_locomotion prints it)")
    if buttons:
        print("  buttons that reached the app:", ", ".join(buttons))
    if problems:
        counts = {}
        for line in problems:   # Qt repeats some every frame: count, keep the first order
            counts[line] = counts.get(line, 0) + 1
        print(f"  {len(problems)} lines with failed/error/warning, {len(counts)} different:")
        for line, n in list(counts.items())[:10]:
            print(f"    {n:>7} x {line[:180]}")

    states, devices, apps, transports, errors = set(), set(), set(), set(), set()
    refresh, lat, encoded = [], {}, []
    samples = 0
    try:
        with open(jsonl_path) as f:
            for line in f:
                try:
                    s = json.loads(line)
                except ValueError:
                    continue
                samples += 1
                for key, into in (("state", states), ("device_type", devices),
                                  ("application_name", apps), ("transport", transports),
                                  ("last_error", errors), ("last_disconnect_reason", errors)):
                    if s.get(key):
                        into.add(str(s[key]))
                st = s.get("streaming_stats") or {}
                if "refresh_rate_hz" in st:
                    refresh.append(st["refresh_rate_hz"])
                counters = st.get("counters") or {}
                if "encoded_frames_total" in counters and "sample_unix_ms" in st:
                    encoded.append((st["sample_unix_ms"], counters["encoded_frames_total"]))
                for key, value in (st.get("latency_ms") or {}).items():
                    if isinstance(value, (int, float)):
                        lat.setdefault(key, []).append(value)
    except FileNotFoundError:
        pass

    print("OXRSys samples:", jsonl_path, f"({samples})")
    if not samples:
        print("  none: OXRSys wrote no runtime_status.json while the app ran")
        return
    print("  states:", ", ".join(sorted(states)) or "-")
    print("  transports:", ", ".join(sorted(transports)) or "-")
    print("  devices:", ", ".join(sorted(devices)) or "-")
    for e in sorted(errors):
        print("  reported:", e)
    if apps:
        print("  apps:", ", ".join(sorted(apps)))
    if refresh:
        print("  headset refresh rate (Hz):", ", ".join(str(r) for r in sorted(set(refresh))))
    else:
        print("  no streaming_stats: the headset never streamed")
    # frames OXRSys encoded per second, from its running total; the stats are
    # refreshed at most once a second, so repeated samples are skipped
    rates, last = [], None
    for t, n in sorted(set(encoded)):
        if last and t > last[0] and n >= last[1]:
            rates.append((n - last[1]) * 1000.0 / (t - last[0]))
        last = (t, n)
    if rates:
        mp = median_p95(rates)
        print(f"  frames encoded per second: median {mp[0]:.1f}, lowest {min(rates):.1f} "
              f"({len(rates)} intervals)")
    for key in sorted(lat):
        mp = median_p95(lat[key])
        print(f"  latency {key}: median {mp[0]:.1f} ms, p95 {mp[1]:.1f} ms")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: summarize.py LOG JSONL")
    main(sys.argv[1], sys.argv[2])
