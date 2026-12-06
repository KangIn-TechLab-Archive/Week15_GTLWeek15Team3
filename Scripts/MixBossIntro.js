// Pre-mixes the 34 s BossIntro soundtrack (Content/Audio/BossIntro/BossIntro.wav, 48 kHz stereo, played from 0 s):
// Malenia's six lines with a light hall tail, corridor and vault ambience, the great doors, the Hunter's steps and
// Malenia's armoured footfalls. Every cue time follows the animation in Scripts/GenerateBossIntro.js / BossIntro.lua.
//
// Sources (staged locally, not committed; see Content/Audio/BossIntro/Credits.md):
//   Intermediate/BossIntroAudio/1-6.wav            Malenia's lines (game voice files)
//   Intermediate/BossIntroAudio/door/*.wav         qubodup door set (CC0), converted from FLAC
//   Intermediate/FieldIntroAudio/*.wav              CC0 cues shared with the field intro (boom, footsteps, rustle)
//   <MaleniaSound>/01_Character/WAV/*.wav           Malenia's walk footfall events (game files)
// Run from the repository root: node Scripts/MixBossIntro.js [MaleniaSoundDir]
"use strict";
const fs = require("node:fs");
const path = require("node:path");
const voiceDir = "Intermediate/BossIntroAudio";
const fieldDir = "Intermediate/FieldIntroAudio";
const malenia = process.argv[2] || "C:/Program Files (x86)/Steam/steamapps/common/ELDEN RING/Game/asset/Malenia/Malenia_Sound";
const out = "GTLWeek15Team3Game/Content/Audio/BossIntro/BossIntro.wav";
const rate = 48000, duration = 33.9;
const left = new Float32Array(Math.round(rate * duration)), right = new Float32Array(left.length);
const sampleTime = s => Math.round(rate * s);
let seed = 20261207;
const noise = () => { seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0; return seed / 2147483648 - 1; };
const clamp = (v, lo = 0, hi = 1) => Math.min(hi, Math.max(lo, v));
const smooth = v => { const t = clamp(v); return t * t * (3 - 2 * t); };
const ramp = (t, a, b) => smooth((t - a) / (b - a));

function add(index, sample, pan = 0) {
    if (index < 0 || index >= left.length) return;
    left[index] += sample * Math.sqrt((1 - pan) * .5);
    right[index] += sample * Math.sqrt((1 + pan) * .5);
}
const cache = new Map();
function readWav(file) {
    if (cache.has(file)) return cache.get(file);
    const data = fs.readFileSync(file);
    if (data.toString("ascii", 0, 4) !== "RIFF" || data.toString("ascii", 8, 12) !== "WAVE") throw Error(file + " is not a wave.");
    let format, pcm;
    for (let i = 12; i + 8 <= data.length;) {
        const tag = data.toString("ascii", i, i + 4), length = data.readUInt32LE(i + 4);
        if (tag === "fmt ") format = data.subarray(i + 8, i + 8 + length);
        if (tag === "data") pcm = data.subarray(i + 8, i + 8 + length);
        i += 8 + length + (length % 2);
    }
    const channels = format.readUInt16LE(2), hz = format.readUInt32LE(4), bits = format.readUInt16LE(14);
    if (format.readUInt16LE(0) !== 1 || bits !== 16) throw Error(file + ": expected 16-bit PCM.");
    const values = new Float32Array(pcm.length / (2 * channels));
    for (let f = 0; f < values.length; f++) {
        let sum = 0;
        for (let c = 0; c < channels; c++) sum += pcm.readInt16LE((f * channels + c) * 2);
        values[f] = sum / channels / 32768;
    }
    const wav = {values, hz};
    cache.set(file, wav);
    return wav;
}
const peakPosition = wav => { let p = 0; wav.values.forEach((v, i) => { if (Math.abs(v) > Math.abs(wav.values[p])) p = i; }); return p / wav.hz; };
// Plays [from, from + length) of a source at `at`, resampled by `pitch`, one-pole low-passed by `cutoff` (1 = open).
function excerpt(wav, at, from, length, gain, pan = 0, pitch = 1, cutoff = 1, attack = .006, release = .05) {
    const n = Math.floor(rate * length), step = wav.hz / rate * pitch, start = sampleTime(at);
    let low = 0;
    for (let i = 0; i < n; i++) {
        const pos = from * wav.hz + i * step, k = Math.floor(pos);
        if (k >= wav.values.length - 1) break;
        if (k < 0) continue;
        low += (wav.values[k] + (wav.values[k + 1] - wav.values[k]) * (pos - k) - low) * cutoff;
        add(start + i, low * gain * Math.min(1, i / (rate * attack), (n - i) / (rate * release)), pan);
    }
}
// A small stone-hall tail: a few delayed, darker copies of a cue.
function hall(wav, at, from, length, gain, pan, pitch = 1) {
    [[.061, .30, .5, .22], [.113, .22, -.45, .16], [.187, .15, .35, .12], [.271, .10, -.25, .09], [.39, .065, .1, .07]]
        .forEach(([d, g, p, c]) => excerpt(wav, at + d, from, length + .3, gain * g, clamp(pan + p, -1, 1), pitch, c, .02, .3));
}

