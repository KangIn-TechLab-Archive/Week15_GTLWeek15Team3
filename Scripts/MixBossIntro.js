// Lays Malenia's six intro lines (Intermediate/BossIntroAudio/1-6.wav, mono 48 kHz) onto one track at the times
// Scripts/BossIntro.lua shows their subtitles, and writes Content/Audio/BossIntro/BossIntro.wav (played from 0 s).
// The clips are the game's own voice files, staged locally; they are not committed.
const fs = require("node:fs");
const path = require("node:path");
const source = "Intermediate/BossIntroAudio";
const out = "GTLWeek15Team3Game/Content/Audio/BossIntro/BossIntro.wav";
const Lines = [[1, 11.2], [2, 13.9], [3, 19.0], [4, 23.2], [5, 25.8], [6, 30.3]];   // [clip, start seconds]
const Duration = 33.6, Rate = 48000, Gain = 0.9;

function readWav(file) {
    const data = fs.readFileSync(path.join(source, file));
    if (data.toString("ascii", 0, 4) !== "RIFF" || data.toString("ascii", 8, 12) !== "WAVE") throw Error(file + " is not a wave.");
    let format, pcm;
    for (let i = 12; i + 8 <= data.length;) {
        const tag = data.toString("ascii", i, i + 4), length = data.readUInt32LE(i + 4);
        if (tag === "fmt ") format = data.subarray(i + 8, i + 8 + length);
        if (tag === "data") pcm = data.subarray(i + 8, i + 8 + length);
        i += 8 + length + (length % 2);
    }
    const channels = format.readUInt16LE(2), hz = format.readUInt32LE(4), bits = format.readUInt16LE(14);
    if (format.readUInt16LE(0) !== 1 || bits !== 16 || hz !== Rate) throw Error(`${file}: expected 16-bit PCM at ${Rate} Hz.`);
    const frames = pcm.length / (2 * channels), samples = new Float32Array(frames);
    for (let f = 0; f < frames; f++) {
        let sum = 0;
        for (let c = 0; c < channels; c++) sum += pcm.readInt16LE((f * channels + c) * 2);
        samples[f] = sum / channels / 32768;
    }
    return samples;
}

const mix = new Float32Array(Math.round(Duration * Rate));
for (const [clip, start] of Lines) {
    const samples = readWav(clip + ".wav"), at = Math.round(start * Rate);
    for (let i = 0; i < samples.length && at + i < mix.length; i++) mix[at + i] += samples[i] * Gain;
}
const fade = Math.round(.05 * Rate);   // keep the tail click-free
for (let i = 0; i < fade; i++) mix[mix.length - 1 - i] *= i / fade;

const pcm = Buffer.alloc(mix.length * 2);
mix.forEach((v, i) => pcm.writeInt16LE(Math.round(Math.max(-1, Math.min(1, v)) * 32767), i * 2));
const header = Buffer.alloc(44);
header.write("RIFF", 0); header.writeUInt32LE(36 + pcm.length, 4); header.write("WAVE", 8);
header.write("fmt ", 12); header.writeUInt32LE(16, 16); header.writeUInt16LE(1, 20); header.writeUInt16LE(1, 22);
header.writeUInt32LE(Rate, 24); header.writeUInt32LE(Rate * 2, 28); header.writeUInt16LE(2, 32); header.writeUInt16LE(16, 34);
header.write("data", 36); header.writeUInt32LE(pcm.length, 40);
fs.mkdirSync(path.dirname(out), {recursive: true});
fs.writeFileSync(out, Buffer.concat([header, pcm]));
console.log(`Wrote ${out} (${Duration} s, ${Lines.length} lines).`);
