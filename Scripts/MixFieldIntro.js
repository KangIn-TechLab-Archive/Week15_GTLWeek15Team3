// Pre-mixes the 24 s FieldIntro soundtrack (Content/Audio/FieldIntro/FieldIntro.wav) from synth layers and the CC0 cues in Intermediate/FieldIntroAudio.
// Cue times follow Scripts/GenerateFieldIntro.js / FieldIntro.lua: nave walk 7.08 + 0.52k, door slam 17.44 s, stair footfalls 18.55 + 0.62k, torches 19 + 0.6i.
const fs=require("node:fs");
const path=require("node:path");
const tmp="Intermediate/FieldIntroAudio";
const out="GTLWeek15Team3Game/Content/Audio/FieldIntro";
const rate=44100, duration=24;
const left=new Float32Array(rate*duration), right=new Float32Array(left.length);
const sampleTime=s=>Math.round(rate*s);
let seed=20261206;
function noise() { seed=(Math.imul(seed,1664525)+1013904223)>>>0; return seed/2147483648-1; }
const limit=(v,min=0,max=1)=>Math.min(max,Math.max(min,v));
const smooth=v=>{const t=limit(v);return t*t*(3-2*t);};
function add(index, sample, pan) {
    if(index<0||index>=left.length) return;
    left[index]+=sample*Math.sqrt((1-pan)*.5);
    right[index]+=sample*Math.sqrt((1+pan)*.5);
}
function readWav(file) {
    const data=fs.readFileSync(path.join(tmp,file));
    if(data.toString("ascii",0,4)!=="RIFF"||data.toString("ascii",8,12)!=="WAVE") throw Error(file+" is not a wave.");
    let format, pcm;
    for(let i=12;i+8<=data.length;) {
        const tag=data.toString("ascii",i,i+4), length=data.readUInt32LE(i+4);
        const chunk=data.subarray(i+8,i+8+length);
        if(tag==="fmt ") format=chunk;
        if(tag==="data") pcm=chunk;
        i+=8+length+(length%2);
    }
    const tag=format.readUInt16LE(0), channels=format.readUInt16LE(2), hz=format.readUInt32LE(4), stride=format.readUInt16LE(12), bits=format.readUInt16LE(14);
    const integer=tag===1 || (tag===65534&&format.readUInt16LE(24)===1);
    if(!pcm||!([16,24,32].includes(bits))) throw Error("Unsupported PCM "+file);
    const values=new Float32Array(Math.floor(pcm.length/stride));
    for(let f=0;f<values.length;f++) {
        let value=0;
        for(let c=0;c<channels;c++) {
            const i=f*stride+c*bits/8;
            value+=!integer&&bits===32?pcm.readFloatLE(i):pcm.readIntLE(i,bits/8)/2**(bits-1);
        }
        values[f]=value/channels;
    }
    return {values,hz};
}
function peakPosition(wav, low=0) {
    const start=Math.round(low*wav.hz);
    let peak=start;
    for(let i=start+1;i<wav.values.length;i++) if(Math.abs(wav.values[i])>Math.abs(wav.values[peak])) peak=i;
    return peak/wav.hz;
}
function excerpt(wav, at, from, length, gain, pan, pitch=1, cutoff=1) {
    const n=Math.floor(rate*length), step=wav.hz/rate*pitch, atIndex=sampleTime(at);
    let low=0;
    for(let i=0;i<n;i++) {
        const pos=i*step+from*wav.hz, floor=Math.floor(pos);
        if(floor>=wav.values.length-1) break;
        if(floor<0) continue;
        const signal=wav.values[floor]+(wav.values[floor+1]-wav.values[floor])*(pos-floor);
        low+=(signal-low)*cutoff;
        const edge=Math.min(1,i/(rate*.012),(n-i)/(rate*.055));
        add(atIndex+i,low*gain*edge,pan);
    }
}
function closeCue(file, at, gain, pan, pitch) {
    const wav=readWav(file), peak=peakPosition(wav);
    const before=Math.min(.075,peak)/pitch;
    excerpt(wav,at-before,peak-before*pitch,.56,gain,pan,pitch,.47);
    excerpt(wav,at-before+.037,peak-before*pitch,.61,gain*.21,-pan,pitch,.12);
    excerpt(wav,at-before+.086,peak-before*pitch,.64,gain*.125,pan*.3,pitch,.085);
}
const breaths=[];
for(let at=14.15, k=0; at<17.3; k++) { const gap=.78-.26*smooth((at-14)/3); breaths.push([at,.15,k%2?.7:1]); at+=gap*(k%2?.62:.38); }
breaths.push([17.62,.12,1.25]); // gasp after the slam
let air=0, deep=0, hush=0, drift=0;
for(let i=0;i<left.length;i++) {
    const t=i/rate;
    const grain=noise();
    air+=.043*(grain-air);
    deep+=.0016*(grain-deep);
    hush+=.009*(grain-hush);
    drift+=.0031*(noise()-drift);
    const opening=smooth(t/.38);
    const moveInside=1-smooth((t-7.8)/1.24);
    const doorClose=1-smooth((t-17.18)/.26);
    const end=smooth((24-t)/.42);
    const gust=.65+.31*Math.sin(2.1*t)+.18*Math.sin(5.3*t);
    const wind=(air*.36+deep*1.82+drift*.20)*gust;
    const ambient=opening*(wind*moveInside+(1-moveInside)*hush*.18)*doorClose;
    const drone=(.026*Math.sin(2*Math.PI*40.9*t)+.017*Math.sin(2*Math.PI*61.5*t+.7*Math.sin(t))
        +.010*Math.sin(2*Math.PI*82.35*t+.46*Math.sin(2.2*t)))*(0.71+0.28*Math.sin(1.3*t));
    const breathShape=breaths.reduce((v,[at,w,g])=>v+g*Math.exp(-Math.pow((t-at)/w,2)),0);
    add(i,ambient+opening*doorClose*drone+breathShape*(air-hush)*.39,.12*Math.sin(.6*t));
    if(t>19) add(i,(air-hush)*.026*smooth((t-19)/2.4)*end,.15*Math.cos(2.1*t));
}
const rustle=readWav("rustling_of_the_weeds.wav");
for(const [at, pan, gain] of [[1.3,-.64,.07],[3.7,.39,.055],[5.22,-.44,.047],[6.6,.43,.035]]) {
    excerpt(rustle,at,0,.74,gain,pan,.76,.15);
}
if(fs.existsSync(path.join(tmp,"DoorCreak.wav")) && fs.statSync(path.join(tmp,"DoorCreak.wav")).size>44) {
    const creak=readWav("DoorCreak.wav");
    excerpt(creak,4.77,0,.81,.09,-.46,.73,.28);
    excerpt(creak,6.55,.1,.7,.06,.38,.66,.22);
    excerpt(creak,17.12,0,.31,.24,-.56,1.03,.52);
}
for(const t of [11.45,12.73,13.87,15.1,16.2,17.0]) {
    for(const [d,gain] of [[0,.076],[.15,.043]]) {
        const start=sampleTime(t+d);
        for(let i=0;i<sampleTime(.27);i++) {
            const r=i/rate;
            add(start+i,Math.sin(2*Math.PI*(67-39*r)*r)*Math.exp(-r*22)*smooth(r/.009)*gain,0);
        }
    }
}
if(fs.existsSync(path.join(tmp,"DoorClose.wav")) && fs.statSync(path.join(tmp,"DoorClose.wav")).size>44) closeCue("DoorClose.wav",17.44,.60,-.49,.81);
closeCue("dull_explosion.wav",17.44,.29,-.24,.86);
{   // stone-chapel reverb tail ringing into the blackout
    const boom=readWav("dull_explosion.wav"), at=peakPosition(boom);
    [[.11,.10,.5],[.19,.08,-.4],[.29,.065,.3],[.41,.05,-.2],[.56,.038,.1],[.74,.027,0]].forEach(([d,g,p])=>excerpt(boom,17.44+d,at,1.1,g,p,.8,.06));
}
const stone=readWav("snd_footsteps1.wav");
const peak=peakPosition(stone);
for(const [i,at] of [18.55,19.17,19.79,20.41,21.03,21.65,22.27,22.89,23.51].entries()) {
    const pan=i%2===0 ? -.17:.17;
    const speed=[.82,.91,.78,.87][i%4], start=Math.max(0,peak-.054);
    excerpt(stone,at-.055,start,.30,[.58,.49,.52][i%3],pan,speed,.72);
    excerpt(stone,at+.017,start,.50,.10,-pan,speed,.085);
}
// Cuts 3-4: the walk up the nave (FieldIntro.lua Falls: 7.08 + 0.52k for nine steps, then three slowing steps).
// Heard from the overhead camera: a little softer and wetter than the stairs, quiet while he is still outside the door.
{
    const falls=[];
    let T=7.08;
    for(let k=0;k<9;k++) { falls.push([T,1]); T+=.52; }
    for(const [d,g] of [[.56,.8],[.58,.62],[.62,.3]]) { const at=T-.52+d; falls.push([at,g]); T=at+.52; }
    falls.forEach(([at,weight],i)=>{
        const pan=i%2===0 ? .1:-.1, speed=[.86,.93,.8,.9][i%4], start=Math.max(0,peak-.054);
        const outside=at<7.9 ? .45:1;
        const gain=[.36,.31,.33][i%3]*weight*outside;
        excerpt(stone,at-.055,start,.30,gain,pan,speed,.6);
        [[.07,.22,-.4],[.15,.14,.35],[.26,.08,-.2]].forEach(([d,g,p])=>excerpt(stone,at-.055+d,start,.45,gain*g,p,speed,.1));
    });
}
const hasFire=fs.existsSync(path.join(tmp,"TorchIgnition.wav")) && fs.statSync(path.join(tmp,"TorchIgnition.wav")).size>44;
const flame=hasFire ? readWav("TorchIgnition.wav") : rustle;
const firePeak=peakPosition(flame);
for(let i=0;i<5;i++) {
    const t=19+i*.6, pan=i%2===0?-.58:.62, pitch=.86+i*.052;
    const from=Math.max(0,firePeak-.11);
    excerpt(flame,t,from,.45,.33-i*.016,pan,pitch,.65);
    let puff=0;
    for(let j=0;j<sampleTime(.56);j++) {
        puff+=(noise()-puff)*.058;
        const r=j/rate;
        add(sampleTime(t)+j,puff*.2*smooth(r/.039)*Math.exp(-8*r),pan);
    }
}
let maximum=0;
for(let i=0;i<left.length;i++) {
    const fade=smooth((left.length-1-i)/sampleTime(.33));
    left[i]*=fade; right[i]*=fade;
    maximum=Math.max(maximum,Math.abs(left[i]),Math.abs(right[i]));
}
const master=Math.min(1.35,.89/maximum);
const pcm=Buffer.alloc(44+left.length*4);
pcm.write("RIFF"); pcm.writeUInt32LE(pcm.length-8,4); pcm.write("WAVEfmt ",8);
pcm.writeUInt32LE(16,16); pcm.writeUInt16LE(1,20); pcm.writeUInt16LE(2,22);
pcm.writeUInt32LE(rate,24); pcm.writeUInt32LE(rate*4,28); pcm.writeUInt16LE(4,32); pcm.writeUInt16LE(16,34);
pcm.write("data",36); pcm.writeUInt32LE(left.length*4,40);
for(let i=0;i<left.length;i++) {
    pcm.writeInt16LE(Math.round(left[i]*master*32767),44+i*4);
    pcm.writeInt16LE(Math.round(right[i]*master*32767),46+i*4);
}
fs.mkdirSync(out,{recursive:true});
fs.writeFileSync(path.join(out,"FieldIntro.wav"),pcm);
console.log(duration+"s stereo PCM, "+pcm.length+" bytes, peak "+(maximum*master).toFixed(3));
