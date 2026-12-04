# 야도·그라지 플레이어 연동 안내

### 원본 마스크로 재구성한 플레이어 효과
원본 EFX의 그룹 이름과 마스크를 근거로 팀 엔진에서 재구성했다. 원본 레이어별 재료·곡선·색은 미확정이며 현재 수치는 팀 튜닝이다. 기존 LocalHunter.zip에 HunterFX.zip을 추가로 저장소 루트에 풀면 된다. 두 ZIP과 캡처는 로컬 전용이다.
- 캐릭터 생성 시 마스크 5종의 재질과 텍스처를 미리 읽는다. 하나라도 로드 실패하거나 MACAW_HUNTER_FX=legacy를 설정하면 기존 파티클을 쓴다. 기존 WAV와 판정은 유지한다.
- 검끝 2cm 안쪽부터 22cm 폭을 표본화해 0.105초간 감쇠시킨다. 101은 53~63프레임, 다른 동작은 각 타격 구간과 속도를 사용한다. 엔진 리본에 투영한 폭을 쓰므로 시점에 따른 차이가 있다. 캔슬은 잔광만 남기고 교체는 궤적을 지운다.
- Contact에서 참격(needle·core·불티 9개) 또는 둔격(star·glow·불티 15개)을 한 번 생성한다. 지연 참격은 각 타격을 별도로 처리한다. Counter와 Glint는 star·glow를 사용한다. 밝은 바닥에서도 읽히도록 색을 입힌 반투명 마스크를 사용했다.
- 동일 카메라와 노출의 DevLevel에서 기본 조명과 낮은 조명, 30/60Hz 고정 시간 간격으로 비교했다. 비교용 명중은 고정 좌표에 Cue를 호출했다. 별도 충돌 검사에서는 한 번의 베기에 두 대상을 차례로 배치해 각각 피해 13과 명중 효과 1회씩 확인했다. 연타 20회 후 입자는 모두 회수됐다. UI·적 코드는 바꾸지 않았다.
- 로컬 재생성은 Pillow가 있는 Python으로 Scripts/HunterMasks.py ../Hack 실행 후 HunterAssets.exe --hunter-assets masks LocalHunter GTLWeek15Team3Game/Saved/HunterReview/Masks를 실행한다. --review-fx 60 1 0은 60Hz·어두운 조명·신규 효과 캡처다. --check-fx-targets 30 또는 60으로 복수 대상 검사를 재현한다.

## UI 전달용 조작표

공통 입력은 WASD 이동, Space 또는 I 회피, V 점프, B 무기 교체, P 상태 로그다. MB4는 첫 번째 측면 버튼(뒤로), MB5는 두 번째 측면 버튼(앞으로)이다.

입력|야도 · 태도|그라지 · 해머
---|---|---
좌클릭|기본 연계 · 납도 대기 중 발도베기|커서 방향 평타 · 연타로 3타 · 유지하면 반복
우클릭|찌르기|지면 이동 · 적 위를 눌러도 추적하지 않음
좌우 동시 클릭|뒤로 빠지며 베기|우클릭 이동 우선
MB4|기인베기 · 납도 대기 중 발도 기인베기|유지해 모으기 · 놓아서 공격
MB4 + 우클릭|공격 연계 중 간파베기|모으는 동안 지면 이동
MB4 + Space|공격 연계 중 특수 납도|모으기 취소 후 회피
Y → MB4|날아차기 명중 후 기인 색 1단계를 소비해 투구 깨기|—
Q 또는 MB5 유지|—|휠윈드 · 놓으면 마무리 · 회전 중 좌클릭으로 파생
H|찌르기 보조 키|내려치기 · 명중 후 H로 연계
J|기본 공격 보조 키|수동 평타 · 이동 키 + J 후 J로 이동 공격 연계
K / L / U|기인·발도 / 특수 납도 / 간파|—
T / O|가까운 적 바라보기 / 납도술 0~3 순환|—

