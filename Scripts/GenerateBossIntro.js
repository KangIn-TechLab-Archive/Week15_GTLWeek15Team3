// Builds the 34 s boss intro cutscene: set actors in Maps/BossArena.masset and Sequences/BossIntro.masset.
// Run from the repository root with Node 18+ (Visual Studio ships one under MSBuild/Microsoft/VisualStudio/NodeJs):
//   node Scripts/GenerateBossIntro.js
//   node Scripts/GenerateBossIntro.js --convert-particles
//   node Scripts/GenerateBossIntro.js --chapel-lighting
// The map is rebuilt from the pre-intro BossArena.masset (baseRef below) plus HEAD's non-intro actors, so committed arena edits are kept and old intro actors are replaced.
// --convert-particles updates only the decoration actors and their tracks in the existing working map.
// --chapel-lighting updates the window, lighting and establishing shot in the existing working map.
//
// Cut 1 (0-7 s)   high-angle fixed camera: the Hunter pushes the great doors open and vanishes into the light.
// Cut 2 (7-13 s)  establishing shot behind the Hunter: the vault, the roots on the far wall, falling motes.
// Cut 3 (13-34 s) medium close-up on the boss walking through the flowers, slow tilt up and dolly-in; she stops
//                 at 21.7 s and speaks the rest of her lines (voice: Scripts/MixBossIntro.js, subtitles: BossIntro.lua).
// Characters, subtitles, letterbox and fades are driven by Scripts/BossIntro.lua.
"use strict";
const fs = require("node:fs");
const crypto = require("node:crypto");
const path = require("node:path");
const childProcess = require("node:child_process");
const {writeBossIntroParticleTemplates} = require("./BossIntroParticleTemplates");

const root = "GTLWeek15Team3Game/Content";
const mapPath = path.join(root, "Maps/BossArena.masset");
const sequencePath = "Sequences/BossIntro.masset";
const convertExistingParticles = process.argv.includes("--convert-particles");
const applyExistingLighting = process.argv.includes("--chapel-lighting");
const editExisting = convertExistingParticles || applyExistingLighting;
// The arena as it was before the intro was first generated (c1404894 added it); every full run rebuilds on top of that.
const baseRef = process.env.BOSSINTRO_BASE || "c1404894^";
const source = editExisting ? fs.readFileSync(mapPath) :
    childProcess.execFileSync("git", ["show", baseRef + ":GTLWeek15Team3Game/Content/Maps/BossArena.masset"], {maxBuffer: 64 << 20});
const sourceStart = 60;
const sourceEnd = sourceStart + source.readUInt32LE(56);
const scene = JSON.parse(source.subarray(sourceStart, sourceEnd).toString("utf8"));
const actors = scene.World.PersistentLevel.Actors;
if (!editExisting && actors.some(a => a.Name.startsWith("BossIntro_"))) throw Error(baseRef + " BossArena already contains intro actors.");
if (!editExisting) {
    // Arena edits made after baseRef (Malenia's components, props) come from arenaRef; only the intro actors are rebuilt.
    const arenaRef = process.env.BOSSINTRO_ARENA || "HEAD";
    const arenaSource = childProcess.execFileSync("git", ["show", arenaRef + ":GTLWeek15Team3Game/Content/Maps/BossArena.masset"], {maxBuffer: 64 << 20});
    const arenaActors = JSON.parse(arenaSource.subarray(sourceStart, sourceStart + arenaSource.readUInt32LE(56)).toString("utf8")).World.PersistentLevel.Actors;
    const baseIntro = actors.find(a => a.Name === "BossIntro");
    const merged = arenaActors.filter(a => !a.Name.startsWith("BossIntro_")).map(a => a.Name === "BossIntro" ? baseIntro : a);
    if (!merged.includes(baseIntro)) merged.push(baseIntro);
    actors.splice(0, actors.length, ...merged);
}
const originalActorCount = actors.length;
const byName = name => actors.find(a => a.Name === name);
const intro = byName("BossIntro");
const clone = structuredClone;

// ---------------------------------------------------------------- helpers
const Length = 34;
const time = seconds => Math.round(seconds * 24000);
const lastTick = time(Length);
const generated = [], bindings = [], cuts = [], targets = [];
const id = name => {
    const hex = crypto.createHash("sha256").update("BossIntro:" + name).digest("hex").slice(0, 32).toUpperCase();
    return hex.replace(/^(.{8})(.{4})(.{4})(.{4})(.{12})$/, "$1-$2-$3-$4-$5");
};
let seed = 51229;
const random = () => { seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0; return seed / 4294967296; };
const range = (a, b) => a + (b - a) * random();
const round = v => +v.toFixed(5);
const xyz = ([X, Y, Z]) => ({X: round(X), Y: round(Y), Z: round(Z)});
const rgba = ([X, Y, Z, W = 1]) => ({X, Y, Z, W});
const transform = (loc, [Pitch, Yaw, Roll] = [0, 0, 0], scale = [1, 1, 1]) =>
    ({Location: xyz(loc), Rotation: {Pitch: round(Pitch), Yaw: round(Yaw), Roll: round(Roll)}, Scale: xyz(scale)});
const shifted = (p, origin) => p.map((v, i) => v + origin[i]);
const smooth = v => { const t = Math.max(0, Math.min(1, v)); return t * t * (3 - 2 * t); };
const deg = Math.PI / 180;
const lerp = (a, b, t) => a.map((v, i) => v + (b[i] - v) * t);

