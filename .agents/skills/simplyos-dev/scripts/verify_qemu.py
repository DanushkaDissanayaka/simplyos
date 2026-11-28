#!/usr/bin/env python3
"""Headless QEMU end-to-end verification script for SimplyOS."""

import argparse
import os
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
        self.proc = subprocess.Popen(
            [
                "/usr/bin/qemu-system-i386",
                "-cdrom", iso_path,
                "-m", "128M",
                "-display", "none",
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


def run_tests(iso_path, screenshot_path=None):
    with tempfile.TemporaryDirectory(prefix="simplyos-test-") as tmp_dir:
        qemu = QemuSession(iso_path, tmp_dir)
        try:
            # 1. Boot banner & prompt
            lines = qemu.wait_for_text("SimplyOS>", timeout=12.0)
            screen = "\n".join(lines)
            assert "SimplyOS v0.1 (x86 32-bit)" in screen
            assert "GDT, IDT, PIC, and PS/2 keyboard initialized." in screen
            assert "KERNEL PANIC" not in screen
            print("[PASS] 1. Boot banner & initial prompt rendered")

            # 2. help command
            qemu.type_text("help\n")
            lines = qemu.wait_for_text("Available commands:")
            assert "reboot       - Reboot the system" in "\n".join(lines)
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
            lines = qemu.wait_for_text("PS/2 Keyboard Driver (IRQ1)")
            assert "SimplyOS> about" in "\n".join(lines)
            print("[PASS] 5. Backspace, prompt protection, arrow filtering, and 'about' verified")

            # 6. Unknown command
            qemu.type_text("foobar\n")
            qemu.wait_for_text("Unknown command: 'foobar'")
            print("[PASS] 6. Unknown command error handling verified")

            if screenshot_path:
                qemu.screenshot(screenshot_path)
                print(f"[INFO] Saved screenshot to {screenshot_path}")

            # 7. Clear screen
            qemu.type_text("clear\n")
            time.sleep(0.3)
            lines = qemu.read_vga_lines()
            assert lines[0] == "SimplyOS>" and all(line == "" for line in lines[1:])
            print("[PASS] 7. 'clear' command verified")

            # 8. Reboot via PS/2 controller
            qemu.type_text("reboot\n")
            time.sleep(0.5)
            lines = qemu.wait_for_text("GDT, IDT, PIC, and PS/2 keyboard initialized.", timeout=12.0)
            assert any(line == "SimplyOS>" for line in lines)
            print("[PASS] 8. 'reboot' command verified")

            # 9. Halt command
            qemu.type_text("halt\n")
            qemu.wait_for_text("System halted.")
            qemu.type_text("ignored")
            time.sleep(0.25)
            assert "ignored" not in "\n".join(qemu.read_vga_lines())
            print("[PASS] 9. 'halt' command verified")

            print("\nALL 9 SIMPLYOS QEMU TESTS PASSED!")
        finally:
            qemu.close()


def main():
    parser = argparse.ArgumentParser(description="Verify SimplyOS in headless QEMU")
    parser.add_argument("--iso", default="SimplyOS.iso", help="Path to SimplyOS ISO")
    parser.add_argument("--screenshot", default=None, help="Optional PNG screenshot output path")
    args = parser.parse_args()

    if not os.path.exists(args.iso):
        print(f"Error: ISO not found at {args.iso}. Run 'make iso' first.", file=sys.stderr)
        sys.exit(1)

    run_tests(args.iso, args.screenshot)


if __name__ == "__main__":
    main()
