"""Rauchlauf des internen Menüs (F10) an einer echten silver.exe, unsichtbar (docs/module-ablauf.md, Karte 3824).

Vier Läufe mit `-shell` im Hintergrundmodus (Fenster minimiert, ohne Fokus, kein Ton) und dem Test-Schalter
SILVER_MENU_TEST=1, der das Menü dort zulässt. Tasten und Maus kommen als Fensternachrichten (PostMessage) an genau das
Fenster des gestarteten Prozesses, so wie Windows sie schickt (F10 als WM_SYSKEYDOWN/UP):

  basis    neues Spiel, nie F10, Bild
  offen    F10, Pfeile, Enter, Klick auf einen Reiter, Klick in eine Zeile; Menü offen, Bild
  zu       F10, Klick, Esc, nach 1,5 s noch einmal F10 und Esc; Bild
  sprung   cheats=yes (eigene silver.ini, leerer Ordner für Spielstände): Teleporter aus dem Hauptmenü, dann noch
           einmal aus dem Raum, in dem er gelandet ist (docs/testing.md); Bild mit dem Reiter Teleporter

Geprüft wird an silver.log und an den Bildern: öffnen und schließen im Log, der Spieltakt steht, solange das Menü offen
ist (gleicher Wert beim Öffnen und Schließen), das Spiel läuft dazwischen weiter; das Menürechteck unterscheidet sich im
offenen Bild fast ganz vom Bild ohne Menü, nach dem Schließen kaum noch.

  uv run --no-project --with pillow python -I tools/menu-smoke.py [--game <spielordner>] [--out-dir <ordner>] [--png <datei>]

Ohne --game gilt game_dir aus .local/machine.json. Nichts davon legt Fenster auf den Bildschirm: Fensterinhalt wird nicht
vom Bildschirm gelesen, die Bilder schreibt die Engine selbst (-shot, aus dem Bildspeicher).
"""

import argparse
import ctypes
import json
import os
import re
import shutil
import subprocess
import sys
import time
from ctypes import wintypes
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import hidden  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
WM_KEYDOWN, WM_KEYUP, WM_SYSKEYDOWN, WM_SYSKEYUP = 0x100, 0x101, 0x104, 0x105
WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP = 0x200, 0x201, 0x202
MK_LBUTTON = 1
VK_RETURN, VK_ESCAPE, VK_LEFT, VK_UP, VK_RIGHT, VK_DOWN, VK_F10 = 0x0D, 0x1B, 0x25, 0x26, 0x27, 0x28, 0x79
SHOT_AT, QUIT_AT = 18.0, 20.0
CLASS_NAME = "SilverEngineWindow"

user32 = ctypes.WinDLL("user32", use_last_error=True)
# Ohne DPI-Angabe rechnet Windows die Mauskoordinaten, die dieser Prozess an ein DPI-bewusstes Fenster schickt, um
# (bei 150 % aus 320 wird 480): die Klicks träfen daneben.
user32.SetProcessDPIAware()
user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
user32.GetClassNameA.argtypes = [wintypes.HWND, ctypes.c_char_p, ctypes.c_int]
user32.MapVirtualKeyW.argtypes = [wintypes.UINT, wintypes.UINT]
user32.IsIconic.argtypes = [wintypes.HWND]
user32.GetForegroundWindow.restype = wintypes.HWND


def find_window(pid, timeout=30.0):
    """Fenster des Prozesses nach PID (nie nach Klasse: ein anderes Spiel derselben Art hat dieselbe)."""
    found = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def visit(hwnd, _):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        name = ctypes.create_string_buffer(64)
        user32.GetClassNameA(hwnd, name, 64)
        if owner.value == pid and name.value.decode("ascii", "replace") == CLASS_NAME:
            found.append(hwnd)
        return True

    end = time.time() + timeout
    while time.time() < end:
        user32.EnumWindows(visit, 0)
        if found:
            return found[0]
        time.sleep(0.1)
    raise RuntimeError("Fenster des Prozesses nicht gefunden")


def lparam(value):
    return value - (1 << 32) if value >= 1 << 31 else value


