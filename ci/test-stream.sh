#!/usr/bin/env bash
set -euo pipefail
exe="$1"
fixtures="$(mktemp -d)"
python3 - "$fixtures/tone.wav" <<'PY'
import math, struct, sys, wave
with wave.open(sys.argv[1], "wb") as output:
    output.setparams((1, 2, 48000, 0, "NONE", "not compressed"))
    output.writeframes(b"".join(struct.pack("<h", int(6000 * math.sin(2 * math.pi * 440 * i / 48000))) for i in range(48000 * 6)))
PY
if command -v ffmpeg >/dev/null; then
  ffmpeg -hide_banner -loglevel error -i "$fixtures/tone.wav" -c:a aac "$fixtures/tone.aac"
  ffmpeg -hide_banner -loglevel error -i "$fixtures/tone.wav" -c:a aac -hls_time 2 -hls_list_size 0 "$fixtures/tone.m3u8"
fi
port=38761
python3 -m http.server "$port" --bind 127.0.0.1 --directory "$fixtures" >"$fixtures/server.log" 2>&1 &
server=$!
trap 'kill "$server" 2>/dev/null || true' EXIT
for attempt in 1 2 3 4 5; do
  if curl -fsS "http://127.0.0.1:$port/tone.wav" -o /dev/null; then break; fi
  sleep 1
done
"$exe" "http://127.0.0.1:$port/tone.wav"
if [[ -e "$fixtures/tone.aac" ]]; then
  "$exe" "http://127.0.0.1:$port/tone.aac"
  "$exe" "http://127.0.0.1:$port/tone.m3u8"
fi