function add(name, klass, component) {
    const nameInMap = "BossIntro_" + name;
    if (generated.some(a => a.Name === nameInMap)) throw Error("Duplicate actor " + nameInMap);
    const actor = {Class: klass, Id: id(nameInMap), Name: nameInMap, Visible: true, IsSpatiallyLoaded: false,
        Components: [component], RootComponent: id(nameInMap + ".Root")};
    component.Id = actor.RootComponent;
    generated.push(actor);
    return actor;
}
const meshTemplate = byName("SepulchreSpolia").Components[0];
const F = name => "FieldIntro/" + name + ".masset";
const MAT = {
    stone: "Temple/TombStone.masset", court: "Temple/CourtStone.masset", slate: "Temple/SlateAsh.masset",
    bark: "Materials/FieldBark.masset", wood: F("M_IntroRuinWood"), panel: F("M_IntroPew"), bronze: F("M_IntroBronze"),
    black: F("M_IntroBlack"), sky: F("M_IntroSkyCard"), beam: F("M_IntroBeam"), dust: F("M_IntroDust"), glow: F("M_IntroGlow"),
    grass: F("M_IntroGrass"), crypt: F("M_IntroCryptWall"),
};

// mesh(name, stage, position, scale, material, [pitch,yaw,roll], primitive, castShadow)  primitive: 0 plane, 1 cube, 2 sphere
function mesh(name, stage, position, scale, material = MAT.stone, rotation = [0, 0, 0], primitive = 1, castShadow = true) {
    const comp = clone(meshTemplate);
    comp.Transform = transform(shifted(position, stage), rotation, scale);
    comp.Material = material;
    comp.Mesh = "";
    comp.Primitive = primitive;
    comp.CastShadow = castShadow;
    comp.CollisionEnabled = false;
    comp.BodyInstance.CollisionEnabled = 0;
    comp.BodyInstance.CollisionResponse = 0;
    comp.BodyInstance.GenerateOverlapEvents = false;
    comp.SlotMaterials = [];
    return add(name, "AStaticMeshActor", comp);
}
const glowMesh = (name, stage, p, s, material, primitive = 2) => mesh(name, stage, p, s, material, [0, 0, 0], primitive, false);

function light(name, stage, p, power, color, radius, {rotation = [0, 0, 0], cone, shadows = false} = {}) {
    const comp = clone(byName(cone ? "ASpotLightActor_1" : "SepulchralBrazier1").Components[0]);
    comp.Transform = transform(shifted(p, stage), rotation);
    comp.Intensity = power;
    comp.LightColor = rgba(color);
    comp.AttenuationRadius = radius;
    comp.CastShadows = shadows;
    if (cone) [comp.InnerConeAngle, comp.OuterConeAngle] = cone;
    return add(name, cone ? "ASpotLightActor" : "APointLightActor", comp);
}

const channel = (keys, mode = "Linear") => ({Keys: keys.map(([seconds, Value, Interpolation = mode]) =>
    ({Tick: time(seconds), Value: round(Value), Interpolation}))});
const transformNames = ["LocationX", "LocationY", "LocationZ", "RotationPitch", "RotationYaw", "RotationRoll", "ScaleX", "ScaleY", "ScaleZ"];
function trs(poses, mode = "Linear") {
    const channels = {};
    transformNames.forEach((name, i) => {
        if (i < poses[0][1].length) channels[name] = channel(poses.map(([s, values, interp = mode]) => [s, values[i], interp]));
    });
    return {Type: "Transform", Sections: [{StartTick: 0, EndTick: lastTick, Channels: channels}]};
}
const prop = (name, keys, mode) => ({Type: "Property", Property: name, Channel: channel(keys, mode)});
function bind(name, actor, tracks) {
    const Id = id("Binding/" + name);
    bindings.push({Id, Name: name, Tracks: tracks});
    targets.push({Binding: Id, Object: actor.RootComponent});
    return Id;
}
// Pitch/yaw that aim from `from` at `to` (yaw 0 = +X, negative pitch looks down).
function aim(from, to) {
    const d = to.map((v, i) => v - from[i]);
    return [Math.atan2(d[2], Math.hypot(d[0], d[1])) / deg, Math.atan2(d[1], d[0]) / deg];
}
// keys: [seconds, [x, y, z], [tx, ty, tz] look-at target, interpolation]
function view(name, stage, lens, keys, focus, fstop = 2.8) {
    const poses = keys.map(([s, at, target, interp]) => {
        const p = shifted(at, stage), [pitch, yaw] = aim(p, shifted(target, stage));
        return [s, [...p, pitch, yaw, 0], interp];
    });
    const [x, y, z, pitch, yaw, roll] = poses[0][1];
    const camera = add(name, "ACameraActor", {
        Class: "UCameraComponent", Name: "CameraComponent",
        Transform: transform([x, y, z], [pitch, yaw, roll]),
        UseFieldOfView: false, SensorHeight: 24, FocalLength: lens,
        DepthOfField: {Enabled: Boolean(focus), FocalDistance: focus ?? 5, FStop: fstop, MaxBlurRadius: 10, ApertureShape: 0, NearBlur: true, FarBlur: true},
        AttachParent: ""
    });
    cuts.push({Tick: time(poses[0][0]), Camera: bind(name, camera, [trs(poses)])});
    return camera;
}
// Root-like chain of bark segments through control points, tapering from r0 to r1.
function root_(name, stage, points, r0, r1) {
    for (let i = 0; i + 1 < points.length; i++) {
        const [a, b] = [points[i], points[i + 1]];
        const d = b.map((v, k) => v - a[k]), len = Math.hypot(...d);
        const pitch = Math.atan2(d[2], Math.hypot(d[0], d[1])) / deg, yaw = Math.atan2(d[1], d[0]) / deg;
        const r = r0 + (r1 - r0) * (i + .5) / (points.length - 1);
        mesh(`${name}_${i}`, stage, lerp(a, b, .5), [len + r * .9, r, r * range(.8, 1.05)], MAT.bark, [pitch, yaw, range(-20, 20)]);
        if (i > 0 && random() < .5) mesh(`${name}Knot_${i}`, stage, a, [r * 1.5, r * 1.35, r * 1.3], MAT.bark, [0, range(0, 360), 0], 2);
    }
}
// Wandering control points from `start` toward `end` with sideways jitter.
function wander(start, end, steps, jitter) {
    const pts = [start];
    for (let i = 1; i < steps; i++) {
        const p = lerp(start, end, i / steps);
        pts.push([p[0] + range(-jitter, jitter), p[1] + range(-jitter, jitter), p[2] + range(-jitter, jitter) * .6]);
    }
    pts.push(end);
    return pts;
}
// Skeletal stand-ins are parked under the floor and hidden; Scripts/BossIntro.lua shows and poses them.
function character(name, mesh_, skeleton, clip) {
    return add(name, "ASkeletalMeshActor", {
        Class: "USkeletalMeshComponent", Name: "SkeletalMeshComponent", Transform: transform([0, 0, -80], [0, 0, 0]),
        SkeletalMesh: mesh_, Skeleton: skeleton, Animation: clip, PlayRate: 0, Looping: true, CollisionEnabled: false,
        ApplyRootMotionToActor: false, CastShadow: true, HiddenInGame: true, AttachParent: ""
    });
}

