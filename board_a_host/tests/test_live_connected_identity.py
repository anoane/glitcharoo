"""Native Pico A-profile selection stays exact before any control request."""

from __future__ import annotations

import copy
import unittest
from typing import Any

from board_a_host.live import Client


class Port:
    def close(self) -> None:
        pass


def envelope(line: str, device: str = "A") -> dict[str, Any]:
    raw = (line + "\n").encode("ascii")
    return {"device": device, "uart_hex": raw.hex(), "uart_len": len(raw), "pico_us": 1}


class ScriptedClient(Client):
    def __init__(self, hello: dict[str, Any], identity: str) -> None:
        super().__init__(Port())
        self.advertisement = hello
        self.identity = identity
        self.requests: list[str] = []

    def request(self, session: int, op: str, **params: Any) -> dict[str, Any]:
        self.requests.append(op)
        if op == "hello":
            return self.advertisement
        if op == "open" and params.get("device") in ("A", "B"):
            return envelope(self.identity, params["device"])
        raise AssertionError("unexpected native request")


def connected_hello() -> dict[str, Any]:
    return {
        "ok": True,
        "firmware": "pico_v61",
        "version": 61,
        "protocol": 1,
        "a_profile": "connected_v43_v61",
        "a_control": True,
        "measurement_only": False,
        "a_expected": "dutbus",
        "a_version": 3,
        "a_baud": 921600,
        "a_identity_tokens": (
            "fw=dutbus ver=3 ext=connected_a_v61 profile=connected_hrtim"
        ),
    }


