# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Sly2 Open Co-op contributors
"""Run only this project's demo, on an OS-assigned loopback port, without a game install."""

import queue
import re
import subprocess
import sys
import threading
import time
from pathlib import Path


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def main(executable):
    exe = str(Path(executable).resolve(strict=True))
    room = "QA-FRIENDS"
    host_lines = []
    announcements = queue.Queue()
    children = []

    def spawn(*args):
        process = subprocess.Popen(
            [exe, *args], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace"
        )
        children.append(process)
        return process

    host = spawn("host", room, "0", "7", "127.0.0.1")

    def read_host():
        for line in host.stdout:
            host_lines.append(line.rstrip())
            announcements.put(line)
        announcements.put(None)

    reader = threading.Thread(target=read_host, daemon=True)
    reader.start()
    try:
        until = time.monotonic() + 6
        announcement = None
        while time.monotonic() < until:
            try:
                line = announcements.get(timeout=0.1)
            except queue.Empty:
                continue
            if line is None:
                break
            match = re.search(r"^HOST 127\.0\.0\.1:(\d+)\b", line)
            if match:
                announcement = match
                break
        require(announcement, "host did not announce a listening loopback port: " + str(host_lines))
        port = announcement.group(1)
        require(0 < int(port) <= 65535, "invalid OS-assigned port")

        wrong = spawn("join", "WRONG-CODE", "127.0.0.1", port, "2")
        wrong_out = wrong.communicate(timeout=4)[0]
        require(wrong.returncode == 2 and "Room rejected" in wrong_out,
                "wrong room code was not refused: " + wrong_out)
        clients = [spawn("join", room, "127.0.0.1", port, "3") for _ in range(2)]
        transcripts = []
        ids = set()
        for client in clients:
            output = client.communicate(timeout=6)[0]
            print(output.rstrip())
            require(client.returncode == 0, "client did not receive host state")
            joined = re.search(r"^JOINED (\d+)\s*$", output, re.MULTILINE)
            require(joined, "missing assigned slot")
            ids.add(int(joined.group(1)))
            samples = [line for line in output.splitlines() if line.startswith("state revision=")]
            require(len(samples) >= 2, "fewer than two printed snapshots")
            ticks = [int(re.search(r"\btick=(\d+)", line).group(1)) for line in samples]
            require(ticks[-1] > ticks[0], "authoritative tick did not advance")
            require(all("world=1" in line and "p0=(" in line for line in samples),
                    "missing host or world")
            transcripts.append(output)
        require(ids == {1, 2}, "expected distinct guest slots, got " + str(ids))
        for output in transcripts:
            # Both guests must see both nonzero guest velocities integrated by the host;
            # merely receiving a welcome packet or local prediction is not sufficient.
            for slot in ids:
                poses = re.findall(r"\bp" + str(slot) + r"=\((-?\d+),(-?\d+),(-?\d+)\)", output)
                require(any(int(x) > slot * 1000 and int(z) > 0 for x, _, z in poses),
                        "replicated movement missing for slot " + str(slot))
        require(host.wait(timeout=8) == 0, "host did not exit cleanly")
        reader.join(timeout=1)
        for slot in ids:
            require("JOIN " + str(slot) in host_lines, "host missed join")
            require("LEAVE " + str(slot) in host_lines, "host missed leave")
        print("PASS: host + two process clients, refused wrong room, exchanged authoritative movement, and left.")
    finally:
        for process in reversed(children):
            if process.poll() is None:
                process.kill()
            process.wait(timeout=3)
        reader.join(timeout=1)
        for process in children:
            if process.stdout is not None:
                process.stdout.close()


if __name__ == "__main__":
    main(sys.argv[1])