### UI 담당자용 조회 API
현재 빙의한 ATestCharacter에서 Combat.View()를 호출하면 FHunterCombatView가 반환된다. Ready가 false면 표시를 숨기고, 재빙의 후에는 새 Pawn을 조회한다. HUD 위젯 연결은 별도다.
- Hammer와 Motion을 함께 사용한다. 두 무기는 같은 클립 번호를 사용한다. Spirit·SpiritLevel·ColorSeconds·QuickSheath·WireSeconds는 기인 게이지·색 단계·남은 초·납도술·벌레 쿨다운이다.
- ChargeStage(0~3), ChargeSeconds, Whirlwind는 해머 상태다. ParryOpen은 방어 기회, CounterEmpowered는 이번 모션의 패링 성공, Landed는 접촉 여부다. 상태 조회값이며 개별 피해 이벤트나 최종 피해량은 아니다.
### 발도 패링 지연 참격
앉아발도 기인베기 155에서 패링에 성공하고 첫 타가 실제 체력을 줄인 생존 대상에만 적용한다. 명중 후 0.20·0.32·0.44초에 같은 대상에 최초 요청 피해의 20%씩 추가한다. 각 타격은 별도 피해 GameplayEffect와 기존 Contact Cue를 사용한다. 대상이 이동해도 따라가고 사망·소멸 시 중단한다. 일반 발도·간파·회피·빗나감에는 적용하지 않는다. 공격 후딜은 0.03초 그대로다.
실전은 Enemy의 TryDefend 호출이 필요하다. 자동 검사에서는 직접 호출해 UI 상태 전환, 실제 체력 감소 시점·3회 횟수·빗나감 시 추가 피해 없음을 확인했다.

## 스킬별 GAS 구현

PlayerState ASC에 10개 Ability를 부여하고 재빙의 시 기존 스펙을 재사용한다. 무기 조작과 Enemy 방어 API는 유지한다.
- 태도는 GA_Yado(기본), GA_YadoSpirit(기인), GA_YadoForesight(간파), GA_YadoDraw(납도·발도), GA_YadoWire(날아차기·투구 깨기)로 나눈다.
- 해머는 GA_Graji(평타·이동 공격), GA_GrajiCharge(모으기와 단계별 해제), GA_GrajiSpin(회전·휠윈드·마무리), GA_GrajiSlam(내려치기)으로 나눈다. 회피는 GA_HunterEvade를 공유한다.
- HunterAbilities.cpp에서 활성 태그, 연계·비용·명중 보상과 후속 모션을 결정한다. 같은 스킬 안에서는 활성 상태를 유지하며 단계만 바꾸고, 다른 스킬로 넘어가면 기존 Ability를 종료한다. 단계별 기인 비용은 각 단계에서 적용한다.
- 활성 태그는 Ability.Hunter.Yado.Basic 등이다. GA_YadoWire의 CommitAbility가 GE_YadoWireCooldown을 한 번 적용한다. Cooldown.Hunter.Yado.Wire로 재사용을 차단하고 ASC의 GetCooldownTimeRemaining으로 남은 시간을 조회한다. 12초 쿨다운은 기존 GameInstance 스냅샷에 포함된다.
- 앉아발도베기 명중 시 GE_YadoSpiritRegen이 10초간 0.1초마다 기인 0.5를 회복한다. 중복 명중 시 갱신하고 무기 교체·사망 시 제거한다.
- HunterCombat.cpp는 입력 예약, 모션·충돌·이동, 0.03초 후딜과 기인 색 만료 시간 계산을 담당한다. HunterMoveRules.h에 타격·연계 프레임과 피해 수치를 모았다.
- DevLevel 자동 검사 5회 연속 통과. 반격 검사는 새 월드에서 TryDefend를 직접 호출하고 플레이어를 사거리 안에 배치해 적 체력 감소까지 확인한다. 실전 적 공격의 방어 호출은 미연결이다. 기인 회복 총량은 Effect 직접 적용으로 확인했다.

