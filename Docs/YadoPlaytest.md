# 야도·그라지 플레이어 연동 안내

DevLevel에서 B로 야도와 그라지를 교체한다. 두 무기 모두 PlayerState의 ASC를 사용한다. 장비, 납도술, 기인 단계와 남은 시간, 벌레 재사용 시간을 플레이어 스냅샷에 보존한다. 교체 시 진행 중인 공격과 모으기, 추적은 취소한다.
- 야도는 기존 마우스 조작을 유지한다. Y로 날아차기를 맞힌 뒤 기인 색이 있으면 MB4 또는 K로 투구 깨기를 잇는다. 색 한 단계를 소비한다. 재사용 12초와 동작 타이밍은 프로젝트 설정값이다.
- 그라지는 바닥 좌클릭으로 이동하고 적 좌클릭으로 추적하며 연속 공격한다. 우클릭을 모았다 놓으면 0.8초와 1.6초를 기준으로 단계가 달라진다. 이동 중 3단계를 놓으면 회전하고 좌클릭으로 마무리한다. MB4는 내려치기, Space는 회피다.
- 독립 실행은 화면 커서를 쓴다. 에디터 내 플레이는 캐릭터 반경 7m의 바닥 표식을 기준으로 클릭한다. 지면 선택은 플레이어 발 높이의 평면 기준이다.
- 독립 실행에서 이동, 적 추적과 명중을 확인했다. HunterAssets.exe --check-combat로 DevLevel의 이동, 명중, 양방향 교체, 투구 깨기, 모으기와 취소, 재빙의, 새 월드로 스냅샷 복원을 검증했다. 실제 씬 로더의 자동 저장·복원은 별도다.
- Enemy, AI, 맵은 변경하지 않았다. 적 체력 감소, 기절 반응과 적 공격에 대한 카운터는 연동 후 검증해야 한다. 소리와 화면 효과는 조정 가능하다.

## 이전 야도 단독 구현 기록

아래 내용 중 장비와 상태 소유권은 위 안내를 따른다.