// ---------------------------------------------------------------- timing shared with the animation
// Door swing (GenerateBossIntro.js doorKeys; the right leaf trails 0.09 s at 0.965 of the angle).
const doorKeys = [[1.4, 0], [1.6, .6], [1.78, 3.0], [1.9, 2.5], [2.2, 3.3], [2.6, 7.5], [3.0, 15], [3.4, 26], [3.8, 39],
    [4.3, 54], [4.8, 65.5], [5.3, 72.5], [5.8, 76.3], [6.3, 77.2], [6.8, 76.7], [7.0, 76.8]];
function doorCurve(t) {
    if (t <= doorKeys[0][0]) return 0;
    if (t >= doorKeys[doorKeys.length - 1][0]) return doorKeys[doorKeys.length - 1][1];
    let i = 0; while (doorKeys[i + 1][0] < t) i++;
    const k = j => doorKeys[clamp(j, 0, doorKeys.length - 1)];
    const [t1, p1] = k(i), [t2, p2] = k(i + 1), p0 = k(i - 1)[1], p3 = k(i + 2)[1];
    const u = (t - t1) / (t2 - t1), u2 = u * u, u3 = u2 * u;
    return .5 * (2 * p1 + (p2 - p0) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u2 + (3 * p1 - p0 - 3 * p2 + p3) * u3);
}
const doorSpeed = (t, lag = 0) => Math.abs(doorCurve(t - lag + .01) - doorCurve(t - lag - .01)) / .02;   // degrees per second
// Hunter jog (BossIntro.lua AnimateDoor): clip = 0.25 + distance / 4.31, footfalls every 0.41665 clip s (FieldIntro gait).
const WalkStart = 4.3, WalkSpeed = 1.8;
const jogDistance = e => e < .5 ? WalkSpeed * e * e : WalkSpeed * (e - .25);
// Malenia walk (BossIntro.lua BossDistance): clip = distance / stride; her walk events fire at clip 0.10 and 0.93 of 1.733 s.
const BossFrom = 11.37, BossTo = 6.0, BossWalk = [13.0, 21.67], BossStride = 1.79 / 1.7333, BossCycle = 1.7333;
function bossDistance(t) {
    const u = clamp((t - BossWalk[0]) / (BossWalk[1] - BossWalk[0]));
    const s = u < .75 ? u / .875 : (.75 + (u - .75) * (2 - (u - .75) / .25) / 2) / .875;
    return (BossFrom - BossTo) * s;
}
// Times at which clip(t) passes a phase of a looping clip.
function crossings(clipAt, from, to, cycle, phases) {
    const hits = [];
    for (let t = from, prev = clipAt(from); t < to; t += .001) {
        const now = clipAt(t + .001);
        for (const p of phases) {
            const a = Math.floor((prev - p) / cycle), b = Math.floor((now - p) / cycle);
            if (b > a) hits.push(+(t + .001).toFixed(3));
        }
        prev = now;
    }
    return hits;
}

