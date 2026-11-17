# 10th-Team13-CH4-Project

## DLSS와 DLAA (Windows, Unreal Engine 5.6)

1. [NVIDIA DLSS 공식 다운로드](https://developer.nvidia.com/rtx/dlss)에서 **UE 5.6 DLSS Plugin** ZIP을 받습니다.
2. 언리얼 에디터를 닫고 프로젝트 루트에서 다운로드한 ZIP 경로로 설치 스크립트를 실행합니다.

   ```powershell
   .\Tools\Install-DLSS.ps1 -ArchivePath "C:\경로\UE5.6_DLSS_Plugin.zip"
   ```

3. 프로젝트를 다시 열고 메인 화면의 **톱니 → 안티앨리어싱 모드**에서 **NVIDIA DLSS Quality** 또는 **NVIDIA DLAA**를 선택한 뒤 적용합니다. 메인 화면을 건너뛰는 2인 PIE에서는 개발 콘솔의 `Arukiel.GraphicsOptions`로 설정을 열 수 있습니다.

설치 스크립트는 `DLSS`와 `StreamlineNGXCommon`을 프로젝트의 `Plugins` 폴더에 설치합니다. 호환 GPU와 드라이버에서 NVIDIA 옵션이 표시됩니다. 플러그인이 없으면 기본 안티앨리어싱을 사용할 수 있습니다.
