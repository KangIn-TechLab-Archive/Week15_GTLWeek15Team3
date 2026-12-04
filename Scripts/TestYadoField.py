"""Run deterministic keyboard replays against the six real Field enemies."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

PROJECT = Path("GTLWeek15Team3Game/GTLWeek15Team3Game.mproject")
GAME = Path("Binaries/Release/GameRuntime/MacawGame.exe")


def replay(total, keys, scene="Field"):
    env = os.environ.copy()
    env.pop("MACAW_HUNTER_PREVIEW", None)
    env["MACAW_SCENE"] = f"Maps/{scene}.masset"
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / f"{scene}_{Path(tmp).name}.txt"
        path.write_text(str(total) + "\n" + keys, encoding="ascii")
        env["MACAW_REPLAY"] = str(path)
        with subprocess.Popen([GAME, "--project", PROJECT], env=env, startupinfo=startup) as process:
            try:
                code = process.wait(timeout=120)
            except subprocess.TimeoutExpired:
                process.kill()
                raise
            if code:
                raise RuntimeError(f"{scene} replay exited with {code}")
    log = max(Path("Log").glob(f"runtime_*_{process.pid}.txt"), key=lambda p: p.stat().st_mtime)
    print(log)
    return log.read_text(encoding="utf-8", errors="replace")


def expect(log, pattern, count=None):
    matches = re.findall(pattern, log)
    if not matches or count is not None and len(matches) != count:
        raise AssertionError(f"Expected {pattern!r}, got {len(matches)} occurrences")


def encounter(total, actions, turn=214):
    # Start at FieldEntry. Turn towards the first grave and thrust.
    keys = f"1 +W\n{turn} +A\n250 -A\n250 -W\n251 RMB\n" + actions
    log = replay(total, keys)
    expect(log, r"ready OssuaryWraith\d+", 6)
    damage = re.findall(r"f=(\d+) BlockoutPlayer -> OssuaryWraith", log)
    contact = re.findall(r"f=(\d+) Hunter.Contact burst=1", log)
    defended = re.findall(r"f=(\d+) OssuaryWraith\d+ contact pulse=1 defended=true", log)
    counter = re.findall(r"f=(\d+) Hunter.Counter burst=1", log)
    if damage != contact or defended != counter:
        raise AssertionError("Damage/defense and contact/counter bursts disagree")
    for cue, before, after, loops in re.findall(
        r"Hunter\.(\w+) burst=\d+ voices=(\d+)->(\d+) loops=(\d+)", log
    ):
        audible = cue in ("Swing", "SpiritSwing", "Sheathe", "Contact")
        if int(loops) or int(after) != min(16, int(before) + audible):
            raise AssertionError(f"Unexpected audio/loop state for {cue}")
    return log


def main():
    combo = encounter(770, "290 J\n335 J\n401 K\n466 K\n514 K\n617 K")
    for move, spirit in ((104, 25), (105, 50), (102, 75), (106, 60), (107, 45), (108, 30)):
        expect(combo, f" hit move={move} .*Spirit={spirit} ", 1)
    expect(combo, r" begin move=109 .*Spirit=15 ", 1)
    expect(combo, r"OssuaryWraith01 head damage=")
    expect(combo, r"OssuaryWraith01 body damage=\d+ hp=0", 1)
    expect(combo, r"OssuaryWraith01 resumed")

    # Earn 75 from the first wraith, cross the hall and spend 60 on the second.
    finish = encounter(930, "290 LMB\n335 LMB\n440 +D\n584 MB4\n601 -D\n649 MB4\n697 MB4\n798 MB4")
    for move, spirit in ((106, 60), (107, 45), (108, 30), (109, 15)):
        expect(finish, f" begin move={move} .*Spirit={spirit} ", 1)
    expect(finish, r" hit move=108 .*strike=0 ", 1)
    expect(finish, r" hit move=108 .*strike=1 ", 1)
    expect(finish, r"OssuaryWraith02 body damage=26 hp=0", 1)
    expect(finish, r" hit move=109 .*Spirit=15 White", 1)

    # The opponent commits to its heading. Aim the return cut with D.
    setup = "330 +W\n333 -W\n336 H\n"
    hit = encounter(520, setup + "379 +MB4\n381 +D\n381 RMB\n382 -MB4\n382 -D\n469 MB4")
    expect(hit, r" counter move=147 .*HP=150 Spirit=0 ", 1)
    expect(hit, r" hit move=147 .*HP=150 Spirit=100 ", 1)
    expect(hit, r" hit move=109 .*Spirit=85 White", 1)
    miss = encounter(520, setup + "381 U")
    expect(miss, r"end move=147 .*Spirit=0 .*147 COUNTER / MISS", 1)
    if "begin move=109" in miss:
        raise AssertionError("Unexpected automatic roundslash")
    fail = encounter(610, "340 H\n376 U\n590 J")
    expect(fail, r"end move=147 .*Spirit=0 .*147 FAIL / HIT", 1)
    expect(fail, r"recover move=0 .*HP=141 ")
    expect(fail, r"begin move=101 .*HP=141 ")

    iai = encounter(890, "284 +Space\n286 MB4\n287 -Space\n430 MB4\n463 O\n465 O\n467 O\n489 L\n591 K\n650 L\n709 K\n890 P")
    for color in ("White", "Yellow", "Red"):
        expect(iai, rf"counter move=155 .*HP=150 Spirit=\d+ {color} ", 1)
    expect(iai, r"end move=155 .*155 COUNTER / MISS #63", 1)
    expect(iai, r"end move=155 .*155 COUNTER / HIT #63", 2)
    expect(iai, r"inspect move=0 .*HP=150 Spirit=85 Red QS=3")
    expect(iai, r"Hunter.Glint burst=1", 6)
    expect(iai, r"Hunter.Sheathe burst=0", 3)
    early = encounter(535, "286 L\n380 K", turn=195)
    expect(early, r"cancel move=155 .*155 FAIL / HIT #62", 1)
    expect(early, r"recover move=0 .*HP=141")
    if "begin move=154" in early:
        raise AssertionError("Iai failure played motion 154")

    draw = encounter(3151, "286 L\n408 LMB\n1045 P\n3150 J\n3151 P")
    expect(draw, r"hit move=154 .*Spirit=25 ")
    expect(draw, r"inspect move=0 .*Spirit=75 ")
    expect(draw, r"inspect move=0 .*HP=0 Spirit=0 None .*DEAD")
    fade = replay(160, "1 +LMB\n3 RMB\n4 -LMB\n67 Space\n140 P")
    expect(fade, r"begin move=103 ", 1)
    expect(fade, r"begin move=10 ", 1)
    print("Field PASS: mouse chords, combo, spirit, three colors, both counters, damage, recovery, death, cues")


if __name__ == "__main__":
    main()
