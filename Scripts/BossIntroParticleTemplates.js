const crypto = require("node:crypto");
const fs = require("node:fs");
const path = require("node:path");

const directory = "BossArena/Particles";
const stemMesh = directory + "/BossIntroFlowerStemMesh.masset";
const sphereMesh = directory + "/BossIntroFlowerHeadMesh.masset";

function placedMeshEmitter(name, mesh, material, transforms) {
    return {
        Name: name,
        LODLevels: [{
            Enabled: true,
            RequiredModule: {
                Enabled: true,
                Material: material,
                UseLocalSpace: true,
                EmitterDuration: 1,
                EmitterLoops: 1,
                MaxActiveParticles: transforms.length,
            },
            SpawnModule: {
                Enabled: true,
                Rate: {Mode: 0, Constant: 0},
                BurstList: [{Count: transforms.length, CountLow: -1, Time: 0}],
            },
            TypeDataModule: {
                Class: "UParticleModuleTypeDataMesh",
                Data: {
                    Enabled: true,
                    Mesh: mesh,
                    OverrideMaterial: true,
                    SpawnTransforms: transforms,
                },
            },
            Modules: [
                {Class: "UParticleModuleLifetime", Data: {Lifetime: {Mode: 0, Constant: 0}}},
                {Class: "UParticleModuleSize", Data: {StartSize: {Mode: 0, Constant: {X: 1, Y: 1, Z: 1}}}},
                {Class: "UParticleModuleColor", Data: {
                    StartColor: {Mode: 0, Constant: {X: 1, Y: 1, Z: 1}},
                    StartAlpha: {Mode: 0, Constant: 1},
                }},
            ],
        }],
    };
}

function writeTemplate(contentRoot, name, emitters) {
    // 맵과 같은 방식으로 재생성 때도 유지되는 네이티브 에셋 식별자
    const guid = crypto.createHash("sha256").update("BossIntro:ParticleSystem:" + name).digest().subarray(0, 16);
    const hex = guid.toString("hex").toUpperCase();
    const id = hex.replace(/^(.{8})(.{4})(.{4})(.{4})(.{12})$/, "$1-$2-$3-$4-$5");
    const payload = Buffer.from(JSON.stringify({
        Id: id,
        Name: name,
        LODDistances: [0],
        LODMethod: 1,
        ParticleSystemVersion: 1,
        Emitters: emitters,
    }));
    const header = Buffer.alloc(44);
    header.write("MACAWAST");
    header.writeUInt32LE(3, 8); // 썸네일 길이를 포함하는 에셋 헤더 버전
    header.writeUInt32LE(11, 12); // ParticleSystem 타입
    header.writeBigUInt64LE(BigInt(payload.length), 16);
    guid.copy(header, 24);
    fs.writeFileSync(path.join(contentRoot, directory, name + ".masset"), Buffer.concat([header, payload]));
}

function writeBossIntroParticleTemplates(contentRoot, stems, heads, motes) {
    fs.mkdirSync(path.join(contentRoot, directory), {recursive: true});

    // 원래 배치의 변환을 한 번에 생성하고, 컷신과 전투에서 재생성 없이 유지하는 파티클
    writeTemplate(contentRoot, "PS_BossIntroFlowers", [
        placedMeshEmitter("Flower stems", stemMesh, "FieldIntro/M_IntroGrass.masset", stems),
        placedMeshEmitter("Flower heads", sphereMesh, "FieldIntro/M_IntroSkyCard.masset", heads),
    ]);
    const motesEmitter = placedMeshEmitter("Vault motes", sphereMesh, "FieldIntro/M_IntroDust.masset", motes);
    motesEmitter.LODLevels[0].Modules.push({
        Class: "UParticleModuleVelocity",
        Data: {
            Enabled: true,
            StartVelocity: {
                Mode: 1,
                MinValue: {X: -0.045, Y: -0.045, Z: -0.015},
                MaxValue: {X: 0.045, Y: 0.045, Z: 0.025},
            },
        },
    });
    writeTemplate(contentRoot, "PS_BossIntroMotes", [motesEmitter]);
}

module.exports = {writeBossIntroParticleTemplates};