function particleActor(name, template) {
    const actorId = id(name);
    const rootId = id(name + ".Root");
    return {
        Class: "AParticleSystemActor", Id: actorId, Name: name, Visible: true, IsSpatiallyLoaded: false,
        RootComponent: rootId, Components: [{
            Class: "UParticleSystemComponent", Id: rootId, Name: "ParticleSystemComponent",
            EditorTickable: true, Transform: transform([0, 0, 0]), Template: template, AutoActivate: true,
            CastShadow: false, GenerateOverlapEvents: false, BodyInstance: {CollisionEnabled: 0}, AttachParent: ""
        }]
    };
}

function convertParticleDecorations(sequence) {
    const groups = {FlowerStem: [], FlowerHead: [], Mote: []};
    const specimens = new Set();
    for (const actor of actors) {
        const match = /^BossIntro_(FlowerStem|FlowerHead|Mote)_\d+$/.exec(actor.Name);
        if (!match || actor.Class !== "AStaticMeshActor") {
            continue;
        }
        groups[match[1]].push(actor.Components[0]);
        specimens.add(actor);
    }
    const {FlowerStem: stems, FlowerHead: heads, Mote: motes} = groups;
    if (specimens.size === 0 && byName("BossIntro_Flowers") && byName("BossIntro_Motes")) {
        return false;
    }
    if (!stems.length || stems.length !== heads.length || !motes.length) {
        throw Error("BossIntro flower pairs and motes are required.");
    }

    const picked = new Map(motes.map(component => [component.Id, component]));
    const oldBindings = new Map(intro.BindingTargets.filter(target => picked.has(target.Object))
        .map(target => [target.Binding, picked.get(target.Object)]));
    const oldTracks = sequence.Bindings.filter(binding => oldBindings.has(binding.Id)).map(binding => ({
        transform: oldBindings.get(binding.Id).Transform,
        channels: binding.Tracks[0].Sections[0].Channels
    }));
    if (oldTracks.length !== motes.length) {
        throw Error("Every BossIntro mote must have a motion track before conversion.");
    }

    const flowers = particleActor("BossIntro_Flowers", "BossArena/Particles/PS_BossIntroFlowers.masset");
    const dust = particleActor("BossIntro_Motes", "BossArena/Particles/PS_BossIntroMotes.masset");
    const binding = id("Binding/BossIntro_Motes");
    const channels = {};
    // 기존 모트 위치의 평균 이동량을 한 트랙에 기록. 7초 전에는 카메라 밖에 두고 종료 시 원래 배치로 복귀
    for (const axis of ["X", "Y", "Z"]) {
        const name = "Location" + axis;
        channels[name] = {Keys: oldTracks[0].channels[name].Keys.map(({Tick, Interpolation}, index) => ({
            Tick, Interpolation,
            Value: Tick < time(7) ? (axis === "Z" ? -60 : 0) :
                round(oldTracks.reduce((sum, track) =>
                    sum + track.channels[name].Keys[index].Value - track.transform.Location[axis], 0) / oldTracks.length)
        }))};
    }
    sequence.Bindings = sequence.Bindings.filter(item => !oldBindings.has(item.Id));
    sequence.Bindings.push({Id: binding, Name: "Falling motes", Tracks: [{
        Type: "Transform", Sections: [{StartTick: sequence.StartTick, EndTick: sequence.EndTick, Channels: channels}]
    }]});
    intro.BindingTargets = intro.BindingTargets.filter(target => !oldBindings.has(target.Binding));
    intro.BindingTargets.push({Binding: binding, Object: dust.RootComponent});
    scene.World.PersistentLevel.Actors = actors.filter(actor => !specimens.has(actor)).concat(flowers, dust);
    writeBossIntroParticleTemplates(root, stems.map(c => c.Transform), heads.map(c => c.Transform), motes.map(c => c.Transform));
    return true;
}