def key_lparam(vk, up):
    lp = 1 | (user32.MapVirtualKeyW(vk, 0) << 16)
    if 0x21 <= vk <= 0x28 or vk in (0x2D, 0x2E):
        lp |= 1 << 24
    if up:
        lp |= (1 << 30) | (1 << 31)
    return lparam(lp)


class Driver:
    def __init__(self, hwnd):
        self.hwnd = hwnd

    def post(self, msg, wp, lp):
        if not user32.PostMessageW(self.hwnd, msg, wp, lp):
            raise RuntimeError("PostMessage fehlgeschlagen")

    def tap(self, vk, system=False):
        """Drücken, kurz halten (die Schleife braucht ein Bild dazwischen), loslassen."""
        down, up = (WM_SYSKEYDOWN, WM_SYSKEYUP) if system else (WM_KEYDOWN, WM_KEYUP)
        self.post(down, vk, key_lparam(vk, False))
        time.sleep(0.12)
        self.post(up, vk, key_lparam(vk, True))
        time.sleep(0.12)

    def click(self, x, y):
        pos = lparam((y << 16) | (x & 0xFFFF))
        self.post(WM_MOUSEMOVE, 0, pos)
        time.sleep(0.1)
        self.post(WM_LBUTTONDOWN, MK_LBUTTON, pos)
        time.sleep(0.12)
        self.post(WM_LBUTTONUP, 0, pos)
        time.sleep(0.12)


class Run:
    def __init__(self, name, exe, game, out_dir, extra=()):
        self.name = name
        self.log_path = exe.parent / "silver.log"
        self.bmp = (out_dir / f"menu-{name}.bmp").resolve()
        self.log_path.unlink(missing_ok=True)
        self.bmp.unlink(missing_ok=True)
        env = dict(os.environ, SILVER_MENU_TEST="1")
        args = [str(exe), "-shell", "-data", str(game), "-skipintro", "-mute", "-scale", "1",
                "-shot", str(self.bmp), "-shot-at", str(SHOT_AT), "-quit", str(QUIT_AT), *extra]
        self.saved_log = None
        self.proc = hidden.popen(args, env=env, show=hidden.SW_SHOWMINNOACTIVE, cwd=exe.parent)
        self.driver = Driver(find_window(self.proc.pid))
        assert user32.IsIconic(self.driver.hwnd), "das Fenster sollte minimiert sein"
        assert user32.GetForegroundWindow() != self.driver.hwnd, "das Fenster sollte nicht vorn sein"

    def log(self):
        if self.saved_log is not None:  # der nächste Lauf überschreibt silver.log
            return self.saved_log
        try:
            return self.log_path.read_bytes().decode("utf-8", "replace")
        except OSError:
            return ""

    def wait_log(self, pattern, count=1, timeout=30.0):
        end = time.time() + timeout
        while time.time() < end:
            hits = re.findall(pattern, self.log())
            if len(hits) >= count:
                return hits
            if self.proc.poll() is not None:
                break
            time.sleep(0.1)
        raise RuntimeError(f"{self.name}: im Log nicht gefunden: {pattern} (mal {count})")

    def main_menu(self):
        time.sleep(1.0)
        self.driver.click(320, 353)  # der Titelfilm läuft auch mit -skipintro: der erste Klick überspringt ihn
        self.wait_log(r"Ablauf: Hauptmen")

    def new_game(self):
        self.main_menu()
        for _ in range(4):  # das Hauptmenü braucht einen Moment, bis es Klicks annimmt
            time.sleep(1.0)
            self.driver.click(320, 353)  # "Neues Spiel" im Hauptmenü (docs/module-ablauf.md)
            try:
                self.wait_log(r"Neues Spiel in", timeout=3.0)
                break
            except RuntimeError:
                continue
        self.wait_log(r"Neues Spiel in", timeout=1.0)
        time.sleep(2.0)

    def layout(self):
        """Letzte Trefferflächen aus dem Log: Fenster, Reiter, Zeilen als Listen (x, y, w, h)."""
        lines = re.findall(r"Internes Men\S* Fenster (.*)", self.log())
        if not lines:
            raise RuntimeError("keine Trefferflächen im Log")
        parts = re.match(r"(\S+) Reiter (.*) Zeilen ?(.*)", lines[-1])
        rects = lambda text: [tuple(int(v) for v in r.split(",")) for r in text.split()]
        return rects(parts.group(1))[0], rects(parts.group(2)), rects(parts.group(3))

    def finish(self):
        self.proc.wait(timeout=QUIT_AT + 40)
        assert self.bmp.exists(), f"{self.name}: kein Bild geschrieben"
        shutil.copy(self.log_path, self.bmp.with_suffix(".log"))
        self.saved_log = self.log_path.read_bytes().decode("utf-8", "replace")


