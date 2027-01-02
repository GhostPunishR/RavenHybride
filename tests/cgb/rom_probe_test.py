"""Contrat de la sonde CLI avec des ROM synthétiques temporaires."""
import pathlib
import subprocess
import sys
import tempfile


def write_rom(path, program, ram=False):
    rom = bytearray(0x8000)
    rom[0x100:0x100 + len(program)] = program
    rom[0x143] = 0x80
    if ram:
        rom[0x147] = 0x02
        rom[0x149] = 0x02
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    path.write_bytes(rom)


def load_registers(values):
    return bytes(x for pair in zip((0x06, 0x0E, 0x16, 0x1E, 0x26, 0x2E), values) for x in pair)


def store_byte(address, value):
    return bytes((0x3E, value, 0xEA, address & 0xFF, address >> 8))


def check(probe, path, program, status, success, steps, *options, budget=20, ram=False, code=None):
    write_rom(path, program, ram)
    result = subprocess.run(
        [probe, str(path), str(budget), *options],
        capture_output=True, text=True, timeout=15, check=False,
    )
    fields = dict(line.split("=", 1) for line in result.stdout.splitlines() if "=" in line)
    if ((result.returncode == 0) != success or fields.get("status") != status
            or (steps is not None and fields.get("steps") != str(steps))
            or fields.get("blargg_code") != (None if code is None else str(code))):
        raise AssertionError((options, status, success, steps, result.returncode, result.stdout, result.stderr))


def main(probe):
    passed = load_registers((3, 5, 8, 13, 21, 34))
    failed = load_registers((0x42,) * 6)
    marker = b"\x40"
    loop = b"\x18\xfe"
    with tempfile.TemporaryDirectory() as directory:
        path = pathlib.Path(directory) / "probe.gb"
        check(probe, path, passed + marker + loop, "test_pass", True, 7, "--mooneye")
        check(probe, path, failed + marker + loop, "test_fail", False, 7, "--mooneye", "--test-entry")
        check(probe, path, passed + marker + loop, "test_pass", True, 7, "--test-entry", "--mooneye", budget=7)
        check(probe, path, passed + marker + loop, "budget_reached", False, 6, "--mooneye", budget=6)
        check(probe, path, passed + marker + loop, "budget_reached", True, 20)
        check(probe, path, marker + passed + marker, "test_pass", True, 8, "--mooneye")
        check(probe, path, passed + b"\x3e\x40\xcb\x40" + loop, "budget_reached", False, 20, "--mooneye")
        check(probe, path, passed + b"\x76" + marker, "budget_reached", False, 20, "--mooneye", "--test-entry")
        check(probe, path, passed + b"\x10\x00" + marker, "stopped", False, 8, "--mooneye", "--test-entry")
        check(probe, path, passed + b"\xd3" + marker, "error", False, 6, "--mooneye")
        # Programme original : envoyer un octet, attendre SC.7 bas, contrôler SB.
        serial = bytes((0x3E, 0x41, 0xE0, 0x01, 0x3E, 0x83, 0xE0, 0x02,
                        0xF0, 0x02, 0xCB, 0x7F, 0x20, 0xFA, 0xF0, 0x01,
                        0xFE, 0xFF, 0x20, 0x0D))
        check(probe, path, serial + passed + marker + failed + marker,
              "test_pass", True, None, "--mooneye", "--test-entry", budget=100)
        enable = store_byte(0x0000, 0x0A)
        signature = b"".join(store_byte(0xA001 + i, value)
                             for i, value in enumerate((0xDE, 0xB0, 0x61)))
        started = enable + store_byte(0xA000, 0x80) + signature
        finish = store_byte(0xA000, 0)
        check(probe, path, started + finish + loop, "test_pass", True, 12,
              "--blargg", ram=True, code=0)
        check(probe, path, started + store_byte(0xA000, 3) + loop, "test_fail", False, 12,
              "--test-entry", "--blargg", ram=True, code=3)
        check(probe, path, started + finish + loop, "budget_reached", False, 11,
              "--blargg", ram=True, budget=11)
        check(probe, path, started + loop, "budget_reached", False, 20, "--blargg", ram=True)
        check(probe, path, enable + signature + finish + loop, "budget_reached", False, 20,
              "--blargg", ram=True)
        check(probe, path, enable + store_byte(0xA000, 0x80) + signature[:-5] + finish + loop,
              "budget_reached", False, 20, "--blargg", ram=True)
        check(probe, path, started + b"\x10\x00", "stopped", False, 12,
              "--blargg", "--test-entry", ram=True)
        check(probe, path, started + b"\xd3", "error", False, 10, "--blargg", ram=True)
        check(probe, path, started + finish + loop, "budget_reached", True, 20, ram=True)
        check(probe, path, loop, "budget_reached", False, 20, "--blargg")
        for options in (("--mooneye", "--mooneye"), ("--blargg", "--blargg"),
                        ("--mooneye", "--blargg"), ("--blargg", "--mooneye"),
                        ("--test-entry", "--test-entry"), ("--invalid",)):
            result = subprocess.run([probe, str(path), "20", *options], capture_output=True, timeout=15)
            if result.returncode == 0:
                raise AssertionError(f"Options invalides acceptées : {options}")


if __name__ == "__main__":
    main(sys.argv[1])
