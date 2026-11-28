#!/usr/bin/env python3
"""Headless QEMU end-to-end verification script for SimplyOS."""

import argparse
import os
import re
import struct
import subprocess
import sys
import tempfile
import time
import zlib

CHAR_TO_KEY = {
    ' ': 'spc',
    '\n': 'ret',
    '\b': 'backspace',
    '-': 'minus',
    '=': 'equal',
    ',': 'comma',
    '.': 'dot',
    '/': 'slash',
    ';': 'semicolon',
    '\'': 'apostrophe',
    '[': 'bracket_left',
    ']': 'bracket_right',
    '\\': 'backslash',
    '!': 'shift-1',
    '@': 'shift-2',
    '#': 'shift-3',
    '$': 'shift-4',
    '%': 'shift-5',
    '^': 'shift-6',
    '&': 'shift-7',
    '*': 'shift-8',
    '(': 'shift-9',
    ')': 'shift-0',
    '_': 'shift-minus',
    '+': 'shift-equal',
    ':': 'shift-semicolon',
    '?': 'shift-slash',
}

INIT_BANNER = "GDT, IDT, PIC, PIT (100 Hz), COM1 serial (ok), and PS/2 keyboard initialized."


def ppm_to_png(ppm_path, png_path):
    with open(ppm_path, "rb") as f:
        magic = f.readline().strip()
        assert magic == b"P6", f"Unexpected PPM magic: {magic}"
        line = f.readline()
        while line.startswith(b"#"):
            line = f.readline()
        width, height = map(int, line.split())
        maxval = int(f.readline().strip())
        assert maxval == 255
        raw = f.read(width * height * 3)

    rows = []
    stride = width * 3
    for y in range(height):
        rows.append(b"\x00" + raw[y * stride:(y + 1) * stride])
    compressed = zlib.compress(b"".join(rows), level=6)

    def chunk(tag, data):
        return (
            struct.pack(">I", len(data))
            + tag
            + data
            + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
        )

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", compressed)
        + chunk(b"IEND", b"")
    )
    with open(png_path, "wb") as f:
        f.write(png)


class QemuSession:
    def __init__(self, iso_path, tmp_dir):
        self.vga_dump = os.path.join(tmp_dir, "vga.bin")
        self.ppm_dump = os.path.join(tmp_dir, "screen.ppm")
        self.serial_log = os.path.join(tmp_dir, "serial.log")
        self.proc = subprocess.Popen(
            [
                "/usr/bin/qemu-system-i386",
                "-cdrom", iso_path,
                "-m", "128M",
                "-display", "none",
                "-serial", f"file:{self.serial_log}",
                "-monitor", "stdio",
            ],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
        )
        time.sleep(0.5)

    def cmd(self, text, delay=0.05):
        self.proc.stdin.write(text + "\n")
        self.proc.stdin.flush()
        time.sleep(delay)

    def send_key(self, key, delay=0.04):
        self.cmd(f"sendkey {key}", delay=delay)

    def type_text(self, text, delay=0.035):
        for ch in text:
            if 'a' <= ch <= 'z' or '0' <= ch <= '9':
                key = ch
            elif 'A' <= ch <= 'Z':
                key = f"shift-{ch.lower()}"
            elif ch in CHAR_TO_KEY:
                key = CHAR_TO_KEY[ch]
            else:
                raise ValueError(f"Unsupported char: {ch!r}")
            self.send_key(key, delay=delay)

    def read_vga_lines(self):
        if os.path.exists(self.vga_dump):
            os.remove(self.vga_dump)
        self.cmd(f'pmemsave 0xb8000 4000 "{self.vga_dump}"', delay=0.2)
        for _ in range(30):
            if os.path.exists(self.vga_dump) and os.path.getsize(self.vga_dump) == 4000:
                break
            time.sleep(0.05)
        if not os.path.exists(self.vga_dump):
            stderr = self.proc.stderr.read() if self.proc.poll() is not None else "running"
            raise RuntimeError(f"VGA dump missing (poll={self.proc.poll()}, stderr={stderr})")
        with open(self.vga_dump, "rb") as f:
            data = f.read()
        lines = []
        for row in range(25):
            chars = []
            for col in range(80):
                offset = (row * 80 + col) * 2
                ch = data[offset]
                chars.append(chr(ch) if 32 <= ch < 127 else ' ')
            lines.append("".join(chars).rstrip())
        return lines

    def read_serial_log(self):
        if not os.path.exists(self.serial_log):
            return ""
        with open(self.serial_log, "r", encoding="ascii", errors="replace") as f:
            return f.read()

    def wait_for_text(self, needle, timeout=10.0):
        deadline = time.time() + timeout
        last_lines = []
        while time.time() < deadline:
            last_lines = self.read_vga_lines()
            if needle in "\n".join(last_lines):
                return last_lines
            time.sleep(0.25)
        raise AssertionError(
            f"Timed out waiting for {needle!r}.\nScreen:\n" + "\n".join(last_lines)
        )

    def wait_for_serial(self, needle, timeout=5.0):
        deadline = time.time() + timeout
        last_log = ""
        while time.time() < deadline:
            last_log = self.read_serial_log()
            if needle in last_log:
                return last_log
            time.sleep(0.1)
        raise AssertionError(
            f"Timed out waiting for serial text {needle!r}.\nSerial log:\n{last_log}"
        )

    def screenshot(self, png_path):
        if os.path.exists(self.ppm_dump):
            os.remove(self.ppm_dump)
        self.cmd(f'screendump "{self.ppm_dump}"', delay=0.25)
        for _ in range(20):
            if os.path.exists(self.ppm_dump) and os.path.getsize(self.ppm_dump) > 100:
                break
            time.sleep(0.05)
        ppm_to_png(self.ppm_dump, png_path)

    def close(self):
        try:
            self.cmd("quit", delay=0.1)
            self.proc.wait(timeout=3)
        except Exception:
            self.proc.kill()


