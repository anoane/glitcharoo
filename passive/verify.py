"""Rebuild and exercise P1 sources with fixed offline argv and no shell.

There are no flash or hardware steps.
"""

import ast
import hashlib
import json
import os
import re
import shutil
import subprocess  # nosec B404
import sys
import tempfile
from pathlib import Path
from typing import Optional

ROOT = Path(__file__).resolve().parent
C_SOURCE = "board-a/observation.c"
C_HEADER = "board-a/observation.h"
C_TEST = "tests/collector_test.c"
REPORT = "observation_report"
SENSOR = "board-a/internal_temperature.c"
LAYOUT = "board-a/internal_temperature.ld"
IDLE = "board-a/idle.S"
BENCH_DIR = "evidence/board-a-20261212"
BENCH_FILES = (
    "before-1.ram",
    "before-2.ram",
    "after-1.ram",
    "after-2.ram",
    "before.pad",
    "after.pad",
    "post-install.json",
    "post-restart.json",
    "recovery.log",
    "restart.log",
)
PRODUCT = (
    C_SOURCE,
    C_HEADER,
    SENSOR,
    LAYOUT,
    IDLE,
    REPORT + "/__init__.py",
    REPORT + "/__main__.py",
)
STAGE = (
    *PRODUCT,
    "evidence/bench.json",
    *(f"{BENCH_DIR}/{name}" for name in BENCH_FILES),
    C_TEST,
    "tests/run_m4.py",
    "tests/temperature_m4.py",
    "tests/test_report.py",
    "tests/test_reference.py",
    "tests/test_readback.py",
    "review_reference.py",
    "review_readback.py",
    "tests/data/simulated_adc.pad",
    "tests/data/simulated_adc.txt",
    ".clang-format",
    "pyproject.toml",
    "REQUIREMENTS.md",
    "tests/test_inventory.py",
    "verify.py",
    "inventory.py",
)
FLAGS = (
    "-O2",
    "-pedantic-errors",
    "-Wall",
    "-Wextra",
    "-Werror",
    "-Wconversion",
    "-Wshadow",
    "-Wcast-align",
    "-Wstrict-prototypes",
    "-Wmissing-prototypes",
    "-Wundef",
    "-Wformat=2",
    "-fno-common",
)
ARM = ("-ffreestanding", "-fno-builtin", "-mcpu=cortex-m4", "-mthumb", "-mfloat-abi=soft")
TIDY = "-*,clang-analyzer-*,bugprone-*,cert-*,portability-*"
PY39 = os.getenv("PY39", "python3.9")
PY315 = os.getenv("PY315", "python3.15")
GCC = os.getenv("ARM_CC", "arm-none-eabi-gcc")
CLANG = os.getenv("LLVM_CC", "clang")
EMU_PYTHON = os.getenv("P1_EMULATOR_PY", sys.executable)
ENV = {key: os.environ[key] for key in ("HOME", "PATH", "TMPDIR", "SDKROOT") if key in os.environ}
ENV.update(
    PYTHONDONTWRITEBYTECODE="1",
    PYTEST_DISABLE_PLUGIN_AUTOLOAD="1",
    LC_ALL="C",
    SOURCE_DATE_EPOCH="0",
    NO_COLOR="1",
)


def require(ok: bool, message: str) -> None:
    if not ok:
        raise RuntimeError(message)


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def run(work: Path, *args: str, reject: str = "", extra: Optional[dict[str, str]] = None) -> bytes:
    """Fail closed on any unexpected exit, including a failed negative control."""
    proc = subprocess.run(  # nosec B603
        args,
        cwd=work,
        env={**ENV, **(extra or {})},
        capture_output=True,
        stdin=subprocess.DEVNULL,
        check=False,
        timeout=120,
    )
    log = proc.stderr.decode(errors="replace")
    if reject:
        require(
            proc.returncode > 0 and reject in log, f"Unexpected negative control: {args}\n{log}"
        )
    elif proc.returncode:
        raise RuntimeError(f"{args} returned {proc.returncode}\n{proc.stdout!r}\n{log}")
    else:
        require("warning:" not in log and "error:" not in log, log)
    return proc.stdout


