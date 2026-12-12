"""Run the bounded sixteen-step high-time-only trigger smoke case."""

import runpy
import sys
from pathlib import Path

if __name__ == "__main__":
    script = Path(__file__).with_name("physical-line-waveform-capture.py")
    sys.argv = [str(script), "--sixteen-step-high-only", *sys.argv[1:]]
    runpy.run_path(str(script), run_name="__main__")
