"""Run Linux offscreen workflow binaries alternately, without reading user photos."""
import argparse
import os
from pathlib import Path
import subprocess
import time


def run(binary, log):
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software")
    with log.open("x") as output, log.with_suffix(".rss").open("x") as trace:
        start = time.monotonic()
        with subprocess.Popen([binary.resolve(), "--profile"], env=env,
                              stdout=output, stderr=subprocess.STDOUT) as proc:
            while proc.poll() is None:
                try:
                    info = Path(f"/proc/{proc.pid}/status").read_text().splitlines()
                except (FileNotFoundError, ProcessLookupError):
                    break
                for line in info:
                    if line.startswith("VmRSS:"):
                        print(round((time.monotonic() - start) * 1000), line.split()[1], file=trace)
                time.sleep(0.05)
            if proc.wait():
                raise SystemExit(f"Workflow failed: {log}")
    print(log, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("binaries", type=Path, nargs="+")
    parser.add_argument("--rounds", type=int, default=3)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    for trial in range(1, args.rounds + 1):
        for index, exe in enumerate(args.binaries):
            run(exe, args.output / f"{index}-{trial}.log")
