"""Offline tests for Bin Desk v2.0 AI Voice Server (BINV1, personas, commands, HTTP)."""
from __future__ import annotations

import base64
import json
import os
import struct
import sys
import threading
import urllib.error
import urllib.request
from http.server import ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "server"))
import bin_server as srv  # noqa: E402


def make_wav(samples: int = 1600) -> bytes:
    pcm = b"\x00\x00" * samples
    return (
        b"RIFF"
        + struct.pack("<I", 36 + len(pcm))
        + b"WAVEfmt "
        + struct.pack("<IHHIIHH", 16, 1, 1, 16000, 32000, 2, 16)
        + b"data"
        + struct.pack("<I", len(pcm))
        + pcm
    )


def main() -> None:
    os.environ["BIN_QUIET"] = "1"
    # 1. Persona prompt building (presets + custom role)
    p_lay = srv.build_system_prompt("lay", "", "Gio 10:00")
    assert "lầy lội" in p_lay and "Gio 10:00" in p_lay
    p_custom = srv.build_system_prompt("custom", "Mèo máy khó ở hay gọi chủ là sen", "")
    assert "Mèo máy khó ở hay gọi chủ là sen" in p_custom

    # 2. JSON parsing and command sanitization
    parsed = srv.parse_ai_json(
        '```json\n{"user_text":"Đặt hẹn giờ 5 phút","reply":"Ok luôn sếp ơi!",'
        '"expr":"happy","commands":["timer:300","timer:5","alarm:on:06:30","rm -rf /","theme:2","vol:80","bright:50"]}\n```'
    )
    assert parsed["user_text"] == "Đặt hẹn giờ 5 phút"
    assert parsed["expr"] == 1
    assert parsed["commands"] == ["timer:300", "alarm:on:06:30", "theme:2", "vol:80"]

    # 3. 24k -> 16k pure-Python PCM downsampling
    pcm16 = srv.downsample_24k_to_16k(struct.pack("<6h", 0, 100, 200, 300, 400, 500))
    assert len(pcm16) == 8

    # 4. End-to-end HTTP /health and /v1/voice with auth + BINV1 binary framing
    captured: dict = {}

    def fake_ai(wav: bytes, sys_prompt: str) -> dict:
        captured["wav_len"] = len(wav)
        captured["sys_prompt"] = sys_prompt
        return {
            "user_text": "Đổi màu biển sâu",
            "reply": "Đổi sang biển sâu rồi nhé bạn thân!",
            "expr": 4,
            "commands": ["theme:1", "bright:60"],
        }

    def fake_tts(text: str, voice_id: str) -> bytes:
        captured["tts_voice"] = voice_id
        return struct.pack("<4h", 1000, -1000, 500, -500)

    httpd = ThreadingHTTPServer(("127.0.0.1", 0), srv.make_handler(fake_ai, fake_tts, token="secret123"))
    port = httpd.server_address[1]
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()
    try:
        with urllib.request.urlopen(f"http://127.0.0.1:{port}/health") as r:
            health = json.loads(r.read().decode())
            assert health["ok"] and "lay" in health["personas"]

        # Unauthorized must return 401
        req_bad = urllib.request.Request(f"http://127.0.0.1:{port}/v1/voice", data=make_wav(), method="POST")
        try:
            urllib.request.urlopen(req_bad)
            raise AssertionError("Expected 401")
        except urllib.error.HTTPError as exc:
            assert exc.code == 401

        # Authorized voice request with Vietnamese base64 custom prompt & state
        custom = "Trợ lý lầy lội thích in 3D"
        state = "Gio 10:30 | Ha Noi 26C"
        req = urllib.request.Request(
            f"http://127.0.0.1:{port}/v1/voice",
            data=make_wav(),
            headers={
                "Authorization": "Bearer secret123",
                "Content-Type": "audio/wav",
                "X-Bin-Persona": "custom",
                "X-Bin-Voice": "male",
                "X-Bin-Prompt": base64.b64encode(custom.encode()).decode(),
                "X-Bin-State": base64.b64encode(state.encode()).decode(),
            },
            method="POST",
        )
        with urllib.request.urlopen(req) as r:
            assert r.status == 200
            raw = r.read()
        magic, expr, flags, ulen, rlen, clen, plen = struct.unpack("<6sBBHHHI", raw[:18])
        assert magic == b"BINV1\x00" and expr == 4 and flags == 0
        pos = 18
        u_txt = raw[pos : pos + ulen].decode("utf-8")
        pos += ulen
        r_txt = raw[pos : pos + rlen].decode("utf-8")
        pos += rlen
        c_txt = raw[pos : pos + clen].decode("utf-8")
        pos += clen
        pcm = raw[pos : pos + plen]
        assert u_txt == "Đổi màu biển sâu"
        assert r_txt == "Đổi sang biển sâu rồi nhé bạn thân!"
        assert c_txt == "theme:1\nbright:60"
        assert len(pcm) == 8 and pos + plen == len(raw)
        assert custom in captured["sys_prompt"] and state in captured["sys_prompt"]
        assert captured["tts_voice"] == "male"
    finally:
        httpd.shutdown()
        httpd.server_close()
    print("Voice server personas, command sanitizer, BINV1 binary framing and HTTP auth checks passed.")


if __name__ == "__main__":
    main()
