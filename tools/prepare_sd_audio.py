"""Create the 32 kHz unsigned PCM archive read directly by the Diymore SD player."""
from array import array
from pathlib import Path
import struct
import subprocess
import imageio_ffmpeg
from prepare_audio import normalize

ROOT = Path(__file__).resolve().parents[1]
RATE = 32000
MAGIC = b'CAJA32P1'
OUTPUT = ROOT / 'audio/SD/caja32.pcm'


def main():
    tracks = sorted((ROOT / 'audio/MP3').glob('*.mp3'))
    ffmpeg = imageio_ffmpeg.get_ffmpeg_exe()
    records, data = [], bytearray()
    offset = 16 + 12 * len(tracks)
    for path in tracks:
        number = int(path.stem)
        filters = ['highpass=f=90', 'lowpass=f=6200',
                   'acompressor=threshold=0.1:ratio=3:attack=8:release=100:makeup=2']
        if 50 <= number % 1000 <= 108:
            filters += ['silenceremove=start_periods=1:start_threshold=-50dB:start_silence=0.025',
                        'areverse','silenceremove=start_periods=1:start_threshold=-50dB:start_silence=0.06','areverse']
        pcm = subprocess.check_output([
            ffmpeg,'-hide_banner','-loglevel','error','-i',str(path),'-ac','1','-ar',str(RATE),
            '-af',','.join(filters),'-f','s16le','-acodec','pcm_s16le','-'
        ])
        samples = array('h'); samples.frombytes(pcm)
        if not samples:
            raise RuntimeError(f'Empty track: {path.name}')
        encoded = bytes((sample+32768)>>8 for sample in normalize(samples))
        records.append(struct.pack('<HHII',number,0,offset+len(data),len(encoded)))
        data.extend(encoded)
    OUTPUT.parent.mkdir(parents=True,exist_ok=True)
    with OUTPUT.open('wb') as file:
        file.write(MAGIC)
        file.write(struct.pack('<II',RATE,len(records)))
        file.writelines(records)
        file.write(data)
    print(f'{len(records)} pistas PCM a {RATE} Hz, {OUTPUT.stat().st_size} bytes')


if __name__ == '__main__':
    main()
