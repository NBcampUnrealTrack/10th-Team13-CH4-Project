# 메인레벨 2인 PIE 실행

에디터를 열면 경량 로비 `L_Lobby`에서 시작해. 일반 PIE에서 **Play As Listen Server**와 **플레이어 2명**으로 실행한 뒤, 두 창에서 서로 다른 역할을 선택하면 `MainLevel`로 이동해. 방별 장식은 `MainLevel_Decor_Reality`와 `MainLevel_Decor_Mirror`에서 편집할 수 있어.

브랜치를 체크아웃하고 저장소 루트에서 PowerShell로 실행해.

```powershell
.\Tools\Performance\Start-PerfPIE.ps1 -Build -AutoSelectRoles
```

`-Build`는 Visual Studio C++ 도구로 에디터 모듈을 빌드해. 같은 체크아웃을 이미 빌드했다면 생략해도 돼. 설치 경로를 자동으로 찾지 못하면 `-EngineRoot 'D:\Epic Games\UE_5.6'`처럼 지정해.

하나의 언리얼 에디터에서 실제 로컬 2인 플레이 창 두 개가 열려. `-AutoSelectRoles`를 쓰면 호스트 Reality, 클라이언트 Mirror로 선택한 뒤 메인레벨에 도착해. 직접 역할을 선택하려면 이 옵션을 빼고 각 창에서 선택해. 플레이 중에는 각 창을 클릭하면 그 플레이어를 조작할 수 있어.

기본 창 크기는 1280×720이야. 측정 때의 렌더 해상도와 초기 품질을 사용하려면 `-MatchBenchmarkRender`를 추가해. 이 옵션은 두 뷰포트 내부를 2554×1352로 고정하고, 전역조명과 그림자는 높음(2), 다른 품질 항목은 시네마틱으로 시작해. 다른 내부 해상도를 쓰려면 `-RenderWidth 1920 -RenderHeight 1080`처럼 두 값을 함께 넣어. 플레이 중에는 선택한 전역조명과 그림자 품질이 그대로 적용돼.

세션 로그는 `Saved/PerformanceReview` 아래 실행별 폴더에 저장돼. 테스트가 끝나면 에디터에서 직접 플레이를 종료해.

최적화 전 성능을 다시 측정하려면 이전 기준 커밋을 별도 체크아웃하고 그 버전의 실행 도구를 사용해.
