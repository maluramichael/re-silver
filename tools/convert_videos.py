"""Converts the 4 AVI films of Silver (silver/intro/intro.avi, info.avi, out2.avi, outcomp.avi; picture in Intel Indeo
3.2) once into a form that re-silver decodes itself: AVI with Motion-JPEG (one baseline JPEG per picture,
engine/video/jpeg.h) and the original sound copied unchanged (IMA ADPCM). The originals stay as they are. Needs ffmpeg
installed by yourself, with Indeo 3 decoder and MJPEG encoder (checked with 7.1.1). Background and choice of the format:
docs/module-video.md, section "Gewandelte Filme".

    uv run --no-project python -I tools/convert_videos.py [--game <folder>] [--ffmpeg <ffmpeg>] [--target <folder>]
                                                          [--quality 3] [--force]

--game     game folder (the one with silver/), else "game_dir" of .local/machine.json
--ffmpeg   ffmpeg, else "ffmpeg" of .local/machine.json, else ffmpeg in the PATH
--target   target folder, else "video_dir" of .local/machine.json, else <game>/silver/intro/re-silver
           (silver.exe looks there on its own; another folder needs silver.exe -video-dir <folder>)
--quality  MJPEG quantiser 2 (better, larger) to 31; 3 gives 38 dB PSNR to the original on average for the intro
--force    convert finished files again

-fps_mode cfr: the Russian intro.avi has one broken Indeo frame; ffmpeg drops it, cfr repeats the previous one so the
frame count still matches the original. The sound is IMA ADPCM, or MS ADPCM in the English and Russian intro.avi.
Finished files are skipped when their check passes (frame count, size, codec, sound blocks as in the original).
"""
from __future__ import annotations

import argparse
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine

NAMES = ("intro", "info", "out2", "outcomp")
# The two messages about the broken Indeo picture in the Russian intro.avi.
KNOWN_FRAME = re.compile(r"RLE code \w+ is not allowed|Error submitting packet to decoder", re.I)


def output(*command: str) -> subprocess.CompletedProcess:
    return subprocess.run(command, capture_output=True, encoding="utf-8", errors="replace", stdin=subprocess.DEVNULL)


def known_broken_frame(lines: list[str]) -> bool:
    """Whether ffmpeg only complained about that one picture."""
    broken = sum("error submitting packet to decoder" in line.lower() for line in lines)
    return bool(lines) and broken <= 1 and all(KNOWN_FRAME.search(line) for line in lines)


def stream_info(ffprobe: str, file: Path, select: str) -> dict[str, str] | None:
    """Codec, size and counted packets (pictures or sound blocks) of a stream."""
    done = output(ffprobe, "-v", "error", "-select_streams", select, "-count_packets", "-show_entries",
                  "stream=codec_name,width,height,nb_read_packets", "-of", "default=noprint_wrappers=1", str(file))
    if done.returncode:
        return None
    return dict(re.findall(r"^([a-z_]+)=(.*)$", done.stdout, re.M))


def mismatch(video: dict | None, converted: dict | None, sound: dict | None, converted_sound: dict | None) -> str:
    """What differs between the streams of the original and of the converted file, "" when nothing does."""
    video = video or {}
    if not converted:
        return "ffprobe cannot read the file"
    if converted.get("codec_name") != "mjpeg":
        return f"video codec is {converted.get('codec_name')}"
    size = (converted.get("width"), converted.get("height"))
    if size != (video.get("width"), video.get("height")):
        return f"size {size[0]}x{size[1]} instead of {video.get('width')}x{video.get('height')}"
    if converted.get("nb_read_packets") != video.get("nb_read_packets"):
        return f"{converted.get('nb_read_packets')} frames instead of {video.get('nb_read_packets')}"
    if sound and sound.get("codec_name"):
        if not converted_sound or converted_sound.get("codec_name") != sound["codec_name"]:
            return "sound is missing or was not copied"
        if converted_sound.get("nb_read_packets") != sound.get("nb_read_packets"):
            return (f"{converted_sound.get('nb_read_packets')} sound blocks instead of "
                    f"{sound.get('nb_read_packets')}")
    return ""


def problem(converted: Path, original: Path, ffmpeg: str, ffprobe: str) -> str:
    """Checks a converted file against its original: "" when all is well, else the reason."""
    if not converted.is_file():
        return "missing"
    with converted.open("rb") as file:
        head = file.read(4096)
    if not head.startswith(b"RIFF") or head[8:12] != b"AVI ":
        return "not an AVI file"
    if b"MJPG" not in head:
        return "no MJPG in the header"
    if ffprobe:
        return mismatch(*(stream_info(ffprobe, file, select) for select in ("v:0", "a:0")
                          for file in (original, converted)))
    # Without ffprobe: decode it once as a whole and count errors.
    done = output(ffmpeg, "-v", "error", "-nostdin", "-i", str(converted), "-f", "null", "-")
    errors = (done.stdout + done.stderr).strip()
    return f"ffmpeg reports errors: {errors}" if done.returncode or errors else ""