def stage(work: Path) -> dict[str, str]:
    hashes = {}
    for name in STAGE:
        src = ROOT / name
        require(not src.is_symlink() and src.resolve() == src, f"Link in staged path {name}")
        dst = work / name
        dst.parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(src, dst)
        hashes[name] = digest(dst.read_bytes())
    return hashes


def boundary(work: Path) -> list[str]:
    dependencies: set[str] = set()
    for path in sorted((work / REPORT).glob("*.py")):
        tree = ast.parse(path.read_text(encoding="utf-8"))
        for node in ast.walk(tree):
            if isinstance(node, ast.Import):
                dependencies.update(alias.name for alias in node.names)
            elif isinstance(node, ast.ImportFrom):
                dependencies.add(node.module or ".")
    allowed = {
        ".",
        "argparse",
        "hashlib",
        "json",
        "os",
        "pathlib",
        "stat",
        "struct",
        "sys",
        "typing",
        "zlib",
    }
    require(dependencies == allowed, f"Review import change: {dependencies ^ allowed}")
    includes = set()
    for name in (C_SOURCE, C_HEADER, SENSOR):
        text = (work / name).read_text(encoding="utf-8")
        includes.update(re.findall(r"^#include (.+)$", text, re.M))
    require(includes == {'"observation.h"', "<limits.h>", "<stddef.h>"}, repr(includes))
    return sorted(includes | dependencies)


def compile_objects(work: Path) -> dict[str, str]:
    artifacts = {}
    for name, tool, options in (
        ("native", CLANG, ("-ffreestanding", "-fno-builtin")),
        ("cortex-m4", GCC, ARM),
    ):
        for mode in ("c89", "c11"):
            flags = (tool, "-std=" + mode, *FLAGS, *options)
            obj = f"{name}-{mode}.o"
            run(work, *flags, "-c", C_SOURCE, "-o", obj)
            symbols = run(work, "llvm-nm", "-u", obj)
            require(not symbols.strip(), f"Unexpected externals {symbols!r}")
            exports = run(work, "llvm-nm", "-g", "--defined-only", obj).decode().splitlines()
            names = {line.split()[-1].lstrip("_") for line in exports}
            require(names == {"obs_begin", "obs_append", "obs_end"}, repr(names))
            artifacts[obj] = digest((work / obj).read_bytes())
            source = (work / C_SOURCE).read_text(encoding="ascii")
            false_case = source.replace("OBS_MAX_BYTES == 528U", "OBS_MAX_BYTES == 527U")
            require(false_case != source, "assertion probe did not change")
            (work / "negative.c").write_text(false_case, encoding="ascii")
            probe = (*flags, "-Iboard-a", "negative.c")
            if mode == "c89":
                output = run(work, *probe, "-E", "-P")
                require(b"_Static_assert" not in output, "C89 retained an assertion")
                run(work, *probe, "-fsyntax-only")
            else:
                run(work, *probe, "-fsyntax-only", reject="P1 size changed")
    return artifacts


def exercise(work: Path, mode: str) -> tuple[bytes, dict[str, object]]:
    run(
        work,
        CLANG,
        "-std=" + mode,
        *FLAGS,
        "-Iboard-a",
        "-fsanitize=address,undefined",
        "-fno-sanitize-recover=all",
        "-fprofile-instr-generate",
        "-fcoverage-mapping",
        C_SOURCE,
        C_TEST,
        "-o",
        "collector",
    )
    data = run(work, "./collector", extra={"LLVM_PROFILE_FILE": "measured.profraw"})
    run(work, "llvm-profdata", "merge", "-sparse", "measured.profraw", "-o", "results.profdata")
    result = run(
        work,
        "llvm-cov",
        "export",
        "./collector",
        "-instr-profile=results.profdata",
        "-summary-only",
        C_SOURCE,
    )
    counts = json.loads(result)["data"][0]["totals"]
    for field in ("functions", "lines", "branches"):
        require(counts[field]["count"] == counts[field]["covered"], f"Missing coverage {counts}")
    return data, counts