function applyChapelLighting(sequence) {
    const setActors = scene.World.PersistentLevel.Actors;
    const find = name => setActors.find(a => a.Name === "BossIntro_" + name);
    const center = [17.65, 8.05, 10.0];
    const opening = [17.32, 7.70, 9.55];
    const floor = [8.6, -0.8, .025];
    const [pitch, yaw] = aim(opening, floor);
    const length = Math.hypot(...floor.map((point, axis) => point - opening[axis]));
    const directory = "BossArena/ChapelLight/";

    // 창틀의 개구부에서 시작해 보스 뒤편 바닥으로 이어지는 세 지점을 공유하는 채광 배치
    const placedActors = [];
    for (const [name, asset, position, scale, rotation, receiveShadow, ignoreCameraCollision] of [
        ["ChapelWindow", "SM_ChapelLancet.masset", center, [1, .88, 1], [0, 46, 0], true, false],
        ["ChapelShaft", "ChapelShaftMesh.masset", opening, [length, 2.9, 4.2], [pitch, yaw, 0], false, true],
        ["ChapelFloorLight", "ChapelFloorLightMesh.masset", floor, [8.0, 4.4, 1], [0, yaw, 0], false, true]
    ]) {
        const placed = mesh(name, [0, 0, 0], position, scale, "", rotation, 1, false);
        // 빛줄기와 바닥 투영은 스프링암의 메시 광선 검사에서도 제외
        if (ignoreCameraCollision) {
            placed.IgnoreCameraCollision = true;
        }
        const component = placed.Components[0];
        component.Mesh = directory + asset;
        component.CastFarShadow = false;
        component.ReceiveShadow = receiveShadow;
        component.ReceivesDecals = false;
        placedActors.push(placed);
    }

    // 유리가 어두운 벽에서 떠 보이지 않도록 창틀과 바로 옆 석재에만 닿는 약한 반사광
    const revealLight = light("ChapelRevealLight", [0, 0, 0], [16.65, 7.08, 9.62], 2.2, [.88, .87, .84], 3.6);
    revealLight.Components[0].ShadowResolution = 1024;
    placedActors.push(revealLight);

    for (const placed of placedActors) {
        const index = setActors.findIndex(actor => actor.Name === placed.Name);
        if (index >= 0) {
            setActors[index] = placed;
        } else {
            setActors.push(placed);
        }
    }

    // 기존 인트로 스폿을 창 방향으로 배치. 전투에서는 약한 광량으로 복귀하고 창살 무늬는 바닥 에셋으로 유지
    const lamp = find("VaultSpot").Components[0];
    lamp.Transform = transform(opening, [pitch, yaw, 0]);
    lamp.Intensity = 4.5;
    lamp.LightColor = rgba([.82, .88, 1.0]);
    lamp.AttenuationRadius = 29;
    lamp.InnerConeAngle = 8;
    lamp.OuterConeAngle = 16;
    lamp.CastShadows = false;
    sequence.Bindings.find(item => item.Name === "Vault shaft light").Tracks = [
        prop("Intensity", [[0, 4.5, "Constant"], [7, 8], [9, 9], [Length, 8]])
    ];

    // 전경의 헌터와 뒤쪽 상단 창이 함께 들어오는 와이드 샷. 세 번째 컷의 보스 카메라는 기존 시선 사용
    const keys = [
        [7, [-7.6, .3, 1.5], [7, 1.6, 4.20]],
        [9.5, [-7.24, .27, 1.52], [7, 1.24, 3.95]],
        [13, [-6.7, .25, 1.55], [7, .65, 3.10]]
    ];
    const poses = keys.map(([seconds, position, target]) => [seconds, [...position, ...aim(position, target), 0]]);
    const camera = find("02_ArenaEstablishing").Components[0];
    camera.Transform = transform(keys[0][1], [...aim(keys[0][1], keys[0][2]), 0]);
    camera.DepthOfField.FocalDistance = 12;
    camera.DepthOfField.FStop = 8;
    camera.DepthOfField.MaxBlurRadius = 4;
    sequence.Bindings.find(item => item.Name === "02_ArenaEstablishing").Tracks = [trs(poses, "Cubic")];
}

function writeOutputs(sequence, sequenceHeader) {
    const payload = Buffer.from(JSON.stringify(scene, null, 4), "utf8");
    const mapHeader = Buffer.from(source.subarray(0, sourceStart));
    mapHeader.writeBigUInt64LE(source.readBigUInt64LE(16) + BigInt(payload.length - (sourceEnd - sourceStart)), 16);
    mapHeader.writeUInt32LE(payload.length, 56);
    const sequenceBytes = Buffer.from(JSON.stringify(sequence, null, 2) + "\n");
    sequenceHeader.writeBigUInt64LE(BigInt(sequenceBytes.length), 16);
    fs.writeFileSync(path.join(root, sequencePath), Buffer.concat([sequenceHeader, sequenceBytes]));
    fs.writeFileSync(mapPath, Buffer.concat([mapHeader, payload, source.subarray(sourceEnd)]));
}

if (editExisting) {
    const currentSequence = fs.readFileSync(path.join(root, sequencePath));
    const sequence = JSON.parse(currentSequence.subarray(44).toString("utf8"));
    const converted = convertExistingParticles && convertParticleDecorations(sequence);
    if (applyExistingLighting) {
        applyChapelLighting(sequence);
    }
    if (converted || applyExistingLighting) {
        writeOutputs(sequence, Buffer.from(currentSequence.subarray(0, 44)));
        console.log("Updated the existing BossIntro map and sequence.");
    }
    process.exit(0);
}