def center(rect, fx=0.5):
    x, y, w, h = rect
    return int(x + w * fx), y + h // 2


OPEN_RE = r"Internes Men\S* ge\S*ffnet \(Takt (\d+), Spieltakt (-?\d+)\)"
CLOSE_RE = r"Internes Men\S* geschlossen \(Takt (\d+), Spieltakt (-?\d+)\)"
JUMP_RE = r"Teleporter: (\S+), equipment (\d)"


def scenario_open(run):
    run.new_game()
    d = run.driver
    d.tap(VK_F10, system=True)
    run.wait_log(OPEN_RE)
    d.tap(VK_DOWN)
    d.tap(VK_DOWN)
    d.tap(VK_RETURN)  # Zeile 2 "Pie menu closes"
    _, tabs, _ = run.layout()
    d.click(*center(tabs[1]))  # Reiter Graphics
    time.sleep(0.3)
    _, _, rows = run.layout()
    d.click(*center(rows[0], 0.75))  # Helligkeit einen Schritt vor
    d.click(*center(rows[2], 0.25))  # Zeile 2 wählen und schalten
    # Maus ruht über Zeile 1: die Zeile ist gewählt
    d.post(WM_MOUSEMOVE, 0, lparam((center(rows[1])[1] << 16) | center(rows[1])[0]))


def scenario_closed(run):
    run.new_game()
    d = run.driver
    d.tap(VK_F10, system=True)
    run.wait_log(OPEN_RE)
    _, tabs, _ = run.layout()
    d.click(*center(tabs[2]))
    d.tap(VK_ESCAPE)
    run.wait_log(CLOSE_RE)
    time.sleep(1.5)
    d.tap(VK_F10, system=True)
    run.wait_log(OPEN_RE, count=2)
    d.tap(VK_F10, system=True)  # F10 schließt auch
    run.wait_log(CLOSE_RE, count=2)


def scenario_jump(run):
    run.main_menu()
    d = run.driver
    time.sleep(1.0)
    d.tap(VK_F10, system=True)
    run.wait_log(OPEN_RE)
    d.tap(ord("Q"))  # der letzte Reiter: Teleporter
    d.tap(VK_RIGHT)  # Area: das zweite Gebiet
    for _ in range(3):
        d.tap(VK_DOWN)
    d.tap(VK_RETURN)  # Jump
    run.wait_log(JUMP_RE)
    time.sleep(1.5)
    d.tap(VK_F10, system=True)  # aus dem Raum: Reiter und Zeile (Jump) stehen noch
    run.wait_log(OPEN_RE, count=2)
    d.tap(VK_UP)
    d.tap(VK_UP)
    d.tap(VK_RIGHT)  # Room: der nächste Raum
    d.tap(VK_DOWN)
    d.tap(VK_LEFT)  # Equipment: Everything
    d.tap(VK_DOWN)
    d.tap(VK_RETURN)
    run.wait_log(JUMP_RE, count=2)
    time.sleep(1.5)
    d.tap(VK_F10, system=True)  # offen für das Bild
    run.wait_log(OPEN_RE, count=3)


def pixels(path):
    return Image.open(path).convert("RGB")