def exercise_m4(work: Path, mode: str, expected: bytes) -> dict[str, object]:
    """Link the ordinary collector object to the memory-only test consumer."""
    run(
        work,
        GCC,
        "-std=" + mode,
        *FLAGS,
        *ARM,
        "-Iboard-a",
        "-DP1_SIMULATION",
        "-c",
        C_TEST,
        "-o",
        "test-consumer.o",
    )
    elf = "collector-test.elf"
    run(
        work,
        GCC,
        *ARM,
        "-nostdlib",
        "-Wl,-e,main,-Ttext=0x10000,-Tbss=0x30000",
        "test-consumer.o",
        f"cortex-m4-{mode}.o",
        "-o",
        elf,
    )
    symbols = run(work, "llvm-nm", "--defined-only", "--print-size", elf).decode()
    locations = {}
    for line in symbols.splitlines():
        fields = line.split()
        if fields[-1] in ("main", "simulation_results"):
            locations[fields[-1]] = (int(fields[0], 16), int(fields[1], 16))
    address, size = locations["simulation_results"]
    require(size == len(expected), "Simulation output size does not match test stream")
    layout = {"main": locations["main"][0], "results": address, "size": size}
    (work / "collector-layout.json").write_text(json.dumps(layout), encoding="ascii")
    run(
        work,
        "llvm-objcopy",
        "-O",
        "binary",
        "--only-section=.text",
        "--only-section=.rodata",
        elf,
        "collector-test.img",
    )
    # The emulator wheel is isolated from both offline reader environments.
    packages = (
        run(
            work,
            EMU_PYTHON,
            "-I",
            "-B",
            "-c",
            "import pathlib,unicorn; print(pathlib.Path(unicorn.__file__).parent.parent)",
        )
        .decode()
        .strip()
    )
    bootstrap = (
        "import runpy,sys;sys.path.append(sys.argv[1]);"
        "runpy.run_path('tests/run_m4.py',run_name='__main__')"
    )
    results: dict[str, object] = {}
    for python in (PY39, PY315):
        output = work / "collector-results.dat"
        output.unlink(missing_ok=True)
        details = json.loads(run(work, python, "-I", "-B", "-S", "-c", bootstrap, packages))
        require(output.read_bytes() == expected, f"Cortex-M4 {mode} output differs from native")
        require(details["result_sha256"] == digest(expected), "Unexpected simulation digest")
        results[details["engine_python"]] = details
    require(len(results) == 2, "Expected two interpreter versions for target simulation")
    return results


def temperature_image(work: Path, mode: str) -> dict[str, object]:
    """Build the internal sensor image and exercise its actual reset path."""
    run(work, GCC, *ARM, "-c", IDLE, "-o", "idle.o")
    compiler = (GCC, "-std=" + mode, *FLAGS, *ARM)
    run(
        work,
        *compiler,
        "-nostdlib",
        "-Wl,-T," + LAYOUT,
        SENSOR,
        C_SOURCE,
        "idle.o",
        "-o",
        "temperature.elf",
    )
    run(work, *compiler, "-O0", "-fanalyzer", "-c", SENSOR, "-o", "sensor-analysis.o")
    run(work, "llvm-objcopy", "-O", "binary", "temperature.elf", "temperature.bin")
    assembly = run(work, "llvm-objdump", "-d", "temperature.elf").decode()
    require(
        re.search(r"\b(?:wfi|wfe)\b", assembly, re.I) is None,
        "The bench requires an awake CPU for debug access",
    )
    binary = (work / "temperature.bin").read_bytes()
    require(
        len(binary) <= 2048 and not run(work, "llvm-nm", "-u", "temperature.elf").strip(),
        "Unresolved symbols or excess image size",
    )
    run(work, "clang-format", "--dry-run", "--Werror", SENSOR)
    run(
        work,
        "clang-tidy",
        "--quiet",
        "-checks=" + TIDY,
        "--warnings-as-errors=*",
        SENSOR,
        "--",
        "-std=" + mode,
        "-pedantic-errors",
    )
    run(
        work,
        "cppcheck",
        "--quiet",
        "--error-exitcode=1",
        "--std=" + mode,
        "--enable=warning,style,performance,portability",
        "-Iboard-a",
        SENSOR,
        C_SOURCE,
    )
    run(
        work,
        "cppcheck",
        "--quiet",
        "--std=" + mode,
        "--addon=misra",
        "--enable=style",
        "--template={file}:{line} {id}",
        "-Iboard-a",
        "--output-file=sensor-addon.txt",
        SENSOR,
        C_SOURCE,
    )
    findings = (work / "sensor-addon.txt").read_text(encoding="utf-8").splitlines()
    require(
        len(findings) == 2
        and all(
            line.startswith(SENSOR + ":") and line.endswith("misra-c2012-8.7") for line in findings
        ),
        "Review sensor findings " + repr(findings),
    )
    cases = json.loads(run(work, EMU_PYTHON, "-I", "-B", "tests/temperature_m4.py"))
    require(len(cases) == 8, "Missing sensor tests")
    return {
        "size": len(binary),
        "sha256": digest(binary),
        "emulated": cases,
        "supplemental_2012": findings,
    }


