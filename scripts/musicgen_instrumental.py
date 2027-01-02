#!/usr/bin/env python3
"""Generate a prompt-conditioned, instrumental-only MusicGen WAV preview.

Windows-friendly backend: PyTorch + Hugging Face Transformers + soundfile.
Model weights are downloaded from Hugging Face on first use.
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
    from transformers import AutoProcessor, MusicgenForConditionalGeneration

    processor = AutoProcessor.from_pretrained(args.model)
    model = MusicgenForConditionalGeneration.from_pretrained(args.model)
    device = "cuda" if torch.cuda.is_available() else "cpu"
    model.to(device)
    model.eval()
    description = (args.prompt.strip()
                   + ", instrumental music only, no singing, no vocals, no speech")
    inputs = processor(text=[description], padding=True, return_tensors="pt")
    inputs = {name: value.to(device) for name, value in inputs.items()}
    max_tokens = min(1503, max(250, int(round(args.duration * 50.1))))
    with torch.inference_mode():
        generated = model.generate(**inputs, do_sample=True, guidance_scale=3.0,
                                   max_new_tokens=max_tokens)
    audio = generated[0].detach().cpu().float().numpy().T
    destination = Path(args.output)
    destination.parent.mkdir(parents=True, exist_ok=True)
    sf.write(str(destination), audio, model.config.audio_encoder.sampling_rate, subtype="PCM_16")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