def differing_fraction(a, b, box):
    pa, pb = a.crop(box).tobytes(), b.crop(box).tobytes()  # RGB, drei Byte je Pixel
    total = len(pa) // 3
    return sum(1 for i in range(0, len(pa), 3) if pa[i:i + 3] != pb[i:i + 3]) / total


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--exe", type=Path, default=REPO / ".local/bin/silver.exe")
    ap.add_argument("--game", type=Path)
    ap.add_argument("--out-dir", type=Path, default=REPO / ".local/menu-smoke")
    ap.add_argument("--png", type=Path, help="das Bild mit offenem Menü zusätzlich als PNG dorthin")
    args = ap.parse_args()
    game = args.game or Path(json.loads((REPO / ".local/machine.json").read_text(encoding="utf-8"))["game_dir"])
    args.out_dir.mkdir(parents=True, exist_ok=True)
    problems = []

    def check(ok, text):
        print(("ok   " if ok else "FAIL ") + text)
        if not ok:
            problems.append(text)

    runs = {}
    for name, scenario in (("basis", lambda r: r.new_game()), ("offen", scenario_open), ("zu", scenario_closed)):
        run = Run(name, args.exe, game, args.out_dir)
        try:
            scenario(run)
            run.finish()
        finally:
            if run.proc.poll() is None:
                run.proc.kill()
        runs[name] = run
        print(f"{name}: Lauf zu Ende, Bild {run.bmp.name}")

    opened = runs["offen"]
    text = opened.log()
    check(len(re.findall(OPEN_RE, text)) == 1 and "Internes Men" in text, "offen: F10 hat das Menü geöffnet (Log)")
    panel, _, _ = opened.layout()
    x, y, w, h = panel
    box = (x, y, x + w, y + h)
    base, shown = pixels(runs["basis"].bmp), pixels(opened.bmp)
    inside = differing_fraction(base, shown, box)
    check(inside >= 0.9, f"offen: {inside:.1%} der Pixel im Menürechteck {w}x{h} unterscheiden sich vom Bild ohne Menü")

    closed = runs["zu"]
    ctext = closed.log()
    o = [(int(a), int(b)) for a, b in re.findall(OPEN_RE, ctext)]
    c = [(int(a), int(b)) for a, b in re.findall(CLOSE_RE, ctext)]
    check(len(o) == 2 and len(c) == 2, f"zu: zweimal geöffnet und geschlossen ({len(o)} und {len(c)})")
    if len(o) == 2 and len(c) == 2:
        check(o[0][1] == c[0][1] and o[1][1] == c[1][1],
              f"der Spieltakt steht, solange das Menü offen ist: {o[0][1]} bis {c[0][1]} und {o[1][1]} bis {c[1][1]}")
        check(o[0][1] > 0 and o[1][1] > c[0][1] and c[0][0] > o[0][0],
              f"dazwischen läuft das Spiel weiter (Spieltakt {c[0][1]} nach {o[1][1]})")
    ini, saves = (args.out_dir / "jump.ini").resolve(), (args.out_dir / "jump-saves").resolve()
    ini.write_text("[flow]\ncheats=yes\n", encoding="ascii")
    shutil.rmtree(saves, ignore_errors=True)
    saves.mkdir()
    jump = Run("sprung", args.exe, game, args.out_dir, ["-ini", str(ini), "-saves", str(saves)])
    try:
        scenario_jump(jump)
        jump.finish()
    finally:
        if jump.proc.poll() is None:
            jump.proc.kill()
    jumps = re.findall(JUMP_RE, jump.log())
    check(len(jumps) == 2 and jumps[0][0] != jumps[1][0] and [j[1] for j in jumps] == ["0", "2"],
          f"sprung: aus dem Hauptmenü und aus dem Raum, mit F10 als Systemtaste: {jumps}")
    check(not any(saves.iterdir()), "sprung: kein Spielstand geschrieben")
    pixels(jump.bmp).save(args.out_dir / "menu-teleporter.png")

    after = pixels(closed.bmp)
    left = differing_fraction(base, after, box)
    check(left < 0.1, f"zu: nach dem Schließen unterscheiden sich nur {left:.1%} der Pixel im Menürechteck vom Bild ohne Menü")

    if args.png:
        args.png.parent.mkdir(parents=True, exist_ok=True)
        shown.save(args.png)
        print(f"PNG: {args.png}")
    shown.save(args.out_dir / "menu-offen.png")
    after.save(args.out_dir / "menu-zu.png")
    print("Rauchlauf: " + ("alles in Ordnung" if not problems else f"{len(problems)} Fehler"))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