def restart_cases(work: Path, python: str) -> list[str]:
    """Check both simulated warm boots via the same readback reviewer used for the bench."""
    bootstrap = (
        "import sys,os;sys.path.insert(0,os.getcwd());from pathlib import Path;"
        "from review_readback import check_restart;"
        "pairs=[tuple(Path(f'sim-{i}-{j}.ram').read_bytes() for j in (1,2)) for i in (1,2)];"
        "payloads=check_restart(*pairs);"
        "[Path(f'warm-{k}.pad').write_bytes(raw) for k,raw in enumerate(payloads,1)]"
    )
    run(work, python, "-I", "-B", "-S", "-c", bootstrap)
    return ["warm-1.pad", "warm-2.pad"]


def check_bench_snapshot(work: Path, image_digest: str, image_size: int) -> None:
    """Bind this candidate to both physical readbacks before replacing any evidence."""
    manifest = json.loads((work / "evidence/bench.json").read_bytes())
    require(
        image_digest == manifest["replacement_image_sha256"]
        and image_size == manifest["image_bytes"],
        "Rebuilt image differs from the installed diagnostic. Existing evidence retained.",
    )
    require(
        manifest["physical_acquisition_passed"] is True
        and manifest["independent_post_restart_verification"] is True
        and len(manifest["acquisitions"]) == 2,
        "Incomplete bench measurements",
    )
    directory = work / BENCH_DIR
    hashes = {
        f"{directory.name}/{name}": digest((directory / name).read_bytes()) for name in BENCH_FILES
    }
    require(hashes == manifest["artifact_hashes"], "Changed bench records")
    tail_digest = None
    for index, (phase, step) in enumerate((("before", "post-install"), ("after", "post-restart"))):
        capture = json.loads((directory / (step + ".json")).read_bytes())
        acquisition = manifest["acquisitions"][index]
        payload = (directory / (phase + ".pad")).read_bytes()
        mailbox = (directory / (phase + "-1.ram")).read_bytes()
        require(
            capture["readback_sha256"] == image_digest
            and capture["journal_sha256"] == manifest["journal_before"]
            and capture["journal_matches"] is True
            and capture["application_bytes_compared"] == 52872
            and capture["retained_tail_matches"] is True
            and (tail_digest is None or capture["retained_tail_sha256"] == tail_digest)
            and capture["first_page_padding_erased"] is True,
            "Bench readback mismatch",
        )
        tail_digest = capture["retained_tail_sha256"]
        require(
            acquisition["phase"] == phase
            and acquisition["readback"] == capture
            and acquisition["recording_sha256"] == digest(payload)
            and acquisition["mailbox_sha256"] == digest(mailbox)
            and acquisition["paired_reads_identical"] is True
            and type(acquisition["recording_id"]) is int
            and acquisition["recording_id"] == int.from_bytes(payload[4:8], "little")
            and acquisition["samples"] == int.from_bytes(payload[8:10], "little") == 16,
            f"Inconsistent {phase} acquisition summary",
        )