[Player Skill](https://app.notion.com/p/42c4b0d64c3480f5a30dc7e2ea4874d4) · [Player Input](https://app.notion.com/p/42c4b0d64c3480d6af67e1164063adb9)

## 팀 연동 경계

현재 구현은 ATestCharacter의 플레이어 전투다. 적·AI·등장·레벨 전환과 공통 엔진은 기존 Develop을 유지한다. 기존 실전 재생 시험은 적 연결을 포함한 이전 버전의 기록이다.

- 검은 플레이 중인 ASC가 있는 AEnemyCharacter 또는 TAG_Character_Boss / TAG_Character_Monster 대상과 접촉을 검사한다. 살아 있는 UCharacterBaseAttributeSet이 있으면 GE_CharacterBase_DecreaseHealth에 TAG_Data_Damage를 넣어 요청한다. 체력이 없는 대상도 접촉·연기·효과를 확인할 수 있다. 피해 적용 여부는 damageApplied로 구분한다. 경직과 사망 반응은 적 담당자의 영역이다.
- 적 공격은 타격당 한 번 플레이어의 Combat.TryDefend()를 호출한다. true이면 피해와 경직을 생략한다. false이면 피해 GE 적용 후 Combat.React()를 호출한다. 이 연결 전에는 실전 반격이 성립하지 않는다.
- Combat.Capture()/Restore()는 상태 전달용 인터페이스다. Player State 및 레벨 전환과의 연결은 별도 작업이다.

## 플레이

팀 프로젝트의 DevLevel을 열거나 저장소 루트에서 `.\Scripts\PlayYado.cmd`를 실행한다. P로 Output Log 또는 Log/runtime_*.txt의 LogHunter에서 Spirit·색·QS·반격·명중을 조회한다. T는 가까운 대상 바라보기, O는 납도술 순환, B는 야도 재장착이다.

## 라이즈 PC 태도 입력 · 최신 배치
- 좌클릭은 기본 연계, 우클릭은 찌르기, 좌우 동시 클릭은 뒤로 빠지는 베기(plw_LongSword_100_103)다. 측면 버튼 4(MB4, 뒤로 가기)는 기인베기다.
- 공격 연계 중 MB4 + 우클릭은 간파, MB4 + Space는 특수 납도다. 납도 대기에서 좌클릭은 앉아발도베기, MB4는 앉아발도 기인베기다.
- Space는 방향 회피다. 야도 장착 중 점프는 V로 옮겼다. 기존 J/H/K/L/U/I는 보조 키다. J/H/K/L/U/I 순으로 기본·찌르기·기인·납도·간파·회피다.
- 버튼을 겹쳐 누를 때 단일 입력을 최대 55ms 보관한다. 납도 대기에서 발도 반격은 즉시 처리한다. 이 시간과 뒤로 빠지는 베기의 타격 구간 23~44f는 팀 설정이다. 방향별 옆베기와 벌레철사 기술은 제외했다.
[라이즈 PC 기본 조작 참고](https://gameskeys.net/monster-hunter-rise-controls-guide/)

## 빌드와 에셋

설치된 VS 2026 C++ 도구, 저장소의 vcpkg 설치본과 Python 3이 필요하다. VS 개발자 PowerShell에서 실행한다. 로컬 반복 빌드에서는 전체 프로그램 최적화를 껐다.

```powershell
.\Premake.bat vs2026
msbuild MacawGame.vcxproj /m /p:Configuration=Release /p:Platform=x64 /p:WholeProgramOptimization=false
python -B Scripts/BuildHunterAssets.py
python -B Scripts/HunterAssets.py --hack ../Hack
```

HunterAssets.py는 공유 Git 제외 규칙과 추적 여부를 검사한다. Content/LocalHunter가 있으면 읽기만 한다. 비어 있거나 호환되지 않는 기존 폴더는 보존한다. 필요하면 아래처럼 같은 셸에서 다른 캐시를 지정한다.

```powershell
$env:MACAW_HUNTER_CACHE = 'LocalHunterV2'
python -B Scripts/HunterAssets.py --hack ../Hack
.\Scripts\PlayYado.cmd
```

캐시 폴더가 없을 때만 모델 4개, 본 이름에 바인딩하는 애니메이션 전용 클립 31개, 재질·WAV·단발 파티클을 생성한다. 매 실행 시 별도 프로세스에서 다시 연다. 모바일·패드 입력은 구현하지 않았다. 원본과 생성물·캡처는 로컬 전용이다.

기준은 handoff5/motion_setup.csv의 전체 ID와 root60.csv다. +Y 전방, 왼손 Z축 위, 미터, 60Hz, ExportedTime. Hunter 134본과 RiseRoot 1개를 공유한다. 메시와 수평 궤적에 같은 −90° 회전을 적용한다. 컨트롤러가 보행을, 캡슐 충돌 이동이 공격을 담당한다. XY는 포즈에서 제거하고 Z는 남긴다.

|클립|초|표본|최대 위치 오차 m|
|---|---:|---:|---:|
|plw_LongSword_100_101|2.5000|151|0.000004996|
|plw_Hammer_100_105|1.9333|117|0.000000802|
|plw_LongSword_100_147|3.1000|187|0.000004971|

모두 시간 오차 1프레임 미만. 147 최대 3.487342m, 종료 Y −0.554732m. SDK는 궤적 비교 기준이다. 충돌이 발생한 캡슐에 원본 이동량을 강제하지 않는다.


공용 FBX 임포터를 수정하지 않으므로 빈 캐시 생성 시 외부 텍스처 누락 오류가 발생할 수 있다. 기존 캐시 재로드는 별도 HunterAssets.exe로 확인했다.

## 화면 효과를 바꿀 때

현재 화면 효과는 팀 엔진의 단발 파티클이다. 추후 색·크기·모양·지속 시간을 조정하려면 [HunterEffects.cpp](../Source/Engine/Private/AbilitySystem/HunterEffects.cpp)에서 각 GameplayCue의 `BurstEffects.ParticleTemplatePath`에 팀이 제작한 파티클을 연결한다. 기존 로컬 캐시와 음원은 보존한다.

|효과|현재 파티클|유지할 발동 조건|
|---|---|---|
|명중|P_Contact|검이 대상에 실제로 접촉했을 때|
|반격|P_Counter|적 공격 방어에 성공했을 때 한 번|
|납도 섬광|P_Glint|151의 두 Notify 시점|

효과를 교체해도 피해·자원·반격 판정은 그대로 둔다. 반격 성공 후 빗나가면 반격 효과만 나오는지, 취소 후에는 새로운 섬광이 나오지 않는지 확인한다.

## 플레이어 전투 설정

- 팀 설정은 기본 명중 +25, 기인 각 −15, 색 단계당 피해 +10% 및 유지 75초, 155 성공 명중 +30이다. 반격 창은 147의 첫 34프레임, 155의 첫 17프레임, 회피는 첫 20프레임이다. 각 경계는 미포함이다. 155 성공은 색 상승과 기본 피해 42, 실패는 색 유지와 기본 피해 16이다. 방어 성공이 칼 피해를 보장하지 않는다.
- 마지막 일반 연계 입력을 0.35초까지 보관한다. 반격은 선입력하지 않는다. 납도술은 151의 진입 시간만 1.40/1.25/1.05/0.80초로 바꾼다. 152는 142프레임 이후 153으로 복귀한다.
