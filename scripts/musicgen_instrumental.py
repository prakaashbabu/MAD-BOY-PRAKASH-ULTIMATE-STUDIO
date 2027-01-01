#!/usr/bin/env python3
"""Generate an instrumental-only MusicGen WAV preview for MAD BOY BOSS-1.

Requires: PyTorch, AudioCraft (audiocraft), and soundfile.
The model weights are downloaded by AudioCraft on first use.
"""
import argparse
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--prompt", required=True)
    parser.add_argument("--model", default="facebook/musicgen-small",
                        choices=("facebook/musicgen-small", "facebook/musicgen-medium", "facebook/musicgen-large"))
    parser.add_argument("--duration", type=float, default=30.0)
    parser.add_argument("--output", required=True)
    args = parser.parse_args()
    if not args.prompt.strip() or len(args.prompt) > 2000:
        parser.error("prompt must contain 1–2000 characters")
    if not 5.0 <= args.duration <= 30.0:
        parser.error("duration must be between 5 and 30 seconds")

    import torch
    import soundfile as sf
    from audiocraft.models import MusicGen

    model = MusicGen.get_pretrained(args.model)
    model.set_generation_params(duration=args.duration)
    description = (args.prompt.strip()
                   + ", instrumental music only, no singing, no vocals, no speech")
    with torch.inference_mode():
        generated = model.generate([description])
    audio = generated[0].detach().cpu().float().numpy().T
    destination = Path(args.output)
    destination.parent.mkdir(parents=True, exist_ok=True)
    sf.write(str(destination), audio, model.sample_rate, subtype="PCM_16")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