def physical_cases(work: Path, python: str) -> list[str]:
    """Recheck the sealed sensor readings offline without opening the programmer."""
    image = (work / "temperature.bin").read_bytes()
    check_bench_snapshot(work, digest(image), len(image))
    bootstrap = (
        "import os,sys;sys.path.insert(0,os.getcwd());from pathlib import Path;"
        "from review_readback import check_restart;"
        "root=Path(sys.argv[1]);"
        "pairs=[tuple((root/f'{phase}-{i}.ram').read_bytes() for i in (1,2)) "
        "for phase in ('before','after')];"
        "sys.stdout.buffer.write(b''.join(check_restart(*pairs)))"
    )
    recovered = run(work, python, "-I", "-B", "-S", "-c", bootstrap, BENCH_DIR)
    names = [f"{BENCH_DIR}/before.pad", f"{BENCH_DIR}/after.pad"]
    require(
        recovered == b"".join((work / path).read_bytes() for path in names),
        "Saved P1 records differ from the paired physical memory reads",
    )
    return names


def split_cases(work: Path, data: bytes) -> list[str]:
    names = []
    for label, size in (
        ("reference", 48),
        ("disconnected", 16),
        ("unavailable", 16),
        ("stale", 24),
        ("full", 528),
        ("rollover", 32),
    ):
        require(len(data) >= size, "Incomplete C test stream")
        case, data = data[:size], data[size:]
        if label == "reference":
            require(
                case == (work / "tests/data/simulated_adc.pad").read_bytes(),
                "C recording does not match fixture",
            )
        path = label + ".pad"
        (work / path).write_bytes(case)
        names.append(path)
    require(not data, "Excess C test output")
    return names


def check_reports(work: Path, names: list[str], python: str) -> dict[str, str]:
    bootstrap = (
        "import runpy,sys,os;sys.path.insert(0,os.getcwd());"
        "runpy.run_module('observation_report',run_name='__main__')"
    )
    reports = {}
    for path in names:
        body = run(work, python, "-I", "-B", "-S", "-c", bootstrap, path)
        report = json.loads(body)
        status = (
            "complete"
            if path
            in (
                "reference.pad",
                "rollover.pad",
                "warm-1.pad",
                "warm-2.pad",
                f"{BENCH_DIR}/before.pad",
                f"{BENCH_DIR}/after.pad",
            )
            else Path(path).stem
        )
        require(report["status"] == status and report["historical_only"] is True, path)
        require(report["sha256"] == digest((work / path).read_bytes()), "Input hash mismatch")
        if path == "rollover.pad":
            require(report["samples"][-1]["elapsed_ms"] == 1, "Tick mismatch")
        reports[path] = digest(body)
    analysis = run(
        work,
        python,
        "-I",
        "-B",
        "-S",
        "-c",
        bootstrap,
        "reference.pad",
        "--analyze",
        "--lower-code",
        "1000",
        "--upper-code",
        "3000",
        "--gap-ms",
        "1",
    )
    analysis_result = json.loads(analysis)
    require(
        analysis_result["type"] == "passive_analysis"
        and analysis_result["source_sha256"] == digest((work / "reference.pad").read_bytes())
        and analysis_result["selected_count"] == 4,
        "Analysis parity case invalid",
    )
    reports["analysis/reference.pad"] = digest(analysis)
    comparison = run(
        work,
        python,
        "-I",
        "-B",
        "-S",
        "-c",
        bootstrap,
        "reference.pad",
        "--baseline",
        "reference.pad",
        "--max-abs-delta-code",
        "0",
    )
    comparison_result = json.loads(comparison)
    require(
        comparison_result["type"] == "passive_regression" and comparison_result["passed"] is True,
        "Regression parity case invalid",
    )
    reports["regression/reference.pad"] = digest(comparison)
    return reports


