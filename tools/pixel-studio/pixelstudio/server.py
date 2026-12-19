"""The studio daemon: keeps RD Flow 64 loaded and runs requests one at a time on the GPU.

Loopback only (127.0.0.1). Several agents (Claude Code, Gemini, a person's script) can share it: requests queue on one
lock, so they never fight over VRAM, and caption features are shared through the disk cache.

    GET  /health    {"ready": bool, "placement", "load_s", "queue"}
    POST /draw      a request (see studio.draw_run) -> the run meta
    POST /upscale   a request (see studio.upscale_run) -> the run meta
    POST /turnaround a request (see turnaround.turnaround_run) -> the run meta
    POST /tile      a request (see tiles.tile_run) -> the run meta
    POST /extend    a request (see tiles.extend_run) -> the run meta
    POST /tall      a request (see tiles.tall_run) -> the run meta
    POST /paperdoll a request (see paperdoll.paperdoll_run) -> the run meta
    POST /shutdown
"""

from __future__ import annotations

import json
import os
import threading
import traceback
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Optional

from . import __version__, paths

DEFAULT_PORT = int(os.environ.get("MORGANA_PIXEL_PORT", "7071"))
MAX_BODY = 256 * 1024


class _State:
    def __init__(self):
        self.engine = None
        self.error: Optional[str] = None
        self.lock = threading.Lock()
        self.waiting = 0
        self.ready = threading.Event()


def serve(port: int = DEFAULT_PORT, runs: Optional[Path] = None, text_device: str = "auto") -> None:
    state = _State()

    def load():
        try:
            from .engine import Engine
            state.engine = Engine(paths.cache_dir(), text_device=text_device)
            print(f"pixel studio ready on http://127.0.0.1:{port} ({state.engine.placement}, "
                  f"loaded in {state.engine.load_s} s)", flush=True)
        except Exception as e:  # the daemon stays up to report why
            state.error = f"{type(e).__name__}: {e}"
            print("pixel studio failed to load:", state.error, flush=True)
        finally:
            state.ready.set()

    threading.Thread(target=load, daemon=True).start()

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):  # quiet: one line per request
            print("%s %s" % (self.command, self.path), flush=True)

        def _send(self, code: int, obj: dict):
            body = json.dumps(obj).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path == "/health":
                e = state.engine
                return self._send(200, {"ready": e is not None, "error": state.error, "version": __version__,
                                        "placement": e.placement if e else None, "load_s": e.load_s if e else None,
                                        "queue": state.waiting})
            self._send(404, {"error": "not found"})

        def do_POST(self):
            if self.client_address[0] not in ("127.0.0.1", "::1"):
                return self._send(403, {"error": "loopback only"})
            n = int(self.headers.get("Content-Length") or 0)
            if n > MAX_BODY:
                return self._send(413, {"error": "request too large"})
            try:
                req = json.loads(self.rfile.read(n) or b"{}")
            except json.JSONDecodeError as e:
                return self._send(400, {"error": f"bad JSON: {e}"})
            if self.path == "/shutdown":
                self._send(200, {"ok": True})
                threading.Thread(target=httpd.shutdown, daemon=True).start()
                return
            if self.path not in ("/draw", "/upscale", "/turnaround", "/tile", "/extend", "/tall", "/paperdoll"):
                return self._send(404, {"error": "not found"})
            state.ready.wait()
            if state.engine is None:
                return self._send(503, {"error": state.error or "engine not loaded"})
            from .studio import draw_run, upscale_run
            from .paperdoll import paperdoll_run
            from .tiles import extend_run, tall_run, tile_run
            from .turnaround import turnaround_run
            job = {"/draw": draw_run, "/upscale": upscale_run, "/turnaround": turnaround_run,
                   "/tile": tile_run, "/extend": extend_run, "/tall": tall_run, "/paperdoll": paperdoll_run}[self.path]
            state.waiting += 1
            try:
                with state.lock:
                    meta = job(state.engine, req, runs)
                self._send(200, meta)
            except (ValueError, FileNotFoundError, IndexError) as e:
                self._send(400, {"error": str(e)})
            except Exception as e:
                traceback.print_exc()
                self._send(500, {"error": f"{type(e).__name__}: {e}"})
            finally:
                state.waiting -= 1

    httpd = ThreadingHTTPServer(("127.0.0.1", port), Handler)
    print(f"pixel studio listening on http://127.0.0.1:{port} (loading the model...)", flush=True)
    try:
        httpd.serve_forever()
    finally:
        httpd.server_close()
