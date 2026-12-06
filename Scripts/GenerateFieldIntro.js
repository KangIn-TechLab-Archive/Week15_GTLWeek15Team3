// Builds the 24 s Field intro cutscene: set actors in Maps/Field.masset and Sequences/FieldIntro.masset.
// Run from the repository root with Node 18+ (Visual Studio ships one under MSBuild/Microsoft/VisualStudio/NodeJs):
//   node Scripts/GenerateFieldIntro.js
// The map is rebuilt from HEAD's Field.masset each time, so committed Field edits are kept and old intro actors are replaced.
"use strict";
const fs = require("node:fs");
const crypto = require("node:crypto");
const path = require("node:path");
const childProcess = require("node:child_process");

const root = "GTLWeek15Team3Game/Content";
const mapPath = path.join(root, "Maps/Field.masset");
const sequencePath = "Sequences/FieldIntro.masset";
const source = childProcess.execFileSync("git", ["show", "HEAD:GTLWeek15Team3Game/Content/Maps/Field.masset"], {maxBuffer: 64 << 20});
const sourceStart = 60;
const sourceEnd = sourceStart + source.readUInt32LE(56);
const sceneText = source.subarray(sourceStart, sourceEnd).toString("utf8");
const scene = JSON.parse(sceneText);
const actors = scene.World.PersistentLevel.Actors;
if (actors.some(a => a.Name.startsWith("Intro_"))) throw Error("HEAD Field already contains intro actors.");
const byName = name => actors.find(a => a.Name === name);
const intro = byName("FieldIntro");
const clone = structuredClone;

// ---------------------------------------------------------------- helpers
const time = seconds => Math.round(seconds * 24000);
const lastTick = time(24);
const generated = [], bindings = [], cuts = [], targets = [];
const id = name => {
    const hex = crypto.createHash("sha256").update("FieldIntro:" + name).digest("hex").slice(0, 32).toUpperCase();
    return hex.replace(/^(.{8})(.{4})(.{4})(.{4})(.{12})$/, "$1-$2-$3-$4-$5");
};
let seed = 77031;
const random = () => { seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0; return seed / 4294967296; };
const range = (a, b) => a + (b - a) * random();
const round = v => +v.toFixed(5);
const xyz = ([X, Y, Z]) => ({X: round(X), Y: round(Y), Z: round(Z)});
const rgba = ([X, Y, Z, W = 1]) => ({X, Y, Z, W});
const transform = (loc, [Pitch, Yaw, Roll] = [0, 0, 0], scale = [1, 1, 1]) =>
    ({Location: xyz(loc), Rotation: {Pitch: round(Pitch), Yaw: round(Yaw), Roll: round(Roll)}, Scale: xyz(scale)});
const shifted = (p, origin) => p.map((v, i) => v + origin[i]);
const smooth = v => { const t = Math.max(0, Math.min(1, v)); return t * t * (3 - 2 * t); };

function add(name, klass, component) {
    const nameInMap = "Intro_" + name;
    if (generated.some(a => a.Name === nameInMap)) throw Error("Duplicate actor " + nameInMap);
    const actor = {Class: klass, Id: id(nameInMap), Name: nameInMap, Visible: true, IsSpatiallyLoaded: false,
        Components: [component], RootComponent: id(nameInMap + ".Root")};
    component.Id = actor.RootComponent;
    generated.push(actor);
    return actor;
}
const meshTemplate = byName("OssuaryEntryRearStone").Components[0];
const M = name => "FieldIntro/" + name + ".masset";
const MAT = {
    silhouette: M("M_IntroSilhouette"), chapel: M("M_IntroChapelStone"), mountain: M("M_IntroMountain"), moor: M("M_IntroMoor"),
    water: M("M_IntroWater"), ruin: M("M_IntroRuinWood"), pew: M("M_IntroPew"), floor: M("M_IntroFloor"), stair: M("M_IntroStair"),
    cryptWall: M("M_IntroCryptWall"), black: M("M_IntroBlack"), beam: M("M_IntroBeam"), mist: M("M_IntroMist"), flame: M("M_IntroFlame"),
    flameCore: M("M_IntroFlameCore"), dust: M("M_IntroDust"), spark: M("M_IntroSpark"), grass: M("M_IntroGrass"), sky: M("M_IntroSkyCard"),
    glow: M("M_IntroGlow"), bronze: M("M_IntroBronze"), puff: M("M_IntroPuff"),
    slate: "Temple/SlateAsh.masset", rock: "PolyHaven/RockMossMaterial.masset", bark: "Materials/FieldBark.masset",
};
const rockMesh = i => "PolyHaven/MossRock0" + (i % 6 + 1) + ".masset";

// mesh(name, stage, position, scale, material, [pitch,yaw,roll], meshAsset, primitive, castShadow)
function mesh(name, stage, position, scale, material = MAT.chapel, rotation = [0, 0, 0], meshAsset = "", primitive = 1, castShadow = true) {
    const comp = clone(meshTemplate);
    comp.Transform = transform(shifted(position, stage), rotation, scale);
    comp.Material = material;
    comp.Mesh = meshAsset;
    comp.Primitive = primitive;
    comp.CastShadow = castShadow;
    comp.CollisionEnabled = false;
    comp.BodyInstance.CollisionEnabled = 0;
    comp.BodyInstance.CollisionResponse = 0;
    comp.BodyInstance.GenerateOverlapEvents = false;
    return add(name, "AStaticMeshActor", comp);
}
// Downloaded MedievalChapel meshes with the intro copies of their materials (specular tamed: the originals ship at 1.0 and read white).
const ENV = {
    stairs: ["SM_DamagedCastleStairs", "DamagedCastleStairs_SM_DamagedCastleStairs"], floor: ["SM_JapaneseShrineStoneFloorA", "JapaneseShrineStoneFloorA_SM_JapaneseShrineStoneFloorA"],
    lantern: ["SM_ManMade_Lantern_01", "Lantern_01"], gable: ["SM_MedievalModularGable4M", "MedievalModularGable4M"],
    mossWall: ["SM_MossyStoneWallC_00", "MossyStoneWallC_SM_MossyStoneWallC_00"], bench: ["SM_OldWoodenBench", "OldWoodenBench"],
    door: ["SM_OldWoodenDoor", "OldWoodenDoor"], road: ["SM_RoadMeshLayered", "RoadA_SM_RoadMeshLayered"], roof: ["SM_RoofBack", "RoofBack_01", "RoofBack_02"],
    roofHole: ["SM_RoofHole_01", "RoofP_01"], wall: ["SM_StoneWall", "StoneWall"], hook: ["SM_WallMountedMetalHook", "WallMountedMetalHook"],
};
function envMesh(name, stage, position, kind, rotation = [0, 0, 0], scale = [1, 1, 1], castShadow = true) {
    const [asset, ...slots] = ENV[kind];
    const actor = mesh(name, stage, position, scale, "", rotation, `Environment/MedievalChapel/${asset}/${asset}.masset`, 0, castShadow);
    actor.Components[0].SlotMaterials = slots.map(n => `FieldIntro/Env/M_${n}.masset`);
    return actor;
}
const glowMesh = (name, stage, p, s, material, primitive = 2) => mesh(name, stage, p, s, material, [0, 0, 0], "", primitive, false);