// ================================================================ CUT 1 : the great doors (stage far outside the arena)
const D = [-70, 0, 0];   // origin at the threshold, the corridor runs toward -X, the doors open toward +X
const DW = 4.6, DH = 9.5, OW = 1.62, OH = 4.6;   // corridor half width, wall height, door half width, opening height
for (let ix = 0; ix < 9; ix++) for (let iy = 0; iy < 7; iy++)
    mesh(`DoorFloor_${ix}_${iy}`, D, [-12.75 + ix * 1.5, -4.5 + iy * 1.5, -.15 + range(-.012, .012)], [1.47, 1.47, .3], MAT.court, [range(-.4, .4), range(-1, 1), range(-.4, .4)], 1, false);
mesh("DoorCeiling", D, [-6, 0, DH + .3], [16, DW * 2 + 2, .6], MAT.black, [0, 0, 0], 1, true);
for (const side of [-1, 1]) {
    mesh("DoorSideWall_" + side, D, [-6.5, side * (DW + .3), DH / 2], [14, .6, DH], MAT.stone);
    for (let i = 0; i < 4; i++) {   // pilasters with a plinth and capital
        const x = -1.5 - i * 3.2;
        mesh(`Pilaster_${side}_${i}`, D, [x, side * (DW - .2), DH / 2], [.7, .5, DH], MAT.stone);
        mesh(`PilasterBase_${side}_${i}`, D, [x, side * (DW - .3), .35], [.95, .75, .7], MAT.stone);
        mesh(`PilasterCap_${side}_${i}`, D, [x, side * (DW - .3), 6.2], [.95, .75, .45], MAT.stone);
    }
    // Door wall either side of the opening.
    mesh("DoorWall_" + side, D, [.4, side * (OW + .25 + (DW + .6 - OW - .25) / 2), DH / 2], [.8, DW + .6 - OW - .25, DH], MAT.stone);
    mesh("DoorJamb_" + side, D, [-.05, side * (OW + .2), OH / 2 + .15], [.5, .42, OH + .3], MAT.stone);
    mesh("DoorColumn_" + side, D, [-.35, side * (OW + .75), 3.0], [.62, .62, 6.0], MAT.stone);
    mesh("DoorColumnBase_" + side, D, [-.35, side * (OW + .75), .3], [.85, .85, .6], MAT.stone);
    mesh("DoorColumnCap_" + side, D, [-.35, side * (OW + .75), 6.1], [.85, .85, .35], MAT.stone);
}
mesh("DoorLintel", D, [.4, 0, (OH + DH) / 2], [.8, OW * 2 + .5, DH - OH], MAT.stone);
mesh("DoorCornice", D, [-.25, 0, OH + .35], [.6, OW * 2 + 2.4, .4], MAT.stone);
for (let i = 0; i < 5; i++)   // stepped pediment over the doors
    mesh("DoorPediment_" + i, D, [-.2, 0, OH + .75 + i * .32], [.5, OW * 2 + 1.6 - i * .75, .32], MAT.stone);
mesh("DoorRelief", D, [-.47, 0, OH + 1.15], [.06, .9, .9], MAT.bronze, [0, 0, 45]);
mesh("DoorThreshold", D, [.2, 0, .02], [1.0, OW * 2 + .4, .06], MAT.stone);
// What lies beyond: blinding light the Hunter walks into.
mesh("BeyondCard", D, [5.2, 0, 3.4], [.1, 7.5, 7.5], MAT.sky, [0, 0, 0], 1, false);
mesh("BeyondFloor", D, [2.6, 0, -.05], [5, 4.2, .1], MAT.court, [0, 0, 0], 1, false);
for (const side of [-1, 1]) mesh("BeyondWall_" + side, D, [2.8, side * 2.4, 3.5], [5, .3, 7], MAT.stone);
mesh("BeyondCeiling", D, [2.8, 0, 7.1], [5, 5, .3], MAT.stone);

// Two oak leaves on hinges at the jambs; each part keeps its offset from the hinge while the leaf swings inward (+X).
// Yaw = side * angle so each leaf turns about its own outer hinge (left -a, right +a; yaw turns +X toward +Y).
// A heavy door: the latch gives with a small jolt, the leaves creep under the push, then swing on their own weight,
// overshoot a touch and settle. Catmull-Rom through hand-placed keys [seconds, degrees]; the right leaf trails a beat.
const DoorOpen = [1.4, 7.0], DoorMax = 77;
const doorKeys = [[1.4, 0], [1.6, .6], [1.78, 3.0], [1.9, 2.5], [2.2, 3.3], [2.6, 7.5], [3.0, 15], [3.4, 26], [3.8, 39],
    [4.3, 54], [4.8, 65.5], [5.3, 72.5], [5.8, 76.3], [6.3, 77.2], [6.8, 76.7], [7.0, 76.8]];
