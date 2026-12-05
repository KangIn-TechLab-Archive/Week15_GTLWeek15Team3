"""Prepare a private Hunter cache, then reload and sample it in a fresh Macaw process."""
import argparse
import array
import io
import wave
import csv
import json
import math
import os
from pathlib import Path
import subprocess

CONTENT = Path("GTLWeek15Team3Game/Content")
LS = "plw_LongSword_100_"
REQUIRED = (LS + "101", "plw_Hammer_100_105", LS + "147")
CLIPS = {LS + f"{i:03d}" for i in (*range(1, 14), *range(101, 110), 112, 147, *range(151, 156))}
CLIPS.update((*REQUIRED, "fbc_Damage_001_001", "plc_Damage_001_134"))
CLIPS.update(LS + str(n) for n in (128,136,138))
CLIPS.update(f"plw_Hammer_100_{i:03}" for i in (1,4,10,11,12,13,*range(101,121),134,136,138,140))
AUDIO = {"701037100", "428524109", "121212951", "12607224", "77872984", "862187805", "145204752", "1030101520", "183071894"}


def prepare_audio(cache, audio):
    for media, source in audio.items():
        path = cache / (media + ".wav")
        payload = source.read_bytes()
        if not path.exists():
            with path.open("xb") as f:
                f.write(payload)
        require(path.read_bytes() == payload, "Audio mismatch: " + media)
    # MCI cannot raise gain above unity or pitch-shift a cue.
    prepare_variant(audio["862187805"], cache / "YadoParry65G60.wav", .60, 4)
    prepare_variant(audio["12607224"], cache / "YadoThrust40.wav", 4.0, 0)


def prepare_variant(source, path, gain, semitones):
    with wave.open(str(source), "rb") as src:
        require(src.getsampwidth() == 2, "Expected PCM16")
        samples = array.array("h", src.readframes(src.getnframes()))
        result = io.BytesIO()
        with wave.open(result, "wb") as dst:
            dst.setparams(src.getparams())
            dst.setframerate(round(src.getframerate() * 2**(semitones/12)))
            dst.writeframes(array.array("h", (round(x * gain) for x in samples)).tobytes())
    if not path.exists():
        with path.open("xb") as f:
            f.write(result.getvalue())
    require(path.read_bytes() == result.getvalue(), "Unexpected audio cache: " + path.name)


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def check_private(path):
    rule = subprocess.check_output(["git", "check-ignore", "-v", str(path / "Hunter.masset")])
    require(rule.startswith(b".gitignore:"), "Missing shared cache exclusion")
    require(not subprocess.check_output(["git", "ls-files", "--", str(path)]), "Tracked cache entries")


def rows(hack, table):
    with (hack / "handoff5" / (table + ".csv")).open(encoding="utf-8-sig", newline="") as f:
        yield from csv.DictReader(f)


def notifies(hack):
    # One event per weapon sound. 151 has a second sheathe candidate at 50f.
    choices = {3252258451: "Swing", 69849301: "SpiritSwing", 2743954195: "Sheathe"}
    for row in rows(hack, "sound_keys"):
        clip = row["motion"]
        if clip not in CLIPS or not clip.startswith(LS):
            continue
        frame = int(float(row["frame"]))
        if clip == LS + "151" and frame == 50:
            continue
        for event in json.loads(row["event_candidates"]):
            if event in choices:
                yield clip, "Hunter." + choices[event], frame
                break
    for row in rows(hack, "effect_keys"):
        if row["motion"] == LS + "151" and row["provider_element"] in ("50-200", "50-201"):
            yield row["motion"], "Hunter.Glint", int(float(row["start_f"]))


