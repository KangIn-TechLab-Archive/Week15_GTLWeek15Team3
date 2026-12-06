# BossIntro soundtrack

The 34-second stereo cue (`BossIntro.wav`) is pre-mixed by `node Scripts/MixBossIntro.js`.

- Malenia's six intro lines and her walk footfall/armour events (`Play_c212001000`, `Play_c212011000`,
  `Play_c212008000`) are ELDEN RING game files, used for this team project only. Do not ship them.
- qubodup, [Door Open, Door Close Set](https://opengameart.org/content/door-open-door-close-set) (CC0):
  DoorClose03, pitched down under the great doors' booms.
- Spring Spring, [Various Sound Effects](https://opengameart.org/content/various-sound-effects-0) (CC0):
  dull_explosion.wav for the doors' booms, snd_footsteps1.wav and rustling_of_the_weeds.wav for the Hunter's steps and gear.
- Wind, room tone, drone and the door's stone grind are synthesized in the script.

To rebuild, stage the sources first:
`Intermediate/BossIntroAudio/1-6.wav` (voice lines), `Intermediate/BossIntroAudio/door/*.wav`
(the door set converted from FLAC to WAV), `Intermediate/FieldIntroAudio/` (the field intro's CC0 cues), and pass
the extracted Malenia sound folder as the first argument if it is not at the default Steam path.