def convert(ffmpeg: str, original: Path, target: Path, quality: int) -> tuple[int, list[str]]:
    """Converts one file, returns the exit code and the lines ffmpeg reports as errors."""
    done = output(ffmpeg, "-hide_banner", "-loglevel", "error", "-nostdin", "-y", "-i", str(original), "-map", "0:v:0",
                  "-map", "0:a:0?", "-c:v", "mjpeg", "-pix_fmt", "yuvj420p", "-q:v", str(quality), "-c:a", "copy",
                  "-fps_mode", "cfr", "-f", "avi", str(target))
    return done.returncode, [line for line in (done.stdout + done.stderr).splitlines() if line]


def find_tools(named: str) -> tuple[str, str]:
    """ffmpeg and ffprobe; ffprobe may be "" (then a file is checked by decoding it)."""
    ffmpeg = named or shutil.which("ffmpeg")
    if not ffmpeg:
        sys.exit("ffmpeg not found: install it (https://ffmpeg.org) or pass --ffmpeg <path to ffmpeg>")
    if not Path(ffmpeg).is_file():
        sys.exit(f"ffmpeg not found: {ffmpeg}")
    beside = Path(ffmpeg).with_name("ffprobe" + Path(ffmpeg).suffix)
    ffprobe = str(beside) if beside.is_file() else shutil.which("ffprobe") or ""
    version = output(ffmpeg, "-hide_banner", "-version").stdout.partition("\n")[0]
    print(f"ffmpeg: {ffmpeg} ({version})")
    for what, name, line in (("decoder", "indeo3", "Decoder indeo3"), ("encoder", "mjpeg", "Encoder mjpeg")):
        done = output(ffmpeg, "-hide_banner", "-h", f"{what}={name}")
        if line not in done.stdout + done.stderr:
            sys.exit(f"This ffmpeg has no {'Indeo 3 decoder' if what == 'decoder' else 'MJPEG encoder'}, "
                     "use a full build from https://ffmpeg.org")
    return ffmpeg, ffprobe


def game_folder(game: str) -> Path:
    """The folder that contains silver/; silver itself is taken too."""
    folder = Path(game)
    if folder.name.lower() == "silver" and not (folder / "silver/intro").is_dir():
        folder = folder.parent
    return folder


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--game", default="", metavar="FOLDER")
    p.add_argument("--ffmpeg", default="")
    p.add_argument("--target", default="", metavar="FOLDER")
    p.add_argument("--quality", type=int, default=3, choices=range(2, 32), metavar="2..31")
    p.add_argument("--force", action="store_true")
    o = p.parse_args(argv)
    try:
        cfg = machine.config(required=False)  # without .local/machine.json everything goes as a switch
    except ValueError:
        cfg = {}

    game = o.game or cfg.get("game_dir", "")
    if not game:
        sys.exit("Game folder missing: --game <folder that contains silver>")
    intro = game_folder(game) / "silver/intro"
    if not intro.is_dir():
        sys.exit(f"No folder silver/intro in {game}")
    target = Path(o.target or cfg.get("video_dir") or intro / "re-silver")
    target.mkdir(parents=True, exist_ok=True)
    ffmpeg, ffprobe = find_tools(o.ffmpeg or cfg.get("ffmpeg", ""))

    failed = 0
    for name in NAMES:
        original, converted = intro / f"{name}.avi", target / f"{name}.avi"
        if not original.is_file():
            print(f"warning: {original} is missing, skipped")
            continue
        if not o.force and converted.is_file():
            why = problem(converted, original, ffmpeg, ffprobe)
            if not why:
                print(f"{name}.avi: already converted, skipped")
                continue
            print(f"{name}.avi: existing copy is unusable ({why}), converting again")
        part = Path(f"{converted}.part")
        print(f"{name}.avi: converting to {converted} (MJPEG q {o.quality}, sound copied) ...")
        begin = time.monotonic()
        code, lines = convert(ffmpeg, original, part, o.quality)
        known = known_broken_frame(lines)
        # An error code only because of the one known picture does not count when ffprobe shows the file is complete.
        if code == 0 or (known and ffprobe):
            why = problem(part, original, ffmpeg, ffprobe)
        else:
            why = f"ffmpeg exit code {code}"
        if why:
            part.unlink(missing_ok=True)
            print(f"warning: {name}.avi: not converted: {why}")
            for line in lines:
                print(f"  ffmpeg: {line}")
            failed += 1
            continue
        if known:
            print(f"{name}.avi: one picture of the original is broken (Indeo 3), the picture before it is shown "
                  "instead. This is expected.")
        else:
            for line in lines:
                print(f"  ffmpeg: {line}")
        part.replace(converted)
        print(f"{name}.avi: done, {converted.stat().st_size / 1048576:,.1f} MB, {time.monotonic() - begin:,.0f} s")
    if failed:
        sys.exit(f"{failed} movie(s) not converted, see the reason above")
    print(f"Output folder: {target}")


if __name__ == "__main__":
    main()
