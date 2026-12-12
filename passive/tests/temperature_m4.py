"""Exercise the fixed internal temperature image with simulated ADC responses."""

import importlib
import json
import struct
import zlib
from pathlib import Path
from typing import Any

FLASH = 0x08000000
RAM = 0x20000000
CLOCK = 0x4002104C
COMMON = 0x50000308
CONTROL = 0x50000008
STATUS = 0x50000000
SAMPLE_TIME = 0x50000018
SEQUENCE = 0x50000030
RESULT = 0x50000040
TICK = 0xE000E010
ALLOWED = {
    CLOCK: {0x2000},
    COMMON: {0x820000},
    CONTROL: {0, 0x10000000, 0x90000000, 0x10000001, 0x10000005},
    STATUS: {1},
    SAMPLE_TIME: {0x1C0000},
    SEQUENCE: {0x400},
    TICK: {0, 5},
    TICK + 4: {15999},
    TICK + 8: {0},
}


def check(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


def word(value: int) -> bytes:
    return struct.pack("<I", value)


def scenario(image: bytes, situation: str) -> dict[str, int]:
    """Substitute only the internal ADC and core tick. Any other access fails."""
    engine = importlib.import_module("unicorn")
    arm = importlib.import_module("unicorn.arm_const")
    cpu = engine.Uc(engine.UC_ARCH_ARM, engine.UC_MODE_THUMB | engine.UC_MODE_MCLASS)
    cpu.ctl_set_cpu_model(arm.UC_CPU_ARM_CORTEX_M4)
    cpu.mem_map(FLASH, 4096, engine.UC_PROT_READ | engine.UC_PROT_EXEC)
    cpu.mem_write(FLASH, image)
    rw = engine.UC_PROT_READ | engine.UC_PROT_WRITE
    cpu.mem_map(RAM, 16384, rw)
    cpu.mem_write(RAM, b"\xa5" * 16384)
    retained = 0xFFFFFFFF if situation == "id-rollover" else 42
    cpu.mem_write(RAM + 4, word(retained) + word(0xFFFFFFFF - retained))
    for page in [0x40021000, 0x50000000, 0xE000E000]:
        cpu.mem_map(page, 4096, rw)
    sp, entry, handler = struct.unpack_from("<III", image)
    check(sp == RAM + 16384 and entry & 1 == 1 and handler & 1 == 1, "vectors")
    cpu.reg_write(arm.UC_ARM_REG_SP, sp)
    published: list[int] = []
    writes: set[int] = set()
    readings: list[int] = []

    def store(machine: Any, access: int, address: int, size: int, value: int, _: Any) -> None:
        if RAM <= address < RAM + 16384:
            if address == RAM:
                published.append(value)
            return
        check(published == [0], "missing invalidation")
        check(size == 4 and value in ALLOWED.get(address, set()), f"unapproved store {address:#x}")
        writes.add(address)

    def load(machine: Any, access: int, address: int, size: int, value: int, _: Any) -> None:
        if (FLASH <= address < FLASH + len(image)) or (RAM <= address < RAM + 16384):
            return
        check(size == 4, "read width")
        if address == CLOCK:
            if situation == "clock":
                machine.mem_write(address, word(0))
        elif address == TICK:
            machine.mem_write(address, word(0 if situation == "tick" else 0x10005))
        elif address == CONTROL:
            if situation != "calibration":
                machine.mem_write(address, word(0x10000000))
        elif address == STATUS:
            if situation == "ready":
                status = 0
            elif situation == "interrupted" and len(readings) == 3:
                status = 1
            else:
                status = 5
            machine.mem_write(address, word(status))
        elif address == RESULT:
            check({CLOCK, COMMON, SAMPLE_TIME, SEQUENCE}.issubset(writes), "incomplete setup")
            code = 4096 if situation == "out-of-range" else 1111 + len(readings)
            readings.append(code)
            machine.mem_write(address, word(code))
        else:
            raise RuntimeError(f"unapproved read {address:#x}")

    cpu.hook_add(engine.UC_HOOK_MEM_WRITE, store)
    cpu.hook_add(engine.UC_HOOK_MEM_READ, load)
    cpu.emu_start(entry, 0, count=2000000)
    check(len(published) == 2 and published[0] == 0, "record was not sealed")
    check(bytes(cpu.mem_read(RAM, 4)) == word(published[-1]), "uncommitted length")
    raw = bytes(cpu.mem_read(RAM + 12, published[-1]))
    magic, identifier, count, state = struct.unpack_from("<4sIHH", raw)
    check(magic == b"PAD1" and identifier == (1 if situation == "id-rollover" else 43), "record ID")
    complete = situation in ("normal", "id-rollover")
    expected = 16 if complete else (3 if situation == "interrupted" else 0)
    check(count == expected and state == (1 if complete else 3), "record state")
    check(len(raw) == 16 + 8 * count and raw[-4:] == word(zlib.crc32(raw[:-4])), "record CRC")
    for i in range(count):
        check(
            struct.unpack_from("<HHI", raw, 12 + i * 8) == (i, 1111 + i, i * 10), "record content"
        )
    check(
        bytes(cpu.mem_read(RAM + 12 + len(raw), 528 - len(raw))) == bytes(528 - len(raw)),
        "old data",
    )
    if situation == "normal":
        # Re-enter the actual reset vector with retained SRAM and reset peripherals.
        for boot in (1, 2):
            if boot == 2:
                published.clear()
                readings.clear()
                writes.clear()
                for page in [0x40021000, 0x50000000, 0xE000E000]:
                    cpu.mem_write(page, bytes(4096))
                cpu.reg_write(arm.UC_ARM_REG_SP, sp)
                cpu.emu_start(entry, 0, count=2000000)
                check(published == [0, 144], "warm restart did not replace publication")
            for attempt in (1, 2):
                Path(f"sim-{boot}-{attempt}.ram").write_bytes(bytes(cpu.mem_read(RAM, 540)))
                pc = cpu.reg_read(arm.UC_ARM_REG_PC)
                cpu.emu_start(pc | 1, 0, count=1024)
                check(published == [0, 144] and len(readings) == 16, "idle modified acquisition")
    # The fault vector must invalidate a previous completed publication.
    cpu.emu_start(handler, 0, count=128)
    check(bytes(cpu.mem_read(RAM, 4)) == word(0), "fault invalidation")
    return {"samples": count, "state": state, "id": identifier}


def main() -> None:
    image = Path("temperature.bin").read_bytes()
    check(64 < len(image) <= 2048 and len(image) % 8 == 0, "image length")
    cases = (
        "normal",
        "id-rollover",
        "clock",
        "tick",
        "calibration",
        "ready",
        "interrupted",
        "out-of-range",
    )
    print(json.dumps({name: scenario(image, name) for name in cases}, sort_keys=True))


if __name__ == "__main__":
    main()
