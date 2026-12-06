# Macaw GAS 회귀 테스트

게임과 에디터는 이 폴더를 빌드하지 않는다. Ability를 만들거나 부여할 때 테스트 등록은 필요 없다.

## 실행

최초 설정은 저장소 루트의 `Build.bat`을 따른다. 기존 프로젝트에서 이전 검사 파일을 찾는다면 `.\.tools\premake-5.0.0-beta8\premake5.exe vs2026`으로 프로젝트를 재생성한다.

다른 빌드가 끝난 뒤 루트에서 `.\Scripts\RunGASChecks.ps1`을 실행한다. 스크립트는 Debug 엔진을 빌드한 다음 이 폴더의 C++ 파일만 따로 컴파일해 `Intermediate/GASChecks/GASChecks.exe`를 실행한다. 엔진과 생성 헤더가 최신일 때만 `-SkipBuild`를 쓴다. 실패하면 첫 실패 지점에서 멈춘다. Hunter 에셋이 없으면 해당 전환 검사가 SKIP되므로 로그를 확인한다.

## 검사 추가

1. 기존 검사에 사례를 추가하거나 이 폴더에 새 `.cpp`를 만들고 `namespace Engine` 안에 성공 여부를 반환하는 함수를 정의한다.
2. 새 함수는 `GASChecks.cpp`에 선언하고 `RunGASSelfTests()`의 반환식에 연결한다. `Main.cpp`가 결과를 프로세스 종료 코드로 바꾼다.
3. 실제 AttributeSet·Ability·Effect를 사용한다. 검사 전용 클래스를 엔진 Reflection에 등록하거나 게임 코드에서 검사 함수를 호출하지 않는다.

공통 피해·Hunter·씬 전환은 `GASChecks.cpp`, Lua는 `FLuaGASChecks.cpp`에 있다. 기존 그래프·수명·Cue·오디오 검사는 각각 별도 파일에 있다. 폴더 내 검사 코드를 바꿀 때 Player Lab 씬을 수정할 필요는 없다.
