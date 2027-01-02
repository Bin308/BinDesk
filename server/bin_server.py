#!/usr/bin/env python3
"""Bin Desk v2.0 AI Voice Server.

Receives 16 kHz mono WAV from Bin Desk (POST /v1/voice), runs Vietnamese STT +
persona-aware AI + desk command extraction (Gemini or OpenAI), synthesizes
Vietnamese TTS to 16 kHz 16-bit mono PCM (Edge-TTS or OpenAI TTS), and returns
a compact BINV1 binary frame that Bin streams directly to its ES8311 speaker.
"""
from __future__ import annotations

import array
import asyncio
import base64
import hmac
import json
import os
import re
import shutil
import struct
import subprocess
import tempfile
import urllib.error
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from typing import Callable

PERSONAS: dict[str, str] = {
    "ngoan": (
        "Bạn là Bin, một trợ lý để bàn nhỏ nhắn, ngoan hiền, lễ phép, dịu dàng và ấm áp. "
        "Xưng 'Bin' hoặc 'em', nói chuyện nhẹ nhàng, quan tâm người dùng."
    ),
    "lay": (
        "Bạn là Bin, một trợ lý để bàn siêu lầy lội, hài hước, cà khịa nhẹ duyên dáng kiểu bạn thân Gen Z. "
        "Hay pha trò ngắn gọn cho vui nhưng vẫn cực có tâm và luôn làm chuẩn mọi lệnh người dùng nhờ."
    ),
    "gon": (
        "Bạn là Bin, trợ lý công việc chuyên nghiệp, đi thẳng vào trọng tâm, rõ ràng, súc tích và lịch sự."
    ),
    "dongvien": (
        "Bạn là Bin, người bạn để bàn giàu năng lượng tích cực, luôn cổ vũ, khen ngợi và tiếp thêm động lực."
    ),
    "custom": (
        "Bạn là Bin, trợ lý để bàn tiếng Việt linh hoạt. Hãy nhập vai trọn vẹn theo mô tả tính cách của người dùng."
    ),
}

EDGE_VOICES: dict[str, str] = {
    "female": "vi-VN-HoaiMyNeural",
    "male": "vi-VN-NamMinhNeural",
}

EXPR_MAP: dict[str, int] = {
    "neutral": 0,
    "happy": 1,
    "sad": 2,
    "surprised": 3,
    "love": 4,
    "yawn": 5,
    "sleepy": 6,
    "sleep": 7,
}

CMD_PATTERNS = [
    re.compile(r"^timer:(?:stop|reset|[1-9]\d{1,3})$"),
    re.compile(r"^pomo:(?:start|pause|next|reset)$"),
    re.compile(r"^alarm:(?:off|on:(?:[01]?\d|2[0-3]):[0-5]?\d)$"),
    re.compile(r"^bright:(?:100|[1-9]\d)$"),
    re.compile(r"^vol:(?:100|[1-9]?\d)$"),
    re.compile(r"^theme:[0-4]$"),
    re.compile(r"^style:[0-2]$"),
    re.compile(r"^night:(?:on|off)$"),
    re.compile(r"^(?:water|rest):(?:180|1[0-7]\d|[1-9]?\d)$"),
    re.compile(r"^weather:refresh$"),
]


def decode_b64_header(value: str | None, max_bytes: int = 256) -> str:
    if not value:
        return ""
    try:
        raw = base64.b64decode(value.strip(), validate=True)
        return raw[:max_bytes].decode("utf-8", errors="ignore").strip()
    except Exception:
        return ""


def build_system_prompt(persona_id: str, custom_prompt: str, device_state: str) -> str:
    base = PERSONAS.get(persona_id, PERSONAS["ngoan"])
    extra = ""
    if custom_prompt:
        if persona_id == "custom":
            extra = f"\nVai trò / tính cách do người dùng chỉ định (bắt buộc nhập vai đúng): {custom_prompt}"
        else:
            extra = f"\nGhi chú tính cách bổ sung từ người dùng: {custom_prompt}"
    state_line = f"\nTrạng thái hiện tại của Bin: {device_state}" if device_state else ""
    return (
        f"{base}{extra}{state_line}\n\n"
        "Quy tắc trả lời:\n"
        "- Trả lời bằng tiếng Việt tự nhiên, ngắn gọn (1-3 câu, tối đa ~45 từ) để đọc qua loa và hiện đẹp trên màn hình nhỏ.\n"
        "- Không dùng markdown, không dùng emoji, không liệt kê gạch đầu dòng.\n"
        "- Trả về DUY NHẤT một JSON hợp lệ với các trường:\n"
        '  {"user_text": "câu người dùng nói", "reply": "câu Bin trả lời", '
        '"expr": "neutral|happy|sad|surprised|love|sleepy", "commands": []}\n'
        "- Nếu người dùng yêu cầu điều khiển tiện ích trên Bin, thêm lệnh chuẩn vào mảng commands:\n"
        "  timer:<giây 60..5940> | timer:stop | timer:reset\n"
        "  pomo:start | pomo:pause | pomo:next | pomo:reset\n"
        "  alarm:on:HH:MM | alarm:off\n"
        "  bright:<10..100> | vol:<0..100>\n"
        "  theme:<0=Đêm tím,1=Biển sâu,2=Rừng thông,3=Hoàng hôn,4=Tối giản>\n"
        "  style:<0=Cân bằng,1=Đồng hồ lớn,2=Tối giản>\n"
        "  night:on | night:off | water:<phút 0..180> | rest:<phút 0..180> | weather:refresh\n"
        "- Chỉ thêm lệnh khi người dùng thực sự yêu cầu."
    )


