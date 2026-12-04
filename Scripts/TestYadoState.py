"""State and movement regression cases. Run from the repo root on Windows."""
import re
from TestYadoField import replay


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def starts(log, move):
    return [int(f) for f in re.findall(rf"f=(\d+) begin move={move} ", log)]


def main():
    # Use the safe end of Field. Test entry separately from hold and expiry.
    for quick, duration in enumerate((84, 75, 63, 48)):
        keys = "".join(f"{n+1} O\n" for n in range(quick))
        log = replay(397, keys + "6 H\n22 L\n75 K\n390 P")
        entry, hold, exit_ = (starts(log, n)[0] for n in (151, 152, 153))
        check(hold-entry == duration and exit_-hold == 142, f"QS{quick}: {entry, hold, exit_}")
        check(not starts(log, 155) and "inspect move=0" in log, "Early K or stuck stance")
        check(log.count("Hunter.Glint burst=") == 2, "Glint rate mismatch")

    log = replay(315, "1 +J\n35 blur\n43 focus\n55 -J\n60 H\n90 L\n112 B\n130 I\n210 J\n211 L\n310 P")
    check(len(starts(log,101)) == 2 and len(starts(log,151)) == 1, "Stale hold/buffer")
    check("f=34 cancel move=101" in log and "f=111 cancel move=151" in log, "Lost cancel")
    check(not starts(log,152) and starts(log,10) and "inspect move=101" in log, "Stuck after dodge")

    log = replay(660, "2 +S\n95 P\n165 J\n167 -S\n230 P\n281 I\n330 P\n351 +W\n421 P\n521 P\n554 -W\n580 H")
    x = [float(n) for n in re.findall(r"inspect move=.*?xy=\(([^,]+)",log)]
    check(len(x)==5 and all(-23.72<n<-23.64 for n in x[:3]), "Through wall")
    check(5.6<x[4]-x[3]<5.8 and starts(log,104), "Rotation/run loop/return")

    log = replay(260, "1 O\n2 O\n3 H\n32 L\n112 Maps/BossArena.masset\n128 P\n142 H\n198 I")
    check("cancel move=152" in log and "restore move=0" in log and len(starts(log,104))==2,
          "Active stance transition")

    # Reach the actual transition volume on foot, correcting for -12 degree yaw.
    keys = "1 O\n1 +W\n" + "".join(f"{41+92*i} +D\n{66+92*i} -D\n" for i in range(12))
    log = replay(1380, keys+"1150 -W\n1200 H\n1370 P")
    check("restore move=0" in log and log.count("equipped move=0")==2, "Portal or possession")
    check(re.search(r"begin move=104 .*QS=1",log), "Ability/skill not restored")
    log = replay(665, "1 +W\n214 +A\n250 -A\n250 -W\n251 H\n286 L\n430 K\n463 O\n"
                      "465 O\n467 O\n489 L\n591 K\n635 Maps/BossArena.masset\n644 P\n649 K")
    check(re.search(r"restore move=0 .*Spirit=55 Yellow QS=3",log) and
          re.search(r"begin move=106 .*Spirit=40 Yellow QS=3",log), "Lost combat resources")
    print("Passed QS0-3, stance expiry, focus, equip, buffer, wall, recovery and portal.")


if __name__ == "__main__":
    main()
