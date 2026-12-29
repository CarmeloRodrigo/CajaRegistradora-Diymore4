"""Generate Catalan clips locally using the Piper ca_ES-upc_ona-medium model."""
from pathlib import Path
import argparse
import json
import subprocess
import tempfile
import wave
import imageio_ffmpeg
from piper_tts import PiperVoice
from piper_tts.config import SynthesisConfig

TRACKS = {
    1: "Hola! Benvinguda al supermercat. Què comprarem avui?",
    2: "Compra acabada. Moltes gràcies! Fins aviat.",
    10: "Zero", 11: "U", 12: "Dos", 13: "Tres", 14: "Quatre",
    15: "Cinc", 16: "Sis", 17: "Set", 18: "Vuit", 19: "Nou",
    21: "Poma", 22: "Plàtan", 23: "Maduixa", 24: "Pa", 25: "Croissant",
    26: "Galetes", 27: "Llet fresca.", 28: "Formatge", 29: "Iogurt", 30: "Cereals",
    31: "Arròs", 32: "Pasta", 33: "Suc de taronja", 34: "Cafè",
    40: "Busca el producte. Quina tecla hem de prémer?",
    41: "Toca el número que veus.",
    42: "Paga amb monedes. Quant costa?",
    43: "Molt bé!", 44: "Torna-ho a provar.", 45: "Ho has aconseguit!",
}
ROOT = Path(__file__).resolve().parents[1]
MODEL = ROOT / ".venv" / "voice-models" / "ca_ES-upc_ona-medium.onnx"
OUTPUT = ROOT / "audio" / "MP3"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--only-checkout", action="store_true")
    parser.add_argument("--only", nargs="+", type=int)
    parser.add_argument("--model", type=Path, default=MODEL)
    parser.add_argument("--name", default="", help="Optional name in the welcome message")
    args = parser.parse_args()
    checkout = {int(number): phrase for number, phrase in
                json.loads((ROOT / "audio/cobro.json").read_text(encoding="utf-8"))["ca"].items()}
    tracks = checkout if args.only_checkout else {**TRACKS, **checkout}
    if args.name and 1 in tracks:
        tracks[1] = f"Hola, {args.name}! Benvinguda al supermercat. Què comprarem avui?"
    if args.only:
        tracks = {track: tracks[track] for track in args.only}
    voice = PiperVoice.load(args.model)
    config = SynthesisConfig(length_scale=1.1)
    clear_config = SynthesisConfig(length_scale=1.25, noise_scale=0.45,
                                   noise_w_scale=0.5, sentence_silence=0.2)
    ffmpeg = imageio_ffmpeg.get_ffmpeg_exe()
    OUTPUT.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as directory:
        wav = Path(directory) / "speech.wav"
        for track, phrase in tracks.items():
            with wave.open(str(wav), "wb") as file:
                voice.synthesize_wav(phrase, file, syn_config=clear_config if track in (2, 27) else config)
            args = [ffmpeg, "-hide_banner", "-loglevel", "error", "-y"]
            if 21 <= track <= 34:
                args += ["-f", "lavfi", "-i", "sine=frequency=1100:duration=0.09:sample_rate=44100",
                         "-i", str(wav), "-filter_complex",
                         "[0:a]volume=0.5,aformat=sample_rates=44100:channel_layouts=mono[a];"
                         "[1:a]aformat=sample_rates=44100:channel_layouts=mono[b];[a][b]concat=n=2:v=0:a=1[out]",
                         "-map", "[out]"]
            elif track == 2:
                args += ["-f", "lavfi", "-i", "sine=frequency=880:duration=0.12:sample_rate=44100",
                         "-f", "lavfi", "-i", "sine=frequency=1320:duration=0.18:sample_rate=44100", "-i", str(wav),
                         "-filter_complex",
                         "[0:a]volume=0.5[a];[1:a]volume=0.5[b];"
                         "[2:a]aformat=sample_rates=44100:channel_layouts=mono[c];[a][b][c]concat=n=3:v=0:a=1[out]",
                         "-map", "[out]"]
            else:
                args += ["-i", str(wav), "-ar", "44100", "-ac", "1"]
            output = OUTPUT / f"{1000 + track:04d}.mp3"
            if track in (2, 27):
                graph = args.index("-filter_complex") + 1
                pause_after = "[a]" if track == 27 else "[b]"
                args[graph] = args[graph].replace(pause_after + ";", ",apad=pad_dur=0.12" + pause_after + ";", 1)
                args[graph] = args[graph].replace("[out]", ",apad=pad_dur=0.22[out]")
            subprocess.run(args + ["-b:a", "112k" if track in (2, 27) else "64k", str(output)], check=True)
            print(output.name, flush=True)


if __name__ == "__main__":
    main()