def static_checks(work: Path, mode: str) -> dict[str, object]:
    run(work, "clang-format", "--dry-run", "--Werror", C_SOURCE, C_HEADER, C_TEST)
    run(
        work,
        GCC,
        "-std=" + mode,
        *ARM,
        *FLAGS,
        "-O0",
        "-fanalyzer",
        "-c",
        C_SOURCE,
        "-o",
        "analysis.o",
    )
    run(
        work,
        "clang-tidy",
        "--quiet",
        "-checks=" + TIDY,
        "--warnings-as-errors=*",
        C_SOURCE,
        "--",
        "-std=" + mode,
        "-pedantic-errors",
    )
    run(
        work,
        "cppcheck",
        "--quiet",
        "--error-exitcode=1",
        "--std=" + mode,
        "--enable=warning,style,performance,portability",
        "-Iboard-a",
        C_SOURCE,
        C_TEST,
    )
    options = (
        "cppcheck",
        "--quiet",
        "--std=" + mode,
        "--addon=misra",
        "--enable=style",
        "--template={file}:{line} {id}",
        "-Iboard-a",
        "--output-file=addon.txt",
    )
    run(work, *options, C_SOURCE)
    standalone = (work / "addon.txt").read_text(encoding="utf-8").splitlines()
    run(work, *options, C_SOURCE, C_TEST)
    combined = (work / "addon.txt").read_text(encoding="utf-8").splitlines()
    require(
        len(standalone) == 3 and all(item.endswith("misra-c2012-8.7") for item in standalone),
        f"Review add-on change {standalone}",
    )
    require(
        len(combined) == 3
        and all(line.startswith(C_TEST + ":") for line in combined)
        and sorted(line.split()[-1] for line in combined)
        == ["misra-c2012-21.6", "misra-c2012-21.6", "misra-c2012-21.8"],
        f"Review add-on change {combined}",
    )
    probe = "int test(void) { int value = 2; if (value) { value++; } return value; }\n"
    (work / "probe.c").write_text(probe, encoding="ascii")
    run(work, *options, "probe.c")
    probe_result = (work / "addon.txt").read_text(encoding="utf-8")
    require("misra-c2012-14.4" in probe_result, "Missing add-on diagnostic")
    return {
        "arm-gcc-analyzer": "-O0 -fanalyzer",
        "clang-format": "pass",
        "clang-tidy": TIDY,
        "cppcheck": "pass",
        "supplemental_2012_standalone": standalone,
        "supplemental_2012_with_consumer": combined,
        "supplemental_2012_probe": probe_result.splitlines(),
    }


def host_checks(work: Path) -> dict[str, object]:
    files = (
        REPORT,
        "tests",
        "verify.py",
        "inventory.py",
        "review_reference.py",
        "review_readback.py",
    )
    count = sum(name.endswith(".py") for name in STAGE)
    run(work, "ruff", "check", "--no-cache", *files)
    run(work, "ruff", "format", "--no-cache", "--check", *files)
    packages = (
        run(
            work,
            PY315,
            "-I",
            "-B",
            "-c",
            "import pathlib,pytest;print(pathlib.Path(pytest.__file__).parent.parent)",
        )
        .decode()
        .strip()
    )
    run(work, "pylint", "-E", *files, extra={"PYTHONPATH": packages})
    run(
        work,
        "bandit",
        "-q",
        "-r",
        REPORT,
        "review_reference.py",
        "review_readback.py",
        "inventory.py",
        "tests/run_m4.py",
        "tests/temperature_m4.py",
    )
    result = run(
        work,
        PY39,
        "-I",
        "-B",
        "-m",
        "mypy",
        "--cache-dir=/dev/null",
        "--python-version",
        "3.9",
        "--strict",
        *files,
    )
    return {
        "ruff_lint": count,
        "ruff_format": count,
        "pylint_EF": count,
        "bandit_product": 2,
        "bandit_review_tools": 5,
        "mypy_39": result.decode().strip(),
    }


def tests(work: Path, python: str, expected: str) -> dict[str, object]:
    info = run(
        work,
        python,
        "-I",
        "-B",
        "-c",
        "import sys,pytest;print(sys.version.split()[0],pytest.__version__)",
    )
    version, pytest_version = info.decode().split()
    require(version.startswith(expected + "."), version)
    command = (
        python,
        "-I",
        "-B",
        "-m",
        "pytest",
        "--import-mode=importlib",
        "-o",
        "pythonpath=.",
        "-q",
        "-rs",
    )
    collection = run(work, *command, "--collect-only").decode()
    names = [name for name in collection.splitlines() if name.startswith("tests/")]
    require(len(names) > 0, "Empty test collection")
    output = run(work, *command).decode()
    require(re.search(rf"^{len(names)} passed in ", output, re.M) is not None, output)
    return {
        "python": version,
        "pytest": pytest_version,
        "collected": len(names),
        "passed": len(names),
        "skipped": 0,
        "skip_reasons": [],
        "failed": 0,
        "tests": names,
    }


