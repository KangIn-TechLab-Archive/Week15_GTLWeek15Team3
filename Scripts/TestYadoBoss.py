"""Replay real DevLevel AI swings. No simulated hit, teleport or resource grant."""
import re
from TestYadoField import expect, replay

SHEATH = "1 +W\n76 H\n77 -W\n106 L\n"
THRUST = "1 +W\n119 J\n120 -W\n192 +A\n192 H\n193 -A\n"


def battle(frames, keys, *results):
    log = replay(frames, keys, "DevLevel")
    expect(log, r"ready Malenia", 1)
    for result in results:
        expect(log, result, 1)
    for damage, cue in ((r"PlayerDummy -> Malenia", "Contact"),
                        (r"Malenia contact pulse=\d+ defended=true", "Counter")):
        frames = re.findall(r"f=(\d+) " + damage, log)
        bursts = re.findall(r"f=(\d+) Hunter\." + cue + r" burst=1", log)
        if frames != bursts:
            raise AssertionError(f"{cue} frames {bursts} differ from resolved frames {frames}")
    return log


def main():
    # Two consecutive counters. Let 147 end without requesting the follow-up.
    log = battle(850, SHEATH + "225 K\n656 +S\n656 H\n657 -S\n710 U",
                 r"end move=155 .*HP=150 Spirit=30 White .*155 COUNTER / HIT #63",
                 r"end move=147 .*HP=150 Spirit=100 White .*147 COUNTER / HIT")
    if "begin move=109 " in log:
        raise AssertionError("Unrequested roundslash")
    # Recenter, then angle the return cut away. Defense alone must not refill.
    battle(850, SHEATH + "225 K\n656 +S\n656 H\n657 -S\n708 T\n"
           "710 +S\n710 +D\n710 U\n711 -S\n711 -D",
           r"end move=147 .*Spirit=0 White .*147 COUNTER / MISS")

    battle(350, SHEATH + "225 +S\n225 K\n226 -S",
           r"end move=155 .*HP=150 Spirit=0 White .*155 COUNTER / MISS #63")
    battle(330, SHEATH + "201 K",
           r"end move=155 .*Spirit=0 None .*155 FAIL / HIT #62")

    # Guard the first strike. Re-equip and step into the same attack's second strike.
    battle(305, SHEATH + "225 +S\n225 K\n231 B\n254 -S",
           r"Malenia contact pulse=1 defended=true",
           r"Malenia contact pulse=2 defended=false",
           r"Malenia -> PlayerDummy player damage=18 hp=132",
           r" recover move=0 .*HP=132")

    battle(450, THRUST + "230 U\n318 K",
           r"hit move=104 .*Spirit=25 None", r"counter move=147 .*Spirit=0 None",
           r"end move=147 .*Spirit=100 None .*147 COUNTER / HIT",
           r"hit move=109 .*Spirit=85 White")
    battle(380, THRUST + "243 +W\n243 U\n244 -W",
           r"hit move=104 .*Spirit=25 None",
           r"end move=147 .*Spirit=0 None .*147 FAIL / HIT")
    print("PASS DevLevel Malenia")


if __name__ == "__main__":
    main()