class NativeProfileIdentityTests(unittest.TestCase):
    def test_v70_profile_requires_exact_board_a_identity(self) -> None:
        hello = connected_hello()
        hello["a_profile"] = "connected_v43_v70"
        hello["a_identity_tokens"] = (
            "fw=dutbus ver=3 ext=connected_a_v70 profile=connected_hrtim"
        )
        identity = (
            "OK fw=dutbus ver=3 ext=connected_a_v70 profile=connected_hrtim baud=921600"
        )
        client = ScriptedClient(hello, identity)
        client.discover()
        client.open("A")
        wrong = ScriptedClient(
            hello, identity.replace("connected_a_v70", "connected_a_v69")
        )
        wrong.discover()
        with self.assertRaises(ValueError):
            wrong.open("A")

    def test_v71_profile_requires_exact_board_a_identity(self) -> None:
        hello = connected_hello()
        hello["a_profile"] = "connected_v43_v71"
        hello["a_identity_tokens"] = (
            "fw=dutbus ver=3 ext=connected_a_v71 profile=connected_hrtim"
        )
        identity = (
            "OK fw=dutbus ver=3 ext=connected_a_v71 profile=connected_hrtim baud=921600"
        )
        client = ScriptedClient(hello, identity)
        client.discover()
        client.open("A")
        wrong = ScriptedClient(
            hello, identity.replace("connected_a_v71", "connected_a_v70")
        )
        wrong.discover()
        with self.assertRaises(ValueError):
            wrong.open("A")

    def test_v72_profile_requires_exact_board_a_identity(self) -> None:
        hello = connected_hello()
        hello["a_profile"] = "connected_v43_v72"
        hello["a_identity_tokens"] = (
            "fw=dutbus ver=3 ext=connected_a_v72 profile=connected_hrtim"
        )
        identity = (
            "OK fw=dutbus ver=3 ext=connected_a_v72 profile=connected_hrtim baud=921600"
        )
        client = ScriptedClient(hello, identity)
        client.discover()
        client.open("A")
        wrong = ScriptedClient(
            hello, identity.replace("connected_a_v72", "connected_a_v71")
        )
        wrong.discover()
        with self.assertRaises(ValueError):
            wrong.open("A")

    def test_v73_profile_requires_exact_board_a_identity(self) -> None:
        hello = connected_hello()
        hello["a_profile"] = "connected_v43_v73"
        hello["a_identity_tokens"] = (
            "fw=dutbus ver=3 ext=connected_a_v73 profile=connected_hrtim"
        )
        identity = (
            "OK fw=dutbus ver=3 ext=connected_a_v73 profile=connected_hrtim baud=921600"
        )
        client = ScriptedClient(hello, identity)
        client.discover()
        client.open("A")
        wrong = ScriptedClient(
            hello, identity.replace("connected_a_v73", "connected_a_v72")
        )
        wrong.discover()
        with self.assertRaises(ValueError):
            wrong.open("A")

    def test_v74_profile_requires_exact_board_a_identity(self) -> None:
        hello = connected_hello()
        hello["a_profile"] = "connected_v43_v74"
        hello["a_identity_tokens"] = (
            "fw=dutbus ver=3 ext=connected_a_v74 profile=connected_hrtim"
        )
        identity = (
            "OK fw=dutbus ver=3 ext=connected_a_v74 profile=connected_hrtim baud=921600"
        )
        client = ScriptedClient(hello, identity)
        client.discover()
        client.open("A")
        wrong = ScriptedClient(
            hello, identity.replace("connected_a_v74", "connected_a_v73")
        )
        wrong.discover()
        with self.assertRaises(ValueError):
            wrong.open("A")

    def test_v74_measure_profile_requires_exact_board_a_identity(self) -> None:
        hello = connected_hello()
        hello["a_profile"] = "connected_v43_v74_measure"
        hello["a_identity_tokens"] = (
            "fw=dutbus ver=3 ext=connected_a_v74 profile=connected_hrtim"
        )
        identity = (
            "OK fw=dutbus ver=3 ext=connected_a_v74 profile=connected_hrtim baud=921600"
        )
        client = ScriptedClient(hello, identity)
        client.discover()
        client.open("A")
        wrong = ScriptedClient(
            hello, identity.replace("connected_a_v74", "connected_a_v73")
        )
        wrong.discover()
        with self.assertRaises(ValueError):
            wrong.open("A")

    def test_v75_measure_profile_requires_exact_board_a_identity(self) -> None:
        hello = connected_hello()
        hello["a_profile"] = "connected_v43_v75_measure"
        hello["a_identity_tokens"] = (
            "fw=dutbus ver=3 ext=connected_a_v75 profile=connected_hrtim"
        )
        identity = (
            "OK fw=dutbus ver=3 ext=connected_a_v75 profile=connected_hrtim baud=921600"
        )
        client = ScriptedClient(hello, identity)
        client.discover()
        client.open("A")
        wrong = ScriptedClient(
            hello, identity.replace("connected_a_v75", "connected_a_v74")
        )
        wrong.discover()
        with self.assertRaises(ValueError):
            wrong.open("A")

    def test_v76_measure_profile_requires_exact_board_a_identity(self) -> None:
        hello = connected_hello()
        hello["a_profile"] = "connected_v43_v76_measure"
        hello["a_identity_tokens"] = (
            "fw=dutbus ver=3 ext=connected_a_v76 profile=connected_hrtim"
        )
        identity = (
            "OK fw=dutbus ver=3 ext=connected_a_v76 profile=connected_hrtim baud=921600"
        )
        client = ScriptedClient(hello, identity)
        client.discover()
        client.open("A")
        wrong = ScriptedClient(
            hello, identity.replace("connected_a_v76", "connected_a_v75")
        )
        wrong.discover()
        with self.assertRaises(ValueError):
            wrong.open("A")

    def test_v77_measure_profile_requires_exact_board_a_identity(self) -> None:
        hello = connected_hello()
        hello["a_profile"] = "connected_v43_v77_measure"
        hello["a_identity_tokens"] = (
            "fw=dutbus ver=3 ext=connected_a_v77 profile=connected_hrtim"
        )
        identity = (
            "OK fw=dutbus ver=3 ext=connected_a_v77 profile=connected_hrtim baud=921600"
        )
        client = ScriptedClient(hello, identity)
        client.discover()
        client.open("A")
        wrong = ScriptedClient(
            hello, identity.replace("connected_a_v77", "connected_a_v76")
        )
        wrong.discover()
        with self.assertRaises(ValueError):
            wrong.open("A")

    def test_dual_mode_board_b_requires_exact_profile_and_identity(self) -> None:
        hello = connected_hello()
        hello.update(
            b_profile="connected_b_v61",
            b_expected="tester",
            b_identity_tokens=(
                "fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1"
            ),
        )
        identity = (
            "OK fw=tester ver=3 baud=921600 ext=connected_b_v61 profile=dual_mode acq=1"
        )
        client = ScriptedClient(hello, identity)
        client.discover()
        client.open("B")
        for field, value in (
            ("b_expected", "monitor_v61"),
            ("b_identity_tokens", "fw=tester ver=3"),
            ("b_profile", "other"),
        ):
            with self.subTest(field=field):
                wrong_hello = dict(hello, **{field: value})
                with self.assertRaises(ValueError):
                    ScriptedClient(wrong_hello, identity).discover()
        for wrong_identity in (
            "OK fw=tester ver=3 baud=921600",
            "OK fw=tester ver=3 baud=921600 ext=connected_b_v61 profile=dual_mode acq=0",
            "OK fw=monitor_v61 ver=61 baud=921600",
        ):
            with self.subTest(identity=wrong_identity):
                bad = ScriptedClient(hello, wrong_identity)
                bad.discover()
                with self.assertRaises(ValueError):
                    bad.open("B")

    def test_development_board_b_requires_target_sim_identity(self) -> None:
        hello = connected_hello()
        hello.update(
            a_profile="weact_stm32g474ceu6_fi_dev",
            a_identity_tokens=(
                "fw=dutbus ver=3 ext=weact_stm32g474ceu6_fi_dev profile=connected_hrtim"
            ),
            b_profile="weact_stm32g474ceu6_target_sim_dev",
            b_expected="tester",
            b_identity_tokens=(
                "fw=tester ver=3 ext=weact_stm32g474ceu6_target_sim_dev "
                "profile=dual_mode acq=1"
            ),
        )
        identity = (
            "OK fw=tester ver=3 baud=921600 "
            "ext=weact_stm32g474ceu6_target_sim_dev profile=dual_mode acq=1"
        )
        client = ScriptedClient(hello, identity)
        client.discover()
        client.open("B")
        for wrong in (
            identity.replace("target_sim_dev", "target_sim_dev_extra"),
            identity.replace("target_sim_dev", "connected_b_v61"),
            identity.replace("acq=1", "acq=0"),
        ):
            with self.subTest(identity=wrong):
                bad = ScriptedClient(hello, wrong)
                bad.discover()
                with self.assertRaises(ValueError):
                    bad.open("B")
        old_hello = dict(
            hello,
            b_profile="connected_b_v61",
            b_identity_tokens=(
                "fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1"
            ),
        )
        legacy = ScriptedClient(
            old_hello,
            identity.replace("weact_stm32g474ceu6_target_sim_dev", "connected_b_v61"),
        )
        legacy.discover()
        legacy.open("B")

    def test_development_loader_session_has_separate_identity_gate(self) -> None:
        hello = connected_hello()
        hello.update(
            a_profile="weact_stm32g474ceu6_fi_dev",
            a_identity_tokens=(
                "fw=dutbus ver=3 ext=weact_stm32g474ceu6_fi_dev profile=connected_hrtim"
            ),
            b_profile="weact_stm32g474ceu6_target_sim_dev",
            b_expected="tester",
            b_identity_tokens=(
                "fw=tester ver=3 ext=weact_stm32g474ceu6_target_sim_dev "
                "profile=dual_mode acq=1"
            ),
        )
        old_identity = (
            "OK fw=tester ver=3 baud=921600 ext=connected_b_v61 profile=dual_mode acq=1"
        )
        old = ScriptedClient(hello, old_identity)
        old.discover()
        with self.assertRaises(ValueError):
            old.open("B")
        old = ScriptedClient(hello, old_identity)
        old.discover()
        old.open_loader_b()
        loader = ScriptedClient(hello, "OK fw=tboot ver=1 app=0 len=0 psz=2048")
        loader.discover()
        loader.open_loader_b()
        bad = ScriptedClient(hello, "OK fw=tboot ver=1 app=0 len=0 psz=8192")
        bad.discover()
        with self.assertRaises(ValueError):
            bad.open_loader_b()

    def test_connected_control_requires_exact_pico_and_board_a_markers(self) -> None:
        identity = (
            "OK fw=dutbus ver=3 ext=connected_a_v61 profile=connected_hrtim baud=921600"
        )
        client = ScriptedClient(connected_hello(), identity)
        client.discover()
        _, response = client.open("A")
        self.assertEqual(response, envelope(identity))
        self.assertEqual(client.requests, ["hello", "open"])

        for field, value in (
            ("a_control", False),
            ("measurement_only", True),
            ("a_identity_tokens", "fw=dutbus ver=3"),
            ("a_baud", 115200),
        ):
            with self.subTest(field=field):
                hello = copy.deepcopy(connected_hello())
                hello[field] = value
                bad = ScriptedClient(hello, identity)
                with self.assertRaises(ValueError):
                    bad.discover()
                self.assertEqual(bad.requests, ["hello"])

        for invalid in (
            "OK fw=dutbus ver=3 baud=921600",
            "OK fw=dutbus ver=3 ext=connected_a_v61 profile=standalone baud=921600",
            "OK fw=dutbus ver=3 ext=connected_a_v61 profile=connected_hrtim baud=115200",
        ):
            with self.subTest(identity=invalid):
                bad = ScriptedClient(connected_hello(), invalid)
                bad.discover()
                with self.assertRaises(ValueError):
                    bad.open("A")

    def test_default_and_legacy_advertisements_remain_read_only(self) -> None:
        for hello, identity in (
            (
                {
                    "ok": True,
                    "firmware": "pico_v61",
                    "version": 61,
                    "protocol": 1,
                    "measurement_only": True,
                },
                "OK fw=lab_v61 ver=61 role=standalone_isolated",
            ),
            (
                {
                    "ok": True,
                    "firmware": "pico_v61",
                    "version": 61,
                    "protocol": 1,
                    "measurement_only": True,
                    "a_profile": "connected_v43_legacy",
                    "a_expected": "dutbus",
                    "a_version": 3,
                    "a_baud": 921600,
                },
                "OK fw=dutbus ver=3 baud=921600",
            ),
        ):
            with self.subTest(identity=identity):
                client = ScriptedClient(hello, identity)
                discovery = client.discover()
                client.open("A")
                self.assertIsNot(discovery.get("a_control"), True)

        invalid = {
            "ok": True,
            "firmware": "pico_v61",
            "version": 61,
            "protocol": 1,
            "measurement_only": True,
            "a_control": "false",
        }
        with self.assertRaises(ValueError):
            ScriptedClient(invalid, "OK fw=lab_v61 ver=61").discover()


if __name__ == "__main__":
    unittest.main()