def verify(output, hack, clips, expected):
    require({"Burst P_Contact", "Burst P_Glint", "Burst P_Counter", "Prop Ham054",
             "Prop LS_Swd015", "Prop LS_Saya015"} <= set(output.splitlines()),
            "Incomplete validation output. Rebuild MacawGame.")
    times, samples, events = {}, {k: [] for k in clips}, []
    for line in output.splitlines():
        if line.startswith(("Hunter ", "Prop ", "Burst ")):
            print(line)
        elif line.startswith("Clip "):
            _, name, t = line.split()
            times[name] = float(t)
        elif line.startswith("Notify "):
            _, name, event, t = line.split()
            events.append((name, event, round(float(t)*60, 6)))
        elif line.startswith("Sample "):
            _, name, index, x, y, z = line.split()
            require(int(index) == len(samples[name]), name + " missing frame")
            samples[name].append(tuple(map(float, (x, y, z))))
    require(sorted(events) == sorted(expected), f"Notify mismatch: {set(events) ^ set(expected)}")
    reference = {}
    for row in rows(hack, "root60"):
        name = row["motion"]
        if name in clips:
            track = reference.setdefault(name, [])
            require(int(row["frame"]) == len(track), name + " missing reference frame")
            track.append(tuple(float(row[k]) for k in ("dx_m", "dy_m", "dz_m")))
    require(set(REQUIRED) <= reference.keys(), "Incomplete reference")
    for name, row in clips.items():
        length = times[name]
        dt = abs(length - float(row["sdk_s"]))
        track = samples[name]
        require(dt <= 1/60 + 1e-10 and len(track) == round(length*60)+1, name + " duration mismatch")
        require(all(math.isfinite(v) for p in track for v in p), name + " invalid Cog")
        peak = max(math.hypot(*p) for p in track)
        if name in reference:
            target = reference[name]
            require(len(track) == len(target), name + " key count mismatch")
            error = max(math.dist(a, b) for a, b in zip(track, target))
            label = "sample"
        else:
            target = tuple(float(row[k]) for k in ("dx_m", "dy_m", "dz_m"))
            error = math.dist(track[-1], target)
            label = "endpoint"
        print(f"{name} n={len(track)} length={length:.8f}s dt={dt:.3g}s {label}_error={error:.9f}m "
              f"peak={peak:.6f}m endY={track[-1][1]:.6f}m")
        require(error <= 0.01, name + " position error > 1cm")
        if name == LS + "147":
            require(abs(peak-3.487) <= 0.01 and abs(track[-1][1]+0.555) <= 0.01, name + " trajectory mismatch")
    print(f"Verified {len(clips)} clips ({len(reference)} with root60), {len(events)} notifies and {len(AUDIO)} WAVs.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--hack", type=Path, default=Path("../Hack"))
    parser.add_argument("--exe", type=Path, default=Path("Binaries/Release/GameRuntime/HunterAssets.exe"))
    parser.add_argument("--cache", choices=("LocalHunter", "LocalHunterV2"),
                        default=os.getenv("MACAW_HUNTER_CACHE") or "LocalHunter")
    args = parser.parse_args()
    cache = CONTENT / args.cache
    check_private(cache)
    hack = args.hack.resolve(strict=True)
    clips = {r["motion"]: r for r in rows(hack, "motion_setup") if r["motion"] in CLIPS}
    audio = {r["media"]: hack / r["wav"] for r in rows(hack, "audio") if r["media"] in AUDIO}
    require(clips.keys() == CLIPS and audio.keys() == AUDIO, "Incomplete handoff5")
    events = sorted(set(notifies(hack)))
    manifest = [("notify", name, event, str(frame)) for name, event, frame in events]
    for row in rows(hack, "slots"):
        colors = json.loads(row["color_candidates_sRGB"])
        if colors:
            manifest.append(("color", row["slot"], colors[0]))
    models = ("ready/Hunter.fbx", "fbx/LS_Swd015.fbx", "fbx/LS_Saya015.fbx", "fbx/Ham054.fbx")
    manifest.extend(("model", Path(path).stem, path) for path in models)
    manifest.extend(("clip", name, row["fbx"]) for name, row in clips.items())

    def run(mode):
        return subprocess.check_output([args.exe.resolve(strict=True), "--hunter-assets", mode, args.cache, hack],
                                       input="\n".join(" ".join(row) for row in manifest),
                                       encoding="utf-8", errors="replace")

    if not cache.exists():
        for kind, name, path, *_ in manifest:
            if kind != "notify":
                require((hack / path).is_file(), "Missing " + path)
        for source in audio.values():
            require(source.is_file(), str(source))
        run("import")
    prepare_audio(cache, audio)
    if any(not (cache / (name+".masset")).exists() for name in clips):
        run("extend")
    verify(run("verify"), hack, clips, events)
    death = json.loads((hack / "handoff5/death134/setup134.json").read_text(encoding="utf-8"))
    values = list(death["mesh_lift_m"])
    require(len(values) == 215 and death["fps"] == 60, "Unexpected death track")
    for name in ("LS_Swd015", "LS_Saya015", "Ham054"):
        prop = death["props"][name]
        require(prop["rotation_matrix"] == [[1,0,0],[0,1,0],[0,0,1]], "Unexpected prop rotation")
        values.extend(prop["local_origin_m"])
    path = cache / "Death134.dat"
    payload = "\n".join(map(str, values))
    if not path.exists():
        with path.open("x", encoding="ascii") as f:
            f.write(payload)
    require(path.read_text(encoding="ascii") == payload, "Death calibration mismatch")


if __name__ == "__main__":
    main()
