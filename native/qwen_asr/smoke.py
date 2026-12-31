"""Drive the Linux worker through the real Nounn pipes. Run from the repo root."""

import argparse
import json
import os
import re
import signal
import struct
import subprocess
import sys
import time
import wave
from pathlib import Path
from typing import IO

WAV = Path("fixtures/wav")
SID = struct.Struct("<Q")
HEADER = struct.Struct("<IB")


def frame(tag: int, payload: bytes) -> bytes:
    return HEADER.pack(len(payload), tag) + payload


def receive(pipe: IO[bytes], session: int) -> tuple[int, bytes]:
    header = pipe.read(HEADER.size)
    if len(header) != HEADER.size:
        raise RuntimeError(f"incomplete header {header!r}")
    size, tag = HEADER.unpack(header)
    if not 8 <= size <= 1_048_576:
        raise RuntimeError(f"invalid event length {size}")
    data = pipe.read(size)
    if len(data) != size or data[:8] != SID.pack(session):
        raise RuntimeError(f"truncated or stale event {data[:8]!r}")
    if tag == 19:
        raise RuntimeError(f"Failed({session}, {struct.unpack('<i', data[8:])[0]})")
    return tag, data[8:]


def fixture(name: str, session: int) -> tuple[bytes, float]:
    with wave.open(str(WAV / f"{name}.wav"), "rb") as audio:
        channels, width, rate, frames, _, _ = audio.getparams()
        assert width == 2 and (channels, rate) in ((1, 16000), (2, 48000))
        # The stereo fixture repeats each source sample across three frames.
        stride = channels * (rate // 16000)
        samples = [
            sum(block) / (stride * 32768)
            for block in struct.iter_unpack(f"<{stride}h", audio.readframes(frames))
        ]
    sid = SID.pack(session)
    events = bytearray()
    for start in range(0, len(samples), 997):
        chunk = samples[start : start + 997]
        events += frame(2, sid + struct.pack(f"<{len(chunk)}f", *chunk))
    return bytes(events) + frame(3, sid), frames / rate


def main() -> None:
    if sys.platform == "win32":
        sys.exit("The Qwen worker smoke test requires os.wait4 and signal.alarm.")
    signal.alarm(120)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("model", type=Path)
    args = parser.parse_args()
    expected = json.loads((WAV / "transcripts.json").read_text())
    cases = [(name, *fixture(name, i)) for i, name in enumerate(expected, 1)]
    warm = {"backend": "Qwen", "dir": str(args.model.resolve()), "threads": 4}
    failures = []
    start = time.perf_counter_ns()
    with subprocess.Popen(
        [args.binary.resolve()], stdin=subprocess.PIPE, stdout=subprocess.PIPE
    ) as worker:
        assert worker.stdin and worker.stdout
        print(f"pid={worker.pid}", flush=True)
        for sid, (name, audio, duration) in enumerate(cases, 1):
            if sid > 1:
                start = time.perf_counter_ns()
            worker.stdin.write(
                frame(1, json.dumps(dict(warm, session_id=sid)).encode())
            )
            worker.stdin.flush()
            ready = receive(worker.stdout, sid)
            load_ms = (time.perf_counter_ns() - start) / 1e6
            if ready != (16, b""):
                raise RuntimeError(f"expected Ready, received {ready}")
            start = time.perf_counter_ns()
            worker.stdin.write(audio)
            worker.stdin.flush()
            speech = []
            while True:
                tag, data = receive(worker.stdout, sid)
                if tag == 18:
                    break
                if tag != 17 or data not in (b"\x00", b"\x01"):
                    raise RuntimeError(f"unexpected event {tag}, {data!r}")
                speech.append(data[0])
            ms = (time.perf_counter_ns() - start) / 1e6
            text = data.decode("utf-8")
            words = " ".join(re.findall(r"\w+", text.casefold()))
            matched = words == expected[name] and bool(expected[name]) == (1 in speech)
            if not matched or (not expected[name] and text != ""):
                failures.append(name)
            print(
                f"{name} load_ms={load_ms:.3f} audio_s={duration:.3f} "
                f"decode_ms={ms:.3f} rtf={ms / (1000 * duration):.5f} "
                f"speech={speech} text={text!r} exact={text == expected[name]}",
                flush=True,
            )
            # A stale Finish must produce no response, even across a new Warm.
            worker.stdin.write(frame(3, SID.pack(sid)))
        worker.stdin.close()
        if worker.stdout.read():
            raise RuntimeError("unexpected output after last Text")
        _, status, usage = os.wait4(worker.pid, 0)
        worker.returncode = os.waitstatus_to_exitcode(status)
        print(f"peak_rss_kib={usage.ru_maxrss} exit={worker.returncode}")
        if worker.returncode or failures:
            raise SystemExit(f"failed cases {failures}")


if __name__ == "__main__":
    main()