const doorCurve = t => {
    if (t <= doorKeys[0][0]) return 0;
    if (t >= doorKeys[doorKeys.length - 1][0]) return doorKeys[doorKeys.length - 1][1];
    let i = 0; while (doorKeys[i + 1][0] < t) i++;
    const k = j => doorKeys[Math.max(0, Math.min(doorKeys.length - 1, j))];
    const [t1, p1] = k(i), [t2, p2] = k(i + 1), p0 = k(i - 1)[1], p3 = k(i + 2)[1];
    const u = (t - t1) / (t2 - t1), u2 = u * u, u3 = u2 * u;
    return .5 * (2 * p1 + (p2 - p0) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u2 + (3 * p1 - p0 - 3 * p2 + p3) * u3);
};
const doorLeaf = {[-1]: {lag: 0, scale: 1}, [1]: {lag: .09, scale: .965}};
const doorAngle = (t, side = -1) => doorCurve(t - doorLeaf[side].lag) * doorLeaf[side].scale;
const leafParts = [   // [name, u along the leaf from the hinge, x offset (camera face is -X), z, size [thick, width, height], material, primitive]
    ["Leaf", OW / 2, 0, OH / 2, [.18, OW - .03, OH - .04], MAT.wood, 1],
    ["PanelTop", OW / 2, -.1, OH * .7, [.05, OW * .66, OH * .38], MAT.panel, 1],
    ["PanelLow", OW / 2, -.1, OH * .24, [.05, OW * .66, OH * .3], MAT.panel, 1],
    ["Rail", OW / 2, -.11, OH * .47, [.04, OW * .9, .14], MAT.bronze, 1],
    ["Stile", OW - .1, -.1, OH / 2, [.05, .12, OH * .95], MAT.wood, 1],
    ["Ring", OW - .32, -.15, OH * .45, [.08, .2, .2], MAT.bronze, 2],
];
for (const side of [-1, 1]) {
    const hinge = [.35, side * OW];
    for (const [part, u, dx, z, size, material, primitive] of leafParts) {
        // Leaf frame: closed, the leaf spans from the hinge toward the centre (-side * Y).
        const at = t => {
            const a = doorAngle(t, side) * deg;   // swings toward +X
            const along = [Math.sin(a), -side * Math.cos(a)], normal = [Math.cos(a), side * Math.sin(a)];
            return [hinge[0] + along[0] * u + normal[0] * dx, hinge[1] + along[1] * u + normal[1] * dx, z, 0, side * doorAngle(t, side), 0];
        };
        const leaf = mesh(`Door${side < 0 ? "L" : "R"}_${part}`, D, at(0).slice(0, 3), size, material, [0, 0, 0], primitive);
        const keys = [[0, shifted(at(0).slice(0, 3), D).concat(at(0).slice(3)), "Constant"]];
        for (let t = DoorOpen[0]; t <= DoorOpen[1] + .2; t += .05) keys.push([+t.toFixed(2), shifted(at(t).slice(0, 3), D).concat(at(t).slice(3))]);
        keys.push([Length, keys[keys.length - 1][1]]);
        bind(`Door ${side < 0 ? "left" : "right"} ${part}`, leaf, [trs(keys)]);
    }
}
// Light pouring out through the widening gap.
const doorBeams = [];
for (let i = 0; i < 5; i++) {
    const f = 1 - i * .14, from = [.5, 0, 2.4], to = [-6.5, 0, -.3];
    const d = to.map((v, k) => v - from[k]), len = Math.hypot(...d);
    const pitch = Math.atan2(d[2], Math.hypot(d[0], d[1])) / deg;
    doorBeams.push(mesh("DoorBeam_" + i, D, lerp(from, to, .5), [len, 3.0 * f, 2.6 * f], MAT.beam, [pitch, 180, 0], 1, false));
}
doorBeams.forEach((b, i) => {
    const t = b.Components[0].Transform, p = [t.Location.X, t.Location.Y, t.Location.Z, t.Rotation.Pitch, t.Rotation.Yaw, 0];
    const s = [t.Scale.X, t.Scale.Y, t.Scale.Z];
    const at = w => [...p, s[0], Math.max(.001, s[1] * w), Math.max(.001, s[2] * (.4 + .6 * w))];
    const keys = [[0, at(0), "Constant"], [1.7, at(0)]];
    for (let tt = 1.8; tt <= 6.0; tt += .2) keys.push([+tt.toFixed(2), at(Math.min(1, doorAngle(tt) / 70))]);
    keys.push([7, at(1), "Constant"], [7.001, at(0), "Constant"]);
    bind("Door light shaft " + i, b, [trs(keys)]);
});
const doorSpot = light("DoorSpot", D, [3.6, 0, 3.6], 0, [.86, .9, 1.0], 18, {rotation: [-24, 180, 0], cone: [14, 40], shadows: true});
bind("Door spill", doorSpot, [prop("Intensity", [[0, 0, "Constant"], [1.7, 0], [1.8, 1.6], [2.2, 1.9], [3.0, 4.0], [3.8, 7.5], [4.8, 10.5], [5.6, 11], [7, 11], [7.001, 0, "Constant"]])]);
const doorFill = light("DoorFill", D, [-5.5, -1.5, 7.2], 0, [.55, .62, .78], 15);
bind("Corridor fill", doorFill, [prop("Intensity", [[0, 1.1, "Constant"], [7, 1.1, "Constant"], [7.001, 0, "Constant"]])]);
const doorEdge = light("DoorEdgeGlow", D, [-.6, 0, 2.2], 0, [.9, .93, 1.0], 4.5);
bind("Door edge glow", doorEdge, [prop("Intensity", [[0, 0, "Constant"], [1.7, 0], [1.8, .9], [2.6, 1.3], [4.8, 2.2], [7, 2.2], [7.001, 0, "Constant"]])]);
// Roots that have broken through the masonry and crawl over the floor (as in the storyboard).
const doorRoots = [
    [[-1.0, -4.2, 9.0], [-.6, -3.6, 6.0], [-.4, -2.9, 3.5], [-.9, -2.4, 1.2], [-1.8, -2.5, .12], [-3.4, -2.9, .1]],
    [[-1.2, 4.3, 8.5], [-.7, 3.6, 5.8], [-.5, 3.0, 3.0], [-.8, 2.6, .8], [-1.6, 2.9, .12], [-3.0, 3.6, .1]],
    [[-4.6, -4.4, 7.5], [-4.9, -4.0, 4.0], [-5.3, -3.9, 1.0], [-6.2, -3.3, .1], [-8.2, -3.0, .1]],
    [[-7.8, 4.4, 9.0], [-8.0, 4.0, 5.5], [-8.2, 3.8, 2.0], [-8.8, 3.2, .12], [-10.5, 2.6, .1]],
    [[-.5, -3.0, .1], [-1.6, -1.8, .08], [-2.8, -1.4, .08], [-4.0, -1.9, .06]],
    [[-.6, 2.9, .1], [-2.0, 2.1, .08], [-3.4, 2.2, .07]],
];
doorRoots.forEach((pts, i) => root_("DoorRoot" + i, D, pts, i < 4 ? .28 : .14, i < 4 ? .1 : .05));
for (let i = 0; i < 26; i++) {   // thin creepers across the door wall
    const side = i % 2 ? 1 : -1, x0 = range(-.45, -.3), y0 = side * range(OW + .5, DW - .2), z0 = range(5, 9);
    root_("Creeper" + i, D, wander([x0, y0, z0], [x0, y0 + range(-.8, .8), range(.1, 2.5)], 4, .25), .06, .025);
}
for (let i = 0; i < 18; i++)   // fallen leaves and rubble on the threshold side
    mesh("DoorRubble_" + i, D, [range(-9, -.8), range(-3.8, 3.8), .02], [range(.08, .3), range(.08, .25), range(.03, .08)], MAT.stone, [range(-10, 10), range(0, 360), range(-10, 10)], 1, false);

