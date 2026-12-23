"""Makes the sounds and films the scenes here use, with ffmpeg's own generators: python make_media.py [FFMPEG]"""
import pathlib
import subprocess
import sys

ffmpeg = sys.argv[1] if len(sys.argv) > 1 else "ffmpeg"
media = pathlib.Path(__file__).resolve().parent / "media"
media.mkdir(exist_ok=True)


def make(name, *args):
    subprocess.run([ffmpeg, "-nostdin", "-y", "-loglevel", "error", *args, str(media / name)], check=True)


def tone(name, formula, seconds):
    make(name, "-f", "lavfi", "-i", f"aevalsrc={formula}:s=48000:d={seconds}", "-c:a", "pcm_s16le")


# Every frame carries its number: 16 columns, one per bit, bright for 1.
numbered = "geq=lum='if(mod(floor(N/pow(2,floor(X/16))),2),235,16)':cb=128:cr=128"
make("count.mp4", "-f", "lavfi", "-i", f"color=black:s=256x64:r=30,format=yuv420p,{numbered}", "-frames:v", "300", "-c:v", "libx264", "-g", "60", "-bf", "3", "-qp", "5")
make("bars.mp4", "-f", "lavfi", "-i", "testsrc2=s=1280x720:r=30:d=6", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20")
# One click of a single sample at the start of every second.
tone("clicks.wav", "'if(eq(mod(n,48000),0),0.8,0)|if(eq(mod(n,48000),0),0.8,0)'", 10)
tone("music.wav", "'0.25*sin(2*PI*110*t)*(0.6+0.4*sin(2*PI*2*t))+0.12*sin(2*PI*(440+220*floor(mod(t,4)))*t)|0.25*sin(2*PI*110*t)+0.12*sin(2*PI*660*t)*(0.5+0.5*sin(PI*t))'", 8)
tone("voice.wav", "'0.4*sin(2*PI*220*t)*abs(sin(2*PI*3*t))'", 2)