def versions(work: Path) -> dict[str, str]:
    tools = {}
    for program in (
        CLANG,
        GCC,
        "llvm-nm",
        "llvm-objcopy",
        "llvm-cov",
        "llvm-profdata",
        "clang-tidy",
        "clang-format",
        "cppcheck",
        "ruff",
        "pylint",
        "bandit",
    ):
        output = run(work, program, "--version").decode().splitlines()
        tools[Path(program).name] = (
            " ".join(line.strip() for line in output[:2])
            if program in ("llvm-nm", "llvm-objcopy")
            else output[0]
        )
    tools["mypy"] = run(work, PY39, "-I", "-B", "-m", "mypy", "--version").decode().strip()
    return tools


def execute(first: Path, second: Path) -> dict[str, object]:
    staged = stage(first)
    require(stage(second) == staged, "Different staged inputs")
    deps = boundary(first)
    objects = compile_objects(first)
    require(compile_objects(second) == objects, "Non-reproducible object files")
    sensor = temperature_image(first, "c89")
    require(temperature_image(second, "c11") == sensor, "Sensor build or execution mismatch")
    c89, coverage89 = exercise(first, "c89")
    c11, coverage11 = exercise(second, "c11")
    require(c89 == c11, "C output mismatch")
    simulated = {
        "c89": exercise_m4(first, "c89", c89),
        "c11": exercise_m4(second, "c11", c11),
    }
    cases = split_cases(first, c89)
    split_cases(second, c11)
    warm = restart_cases(first, PY39)
    require(warm == restart_cases(second, PY315), "Warm boot cases differ")
    cases.extend(warm)
    recorded = physical_cases(first, PY39)
    require(recorded == physical_cases(second, PY315), "Different physical cases")
    cases.extend(recorded)
    parity = check_reports(first, cases, PY39)
    require(check_reports(second, cases, PY315) == parity, "Report mismatch")
    baseline = tests(first, PY39, "3.9")
    current = tests(second, PY315, "3.15")
    require(baseline["tests"] == current["tests"], "Different collections")
    evidence: dict[str, object] = {
        "scope": "P1 offline software checks including replay of saved Board A measurements",
        "matches_recorded_board_image": sensor["sha256"]
        == json.loads((first / "evidence/bench.json").read_bytes())["replacement_image_sha256"],
        "platform": sys.platform,
        "staged_sha256": staged,
        "product": PRODUCT,
        "dependencies": deps,
        "tools": versions(first),
        "object_flags": {"common": FLAGS, "arm": ARM, "native": ["-ffreestanding", "-fno-builtin"]},
        "identical_objects_two_builds_sha256": objects,
        "undefined_symbols": [],
        "assertion_controls": "C89 and C11 on native and Cortex-M4 passed",
        "sanitizers": ["address", "undefined"],
        "collector_coverage": {"c89": coverage89, "c11": coverage11},
        "cortex_m4_simulation": simulated,
        "internal_temperature": sensor,
        "test_stream_sha256": digest(c89),
        "identical_reports_sha256": parity,
        "pytest": [baseline, current],
        "c_checks": {"c89": static_checks(first, "c89"), "c11": static_checks(second, "c11")},
        "host_checks": host_checks(first),
    }
    for source, value in staged.items():
        require(value == digest((ROOT / source).read_bytes()), f"Source changed {source}")
    return evidence


def main() -> None:
    """Replace the evidence only after every gate succeeds."""
    with tempfile.TemporaryDirectory() as first, tempfile.TemporaryDirectory() as second:
        result = execute(Path(first), Path(second))
        firmware = (Path(first) / "temperature.bin").read_bytes()
    require(result["matches_recorded_board_image"] is True, "Board image match required")
    check_bench_snapshot(ROOT, digest(firmware), len(firmware))
    dest = ROOT / "evidence" / "checks.json"
    dest.parent.mkdir(exist_ok=True)
    (dest.parent / "internal-temperature.bin").write_bytes(firmware)
    interim = dest.with_suffix(".tmp")
    interim.write_text(json.dumps(result, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    interim.replace(dest)
    print("P1 offline gates passed. See", dest)


if __name__ == "__main__":
    main()