// ---------------------------------------------------------------- ambience
// Cut 1 corridor: a cold draught that brightens into a rush of air as the doors part. Cuts 2-3: the vault's low room tone.
{
    let air = 0, deep = 0, hiss = 0, drift = 0, gap = 0;
    for (let i = 0; i < left.length; i++) {
        const t = i / rate, g = noise();
        air += .04 * (g - air); deep += .0015 * (g - deep); hiss += .2 * (g - hiss); drift += .003 * (noise() - drift);
        gap += .09 * (noise() - gap);
        const gust = .7 + .25 * Math.sin(1.7 * t) + .15 * Math.sin(4.1 * t + 1);
        const open = clamp(doorCurve(t) / 70);
        const corridor = (1 - ramp(t, 6.4, 7.0)) * ramp(t, 0, .8);
        const vault = ramp(t, 7.0, 7.7) * (1 - ramp(t, 33.35, 33.9));
        // draught + the rush through the gap (band-limited noise that opens up with the leaves)
        const draught = (air * .30 + deep * 1.5 + drift * .2) * gust * (1 + 1.6 * open);
        const rush = (gap - air) * .11 * Math.sin(Math.PI * clamp(open * 1.25));
        add(i, (draught + rush) * corridor, .25 * Math.sin(.5 * t));
        // vault: deep rumble, faint high air and a slow, barely-there drone
        const room = deep * 2.1 * (.8 + .2 * Math.sin(.31 * t)) + (hiss - air) * .012;
        const drone = (.012 * Math.sin(2 * Math.PI * 43.6 * t) + .008 * Math.sin(2 * Math.PI * 65.4 * t + .6 * Math.sin(.4 * t))) * (.7 + .3 * Math.sin(.23 * t));
        add(i, (room + drone) * vault * (t < 13 ? 1 : .8), .2 * Math.sin(.13 * t + 2));
    }
}
// ---------------------------------------------------------------- the great doors (cut 1)
// No creaks: a stone-and-iron weight. Two deep booms as the latch gives and the leaves break free ("ku-kung"), a low
// rumbling grind that swells with the leaves' angular speed, and a final heavy settle as they run out of momentum.
{
    const boom = readWav(path.join(fieldDir, "dull_explosion.wav")), knock = readWav(path.join(voiceDir, "door/DoorClose03.wav"));
    const boomPeak = peakPosition(boom), knockPeak = peakPosition(knock);
    const sub = (at, freq, drop, decay, gain) => {   // pitched-down body thump
        for (let i = 0; i < sampleTime(1.2); i++) {
            const r = i / rate;
            add(sampleTime(at) + i, Math.sin(2 * Math.PI * (freq - drop * r) * r) * Math.exp(-r * decay) * smooth(r / .006) * gain, 0);
        }
    };
    const impact = (at, gain, pitch) => {
        excerpt(boom, at - .03, Math.max(0, boomPeak - .03), 1.6, .55 * gain, -.1, pitch, .18, .003, .6);
        excerpt(knock, at, Math.max(0, knockPeak - .005), .5, .32 * gain, .1, .38, .25, .002, .2);
        hall(boom, at - .03, Math.max(0, boomPeak - .03), 1.4, .45 * gain, 0, pitch);
        sub(at, 46, 16, 4.5, .26 * gain);
    };
    impact(1.78, 1.0, .62);     // the latch: ku-
    impact(2.12, .85, .52);     // -kung: the leaves break free
    impact(5.85, .55, .48);     // settling at the end of the swing
    // the swing itself: a very low grind and sub rumble with a slow judder, driven by the leaves' speed
    let grind = 0, body = 0, grit = 0;
    for (let i = sampleTime(1.9); i < sampleTime(7.0); i++) {
        const t = i / rate, level = clamp((doorSpeed(t) + doorSpeed(t, .09)) / 50) ** .7;
        grind += .004 * (noise() - grind); body += .0009 * (noise() - body); grit += .03 * (noise() - grit);
        const judder = .75 + .25 * Math.sin(2 * Math.PI * 5.3 * t + 1.5 * Math.sin(2 * Math.PI * .7 * t));
        const rumble = Math.sin(2 * Math.PI * 31 * t + 2 * Math.sin(2 * Math.PI * 1.3 * t)) * .05;
        add(i, (grind * 3.2 * judder + body * 6 + grit * .025 * judder + rumble) * .7 * level * (1 - ramp(t, 6.4, 7.0)), .15 * Math.sin(2 * t));
    }
}

// ---------------------------------------------------------------- the Hunter (cut 1)
{
    const steps = readWav(path.join(fieldDir, "snd_footsteps1.wav")), rustle = readWav(path.join(fieldDir, "rustling_of_the_weeds.wav"));
    const stepPeak = peakPosition(steps);
    const step = (at, gain, pan, pitch) => {
        excerpt(steps, at - .05, Math.max(0, stepPeak - .05), .3, gain, pan, pitch, .7);
        hall(steps, at - .05, Math.max(0, stepPeak - .05), .25, gain * .7, pan, pitch);
        excerpt(rustle, at - .02, .1 + .2 * Math.abs(noise()), .22, gain * .18, -pan, .9, .4);   // coat and gear
    };
    excerpt(rustle, .55, .05, .5, .06, .1, .8, .3, .05, .2);          // hands come up to the leaves
    step(1.80, .30, .05, .78);                                         // braced foot skids with the latch
    step(2.62, .34, -.05, .82);                                        // half step into the door
    excerpt(steps, 2.3, Math.max(0, stepPeak - .02), .6, .05, 0, .5, .2, .1, .3);   // scuff under the drive
    // Jog: footfalls where the clip passes 0.25 + k * 0.41665 (k >= 1); he runs away from the camera into the light.
    const falls = crossings(t => .25 + jogDistance(Math.max(0, t - WalkStart)) / 4.31, WalkStart + .05, 7.0, .41665, [.25]);
    falls.forEach((at, k) => step(at, .40 - .07 * k, k % 2 ? .08 : -.08, .9));
    step(WalkStart + .12, .2, .05, .95);                               // push-off
}