## 플레이어 방어 API

플레이어의 방어 상태는 PlayerState ASC의 GameplayEffect와 Tag로 관리한다. GA_YadoDraw가 발도 155에서 GE_IaiParryWindow(17/60초), GA_YadoForesight가 기인이 있는 간파 147에서 GE_ForesightWindow(34/60초)를 적용한다. 두 효과는 State.Yado.ParryOpen을 부여한다.
- 적 담당자는 중복 명중을 걸러낸 뒤 피해 적용 전에 Player.Combat.TryDefend()를 타격당 한 번 호출한다. true이면 해당 피해·경직을 생략한다. false이면 기존 피해 적용 후 실제 피격 시 Combat.React()를 호출한다. 적 쪽 연결은 아직 없다.
- 플레이어는 모션 시간과 태그를 검사하고 이번 방어 효과를 핸들로 제거한 경우에만 GE_YadoCounterEmpowered로 State.Yado.CounterEmpowered를 부여한다. 발도는 즉시 기인 승급, 반격 명중은 별도 궤적 판정이다. 시간 만료·취소는 성공이 아니다. 종료·교체 시 남은 효과를 정리한다.
- 두 무기의 회피는 GE_HunterEvadeWindow와 State.Hunter.EvadeOpen으로 20/60초간 방어한다. 회피는 반격 강화를 부여하지 않는다.
- 적의 타격 판정은 플레이어의 방어 API를 호출하는 쪽에서 중복을 제거한다.

## 해머 최신 조작

- 해머 우클릭은 적 위에서도 클릭한 지면으로 이동한다. 적 선택·자동 추적·적 클릭 자동 공격은 제거했다. 이동 명령은 기본 공격·휠윈드와 예약 타격을 취소한다. 회피 중이면 회피가 끝난 뒤 이동한다.
- 좌클릭은 커서 방향 평타다. 한 번 누르면 한 타, 연타하면 101→102→103, 누르고 있으면 반복한다. 추가 클릭은 최대 두 타까지 예약한다. 이동 중 공격하면 지면 이동을 멈춘다.
- 모으기는 MB4를 누른 채 유지하다 놓는다. 평타 중 미리 눌러도 된다. 모으면서 우클릭 이동도 가능하다. 내려치기는 H, 휠윈드는 Q/MB5다. 태도 조작은 그대로다.
아래 과거 기록의 해머 좌클릭 이동·추적과 우클릭 모으기는 더 이상 적용하지 않는다.

## 이전 구현 기록

그라지 휠윈드는 대기·이동 또는 적을 추적해 기본 공격하는 중에 MB5(두 번째 마우스 측면 버튼)나 Q를 새로 누르면 시작한다. 유지 중에는 회전마다 입력 방향을 갱신한다. WASD가 커서보다 우선한다. 횟수와 자원 소모 제한은 없다. 놓으면 현재 회전 뒤 마무리하고, 좌클릭하면 회전 횟수에 따라 파생 공격을 한다. Space·B·기절·포커스 상실 시 취소한다.

기존 우클릭 이동 3단계 회전은 최대 3회다. 이동 키와 J로 104를 시작하고 J로 105를 잇는다. 야도 키는 그대로다.

DevLevel 자동 검사에서 클릭 이동·추적 명중, 휠윈드 명중·방향 전환·취소, 단계별 모으기와 회전 파생, 양방향 교체와 야도 투구 깨기를 확인했다. 태도 명중 검사는 플레이어를 사거리 안에 배치한다.

기절은 플레이어 ASC에 머리 타격 누적 함수를 직접 호출해 대상 태그, 12초 만료, 3회 누적, 공격 중단과 2.5초 후 복귀를 검사했다. 실제 적의 부위 판정·체력 감소·AI 복귀·보스 저항은 팀 연동 후 검증한다. 모으기 변화·수면 치기·임팩트 크레이터는 설계 범위로 남긴다.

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