def run_tests(iso_path, screenshot_path=None, panic_screenshot_path=None):
    with tempfile.TemporaryDirectory(prefix="simplyos-test-") as tmp_dir:
        qemu = QemuSession(iso_path, tmp_dir)
        try:
            # 1. Boot banner, prompt & COM1 serial boot log
            lines = qemu.wait_for_text("SimplyOS>", timeout=12.0)
            screen = "\n".join(lines)
            assert "SimplyOS v0.1 (x86 32-bit)" in screen
            assert INIT_BANNER in screen
            assert "KERNEL PANIC" not in screen
            serial_boot = qemu.wait_for_serial("[BOOT] Subsystems ready:")
            assert "[BOOT] SimplyOS v0.1 (x86 32-bit)" in serial_boot
            assert "PIT (100 Hz), COM1 serial" in serial_boot
            print("[PASS] 1. Boot banner, initial prompt, and COM1 serial boot log verified")

            # 2. help command
            qemu.type_text("help\n")
            lines = qemu.wait_for_text("Available commands:")
            help_screen = "\n".join(lines)
            assert "uptime       - Show system uptime and PIT tick count" in help_screen
            assert "sleep <ms>   - Sleep for <ms> milliseconds" in help_screen
            assert "panic        - Trigger a test CPU exception (#6)" in help_screen
            assert "reboot       - Reboot the system" in help_screen
            print("[PASS] 2. 'help' command executed")

            # 3. echo with Shift + punctuation
            qemu.type_text("echo Hello, World!\n")
            lines = qemu.wait_for_text("Hello, World!")
            assert any(line == "Hello, World!" for line in lines)
            print("[PASS] 3. 'echo' with Shift and punctuation verified")

            # 4. Caps Lock toggles letters only
            qemu.type_text("echo ")
            qemu.send_key("caps_lock", delay=0.06)
            qemu.type_text("abc123")
            qemu.send_key("caps_lock", delay=0.06)
            qemu.type_text("xyz\n")
            lines = qemu.wait_for_text("ABC123xyz")
            assert any(line == "ABC123xyz" for line in lines)
            print("[PASS] 4. Caps Lock letter-only behavior verified")

            # 5. Backspace, prompt protection, extended arrow keys, and about
            qemu.type_text("ab")
            for _ in range(5):
                qemu.send_key("backspace", delay=0.04)
            for arrow in ("up", "down", "left", "right"):
                qemu.send_key(arrow, delay=0.04)
            qemu.type_text("about\n")
            lines = qemu.wait_for_text("COM1 UART (0x3F8, ready)")
            about_screen = "\n".join(lines)
            assert "SimplyOS> about" in about_screen
            assert "PIT 8253/8254 (IRQ0, 100 Hz)" in about_screen
            print("[PASS] 5. Backspace, prompt protection, arrow filtering, and 'about' verified")

            # 6. Unknown command
            qemu.type_text("foobar\n")
            qemu.wait_for_text("Unknown command: 'foobar'")
            print("[PASS] 6. Unknown command error handling verified")

            # 7. uptime command & PIT tick progression
            uptime_re = re.compile(r"Uptime: \d{2}:\d{2}:\d{2}\.\d{3} \((\d+) ticks @ 100 Hz\)")
            qemu.type_text("uptime\n")
            lines = qemu.wait_for_text("ticks @ 100 Hz)")
            m1 = [uptime_re.search(line) for line in lines if uptime_re.search(line)]
            assert m1, f"Missing uptime line:\n" + "\n".join(lines)
            ticks_1 = int(m1[-1].group(1))
            time.sleep(0.35)
            qemu.type_text("uptime\n")
            time.sleep(0.25)
            lines = qemu.read_vga_lines()
            m2 = [uptime_re.search(line) for line in lines if uptime_re.search(line)]
            assert len(m2) >= 2
            ticks_2 = int(m2[-1].group(1))
            assert ticks_2 > ticks_1, f"Expected ticks to advance: {ticks_1} -> {ticks_2}"
            print(f"[PASS] 7. 'uptime' verified (ticks advanced {ticks_1} -> {ticks_2})")

            # 8. sleep command validation and timing
            qemu.type_text("sleep abc\n")
            qemu.wait_for_text("Usage: sleep <ms> (0-60000)")
            qemu.type_text("sleep 200\n")
            lines = qemu.wait_for_text("Awake after ")
            sleep_re = re.compile(r"Awake after (\d+) ticks\.")
            sm = [sleep_re.search(line) for line in lines if sleep_re.search(line)]
            assert sm, "Missing sleep completion line"
            elapsed = int(sm[-1].group(1))
            assert elapsed >= 20, f"Expected >= 20 ticks for 200 ms sleep, got {elapsed}"
            print(f"[PASS] 8. 'sleep' validation and 200 ms wait verified ({elapsed} ticks)")

            if screenshot_path:
                qemu.screenshot(screenshot_path)
                print(f"[INFO] Saved screenshot to {screenshot_path}")

            # 9. Clear screen
            qemu.type_text("clear\n")
            time.sleep(0.3)
            lines = qemu.read_vga_lines()
            assert lines[0] == "SimplyOS>" and all(line == "" for line in lines[1:])
            print("[PASS] 9. 'clear' command verified")

            # 10. Reboot via PS/2 controller
            qemu.type_text("reboot\n")
            time.sleep(0.5)
            lines = qemu.wait_for_text(INIT_BANNER, timeout=12.0)
            assert any(line == "SimplyOS>" for line in lines)
            print("[PASS] 10. 'reboot' command verified")

            # 11. Halt command
            qemu.type_text("halt\n")
            qemu.wait_for_text("System halted.")
            qemu.type_text("ignored")
            time.sleep(0.25)
            assert "ignored" not in "\n".join(qemu.read_vga_lines())
            print("[PASS] 11. 'halt' command verified")

            # 12. Reset & verify panic register dump on VGA and COM1 serial
            qemu.cmd("system_reset", delay=0.5)
            qemu.wait_for_text("SimplyOS>", timeout=12.0)
            qemu.type_text("panic\n")
            lines = qemu.wait_for_text("[KERNEL PANIC] CPU Exception #6: Invalid Opcode")
            panic_screen = "\n".join(lines)
            for token in (
                "ERR=0x00000000",
                "EIP=0x",
                "CS =0x00000008",
                "EFLAGS=0x",
                "EAX=0x",
                "ESP=0x",
                "DS =0x00000010",
                "CR2=0x",
                "System halted.",
            ):
                assert token in panic_screen, f"Missing {token!r} on VGA panic screen:\n{panic_screen}"

            serial_panic = qemu.wait_for_serial("[KERNEL PANIC] CPU Exception #6: Invalid Opcode")
            for token in ("EIP=0x", "EAX=0x", "CR2=0x", "System halted."):
                assert token in serial_panic, f"Missing {token!r} in serial panic log"

            if panic_screenshot_path:
                qemu.screenshot(panic_screenshot_path)
                print(f"[INFO] Saved panic screenshot to {panic_screenshot_path}")

            qemu.type_text("ignored")
            time.sleep(0.25)
            assert "ignored" not in "\n".join(qemu.read_vga_lines())
            print("[PASS] 12. 'panic' CPU exception register dump (VGA + COM1) and halt verified")

            print("\nALL 12 SIMPLYOS QEMU TESTS PASSED!")
        finally:
            qemu.close()


def main():
    parser = argparse.ArgumentParser(description="Verify SimplyOS in headless QEMU")
    parser.add_argument("--iso", default="SimplyOS.iso", help="Path to SimplyOS ISO")
    parser.add_argument("--screenshot", default=None, help="Optional PNG screenshot output path")
    parser.add_argument(
        "--panic-screenshot",
        default=None,
        help="Optional PNG screenshot output path for the kernel panic register dump",
    )
    args = parser.parse_args()

    if not os.path.exists(args.iso):
        print(f"Error: ISO not found at {args.iso}. Run 'make iso' first.", file=sys.stderr)
        sys.exit(1)

    run_tests(args.iso, args.screenshot, args.panic_screenshot)


if __name__ == "__main__":
    main()