def sanitize_commands(commands: list[str] | None) -> list[str]:
    clean: list[str] = []
    for raw in commands or []:
        if not isinstance(raw, str):
            continue
        cmd = raw.strip()
        if cmd.startswith("timer:") and cmd[6:].isdigit():
            sec = int(cmd[6:])
            if sec < 60 or sec > 5940:
                continue
        if any(p.match(cmd) for p in CMD_PATTERNS):
            clean.append(cmd)
        if len(clean) >= 4:
            break
    return clean


def parse_ai_json(text: str) -> dict:
    s = (text or "").strip()
    if s.startswith("```"):
        s = re.sub(r"^```[a-zA-Z]*\s*", "", s)
        s = re.sub(r"\s*```$", "", s)
    start, end = s.find("{"), s.rfind("}")
    if start != -1 and end > start:
        s = s[start : end + 1]
    data = json.loads(s)
    user_text = str(data.get("user_text", "")).strip()
    reply = str(data.get("reply", "")).strip() or "Bin nghe rồi nhưng chưa hiểu rõ, bạn nói lại nhé."
    expr_name = str(data.get("expr", "happy")).strip().lower()
    expr = EXPR_MAP.get(expr_name, 1)
    commands = sanitize_commands(data.get("commands") if isinstance(data.get("commands"), list) else [])
    return {"user_text": user_text, "reply": reply, "expr": expr, "commands": commands}


def trim_utf8(text: str, max_bytes: int) -> bytes:
    raw = text.encode("utf-8")
    if len(raw) <= max_bytes:
        return raw
    cut = raw[:max_bytes]
    while cut and (cut[-1] & 0xC0) == 0x80:
        cut = cut[:-1]
    if cut and (cut[-1] & 0x80):
        # Strip possibly incomplete multi-byte start byte.
        lead = cut[-1]
        need = 2 if (lead & 0xE0) == 0xC0 else 3 if (lead & 0xF0) == 0xE0 else 4
        if need > 1:
            cut = cut[:-1]
    return cut


def pack_binv1(
    expr: int,
    user_text: str,
    reply_text: str,
    commands: list[str],
    pcm_bytes: bytes,
) -> bytes:
    u = trim_utf8(user_text, 256)
    r = trim_utf8(reply_text, 512)
    c = trim_utf8("\n".join(commands), 256)
    pcm = pcm_bytes[:960000]
    if len(pcm) & 1:
        pcm = pcm[:-1]
    hdr = struct.pack(
        "<6sBBHHHI",
        b"BINV1\x00",
        max(0, min(7, int(expr))),
        0,
        len(u),
        len(r),
        len(c),
        len(pcm),
    )
    return hdr + u + r + c + pcm


def downsample_24k_to_16k(pcm24: bytes) -> bytes:
    """Linear resample 24 kHz 16-bit mono PCM -> 16 kHz 16-bit mono PCM (pure Python)."""
    if len(pcm24) < 6:
        return b""
    src = array.array("h")
    src.frombytes(pcm24[: len(pcm24) & ~1])
    n = len(src)
    out = array.array("h")
    out_len = (n * 2) // 3
    for i in range(out_len):
        pos = i * 1.5
        idx = int(pos)
        frac = pos - idx
        s0 = src[idx]
        s1 = src[idx + 1] if idx + 1 < n else s0
        out.append(int(s0 + (s1 - s0) * frac))
    return out.tobytes()