function light(name, stage, p, power, color, radius, {rotation = [0, 0, 0], cone, shadows = false} = {}) {
    const comp = clone(byName("OssuaryChamberBrazier1Light").Components[0]);
    comp.Transform = transform(shifted(p, stage), rotation);
    comp.Intensity = power;
    comp.LightColor = rgba(color);
    comp.AttenuationRadius = radius;
    comp.CastShadows = shadows;
    if (cone) {
        comp.Class = "USpotLightComponent";
        comp.Name = "SpotLightComponent";
        [comp.InnerConeAngle, comp.OuterConeAngle] = cone;
    }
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
const pose = (stage, [x, y, z, pitch = 0, yaw = 0, roll = 0]) => [...shifted([x, y, z], stage), pitch, yaw, roll];
function view(name, stage, lens, keys, focus, fstop = 2.8) {
    const poses = keys.map(([s, coords, interp]) => [s, pose(stage, coords), interp]);
    const [x, y, z, pitch, yaw, roll] = poses[0][1];
    const camera = add(name, "ACameraActor", {
        Class: "UCameraComponent", Name: "CameraComponent",
        Transform: transform([x, y, z], [pitch, yaw, roll]),
        UseFieldOfView: false, SensorHeight: 24, FocalLength: lens,
        DepthOfField: {Enabled: Boolean(focus), FocalDistance: focus ?? 5, FStop: fstop, MaxBlurRadius: 10, ApertureShape: 0, NearBlur: true, FarBlur: true},
        AttachParent: ""
    });
    cuts.push({Tick: time(poses[0][0]), Camera: bind(name, camera, [trs(poses)])});
}
// Rotates local offsets around a pivot for grouped props (yaw only, degrees).
function grouped(pivot, yaw) {
    const r = yaw * Math.PI / 180, c = Math.cos(r), s = Math.sin(r);
    return ([x, y, z], rot = [0, 0, 0]) => [[pivot[0] + x * c - y * s, pivot[1] + x * s + y * c, pivot[2] + z], [rot[0], rot[1] + yaw, rot[2]]];
}
// Celtic cross: shaft, four arms around an open centre, an outer ring and a small inner ring.
function celticCross(name, stage, pivot, yaw, size, material) {
    const at = grouped(pivot, yaw);
    const k = size, H = 2.55 * k, part = (n, p, s, rot) => { const [q, r] = at(p, rot); mesh(name + n, stage, q, s, material, r); };
    part("Base", [0, 0, .22 * k], [.62 * k, .78 * k, .44 * k]);
    part("Shaft", [0, 0, (H - .27 * k + .4 * k) / 2], [.30 * k, .40 * k, H - .27 * k - .4 * k]);
    part("ShaftFoot", [0, 0, .62 * k], [.34 * k, .48 * k, .4 * k]);
    part("ArmL", [0, -.62 * k, H], [.28 * k, .70 * k, .38 * k]);
    part("ArmR", [0, .62 * k, H], [.28 * k, .70 * k, .38 * k]);
    part("ArmTop", [0, 0, H + .62 * k], [.28 * k, .38 * k, .70 * k]);
    part("CapL", [0, -1.0 * k, H], [.31 * k, .16 * k, .56 * k]);
    part("CapR", [0, 1.0 * k, H], [.31 * k, .16 * k, .56 * k]);
    part("CapTop", [0, 0, H + 1.0 * k], [.31 * k, .56 * k, .16 * k]);
    for (const [ringName, radius, thick, depth, count] of [["Ring", .66, .15, .22, 36], ["Hub", .25, .11, .30, 20]]) {
        for (let i = 0; i < count; i++) {
            const a = i * 360 / count, r = a * Math.PI / 180;
            part(ringName + i, [0, radius * k * Math.cos(r), H + radius * k * Math.sin(r)],
                [depth * k, 2 * Math.PI * radius * k / count * 1.12, thick * k], [0, 0, -(a + 90)]);
        }
    }
}

// ---------------------------------------------------------------- stages (far from the playable Field)
const E = [0, -600, 20];   // moor + village (cuts 1-2)
const N = [0, -700, 20];   // chapel nave (cuts 3-5)
const K = [0, -760, 20];   // crypt stair (cut 6)

// ================================================================ CUT 1 + 2 : moor, mountain, village
// Ground: dense tiles near the lens, coarse tiles farther away.
for (let ix = 0; ix < 6; ix++) for (let iy = 0; iy < 6; iy++)
    mesh(`MoorNear_${ix}_${iy}`, E, [-58 + ix * 11, -30 + iy * 11, -.5 + range(-.02, .02)], [11.6, 11.6, 1], MAT.moor, [0, 0, 0], "", 1, false);
for (let ix = 0; ix < 5; ix++) for (let iy = 0; iy < 6; iy++)
    mesh(`MoorMid_${ix}_${iy}`, E, [26 + ix * 40, -90 + iy * 40, -.52], [41, 41, 1], MAT.moor, [0, 0, 0], "", 1, false);
mesh("MoorFar", E, [420, 120, -.55], [520, 900, 1], MAT.moor, [0, 0, 0], "", 1, false);

// Creek: winds from the lens to the village.
const creek = [[-41, -1.6], [-34, -.4], [-27, .8], [-19, .2], [-10, 2.2], [0, 4.6], [12, 6.2], [26, 10.5], [40, 14], [56, 19], [70, 24]];
for (let i = 0; i + 1 < creek.length; i++) {
    const [a, b] = [creek[i], creek[i + 1]];
    const length = Math.hypot(b[0] - a[0], b[1] - a[1]), yaw = Math.atan2(b[1] - a[1], b[0] - a[0]) * 180 / Math.PI;
    const width = 1.0 + i * .12;
    mesh("Creek_" + i, E, [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, .012], [length + .9, width, .02], MAT.water, [0, yaw, 0], "", 1, false);
    for (let j = 0; j < 4; j++) {
        const t = random(), side = j % 2 ? 1 : -1, r = yaw * Math.PI / 180;
        const px = a[0] + (b[0] - a[0]) * t - side * Math.sin(r) * width * .55, py = a[1] + (b[1] - a[1]) * t + side * Math.cos(r) * width * .55;
        const s = range(.18, .5);
        mesh(`CreekStone_${i}_${j}`, E, [px, py, .02], [s, s * 1.2, s * .5], MAT.rock, [0, range(0, 360), 0], rockMesh(i + j), 1);
    }
}
// Dry moor grass near the lens (yellow tufts like the reference).
for (let i = 0; i < 170; i++) {
    const near = i < 90, x = near ? range(-39.6, -33) : range(-33, -18), y = near ? range(-9, 4) : range(-16, 12);
    if (Math.abs(y - (-1.0 + (x + 41) * .14)) < 1.0) continue; // keep the creek clear
    const yaw = range(0, 360), h = range(.25, .62);
    for (let j = 0; j < 5; j++) {
        const lean = range(4, 15), a = yaw + j * 72 + range(-20, 20), r = a * Math.PI / 180, off = Math.sin(lean * Math.PI / 180) * h * .5;
        mesh(`Grass_${i}_${j}`, E, [x + Math.cos(r) * off, y + Math.sin(r) * off, h * .45], [.006, .018, h], MAT.grass,
            [0, a, lean], "", 1, false);
    }
}
for (let i = 0; i < 26; i++) {
    const x = range(-30, 60), y = range(-25, 30), s = range(.4, 1.6);
    mesh("MoorRock_" + i, E, [x, y, -.1], [s, s * range(.8, 1.3), s * .6], MAT.rock, [0, range(0, 360), 0], rockMesh(i), 1);
}
// Mountain wall to the right, its top lost in cloud.
const peaks = [[150, 55, 60, 95], [175, 105, 85, 140], [165, 165, 70, 120], [210, 220, 100, 165], [150, 230, 70, 105],
    [200, -15, 60, 70], [250, -100, 80, 55], [260, 320, 130, 180], [128, 120, 40, 55], [118, 70, 30, 34], [135, 18, 30, 30]];
peaks.forEach(([x, y, w, h], i) =>
    mesh("Mountain_" + i, E, [x, y, -h * .18], [w, w * .9, h], MAT.mountain, [range(-6, 6), i * 37, range(-6, 6)], rockMesh(i), 1, false));
for (let i = 0; i < 7; i++)  // cloud banks in front of the upper slopes
    mesh("Cloud_" + i, E, [112 + i * 22, 120, 62 + i * 9], [1, 1400, 260], MAT.mist, [0, 0, 0], "", 1, false);

// Village street and chapel (front faces the moor, -X).
const V = [78, 32, 0];
const vat = (x, y, z) => [V[0] + x, V[1] + y, V[2] + z];
// Street: the layered mud road, tiled toward the chapel, with loose stones.
for (let i = 0; i < 5; i++) envMesh("Street_" + i, E, vat(-27 + i * 8.2, 0, -.06), "road", [0, 0, 0], [1, 1.05, 1], false);
for (let i = 0; i < 14; i++) {
    const sz = range(.2, .5);
    mesh("StreetStone_" + i, E, vat(range(-22, 10), range(-2.0, 2.0), .02), [sz, sz, sz * .4], MAT.rock, [0, range(0, 360), 0], rockMesh(i), 1);
}
// House kit from the downloaded pieces: drystone courses (4.3 m x 1.33 m), a half-timbered gable on each end
// and roof panels (1.3 m wide, the RoofHole piece) laid up to the ridge. Ruin comes from leaving pieces out.
const WALL = 4.3, COURSE = 1.22, GABLE_H = 2.6, PANEL = 1.29, ROOF_STEEPEN = -12.6;
function stoneRun(name, stage, at, yaw, length, courses, openings = []) {   // courses of wall pieces from at, running along yaw
    const r = yaw * Math.PI / 180, n = Math.max(1, Math.round(length / WALL));
    if (!Array.isArray(openings)) openings = [openings];
    for (let c = 0; c < courses; c++) for (let i = 0; i < n; i++) {
        // pieces of this slot left after cutting the openings that reach this course
        let parts = [[i * length / n, (i + 1) * length / n]];
        for (const o of openings) {
            if (c < (o.from ?? 0) || c >= o.courses) continue;
            const g0 = o.at - o.width / 2, g1 = o.at + o.width / 2;
            parts = parts.flatMap(([p, q]) => [[p, Math.min(q, g0)], [Math.max(p, g1), q]]).filter(([p, q]) => q - p > .12);
        }
        parts.forEach(([p, q], k) => {
            const m = (p + q) / 2;
            envMesh(`${name}_${c}_${i}_${k}`, stage, [at[0] + Math.cos(r) * m, at[1] + Math.sin(r) * m, at[2] + c * COURSE], "wall", [0, yaw, 0], [(q - p) / WALL, 1, 1]);
        });
    }
}
// House along +X from x0 (front gable faces the moor, -X), centred on y = cy.
function house(name, x0, cy, length, courses, {roof = 1, backGable = true, door, missingWall} = {}) {
    const z0 = 0, eave = courses * COURSE;
    for (const side of [-1, 1]) {   // run so the rough back of each piece faces inward
        const at = side < 0 ? vat(x0, cy - WALL / 2, z0) : vat(x0 + length, cy + WALL / 2, z0);
        stoneRun(name + "Side" + side, E, at, side < 0 ? 0 : 180, length, missingWall === side ? 1 : courses);
    }
    stoneRun(name + "Front", E, vat(x0, cy + WALL / 2, z0), -90, WALL, courses, door);
    stoneRun(name + "Back", E, vat(x0 + length, cy - WALL / 2, z0), 90, WALL, courses);
    envMesh(name + "GableFront", E, vat(x0, cy, eave - .05), "gable", [0, 90, 0]);
    if (backGable) envMesh(name + "GableBack", E, vat(x0 + length, cy, eave - .05), "gable", [0, -90, 0]);
    const panels = Math.round(length / PANEL);
    for (let i = 0; i < panels; i++) for (const side of [-1, 1]) {
        if (random() > roof) continue;
        const x = x0 + (i + .5) * length / panels;
        envMesh(`${name}Roof_${side}_${i}`, E, vat(x, cy + side * WALL / 4, eave + GABLE_H / 2 - .05), "roofHole",
            [0, side < 0 ? 0 : 180, ROOF_STEEPEN], [length / panels / PANEL, 1, 1]);
    }
}
const SH = 2.5;  // half width of the street
house("HouseL1", -25, -(SH + WALL / 2), 8.6, 2, {roof: .55});
house("HouseR1", -24, SH + WALL / 2, 8.6, 2, {roof: .7, missingWall: 1});
house("HouseL2", -13.5, -(SH + WALL / 2) - .4, 4.3, 2, {roof: .35, backGable: false});
house("HouseR2", -13, SH + WALL / 2 + .3, 6.4, 1, {roof: 0, backGable: false});
house("HouseL3", -4, -(SH + WALL / 2) - .8, 4.3, 2, {roof: .8});
house("HouseR3", -4.5, SH + WALL / 2 + .9, 5.2, 2, {roof: .5});
for (let i = 0; i < 5; i++) {   // fallen roof panels and broken stairs in the street edge
    const side = i % 2 ? 1 : -1;
    envMesh("FallenPanel_" + i, E, vat(-21 + i * 4.6, side * range(1.7, 2.2), .45), "roofHole", [range(-8, 8), range(-30, 30) + (side < 0 ? 0 : 180), range(-30, -20)], [.9, .8, .8]);
}
envMesh("RubbleStairs", E, vat(-9, -2.4, 0), "stairs", [0, 90, 0], [3, 3, 3]);
// Chapel: the same kit in three courses with a doorway, the wooden door ajar, belfry and ringed cross on the front gable.
const C0 = 12, CL = 8.6, CH = 3 * COURSE, CW = WALL / 2;
house("Chapel", C0, 0, CL, 3, {roof: 1, door: {at: WALL / 2, width: 1.25, courses: 2}});
envMesh("ChapelDoor", E, vat(C0 + .05, .62, 0), "door", [0, -90 + 25, 0], [1.08, 1, 1.15]);
mesh("ChapelDoorway", E, vat(C0 + .45, 0, 1.1), [.1, 1.25, 2.2], MAT.black, [0, 0, 0], "", 1, false);
const ridge = CH + GABLE_H;
const BZ = ridge - .4;
for (const [dx, dy] of [[-1, -1], [-1, 1], [1, -1], [1, 1]])
    mesh(`BelfryPier_${dx}_${dy}`, E, vat(C0 + .55 + dx * .42, dy * .42, BZ + .75), [.2, .2, 1.5], MAT.chapel);
mesh("BelfryBase", E, vat(C0 + .55, 0, BZ), [1.1, 1.1, .25], MAT.chapel);
mesh("BelfryCap", E, vat(C0 + .55, 0, BZ + 1.55), [1.2, 1.2, .18], MAT.chapel);
mesh("BelfrySpireA", E, vat(C0 + .55, 0, BZ + 1.85), [.82, .82, .45], MAT.slate, [0, 45, 0]);
mesh("BelfrySpireB", E, vat(C0 + .55, 0, BZ + 2.15), [.42, .42, .3], MAT.slate, [0, 45, 0]);
mesh("Bell", E, vat(C0 + .55, 0, BZ + .85), [.38, .38, .42], MAT.bronze, [0, 0, 0], "", 2);
mesh("BellYoke", E, vat(C0 + .55, 0, BZ + 1.12), [.1, .7, .08], MAT.ruin);
celticCross("ChapelCross", E, vat(C0 + .55, 0, BZ + 2.15), 0, .26, MAT.bronze);
// Drystone field walls around the chapel yard.
stoneRun("YardWallL", E, vat(C0 - 6, -CW - 3.2, 0), 0, 8.6, 1);
stoneRun("YardWallR", E, vat(C0 - 6, CW + 3.2, 0), 0, 8.6, 1);
// Graves around the chapel front.
for (let i = 0; i < 9; i++) {
    const side = i % 2 ? 1 : -1, x = C0 - range(1.2, 4.5), y = side * range(2.2, 5);
    if (i % 3 === 0) celticCross("Grave" + i, E, vat(x, y, 0), range(-20, 20), range(.22, .3), MAT.chapel);
    else mesh("GraveSlab_" + i, E, vat(x, y, .32), [.12, .42, .65], MAT.chapel, [range(-8, 8), range(-15, 15), range(-10, 10)]);
}
// Dead tree behind the left houses.
{
    const base = vat(C0 + 1.5, -6.2, 0);
    mesh("DeadTrunk", E, [base[0], base[1], 2.2], [.32, .32, 4.4], MAT.bark, [0, 0, -4]);
    const limbs = [[3.4, 40, 30, 2.2], [3.9, -35, 150, 2.0], [2.7, 55, 240, 1.6], [4.3, 25, 300, 1.7], [3.0, -50, 90, 1.4], [4.5, 60, 200, 1.2]];
    limbs.forEach(([z, pitch, yaw, len], i) => {
        const r = yaw * Math.PI / 180, lean = Math.cos(pitch * Math.PI / 180) * len / 2;
        mesh("DeadLimb_" + i, E, [base[0] + Math.cos(r) * lean, base[1] + Math.sin(r) * lean, z + Math.sin(Math.abs(pitch) * Math.PI / 180) * len / 2],
            [len, .1, .1], MAT.bark, [Math.abs(pitch), yaw, 0]);
        for (let j = 0; j < 2; j++)
            mesh(`DeadTwig_${i}_${j}`, E, [base[0] + Math.cos(r) * lean * 2, base[1] + Math.sin(r) * lean * 2, z + Math.sin(Math.abs(pitch) * Math.PI / 180) * len + .2],
                [.8, .045, .045], MAT.bark, [range(20, 60), yaw + (j ? 35 : -35), 0]);
    });
}

// Drystone field walls running off across the moor toward the village (cut 1 midground), with breaks in them.
for (const [x0, y0, yaw, n] of [[-30, 7, 8, 6], [-24, -12, 18, 7], [-12, 11, 4, 9], [2, -18, 14, 8]]) {
    const r = yaw * Math.PI / 180;
    for (let i = 0; i < n; i++) {
        if (random() < .18) continue;
        envMesh(`FieldWall_${x0}_${i}`, E, [x0 + Math.cos(r) * i * 4.1, y0 + Math.sin(r) * i * 4.1, -.08], "wall", [0, yaw + range(-3, 3), 0], [1, 1, range(.55, .8)]);
    }
}

// Foreground Celtic cross (cut 1), backlit against the bright cloud.
celticCross("MoorCross", E, [-36.2, -5.55, 0], -8, 1.0, MAT.silhouette);
mesh("MoorCrossMound", E, [-36.2, -5.55, -.25], [2.4, 2.6, .7], MAT.rock, [0, 20, 0], rockMesh(2), 1);

// ================================================================ CUT 3 + 4 + 5 : chapel nave
const NL = 16, NW = 4.3, NH = 4 * COURSE;
mesh("NaveFloor", N, [NL / 2, 0, -.3], [NL + 4, NW * 2 + 1, .5], MAT.cryptWall, [0, 0, 0], "", 1, false);
// Flagstone floor: the moss-stone floor piece (2.44 x 2.54 m, origin at its +X edge) tiled, alternately turned.
for (let i = 0; i < 7; i++) for (let j = 0; j < 4; j++) {
    const cx = -.3 + (i + .5) * 2.44, cy = -NW - .2 + (j + .5) * 2.4, turn = (i + j) % 2 ? 180 : 0;
    envMesh(`NaveFlag_${i}_${j}`, N, [cx + (turn ? -1.1 : 1.1), cy, -.19], "floor", [0, turn, 0], [1, .95, 1], false);
}
// Walls: four drystone courses; the entry wall has the doorway and a slit window either side.
stoneRun("NaveWallL", N, [0, -(NW + .5), 0], 0, NL, 4);
stoneRun("NaveWallR", N, [NL, NW + .5, 0], 180, NL, 4);
stoneRun("NaveAltarWall", N, [NL + .65, -(NW + .5), 0], 90, 2 * NW + 1, 4);
stoneRun("EntryWall", N, [-.5, NW + .5, 0], -90, 2 * NW + 1, 4, [
    {at: NW + .5, width: 1.58, courses: 2},
    {at: NW + .5 - 3.4, width: .34, from: 1, courses: 2},
    {at: NW + .5 + 3.4, width: .34, from: 1, courses: 2}]);
// Pews: the old benches, nine rows a side, two knocked askew.
for (const side of [-1, 1]) for (let row = 0; row < 9; row++) {
    const x = 2.0 + row * 1.32 + range(-.06, .06), y = side * (2.7 + range(-.08, .08)), yaw = range(-4, 4);
    const broken = (row === 4 && side < 0) || (row === 7 && side > 0);
    envMesh(`Pew_${side}_${row}`, N, [x, y, broken ? .12 : 0], "bench", broken ? [0, yaw + 18, side * 14] : [0, yaw, 0], [1.3, 1.34, 1]);
    // backrest: two rough rails on posts behind the seat
    const back = x - .26;
    if (!broken) {
        for (const z of [.68, .92]) mesh(`PewRail_${side}_${row}_${z}`, N, [back, y, z], [.05, 2.5, .13], MAT.pew, [range(-4, 0), yaw, range(-1, 1)]);
        for (const end of [-1, 1]) mesh(`PewPost_${side}_${row}_${end}`, N, [back, y + end * 1.2, .5], [.07, .07, 1.0], MAT.pew, [0, yaw, 0]);
    } else mesh(`PewRail_${side}_${row}`, N, [back + .3, y, .1], [.05, 2.5, .13], MAT.pew, [80, yaw + 10, 0]);
}
mesh("NaveAltar", N, [NL - 1.2, 0, .5], [.9, 2.2, 1.0], MAT.chapel);
// Outside the door: a bright overcast card the door will shut out.
mesh("DoorSky", N, [-4.5, 0, 2], [.1, 9, 6], MAT.sky, [0, 0, 0], "", 1, false);
mesh("DoorStep", N, [-2.2, 0, -.05], [4, 4, .1], MAT.moor, [0, 0, 0], "", 1, false);
// Door: one oak leaf on a hinge at +Y, open against the inner wall until it slams.
const hinge = [-.06, .79, 0], doorScale = [1.5, 1, 2 * COURSE / 1.9];
const door = envMesh("Door_Main", N, hinge, "door", [0, -6, 0], doorScale);
const doorAngle = t => {  // degrees open
    if (t < 17.18) return 84 + 1.2 * Math.sin(t * 1.7);
    if (t < 17.44) { const u = (t - 17.18) / .26; return 84 * (1 - u * u * u); }
    const u = (t - 17.44) / .14; return t < 17.58 ? 2.6 * Math.sin(Math.PI * u) * Math.exp(-u * 2) : 0;
};
// The leaf's width runs along local +X from the hinge: closed it points to world -Y (yaw -90), open swings inward.
const doorPose = t => pose(N, [...hinge, 0, doorAngle(t) - 90, 0]);
{
    const keys = [[0, doorPose(0)]];
    for (let t = 14; t <= 17.7; t += t >= 17.1 && t <= 17.62 ? .02 : .5) keys.push([+t.toFixed(3), doorPose(t)]);
    bind("Door_Main", door, [trs(keys)]);
}
door.Components[0].Transform = transform(doorPose(0).slice(0, 3), [0, doorAngle(0) - 90, 0], doorScale);

// Light coming through the doorway and the two slits.
const beam = (name, from, to, width, height, layers, alpha) => {
    const dx = to[0] - from[0], dz = to[2] - from[2], dy = to[1] - from[1];
    const length = Math.hypot(dx, dy, dz), pitch = Math.atan2(dz, Math.hypot(dx, dy)) * 180 / Math.PI, yaw = Math.atan2(dy, dx) * 180 / Math.PI;
    const mid = [(from[0] + to[0]) / 2, (from[1] + to[1]) / 2, (from[2] + to[2]) / 2];
    const made = [];
    for (let i = 0; i < layers; i++) {
        const f = 1 - i / layers * .62;
        made.push(mesh(`${name}_${i}`, N, mid, [length, width * f, height * f], MAT.beam, [pitch, yaw, 0], "", 1, false));
    }
    return made;
};
const beams = [
    ...beam("DoorBeam", [-.6, 0, 1.5], [6.4, 0, -.4], 1.35, 1.9, 5),
    ...beam("SlitBeamL", [-.5, -3.4, 1.9], [3.6, -3.0, -.3], .22, .8, 2),
    ...beam("SlitBeamR", [-.5, 3.4, 1.9], [3.6, 3.0, -.3], .22, .8, 2),
];
beams.forEach((b, i) => {
    const t = b.Components[0].Transform, s = [t.Scale.X, t.Scale.Y, t.Scale.Z], p = [t.Location.X, t.Location.Y, t.Location.Z, t.Rotation.Pitch, t.Rotation.Yaw, 0];
    const off = [...p.slice(0, 3), p[3], p[4], 0, .001, .001, .001];
    const on = [...p, ...s];
    bind("Light shaft " + i, b, [trs([[0, off, "Constant"], [7.99, off, "Constant"], [8.0, on], [11.0, on], [14.0, [...p, s[0], s[1] * .9, s[2] * .8]],
        [17.2, [...p, s[0], s[1] * .7, s[2] * .7]], [17.44, off, "Constant"]])]);
});
const doorSpot = light("DoorSpot", N, [-3.4, .05, 3.0], 0, [.78, .86, 1.0], 18, {rotation: [-27, 0, 0], cone: [10, 24], shadows: true});
bind("Opening beam 1", doorSpot, [prop("Intensity", [[0, 0, "Constant"], [7.99, 0, "Constant"], [8, 3.6], [11, 3.2], [14, 1.8], [17.18, 1.8], [17.44, 0]])]);
for (const side of [-1, 1]) {
    const slit = light("SlitSpot_" + side, N, [-2.3, side * 3.55, 2.6], 0, [.74, .82, .98], 10, {rotation: [-30, -side * 5, 0], cone: [4, 11]});
    bind("Opening beam " + (side < 0 ? 2 : 3), slit, [prop("Intensity", [[0, 0, "Constant"], [7.99, 0, "Constant"], [8, 1.6], [11, 1.4], [14, .7], [17.44, 0]])]);
}
const naveFill = light("NaveFill", N, [8, 0, 4.4], 0, [.55, .62, .74], 12);
bind("Nave fill", naveFill, [prop("Intensity", [[0, 0, "Constant"], [7.99, 0, "Constant"], [8, 1.0], [11, .8], [14, .35], [17.44, .2], [17.5, 0]])]);
// Dust drifting in the shafts.
for (let i = 0; i < 34; i++) {
    const inSlit = i >= 24, side = i % 2 ? 1 : -1;
    const x = inSlit ? range(.3, 2.8) : range(.2, 5.2), y = inSlit ? side * range(3.0, 3.4) : range(-.55, .55);
    const z = (inSlit ? 1.2 : 1.35) - (x + .5) * (inSlit ? .38 : .27) + range(-.3, .45), s = range(.008, .018);
    const dust = glowMesh("NaveDust_" + i, N, [x, y, Math.max(.1, z)], [s, s, s], MAT.dust);
    const p0 = pose(N, [x, y, Math.max(.1, z)]), p1 = pose(N, [x + range(.1, .35), y + range(-.12, .12), Math.max(.1, z) + range(.05, .25)]);
    bind("Floating nave dust " + i, dust, [trs([[0, [...p0, 0, 0, 0], "Constant"], [7.99, [...p0, 0, 0, 0], "Constant"], [8, [...p0, s, s, s]],
        [14, [...p1, s, s, s]], [17.44, [...p1, 0, 0, 0], "Constant"]])]);
}
// Hunter for the close-up (cut 5): stands in the aisle facing away from the door.
function character(name, stage, p, yaw, clip) {
    return add(name, "ASkeletalMeshActor", {
        Class: "USkeletalMeshComponent", Name: "SkeletalMeshComponent", Transform: transform(shifted(p, stage), [0, yaw, 0]),
        SkeletalMesh: "LocalHunter/Hunter.masset", Skeleton: "LocalHunter/Hunter_Skeleton.masset",
        Animation: "LocalHunter/" + clip + ".masset", PlayRate: 0, Looping: true, CollisionEnabled: false,
        ApplyRootMotionToActor: false, CastShadow: true, AttachParent: ""
    });
}
character("HunterCloseUp", N, [4.0, -.4, 0], -90, "plw_LongSword_100_001");
const rim = light("FaceRim", N, [2.6, .55, 2.0], 0, [.70, .80, .98], 4.0);
bind("Face rim", rim, [prop("Intensity", [[0, 0, "Constant"], [13.99, 0, "Constant"], [14, 2.6], [17.18, 2.6], [17.44, 0]])]);
const fill = light("FaceFill", N, [5.4, -1.25, 1.2], 0, [.62, .62, .66], 3.0);
bind("Face fill", fill, [prop("Intensity", [[0, 0, "Constant"], [13.99, 0, "Constant"], [14, .55], [17.44, .55], [17.47, .12], [17.5, 0]])]);

// ================================================================ CUT 6 : crypt stair
// Shared with Scripts/FieldIntro.lua: tread run R, rise H, step period P, first visible contact T0 on tread J0.
const R = .32, H = .18, P = .62, T0 = 18.55, J0 = 3, TREADS = 22;
const top = j => -(j + 1) * H;
for (let j = -2; j < TREADS; j++) {
    const z = j < 0 ? 0 : top(j), x0 = j < 0 ? j * R - 1.2 : j * R, len = j < 0 ? R + 1.2 : R;
    mesh("StairTread_" + j, K, [x0 + len / 2 + range(-.004, .004), range(-.01, .01), z - .3], [len + .02, 1.62, .6], MAT.stair, [range(-.4, .4), range(-.6, .6), range(-.5, .5)]);
    if (j >= 0) mesh("StairNosing_" + j, K, [j * R + .015, range(-.02, .02), z - .02], [.05, 1.6 - range(0, .25), .05], MAT.stair, [0, 0, range(-1, 1)]);
}
for (const side of [-1, 1]) {
    // drystone courses stepping down with the stair; pieces overlap so the joints never open
    for (let i = 0; i < 9; i++) {
        const x = -2.6 + i * 1.35, floor = x < 0 ? 0 : -(x / R + 1) * H, base = Math.floor((floor - .7) / COURSE) * COURSE;
        for (let row = 0; row < 5; row++)
            envMesh(`CryptWall_${side}_${i}_${row}`, K, [x + (row % 2) * .6, side * 1.3, base + row * 1.05], "wall", [0, side < 0 ? 0 : 180, 0], [.75, 1, 1]);
    }
}
mesh("CryptCeiling", K, [2.0, 0, 1.0], [9.0, 2.4, .3], MAT.black, [Math.atan2(H, R) * 180 / Math.PI, 0, 0], "", 1, false);
// Hunter for the descent. Scripts/FieldIntro.lua moves and poses it every frame.
character("HunterStairs", K, [0, 0, 0], -90, "plw_LongSword_100_004");
// Torches: lit one by one from the top of the stair downward, 0.6 s apart from 19.0 s.
const rootX = t => (J0 + (t - T0) / P) * R - .04;
const torchX = [-1.15, -.24, .57, 1.28, 1.99];
torchX.forEach((x, i) => {
    const side = i % 2 ? 1 : -1, ignite = 19 + i * .6, label = "TorchLight_0" + (i + 1);
    const tread = Math.floor(x / R), z = (x < 0 ? 0 : top(tread)) + .78, y = side * .74;
    // iron hook in the wall with an old lantern hanging from it; the flame sits inside the lantern cage
    envMesh("LanternHook_" + i, K, [x, side * .82, z + .42], "hook", [0, side < 0 ? 90 : -90, 0], [1.4, 1.4, 1.4]);
    envMesh("Lantern_" + i, K, [x, y + side * .02, z + .4], "lantern", [0, range(0, 360), 0], [1.1, 1.1, 1.1]);
    const flame = glowMesh("TorchFlame_" + i, K, [x, y, z + .17], [.001, .001, .001], MAT.flame);
    const core = glowMesh("TorchCore_" + i, K, [x, y, z + .13], [.001, .001, .001], MAT.flameCore);
    const torch = light(label, K, [x, y - side * .1, z + .16], 0, [1, .55, .22], 4.2, {shadows: true});
    const lightKeys = [[0, 0, "Constant"], [ignite, 0], [ignite + .07, 7.5], [ignite + .25, 3.6]];
    const flameKeys = [[0, 0, "Constant"], [ignite, 0], [ignite + .07, 1.6], [ignite + .25, .95]];
    for (let t = ignite + .36; t < 24; t += .09) {
        const flutter = .82 + .12 * Math.sin(t * 43 + i * 2.1) + .07 * Math.sin(t * 77 - i) + .05 * Math.sin(t * 13 + i * 5);
        lightKeys.push([+t.toFixed(3), 4.3 * flutter]);
        flameKeys.push([+t.toFixed(3), flutter]);
    }
    bind(label, torch, [prop("Intensity", lightKeys)]);
    const at = pose(K, [x, y, z + .17]), atCore = pose(K, [x, y, z + .13]);
    bind("Torch flame " + (i + 1), flame, [trs(flameKeys.map(([t, f, c]) => [t, [...at, .07 * f, .07 * f, .14 * f * (1 + .08 * Math.sin(t * 31))], c]))]);
    bind("Torch core " + (i + 1), core, [trs(flameKeys.map(([t, f, c]) => [t, [...atCore, .035 * f, .035 * f, .07 * f], c]))]);
    for (let j = 0; j < 5; j++) {  // ignition sparks
        const s = glowMesh(`TorchSpark_${i}_${j}`, K, [x, y, z + .15], [.001, .001, .001], MAT.spark);
        const end = [x + range(-.15, .15), y - side * range(0, .2), z + .3 + range(.15, .5)];
        bind(`Torch spark ${i}.${j}`, s, [trs([[0, [...at, 0, 0, 0], "Constant"], [ignite, [...at, 0, 0, 0]], [ignite + .05, [...at, .02, .02, .02]],
            [ignite + range(.35, .6), [...pose(K, end), .004, .004, .004]], [ignite + .7, [...pose(K, end), 0, 0, 0], "Constant"]])]);
    }
});
// A faint cold spill from the top of the stair so the boots read in the dark before the first torch.
const spill = light("StairSpill", K, [-2.4, 0, 1.8], 0, [.55, .62, .78], 8, {rotation: [-22, 0, 0], cone: [14, 34]});
bind("Stair spill", spill, [prop("Intensity", [[0, 0, "Constant"], [18.19, 0, "Constant"], [18.2, .9], [19.5, .7], [24, .5]])]);
// Dust and grit kicked from the treads on each footfall.
for (let k = 0; k < 8; k++) {
    const t = T0 + k * P, j = J0 + k, side = k % 2 ? -1 : 1;  // right foot on even steps (world +Y)
    const fx = j * R + .2, fy = side * .11, fz = top(j);
    for (let n = 0; n < 4; n++) {
        const puff = glowMesh(`FootPuff_${k}_${n}`, K, [fx, fy, fz + .02], [.001, .001, .001], MAT.puff);
        const from = pose(K, [fx + range(-.05, .08), fy + range(-.08, .08), fz + .03]);
        const to = pose(K, [fx + range(-.1, .25), fy + range(-.25, .25), fz + range(.06, .16)]);
        const size = range(.015, .028);
        bind(`Footfall dust ${k}.${n}`, puff, [trs([[0, [...from, 0, 0, 0], "Constant"], [t, [...from, 0, 0, 0]], [t + .06, [...from, size * .6, size * .6, size * .35]],
            [t + .55, [...to, size * 1.6, size * 1.6, size * .9]], [t + .9, [...to, 0, 0, 0], "Constant"]])]);
    }
    for (let n = 0; n < 3; n++) {
        const grit = mesh(`FootGrit_${k}_${n}`, K, [fx, fy, fz + .01], [.001, .001, .001], MAT.stair, [0, 0, 0], "", 1, false);
        const from = pose(K, [fx + .1, fy + range(-.05, .05), fz + .012]), peak = pose(K, [fx + range(.12, .22), fy + range(-.16, .16), fz + range(.05, .1)]);
        const land = j + 1, to = pose(K, [land * R + range(.05, .25), fy + range(-.2, .2), top(land) + .01]);
        const s = range(.012, .022);
        bind(`Footfall grit ${k}.${n}`, grit, [trs([[0, [...from, 0, 0, 0, 0, 0, 0], "Constant"], [t, [...from, 0, 0, 0, s, s, s]], [t + .12, [...peak, 40, 60, 10, s, s, s]],
            [t + .3, [...to, 90, 120, 30, s, s, s]], [23.9, [...to, 90, 120, 30, s, s, s]]])]);
    }
}

// ================================================================ global lights + fog per cut
const moon = byName("TempleMoon"), dusk = byName("TempleDuskFill"), mist = byName("TempleLowMist");
{
    const m = moon.Components[0], d = dusk.Components[0];
    const mp = [m.Transform.Location.X, m.Transform.Location.Y, m.Transform.Location.Z];
    const dp = [d.Transform.Location.X, d.Transform.Location.Y, d.Transform.Location.Z];
    const mr = m.Transform.Rotation, dr = d.Transform.Rotation;
    bind("Moon direction", moon, [
        trs([[0, [...mp, -16, 172, 0], "Constant"], [3.99, [...mp, -16, 172, 0], "Constant"], [4, [...mp, -30, 152, 0], "Constant"], [8, [...mp, -30, 152, 0], "Constant"],
            [8.01, [...mp, mr.Pitch, mr.Yaw, mr.Roll], "Constant"], [24, [...mp, mr.Pitch, mr.Yaw, mr.Roll], "Constant"]]),
        prop("Intensity", [[0, 1.25, "Constant"], [3.99, 1.25, "Constant"], [4, .95, "Constant"], [7.99, .95, "Constant"], [8, 0, "Constant"], [24, 0, "Constant"]])]);
    bind("Dusk fill", dusk, [
        trs([[0, [...dp, -25, 10, 0], "Constant"], [24, [...dp, -25, 10, 0], "Constant"]]),
        prop("Intensity", [[0, .42, "Constant"], [3.99, .42, "Constant"], [4, .22, "Constant"], [7.99, .22, "Constant"], [8, 0, "Constant"], [24, 0, "Constant"]])]);
    const mz = mist.Components[0].Transform.Location;
    bind("Intro fog", mist, [
        trs([[0, [mz.X, -600, 20], "Constant"], [7.99, [mz.X, -600, 20], "Constant"], [8, [mz.X, -700, 20], "Constant"], [17.99, [mz.X, -700, 20], "Constant"], [18, [mz.X, -760, 18], "Constant"], [24, [mz.X, -760, 18], "Constant"]]),
        prop("FogDensity", [[0, .0068, "Constant"], [3.99, .0068, "Constant"], [4, .028, "Constant"], [7.99, .028, "Constant"], [8, .01, "Constant"], [24, .01, "Constant"]]),
        prop("FogHeightFalloff", [[0, .018, "Constant"], [3.99, .018, "Constant"], [4, .22, "Constant"], [7.99, .22, "Constant"], [8, .4, "Constant"], [24, .4, "Constant"]]),
        prop("StartDistance", [[0, 6, "Constant"], [3.99, 6, "Constant"], [4, 3, "Constant"], [7.99, 3, "Constant"], [8, 2, "Constant"], [24, 2, "Constant"]]),
        prop("EndDistance", [[0, 0, "Constant"], [24, 0, "Constant"]]),
        prop("FogMaxOpacity", [[0, .82, "Constant"], [3.99, .82, "Constant"], [4, .72, "Constant"], [7.99, .72, "Constant"], [8, .08, "Constant"], [24, .08, "Constant"]])]);
}

// ================================================================ cameras (2.39:1 is drawn by the Lua overlay)
view("01_Moor", E, 35, [[0, [-40.2, -4.55, 1.95, 2.2, 4.6]], [4, [-39.45, -4.42, 1.95, 2.0, 6.0]]]);
view("02_ChapelApproach", E, 40, [[4, vat(-20.5, 0, 1.68).concat([4.6, 0])], [8, vat(-18.2, 0, 1.70).concat([5.2, 0])]]);
// nearly locked off overhead: the doorway at the bottom of frame, the Hunter walks up into it and stops
view("03_04_NaveOverhead", N, 24, [[8, [1.2, -.3, 8.0, -90, 0]], [14, [3.2, -.3, 7.6, -90, 0]]]);
{   // cut 5: handheld micro-drift, then a hard jolt on the slam
    const base = [5.2, -.2, 1.40, -2.0, 193.0, 0];
    const keys = [];
    for (let t = 14; t < 17.44; t += .23) {
        const n = (t - 14) * 1.7;
        keys.push([+t.toFixed(3), [base[0] - .05 * (t - 14) / 3.4, base[1] + .006 * Math.sin(n * 1.3), base[2] + .005 * Math.sin(n * 1.9 + 1),
            base[3] + .25 * Math.sin(n * 1.1), base[4] + .35 * Math.sin(n * .8 + 2), .3 * Math.sin(n * 1.5)], "Cubic"]);
    }
    const last = keys[keys.length - 1][1];
    const jolt = [[17.44, 0], [17.455, 1], [17.47, -.8], [17.485, .6], [17.5, -.4]];
    for (const [t, a] of jolt) keys.push([t, [last[0] - .012 * a, last[1] + .02 * a, last[2] + .025 * a, last[3] + 1.6 * a, last[4] - 1.4 * a, 2.2 * a]]);
    keys.push([18, keys[keys.length - 1][1]]);
    view("05_HunterAndDoor", N, 75, keys, .98, 2.0);
}
{   // cut 6: low in front of the boots, tracking down with them and slowly panning down
    const keys = [];
    for (let t = 18; t <= 24.001; t += .25) {
        const x = rootX(t) + 1.15, u = (t - 18) / 6;
        const z = top(Math.floor(rootX(t) / R)) + .30;
        keys.push([+t.toFixed(2), [x, -.12, z, -4 - 9 * smooth(u), 184 + 1.2 * Math.sin(t * .9), 0]]);
    }
    view("06_StairDescent", K, 50, keys, 1.15, 2.8);
    // Soft warm fill riding with the camera so the boots read against the dark treads.
    const fill = light("BootFill", K, [0, 0, 0], 0, [1, .72, .45], 2.2);
    const fillKeys = [];
    for (let t = 18; t <= 24.001; t += .25) fillKeys.push([+t.toFixed(2), pose(K, [rootX(t) + .7, .25, top(Math.floor(rootX(t) / R)) + .6])]);
    bind("Boot fill", fill, [trs(fillKeys), prop("Intensity", [[0, 0, "Constant"], [18.19, 0, "Constant"], [18.2, .9], [24, .9]])]);
}

// ================================================================ asset gallery (GALLERY=1 only: replaces every camera with one shot per asset)
if (process.env.GALLERY) {
    cuts.length = 0;
    const LIGHT = +(process.env.LIGHT || 1), G = [0, -850, 20], env = "Environment/MedievalChapel/";
    const items = ["SM_DamagedCastleStairs", "SM_JapaneseShrineStoneFloorA", "SM_ManMade_Lantern_01", "SM_MedievalModularGable4M", "SM_MossyStoneWallC_00",
        "SM_OldWoodenBench", "SM_OldWoodenDoor", "SM_RoadMeshLayered", "SM_RoofBack", "SM_RoofHole_01", "SM_StoneWall", "SM_WallMountedMetalHook"];
    const size = [.55, 2.6, .5, 4.3, 3.6, 1.9, 1.9, 8.4, 6.3, 2.6, 4.3, .18];
    mesh("GalleryGround", G, [0, 45, -.05], [60, 120, .1], MAT.floor, [0, 0, 0], "", 1, false);
    // centre [x,y,z] and view yaw per asset (from the bounds printed by FieldIntroTool meshinfo)
    const frame = [[[0,0,.12],90],[[-1.1,0,.09],0],[[0,0,-.23],0],[[0,0,1.2],90],[[0,.2,.45],90],[[0,0,.23],0],[[.5,0,.95],90],[[4.2,0,.1],0],[[0,0,0],0],[[0,0,0],0],[[0,.15,.65],90],[[.08,0,0],90]];
    items.forEach((n, i) => {
        const y = i * 10, k = size[i], [c, yaw] = frame[i], r = yaw * Math.PI / 180, d = k * 1.25 + .25;
        const eye = [c[0] - Math.cos(r) * d + Math.sin(r) * d * .35, y + c[1] - Math.sin(r) * d - Math.cos(r) * d * .35, c[2] + d * .35];
        const lookYaw = Math.atan2(y + c[1] - eye[1], c[0] - eye[0]) * 180 / Math.PI;
        const lookPitch = -Math.atan2(eye[2] - c[2], Math.hypot(c[0] - eye[0], y + c[1] - eye[1])) * 180 / Math.PI;
        envMesh("Gallery_" + n, G, [0, y, 0], Object.keys(ENV).find(k => ENV[k][0] === n));
        const key = light("GalleryKey_" + i, G, [eye[0], eye[1] - k * .5, eye[2] + k * .6], 0, [1, .97, .92], k * 6 + 4);
        bind("Gallery key " + i, key, [prop("Intensity", [[0, LIGHT, "Constant"], [24, LIGHT, "Constant"]])]);
        view("Gallery_" + i, G, 35, [[i, [...eye, lookPitch, lookYaw]], [i + .99, [...eye, lookPitch, lookYaw]]]);
    });
}

// DEBUGVIEW="stage x y z pitch yaw lens": one static camera for the whole sequence (authoring only).
if (process.env.DEBUGVIEW) {
    const [st, ...v] = process.env.DEBUGVIEW.split(" ");
    const stage = {E, N, K}[st], [x, y, z, pitch, yaw, lens = 35] = v.map(Number);
    cuts.length = 0;
    view("Debug", stage, lens, [[0, [x, y, z, pitch, yaw]], [24, [x, y, z, pitch, yaw]]]);
}

// ================================================================ write map + sequence
intro.Sequence = sequencePath;
intro.BindingTargets = targets;
intro.RestoreOnFinish = true;
intro.Components.push({Class: "ULuaScriptComponent", Id: id("OverlayScript"), Name: "FieldIntroPresentation",
    CreationMethod: 0, EditorTickable: false, TickGroup: 4, Enabled: true, ScriptPath: "Scripts/FieldIntro.lua"});
const sequence = {FormatVersion: 1, DisplayRate: 30, StartTick: 0, EndTick: lastTick, Bindings: bindings, CameraCuts: cuts};
const introLine = sceneText.match(/^[ \t]*\{"Class":"ALevelSequenceActor","Id":"7B784AA9-E5D8-4B9D-A9D7-FC25FD711609"[^\r\n]+/m);
if (!introLine || !introLine[0].endsWith(",")) throw Error("FieldIntro line was changed");
let updated = sceneText.replace(introLine[0], "                " + JSON.stringify(intro) + ",");
const listStart = updated.indexOf("[", updated.indexOf('"Actors":'));
let level = 0, quoted = false, end = -1;
for (let i = listStart; i < updated.length; i++) {
    const c = updated[i];
    if (quoted) { if (c === "\\") i++; else if (c === '"') quoted = false; }
    else if (c === '"') quoted = true;
    else if (c === "[") level++;
    else if (c === "]" && --level === 0) { end = i; break; }
}
if (end === -1) throw Error("No matching actor list close");
const newLine = sceneText.includes("\r\n") ? "\r\n" : "\n";
updated = updated.slice(0, end).trimEnd() + "," + newLine + generated.map(a => "                " + JSON.stringify(a)).join("," + newLine) + newLine + "            " + updated.slice(end);
if (JSON.parse(updated).World.PersistentLevel.Actors.length !== actors.length + generated.length) throw Error("Actor count changed");
const payload = Buffer.from(updated, "utf8");
const mapHeader = Buffer.from(source.subarray(0, sourceStart));
mapHeader.writeBigUInt64LE(BigInt(source.readBigUInt64LE(16)) + BigInt(payload.length - (sourceEnd - sourceStart)), 16);
mapHeader.writeUInt32LE(payload.length, 56);
const sequenceBytes = Buffer.from(JSON.stringify(sequence, null, 2) + "\n");
const seqHeader = Buffer.alloc(44);
seqHeader.write("MACAWAST");
seqHeader.writeUInt32LE(3, 8);
seqHeader.writeUInt32LE(6, 12);
seqHeader.writeBigUInt64LE(BigInt(sequenceBytes.length), 16);
Buffer.from(id("Asset").replaceAll("-", ""), "hex").copy(seqHeader, 24);
fs.writeFileSync(path.join(root, sequencePath), Buffer.concat([seqHeader, sequenceBytes]));
fs.writeFileSync(mapPath, Buffer.concat([mapHeader, payload, source.subarray(sourceEnd)]));
console.log(`Added ${generated.length} set actors, ${bindings.length} bindings and ${cuts.length} camera cuts.`);