// ================================================================ arena dressing for cuts 2 + 3 (stays for the fight)
// White flower field around the boss's mark: the densest band where she walks in.
const A = [0, 0, 0];
for (let i = 0; i < 330; i++) {
    const nearPath = i < 170;
    const x = nearPath ? range(3.0, 13.5) : range(-1.5, 15.5), y = nearPath ? range(-2.6, 2.6) * (1 + (x - 3) / 12) : range(-8, 8);
    const h = range(.07, .26), lean = range(-12, 12), yaw = range(0, 360);
    mesh(`FlowerStem_${i}`, A, [x, y, h / 2], [.012, .012, h], MAT.grass, [lean, yaw, 0], 1, false);
    const s = range(.045, .085);
    mesh(`FlowerHead_${i}`, A, [x + Math.sin(lean * deg) * h * .5 * Math.cos(yaw * deg), y + Math.sin(lean * deg) * h * .5 * Math.sin(yaw * deg), h],
        [s, s, s * .45], MAT.sky, [range(-15, 15), range(0, 360), 0], 2, false);
}
// Great roots descending the far wall around the funeral cloth and spilling over the floor.
const wallRoots = [
    [[23.0, -13.5, 19], [22.4, -11.5, 14], [22.6, -10.2, 9], [21.6, -9.4, 4], [19.8, -8.8, .5], [17.2, -7.6, .2]],
    [[23.0, 13.8, 19], [22.4, 11.6, 14.5], [22.5, 10.4, 9], [21.4, 9.6, 4], [19.6, 9.0, .5], [16.8, 8.2, .2]],
    [[23.2, -4, 21], [22.6, -6.5, 16], [22.0, -8.4, 11], [21.0, -9.8, 7]],
    [[23.2, 4, 21], [22.6, 6.4, 16], [22.0, 8.6, 11], [21.0, 10.0, 7]],
    [[23.0, -1.5, 20], [22.3, -.6, 15.5], [22.2, 1.0, 11], [21.5, .4, 7.2]],
    [[22.8, -16.0, 12], [22.0, -15.2, 7], [21.2, -13.8, 2.5], [19.6, -12.2, .3], [17.4, -11.5, .2]],
    [[22.8, 16.0, 12], [22.0, 15.0, 7], [21.2, 13.4, 2.5], [19.4, 12.0, .3], [17.0, 11.6, .2]],
];
wallRoots.forEach((pts, i) => root_("WallRoot" + i, A, pts, i < 2 || i > 4 ? .75 : .5, i < 2 || i > 4 ? .22 : .16));
for (let i = 0; i < 22; i++) {   // secondary roots hanging from the vault edge
    const y = range(-15, 15), top = [23.1, y, range(13, 21)];
    root_("HangRoot" + i, A, wander(top, [range(21.5, 22.6), y + range(-2, 2), top[2] - range(3, 7)], 4, .4), range(.12, .22), .05);
}
for (let i = 0; i < 10; i++) {   // floor roots creeping toward the centre
    const side = i % 2 ? 1 : -1, start = [range(17, 19.5), side * range(6, 12), .15];
    root_("FloorRoot" + i, A, wander(start, [range(9, 13), side * range(3, 8), .08], 4, .5), range(.16, .26), .05);
}
// A cold light from the vault onto the flowers, and motes drifting down through it (cuts 2 + 3).
const vaultSpot = light("VaultSpot", A, [5.2, 0, 16], 0, [.78, .85, 1.0], 26, {rotation: [-84, 0, 0], cone: [12, 30], shadows: true});
bind("Vault shaft light", vaultSpot, [prop("Intensity", [[0, 0, "Constant"], [6.999, 0, "Constant"], [7, 7], [Length, 7]])]);
for (let i = 0; i < 90; i++) {
    const x = range(-4, 14), y = range(-7, 7), z = range(.6, 8), s = range(.012, .03), fall = range(.6, 1.6);
    const mote = glowMesh("Mote_" + i, A, [x, y, z], [s, s, s], MAT.dust);
    const at = (t, sc) => [x + .25 * Math.sin(t * .7 + i), y + .2 * Math.sin(t * .5 + i * 1.7), z - fall * (t - 7) / 20, 0, 0, 0, sc, sc, sc];
    const keys = [[0, at(7, 0), "Constant"], [6.999, at(7, 0), "Constant"]];
    for (let t = 7; t <= Length + .001; t += 2.5) keys.push([+t.toFixed(2), at(t, s)]);
    bind("Falling mote " + i, mote, [trs(keys)]);
}
// Boss lighting for cut 3: a cold rim from behind and a soft key from the camera side, near her final mark.
const bossRim = light("BossRim", A, [8.8, -1.4, 3.6], 0, [.66, .76, 1.0], 7);
bind("Boss rim", bossRim, [prop("Intensity", [[0, 0, "Constant"], [12.999, 0, "Constant"], [13, 3.4], [Length, 3.4]])]);
const bossKey = light("BossKey", A, [3.2, -1.6, 3.0], 0, [1.0, .88, .76], 6);
bind("Boss key", bossKey, [prop("Intensity", [[0, 0, "Constant"], [12.999, 0, "Constant"], [13, 1.1], [20, 1.6], [Length, 1.8]])]);
const hunterRim = light("HunterRim", A, [-1.4, 1.2, 2.6], 0, [.7, .78, .95], 4.5);
bind("Hunter rim", hunterRim, [prop("Intensity", [[0, 0, "Constant"], [6.999, 0, "Constant"], [7, 1.6], [12.999, 1.6], [13, 0, "Constant"]])]);

