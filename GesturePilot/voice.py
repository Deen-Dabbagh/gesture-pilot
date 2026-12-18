"""Transcribe one local recording. No network fallback."""
import os
import sys
from pathlib import Path

os.environ["HF_HUB_OFFLINE"] = "1"
import numpy as np
import wave
import mlx_whisper

def command(text):
    text = " ".join(text.lower().strip(" .!?\n").split())
    return text if text in {
        "pause", "resume", "click", "right click", "scroll up", "scroll down",
        "open safari", "open finder", "practice mode"
    } else "unknown"

if __name__ == "__main__":
    cache = Path.home()/".cache/huggingface/hub/models--mlx-community--whisper-small.en-mlx/snapshots"
    model = next(p.parent for p in cache.glob("*/weights.npz") if p.is_file())
    with wave.open(sys.argv[1], "rb") as f:
        assert (f.getnchannels(), f.getframerate(), f.getsampwidth()) == (1,16000,2)
        audio = np.frombuffer(f.readframes(f.getnframes()), dtype="<i2").astype(np.float32)/32768
    if len(audio)<4000 or np.max(np.abs(audio))<.012:
        print("unknown")
    else:
        result = mlx_whisper.transcribe(audio, path_or_hf_repo=str(model),
            language="en", temperature=0., verbose=None, fp16=True)
        print(command(result["text"]))
