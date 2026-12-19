"""Small UCI adapter for a StockZero executable installed in app-private storage.

The APK can show and play chess without the engine binary. To enable StockZero,
package an Android ARM64 UCI executable and point STOCKZERO_ENGINE to its path.
"""
import os
import subprocess
import threading
import time

import chess


class StockZeroUCI:
    def __init__(self, executable=None):
        self.executable = executable or os.environ.get(
            "STOCKZERO_ENGINE", "/data/data/com.stockzero.kivy/files/stockzero"
        )
        self._lock = threading.Lock()

    def best_move(self, fen, depth=8, timeout=30):
        if not os.path.isfile(self.executable):
            raise RuntimeError("No Android StockZero UCI binary found at: " + self.executable)

        with self._lock:
            process = subprocess.Popen(
                [self.executable],
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.DEVNULL,
                text=True,
                bufsize=1,
            )
            try:
                def send(line):
                    process.stdin.write(line + "\\n")
                    process.stdin.flush()

                send("uci")
                self._wait_for(process, "uciok", timeout)
                send("isready")
                self._wait_for(process, "readyok", timeout)
                send("position fen " + fen)
                send("go depth " + str(int(depth)))
                line = self._wait_for(process, "bestmove", timeout)
                fields = line.strip().split()
                if len(fields) < 2 or fields[1] == "(none)":
                    return None
                return chess.Move.from_uci(fields[1])
            finally:
                try:
                    process.kill()
                    process.wait(timeout=2)
                except Exception:
                    pass

    @staticmethod
    def _wait_for(process, prefix, timeout):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            line = process.stdout.readline()
            if not line:
                if process.poll() is not None:
                    raise RuntimeError("StockZero process exited before " + prefix)
                continue
            if line.strip().startswith(prefix):
                return line.strip()
        raise TimeoutError("Timed out waiting for StockZero " + prefix)