// ================================================================ stand-ins (posed by Scripts/BossIntro.lua)
const hunterMesh = ["LocalHunter/Hunter.masset", "LocalHunter/Hunter_Skeleton.masset"];
character("HunterIdle", ...hunterMesh, "LocalHunter/plw_LongSword_100_001.masset");
character("HunterWalk", ...hunterMesh, "LocalHunter/plw_LongSword_100_004.masset");
character("Malenia", "Characters/Malenia_Mesh/Malenia_Cinematic.masset", "Characters/Malenia_Mesh/Malenia_Mesh_Skeleton.masset",
    "Characters/Malenia_Mesh/Animations/Malenia_Rig_Walk_Foward.masset");

// ================================================================ cameras (2.39:1 is drawn by the Lua overlay)
// Shared with Scripts/BossIntro.lua: the Hunter's door mark, the arena mark and the boss walk.
const HunterDoor = [-.32, 0], HunterArena = [-3.0, 0];
const BossFrom = 11.37, BossTo = 6.0, BossWalk = [13.0, 21.67];
const bossX = t => {   // constant pace, then a gentle stop over the last quarter (matches BossIntro.lua)
    const u = Math.max(0, Math.min(1, (t - BossWalk[0]) / (BossWalk[1] - BossWalk[0])));
    const s = u < .75 ? u / .875 : (.75 + (u - .75) * (2 - (u - .75) / .25) / 2) / .875;
    return BossFrom + (BossTo - BossFrom) * s;
};
view("01_DoorHighAngle", D, 24, [[0, [-8.4, 3.3, 6.6], [-.4, -.35, 1.5]], [7, [-8.25, 3.25, 6.55], [-.4, -.35, 1.5]]]);
view("02_ArenaEstablishing", A, 16, [[7, [-7.6, .3, 1.5], [7, -.1, 2.5]], [13, [-6.7, .25, 1.55], [7, -.1, 2.4], "Cubic"]], 3.6, 5.6);
{   // cut 3: low among the flowers, dolly in and tilt up from her stride to her helm
    const keys = [];
    for (let t = 13; t <= Length + .001; t += .25) {
        const u = smooth((t - 13) / (Length - 13)), bx = bossX(t);
        const cam = lerp([4.15, .5, .42], [3.55, .32, 1.85], u);
        cam[0] = Math.min(cam[0], bx - 2.35);
        keys.push([+t.toFixed(2), cam, [bx, -.05, 1.25 + 1.15 * Math.sqrt(u)], "Cubic"]);
    }
    view("03_BossReveal", A, 40, keys, 6.5, 2.4);
}

// ================================================================ write map + sequence
intro.Sequence = sequencePath;
intro.BindingTargets = targets;
intro.RestoreOnFinish = true;
intro.Components.push({Class: "ULuaScriptComponent", Id: id("PresentationScript"), Name: "BossIntroPresentation",
    CreationMethod: 0, EditorTickable: false, TickGroup: 4, Enabled: true, ScriptPath: "Scripts/BossIntro.lua"});
actors.push(...generated);
const sequence = {FormatVersion: 1, DisplayRate: 30, StartTick: 0, EndTick: lastTick, Bindings: bindings, CameraCuts: cuts};
const seqHeader = Buffer.alloc(44);
seqHeader.write("MACAWAST");
seqHeader.writeUInt32LE(3, 8);
seqHeader.writeUInt32LE(6, 12);
Buffer.from(id("Asset").replaceAll("-", ""), "hex").copy(seqHeader, 24);
convertParticleDecorations(sequence);
applyChapelLighting(sequence);
writeOutputs(sequence, seqHeader);
console.log(`Added ${scene.World.PersistentLevel.Actors.length - originalActorCount} set actors, ${sequence.Bindings.length} bindings and ${cuts.length} camera cuts.`);
