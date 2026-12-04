# Week15 야도 플레이테스트

## 라이즈 PC 태도 입력 · 최신 배치
- 좌클릭은 기본 연계, 우클릭은 찌르기, 좌우 동시 클릭은 뒤로 빠지는 베기(plw_LongSword_100_103)다. 측면 버튼 4(MB4, 뒤로 가기)는 기인베기다.
- 공격 연계 중 MB4 + 우클릭은 간파, MB4 + Space는 특수 납도다. 납도 대기에서 좌클릭은 앉아발도베기, MB4는 앉아발도 기인베기다.
- Space는 방향 회피다. 야도 장착 중 점프는 V로 옮겼다. 기존 J/H/K/L/U/I는 보조 키다. 아래의 키보드 연습도 그대로 쓸 수 있다.
- 버튼을 겹쳐 누를 때 단일 입력을 최대 55ms 보관한다. 납도 대기에서 발도 반격은 즉시 처리한다. 이 시간과 뒤로 빠지는 베기의 타격 구간 23~44f는 팀 설정이다. 방향별 옆베기와 벌레철사 기술은 제외했다.
[라이즈 PC 기본 조작 참고](https://gameskeys.net/monster-hunter-rise-controls-guide/)

[Player Skill](https://app.notion.com/p/42c4b0d64c3480f5a30dc7e2ea4874d4) · [Player Input](https://app.notion.com/p/42c4b0d64c3480d6af67e1164063adb9) · [팀 GAS](AbilitySystem.md)

## 실행

저장소 루트의 PowerShell에서 실행한다. 이 PC는 Release 게임과 기존 로컬 캐시로 바로 시작한다.

```powershell
.\Scripts\PlayYado.cmd DevLevel
```

말레니아가 다가온다. Field를 인수로 주면 망령 6기가 차례로 일어나는 복도에서 시작한다. 게임 창을 클릭하고 키보드로 조작한다. 죽으면 Alt+F4로 닫고 같은 명령으로 다시 시작한다. BossArena는 전환·입장 확인용이다. 야도는 캐시가 있는 프로젝트의 빙의된 ATestCharacter에 자동 장착된다. Player Lab은 기존 동작을 유지한다.

|키|행동|
|---|---|
|WASD / Shift / V / 마우스|이동 / 달리기 / 점프 / 시점. Field는 기존 고정 시점|
|T|24m 이내 가장 가까운 적을 한 번 바라본다. 공격 중에는 몸을 돌리지 않는다. 대기·납도 대기에서는 몸도 돌린다.|
|J / H|기본 연계 / 빠른 찌르기|
|K|기인 연계. 납도 대기에서는 앉아발도 기인베기|
|L|공격 후 특수 납도. DRAW J/K가 뜨면 J로 앉아발도베기, K로 앉아발도 기인베기|
|U|공격 후 LINK에서 간파베기|
|I + 방향|방향 회피. 방향을 누르지 않으면 전방|
|O / P / B|납도술 순환 / 상세 로그 / 중단 후 야도 재장착|

게임 창 제목의 HP, Spirit, None·White·Yellow·Red, QS를 본다. LINK는 다음 공격을 받을 수 있는 구간이다. COUNTER·FAIL은 적 공격 방어 결과이고 HIT·MISS는 칼 접촉 결과다. OPEN은 반격을 받을 수 있는 시간이다. 마지막 반격 결과는 일반 공격 중에도 남는다. 상세 기록은 루트 Log/runtime_*.txt의 LogHunter, LogEnemyCombat에 있다.

### 짧은 연습

1. DevLevel에서 O 세 번으로 QS3을 선택한다. T로 말레니아를 향해 H를 누르고 약 0.55초 뒤 L을 누른다. DRAW J/K가 뜬 뒤 적의 칼이 닿기 직전에 K. 일찍 누르면 155 실패 #62, 맞춰 누르면 성공 #63. 성공하면 색이 올라간다. 앞을 벗어난 적은 T로 다시 찾는다.
2. 같은 자세에서 J를 선택하면 154의 두 번 베기다. 맞히면 10초간 초당 연기 5를 회복한다.
3. H나 J로 연기를 얻고 H의 LINK 때 적의 공격에 맞춰 U. 연기를 모두 쓰고, 방어와 되베기가 모두 성공하면 100으로 돌아온다. 이때 LINK에서 K를 눌러 109를 맞혀야 색이 오른다. 빈 게이지로 U를 누르면 이동·베기만 한다.
4. Field에서 W로 복도를 따라가 첫 망령을 향해 H→J→J를 맞힌다. 양 75에서 다른 적을 향해 K를 LINK마다 네 번 누른다. 마지막 타격이 맞으면 양 15, 흰색 단계가 된다. 연속으로 누르는 간격은 대략 1.08초, 0.80초, 1.68초다.

## 빌드와 에셋

설치된 VS 2026 C++ 도구, 저장소의 vcpkg 설치본과 Python 3이 필요하다. VS 개발자 PowerShell에서 실행한다. 로컬 반복 빌드에서는 전체 프로그램 최적화를 껐다.

```powershell
.\Premake.bat vs2026
msbuild MacawGame.vcxproj /m /p:Configuration=Release /p:Platform=x64 /p:WholeProgramOptimization=false
python -B Scripts/HunterAssets.py --hack ../Hack
```

HunterAssets.py는 공유 Git 제외 규칙과 추적 여부를 검사한다. Content/LocalHunter가 있으면 읽기만 한다. 비어 있거나 호환되지 않는 기존 폴더는 보존한다. 필요하면 아래처럼 같은 셸에서 다른 캐시를 지정한다.

```powershell
$env:MACAW_HUNTER_CACHE = 'LocalHunterV2'
python -B Scripts/HunterAssets.py --hack ../Hack
.\Scripts\PlayYado.cmd Field
```

캐시 폴더가 없을 때만 모델 4개, 본 이름에 바인딩하는 애니메이션 전용 클립 31개, 재질·WAV·단발 파티클을 생성한다. 매 실행 시 별도 프로세스에서 다시 연다. 모바일·패드 입력은 구현하지 않았다. 원본과 생성물·캡처는 로컬 전용이다.

기준은 handoff5/motion_setup.csv의 전체 ID와 root60.csv다. +Y 전방, 왼손 Z축 위, 미터, 60Hz, ExportedTime. Hunter 134본과 RiseRoot 1개를 공유한다. 메시와 수평 궤적에 같은 −90° 회전을 적용한다. 컨트롤러가 보행을, 캡슐 충돌 이동이 공격을 담당한다. XY는 포즈에서 제거하고 Z는 남긴다.

|클립|초|표본|최대 위치 오차 m|
|---|---:|---:|---:|
|plw_LongSword_100_101|2.5000|151|0.000004996|
|plw_Hammer_100_105|1.9333|117|0.000000802|
|plw_LongSword_100_147|3.1000|187|0.000004971|

모두 시간 오차 1프레임 미만. 147 최대 3.487342m, 종료 Y −0.554732m. SDK는 궤적 비교 기준이다. 충돌이 발생한 캡슐에 원본 이동량을 강제하지 않는다.

## 검증 재현

```powershell
python -B Scripts/TestYadoState.py
python -B Scripts/TestYadoField.py
python -B Scripts/TestYadoBoss.py
```

실제 월드·입력·AI·GAS를 60Hz로 구동한다. 테스트에서만 보스 횡이동 난수 시드를 고정한다. 플레이 중에는 같은 시각에 같은 공격이 나온다는 보장이 없다. 아래는 전투와 독립된 부착 검증이다. 이미 저장한 화면은 덮어쓰지 않는다.

```powershell
$name = 'pose-' + [guid]::NewGuid().ToString('N')
New-Item Log -ItemType Directory -Force | Out-Null
$env:MACAW_SCENE = 'Maps/Field.masset'
$env:MACAW_REPLAY = "Log/$name.txt"
$env:MACAW_HUNTER_PREVIEW = '1'
$env:MACAW_HUNTER_YAW = '115'
@('520','32 snap','63 snap','175 snap','184 snap','314 snap','340 snap','379 snap','501 snap','502 snap') | Set-Content -Encoding ascii $env:MACAW_REPLAY
Start-Process .\Binaries\Release\GameRuntime\MacawGame.exe -ArgumentList '--project GTLWeek15Team3Game/GTLWeek15Team3Game.mproject' -WindowStyle Hidden -Wait
Remove-Item Env:MACAW_REPLAY,Env:MACAW_HUNTER_PREVIEW,Env:MACAW_HUNTER_YAW,Env:MACAW_SCENE
```

반대편은 Yaw −90으로 새 이름을 사용한다. 화면은 GTLWeek15Team3Game/Saved/HunterReview 아래, 측정은 LogHunterPose에 기록한다. 1/152/269에서 세 클립을 차례로 시작하고 456에서 147을 다시 시작해 502에서 대기로 바꾼다. 실제 전투 전환 추적에는 MACAW_HUNTER_TRACE=1을 사용한다.

## 화면 효과를 바꿀 때

현재 화면 효과는 팀 엔진의 단발 파티클이다. 추후 색·크기·모양·지속 시간을 조정하려면 [HunterEffects.cpp](../Source/Engine/Private/AbilitySystem/HunterEffects.cpp)에서 각 GameplayCue의 `BurstEffects.ParticleTemplatePath`에 팀이 제작한 파티클을 연결한다. 기존 로컬 캐시와 음원은 보존한다.

|효과|현재 파티클|유지할 발동 조건|
|---|---|---|
|명중|P_Contact|실제 접촉으로 피해를 적용했을 때|
|반격|P_Counter|적 공격 방어에 성공했을 때 한 번|
|납도 섬광|P_Glint|151의 두 Notify 시점|

효과를 교체해도 피해·자원·반격 판정은 그대로 둔다. 반격 성공 후 빗나가면 반격 효과만 나오는지, 취소 후에는 새로운 섬광이 나오지 않는지 확인한다.

## 구현과 판단 범위

일반 게임 창에서 실제 키 입력으로 기본 연계·피격·회피·발도 실패·제목 표시를 확인했다. 반격 성공은 실제 AI가 동작하는 키 재생에서 확인했다. 보스 7건·필드 8건·상태 9건에서 두 반격의 성공과 헛침, 다단 피격, 기인 연계와 색 변화, 사망과 취소, 벽과 레벨 전환을 검사했다. 별도 장시간 실행에서 연기 40을 유지한 채 노랑→흰색→무색으로 낮아졌다. 보스 처치, 보스 공격 10종 각각의 접촉, 기인 III가 보스에게 세 번 모두 맞는 경우는 확인하지 못했다.

- [입력 표](../Source/Engine/Public/Engine/HunterCombat.h)와 [GA_Yado·판정 구간](../Source/Engine/Private/HunterCombat.cpp), [스켈레톤·부착](../Source/Engine/Private/HunterPose.cpp), [적 접촉·피해](../Source/Engine/Private/AbilitySystem/EnemyCombat.cpp), [속성·효과](../Source/Engine/Private/AbilitySystem/HunterEffects.cpp).
- 팀 설정은 기본 명중 +25, 기인 각 −15, 색 단계당 피해 +10% 및 유지 75초, 155 성공 명중 +30이다. 반격 창은 147의 첫 34프레임, 155의 첫 17프레임, 회피는 첫 20프레임이다. 각 경계는 미포함이다. 155 성공은 색 상승과 기본 피해 42, 실패는 색 유지와 기본 피해 16이다. 방어 성공이 칼 피해를 보장하지 않는다.
- 마지막 일반 연계 입력을 0.35초까지 보관한다. 반격은 선입력하지 않는다. 납도술은 151의 진입 시간만 1.40/1.25/1.05/0.80초로 바꾼다. 152는 142프레임 이후 153으로 복귀한다.
- 망령은 원래 등장 순서를 유지하고 등장 완료 후 접근·예고·돌진을 한다. 플레이어 HP 150, 보스 600, 망령 70. 보스 피해 18, 망령 9. 망령 경직 0.42초, 말레니아 일반 경직 저항은 현재 튜닝이다. 머리 구·몸통 캡슐을 사용한다.
- sound_keys와 audio에서 기능별 WAV 1개를 고르고 effect_keys에서 151의 두 섬광을 재현한다. branch_fx의 155 성공 프레임은 상태 기준이라 클립 절대 Notify로 고정하지 않았다. 방어·접촉 시 각각 단발 Cue를 실행한다. 미대응 태도 14개·해머 11개는 대체하지 않았다.
- 기존 캐시로 검증했다. 빈 폴더부터의 전체 임포트, 직접 청취, 모든 경사와 장식의 간섭은 미검증이다. 빠른 발도에서 칼집이 잠깐 분리돼 보일 수 있다. 그라지 전투·양방향 교체와 기인 투구 깨기는 후속 작업이다.
