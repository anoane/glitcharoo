"""Run the in-tree collector test program on an isolated, peripheral-free Cortex-M4."""

import hashlib
import importlib
import json
import sys
from pathlib import Path

# Synthetic emulator regions, unrelated to a physical board's memory layout.
CODE = 0x10000
DATA = 0x30000
STACK = 0x50000
PAGE = 4096
STOP = CODE + PAGE - 2
LIMIT = 200000


def main() -> None:
    """Only invoked by the verifier inside its clean test directory."""
    engine = importlib.import_module("unicorn")
    arm = importlib.import_module("unicorn.arm_const")
    image = Path("collector-test.img").read_bytes()
    layout = json.loads(Path("collector-layout.json").read_bytes())
    entry, result, size = layout["main"], layout["results"], layout["size"]
    if not CODE <= entry < CODE + len(image) <= STOP:
        raise ValueError("invalid test program range")
    if not DATA <= result < result + size <= DATA + PAGE:
        raise ValueError("invalid simulation output range")

    cpu = engine.Uc(engine.UC_ARCH_ARM, engine.UC_MODE_THUMB | engine.UC_MODE_MCLASS)
    cpu.ctl_set_cpu_model(arm.UC_CPU_ARM_CORTEX_M4)
    cpu.mem_map(CODE, PAGE, engine.UC_PROT_READ | engine.UC_PROT_EXEC)
    cpu.mem_write(CODE, image)
    for region in (DATA, STACK):
        cpu.mem_map(region, PAGE, engine.UC_PROT_READ | engine.UC_PROT_WRITE)
    cpu.mem_write(STACK, b"\xa5" * PAGE)
    cpu.reg_write(arm.UC_ARM_REG_SP, STACK + PAGE)
    cpu.reg_write(arm.UC_ARM_REG_LR, STOP | 1)
    cpu.emu_start(entry | 1, STOP, count=LIMIT)
    if cpu.reg_read(arm.UC_ARM_REG_PC) != STOP or cpu.reg_read(arm.UC_ARM_REG_SP) != STACK + PAGE:
        raise RuntimeError("test program failed to return within its execution budget")
    failure = cpu.reg_read(arm.UC_ARM_REG_R0)
    if failure:
        raise RuntimeError(f"collector check failed at C source line {failure}")
    observed = bytes(cpu.mem_read(result, size))
    Path("collector-results.dat").write_bytes(observed)
    evidence = {
        "engine_version": engine.__version__,
        "engine_python": sys.version.split()[0],
        "cpu": "Cortex-M4",
        "mapped_peripherals": 0,
        "instruction_limit": LIMIT,
        "test_program_sha256": hashlib.sha256(image).hexdigest(),
        "result_sha256": hashlib.sha256(observed).hexdigest(),
        "result_bytes": len(observed),
    }
    print(json.dumps(evidence, sort_keys=True))


if __name__ == "__main__":
    main()