// ---------------------------------------------------------------- Malenia's armoured walk (cut 3)
{
    const dir = path.join(malenia, "01_Character/WAV");
    const metal = ["118608398", "461669997", "482414468", "833147178"].map(id => readWav(path.join(dir, id + ".wav")));    // Play_c212001000
    const plate = ["354898589", "694297753", "857823931", "1054409245"].map(id => readWav(path.join(dir, id + ".wav")));   // Play_c212011000
    const cloth = ["258395328", "270331103", "402679910", "592823647"].map(id => readWav(path.join(dir, id + ".wav")));    // Play_c212008000
    const clip = t => bossDistance(t) / BossStride;
    const falls = crossings(clip, BossWalk[0] - .01, BossWalk[1] + .5, BossCycle, [.10, .93]);
    falls.forEach((at, k) => {
        const near = .65 + .35 * bossDistance(at) / (BossFrom - BossTo);   // louder as she nears the camera
        const pan = k % 2 ? .07 : -.07;
        excerpt(metal[k % 4], at, 0, .8, .5 * near, pan, 1, 1, .002, .15);
        excerpt(plate[(k + 1) % 4], at, 0, .75, .38 * near, -pan, 1, 1, .002, .15);
        hall(metal[k % 4], at, 0, .6, .5 * near, pan);
    });
    // the movement layer the walk fires at the start of each loop
    crossings(clip, BossWalk[0] - .01, BossWalk[1], BossCycle, [0]).concat([BossWalk[0]])
        .forEach((at, k) => excerpt(cloth[k % 4], at, 0, 2.0, .16, .0, 1, .6, .05, .4));
    console.log("Malenia footfalls:", falls.map(t => t.toFixed(2)).join(" "));
}

// ---------------------------------------------------------------- voice
const Lines = [[1, 11.2], [2, 13.9], [3, 19.0], [4, 23.2], [5, 25.8], [6, 30.3]];   // [clip, start seconds]; subtitles in BossIntro.lua
for (const [line, at] of Lines) {
    const wav = readWav(path.join(voiceDir, line + ".wav")), length = wav.values.length / wav.hz;
    excerpt(wav, at, 0, length, .92, 0, 1, 1, .001, .02);
    hall(wav, at, 0, length, .38, 0);
}

// ---------------------------------------------------------------- master
let peak = 0;
for (let i = 0; i < left.length; i++) {
    const fade = smooth((left.length - 1 - i) / sampleTime(.05));
    left[i] *= fade; right[i] *= fade;
    peak = Math.max(peak, Math.abs(left[i]), Math.abs(right[i]));
}
const master = .89 / peak;
const pcm = Buffer.alloc(44 + left.length * 4);
pcm.write("RIFF"); pcm.writeUInt32LE(pcm.length - 8, 4); pcm.write("WAVEfmt ", 8);
pcm.writeUInt32LE(16, 16); pcm.writeUInt16LE(1, 20); pcm.writeUInt16LE(2, 22);
pcm.writeUInt32LE(rate, 24); pcm.writeUInt32LE(rate * 4, 28); pcm.writeUInt16LE(4, 32); pcm.writeUInt16LE(16, 34);
pcm.write("data", 36); pcm.writeUInt32LE(left.length * 4, 40);
for (let i = 0; i < left.length; i++) {
    pcm.writeInt16LE(Math.round(left[i] * master * 32767), 44 + i * 4);
    pcm.writeInt16LE(Math.round(right[i] * master * 32767), 46 + i * 4);
}
fs.mkdirSync(path.dirname(out), {recursive: true});
fs.writeFileSync(out, pcm);
console.log(`Wrote ${out}: ${duration} s stereo, peak ${(peak * master).toFixed(3)}, master ${master.toFixed(2)}.`);