def call_gemini(wav_bytes: bytes, system_prompt: str) -> dict:
    api_key = os.getenv("GEMINI_API_KEY", "").strip()
    if not api_key:
        raise RuntimeError("Thiếu GEMINI_API_KEY trên máy chủ")
    model = os.getenv("GEMINI_MODEL", "gemini-flash-latest").strip()
    url = f"https://generativelanguage.googleapis.com/v1beta/models/{model}:generateContent?key={api_key}"
    payload = {
        "systemInstruction": {"parts": [{"text": system_prompt}]},
        "contents": [
            {
                "role": "user",
                "parts": [
                    {
                        "inlineData": {
                            "mimeType": "audio/wav",
                            "data": base64.b64encode(wav_bytes).decode("ascii"),
                        }
                    },
                    {"text": "Hãy nghe đoạn âm thanh tiếng Việt này và trả về JSON theo đúng định dạng."},
                ],
            }
        ],
        "generationConfig": {
            "temperature": 0.7,
            "responseMimeType": "application/json",
        },
    }
    req = urllib.request.Request(
        url,
        data=json.dumps(payload).encode("utf-8"),
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    with urllib.request.urlopen(req, timeout=22) as resp:
        data = json.loads(resp.read().decode("utf-8"))
    parts = data["candidates"][0]["content"]["parts"]
    non_thought = [p.get("text", "") for p in parts if not p.get("thought") and p.get("text")]
    text = "".join(non_thought) if non_thought else "".join(p.get("text", "") for p in parts)
    return parse_ai_json(text)


def call_openai(wav_bytes: bytes, system_prompt: str) -> dict:
    api_key = os.getenv("OPENAI_API_KEY", "").strip()
    if not api_key:
        raise RuntimeError("Thiếu OPENAI_API_KEY trên máy chủ")
    # 1. Whisper Vietnamese STT (multipart/form-data)
    boundary = "----BinDeskBoundary918273"
    body = (
        f"--{boundary}\r\n"
        'Content-Disposition: form-data; name="model"\r\n\r\nwhisper-1\r\n'
        f"--{boundary}\r\n"
        'Content-Disposition: form-data; name="language"\r\n\r\nvi\r\n'
        f"--{boundary}\r\n"
        'Content-Disposition: form-data; name="file"; filename="voice.wav"\r\n'
        "Content-Type: audio/wav\r\n\r\n"
    ).encode("utf-8") + wav_bytes + f"\r\n--{boundary}--\r\n".encode("utf-8")
    req = urllib.request.Request(
        "https://api.openai.com/v1/audio/transcriptions",
        data=body,
        headers={
            "Authorization": f"Bearer {api_key}",
            "Content-Type": f"multipart/form-data; boundary={boundary}",
        },
        method="POST",
    )
    with urllib.request.urlopen(req, timeout=18) as resp:
        transcript = json.loads(resp.read().decode("utf-8")).get("text", "").strip()
    # 2. Chat completion with JSON output
    model = os.getenv("OPENAI_MODEL", "gpt-4o-mini").strip()
    chat_payload = {
        "model": model,
        "response_format": {"type": "json_object"},
        "messages": [
            {"role": "system", "content": system_prompt},
            {"role": "user", "content": transcript or "(không nghe rõ)"},
        ],
    }
    req2 = urllib.request.Request(
        "https://api.openai.com/v1/chat/completions",
        data=json.dumps(chat_payload).encode("utf-8"),
        headers={"Authorization": f"Bearer {api_key}", "Content-Type": "application/json"},
        method="POST",
    )
    with urllib.request.urlopen(req2, timeout=18) as resp:
        msg = json.loads(resp.read().decode("utf-8"))["choices"][0]["message"]["content"]
    parsed = parse_ai_json(msg)
    if not parsed["user_text"] and transcript:
        parsed["user_text"] = transcript
    return parsed


def mp3_to_pcm16k(mp3_bytes: bytes) -> bytes:
    ffmpeg = shutil.which("ffmpeg")
    if ffmpeg:
        proc = subprocess.run(
            [ffmpeg, "-hide_banner", "-loglevel", "error", "-i", "pipe:0",
             "-f", "s16le", "-acodec", "pcm_s16le", "-ac", "1", "-ar", "16000", "pipe:1"],
            input=mp3_bytes,
            capture_output=True,
            check=True,
        )
        return proc.stdout
    try:
        import io
        import av  # type: ignore

        out = bytearray()
        resampler = av.AudioResampler(format="s16", layout="mono", rate=16000)
        with av.open(io.BytesIO(mp3_bytes)) as container:
            for frame in container.decode(audio=0):
                for rf in resampler.resample(frame):
                    out.extend(bytes(rf.planes[0]))
        return bytes(out)
    except Exception:
        return b""


def synthesize_tts(text: str, voice_id: str) -> bytes:
    tts_mode = os.getenv("BIN_TTS", "edge").strip().lower()
    if tts_mode == "none" or not text.strip():
        return b""
    if tts_mode == "openai":
        api_key = os.getenv("OPENAI_API_KEY", "").strip()
        if not api_key:
            return b""
        voice = "nova" if voice_id == "female" else "onyx"
        payload = {"model": "tts-1", "input": text, "voice": voice, "response_format": "pcm"}
        req = urllib.request.Request(
            "https://api.openai.com/v1/audio/speech",
            data=json.dumps(payload).encode("utf-8"),
            headers={"Authorization": f"Bearer {api_key}", "Content-Type": "application/json"},
            method="POST",
        )
        with urllib.request.urlopen(req, timeout=18) as resp:
            return downsample_24k_to_16k(resp.read())
    # Default: edge-tts (free neural Vietnamese voices)
    try:
        import edge_tts  # type: ignore

        voice = EDGE_VOICES.get(voice_id, EDGE_VOICES["female"])

        async def _gen() -> bytes:
            comm = edge_tts.Communicate(text, voice)
            buf = bytearray()
            async for chunk in comm.stream():
                if chunk.get("type") == "audio":
                    buf.extend(chunk["data"])
            return bytes(buf)

        mp3 = asyncio.run(_gen())
        return mp3_to_pcm16k(mp3) if mp3 else b""
    except Exception:
        return b""


def make_handler(
    ai_fn: Callable[[bytes, str], dict] | None = None,
    tts_fn: Callable[[str, str], bytes] | None = None,
    token: str | None = None,
):
    expected_token = token if token is not None else os.getenv("BIN_SERVER_TOKEN", "").strip()

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt: str, *args) -> None:
            if not os.getenv("BIN_QUIET"):
                super().log_message(fmt, *args)

        def send_bytes(self, body: bytes, ctype: str, status: int = 200) -> None:
            self.send_response(status)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self) -> None:
            if self.path == "/health":
                provider = os.getenv("BIN_AI_PROVIDER", "gemini").strip().lower()
                info = {
                    "ok": True,
                    "version": "2.0.0",
                    "provider": provider,
                    "tts": os.getenv("BIN_TTS", "edge").strip().lower(),
                    "personas": list(PERSONAS.keys()),
                }
                self.send_bytes(json.dumps(info).encode("utf-8"), "application/json; charset=utf-8")
                return
            self.send_bytes(b"Bin Desk Voice Server v2.0.0", "text/plain; charset=utf-8")

        def do_POST(self) -> None:
            if self.path != "/v1/voice":
                self.send_bytes(b"Not Found", "text/plain", 404)
                return
            if expected_token:
                auth = self.headers.get("Authorization", "")
                if not auth.startswith("Bearer ") or not hmac.compare_digest(auth[7:], expected_token):
                    self.send_bytes(b"Unauthorized", "text/plain", 401)
                    return
            try:
                length = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                length = 0
            if length < 44 or length > 1024 * 1024:
                self.send_bytes(b"Invalid audio size", "text/plain", 400)
                return
            wav = self.rfile.read(length)
            if not wav.startswith(b"RIFF") or wav[8:12] != b"WAVE":
                self.send_bytes(b"Expected WAV audio", "text/plain", 400)
                return
            persona_id = (self.headers.get("X-Bin-Persona") or "ngoan").strip().lower()
            voice_id = (self.headers.get("X-Bin-Voice") or "female").strip().lower()
            custom_prompt = decode_b64_header(self.headers.get("X-Bin-Prompt"), 16384)
            device_state = decode_b64_header(self.headers.get("X-Bin-State"), 240)
            sys_prompt = build_system_prompt(persona_id, custom_prompt, device_state)
            try:
                if ai_fn is not None:
                    result = ai_fn(wav, sys_prompt)
                else:
                    provider = os.getenv("BIN_AI_PROVIDER", "gemini").strip().lower()
                    result = call_openai(wav, sys_prompt) if provider == "openai" else call_gemini(wav, sys_prompt)
                pcm = tts_fn(result["reply"], voice_id) if tts_fn is not None else synthesize_tts(result["reply"], voice_id)
                packet = pack_binv1(
                    result["expr"],
                    result["user_text"],
                    result["reply"],
                    result["commands"],
                    pcm,
                )
                self.send_bytes(packet, "application/octet-stream", 200)
            except urllib.error.HTTPError as exc:
                self.send_bytes(f"Upstream AI error {exc.code}".encode("utf-8"), "text/plain", 502)
            except Exception as exc:
                self.send_bytes(str(exc).encode("utf-8"), "text/plain", 500)

    return Handler


def main() -> None:
    host = os.getenv("BIN_HOST", "0.0.0.0")
    port = int(os.getenv("BIN_PORT", "8787"))
    srv = ThreadingHTTPServer((host, port), make_handler())
    print(f"Bin Desk AI Voice Server v2.0.0 listening on http://{host}:{port}")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        srv.server_close()


if __name__ == "__main__":
    main()
