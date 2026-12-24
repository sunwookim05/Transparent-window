# System Transparency

🌍 [English](https://github.com/sunwookim05/Transparent-window/blob/main/README.md) | [한국어](https://github.com/sunwookim05/Transparent-window/blob/main/translations/ko.md)

System Transparency는 창·시스템 배경 투명도와 같은 네트워크의 최대 네 대 PC 간 키보드·마우스 공유를 제공하는 가벼운 Windows 트레이 유틸리티입니다.

C와 Win32 API로 작성되었습니다. 앱은 단일 실행 파일로 배포되며, 첫 실행 시 사용자 프로필에 스스로 설치하고, 필요한 인증서를 등록하고, 최고 권한 시작 작업을 만들고, GitHub Releases를 통해 업데이트를 유지할 수 있습니다.

<p align="center">
  <img src="https://img.shields.io/badge/C-100%25-blue?style=flat-square" />
  <img src="https://img.shields.io/badge/Win32-API-blue?style=flat-square&logo=windows" />
  <img src="https://img.shields.io/badge/Platform-Windows%2010%20%2F%2011-blue?style=flat-square" />
  <img src="https://img.shields.io/github/v/release/sunwookim05/Transparent-window?label=release&style=flat-square" />
  <img src="https://img.shields.io/github/license/sunwookim05/Transparent-window?style=flat-square" />
</p>

## 기능

- 트레이 아이콘 좌클릭으로 미니멀 커스텀 창 열기: **투명도 · PC 공유 · 설정** 세 탭. 우클릭 메뉴와 같은 색상을 사용하고 창 자체도 Explorer의 선택한 투명도를 따릅니다.
- 같은 로컬 IPv4 네트워크의 **최대 네 대(이 PC 포함)** 간 키보드·마우스 공유:
  - 상대 컴퓨터 이름 입력으로 연결 요청. 비밀키를 입력하거나 복사할 필요 없음
  - 상대 PC에서 처음 한 번 허용하고 이후에는 인증 정보 기억
  - PC마다 **가로 4대·2×2 배치**를 골라 저장하고 타일 드래그로 위치 변경
  - 상하좌우 화면 경계로 인접한 연결 PC 조작 및 복귀
  - 송신 마우스 감도 **25–300%**, 연결별 자동 재연결, PC별 상태 표시
  - `Ctrl + Alt + Win` 또는 대시보드 체크박스로 화면 경계 넘김 켜기·끄기. 끄면 이 PC로 복귀하고 연결은 유지
  - 대시보드와 우클릭 단축키 메뉴 양쪽에서 경계 넘김 단축키 녹화
  - `Ctrl + Alt + F12` 또는 대시보드 버튼으로 즉시 이 PC로 복귀
  - 자동 암호화 통신, 연결 종료 시 눌린 키·마우스 버튼 해제.
- 지원되는 Windows Explorer 및 메뉴 창에 자동 투명도 적용.
- 기본으로 켜지는 게임 자동 보호: Windows와 런처의 로컬 설치 기록으로 인식한 게임을 자동·단축키 투명화에서 제외합니다. 개별 게임 이름을 고정하지 않습니다.
- 설정 가능한 단축키로 수동 투명도 조절:
  - 기본값 `Ctrl + Middle Click`: 활성 창에 선택한 프리셋 적용.
  - 기본값 `Win + Middle Click`: 활성 창을 완전 불투명으로 복원.
  - 기본값 `Ctrl + Win + Mouse Wheel`: 활성 창의 투명도를 단계별로 조절.
- 어두운 owner-drawn 스타일의 트레이 메뉴.
- 설정창·트레이 메뉴·하위 메뉴는 Explorer의 선택한 투명도를 공유하며, 어느 쪽에서 조절해도 함께 바뀝니다.
- 트레이 메뉴는 열리는 순간 투명도가 적용됩니다. 마우스를 가져다 대거나 클릭할 필요가 없습니다.
- 영어/한국어 UI 언어 지원.
- Explorer·창 알파 프리셋:
  - `Solid`: 255
  - `Soft`: 200
  - `Glass`: 150
  - `Ghost`: 80
  - 사용자 지정: **60–255**, 1단위 조절. 60은 가장 투명하고 255는 불투명합니다.
- 사용자 지정 투명도 하위 메뉴:
  - 어두운 UI
  - 드래그 가능한 슬라이더
  - 실시간 알파 표시와 즉시 저장
  - 활성화된 탐색기·팝업 투명화 대상에 실시간 적용.
- Windows 11의 여섯 시스템 영역을 각각 투명화:
  - 작업표시줄, 숨겨진 트레이 아이콘, 시작 메뉴·검색, 알림 센터·달력, 빠른 설정, 미디어 카드
  - 각 영역의 켜기·끄기, 프리셋, 0–100% 슬라이더를 별도로 저장
  - 대시보드에서는 스위치를 켠 뒤 조절. 꺼진 행은 **기본**으로 표시하고 저장한 값은 유지. 우클릭 프리셋·슬라이더는 선택한 영역만 켬
  - 배경·테두리만 투명해지고 아이콘·글자·앨범 이미지·재생 버튼은 유지
  - 완전 투명에서는 대상의 XAML 그림자도 제거
  - 기존 공통 불투명도와 스위치는 새 설정으로 자동 이전.
- 단축키 하위 메뉴 안의 조합 텍스트를 클릭해 기록.
- 정상 종료 시 변경한 창의 원래 투명도와 layered 스타일 복원.
- 트레이 설정 메뉴의 어두운 제거 확인 다이얼로그.
- 단일 exe 첫 실행 설정:
  - `%LOCALAPPDATA%\SystemTransparency\SystemTransparency.exe`로 자기 자신 복사
  - 필요 시 UAC 요청
  - 포함된 인증서 등록
  - 최고 권한으로 실행되는 Windows 시작 예약 작업 생성.
- GitHub Releases 기반 자동 업데이트.
- 트레이 메뉴에서 업데이트 로그 바로 열기.

## 설치

1. 최신 릴리즈에서 `SystemTransparency.exe`를 다운로드합니다.
2. 한 번 실행합니다.
3. 앱이 첫 실행 설정을 수행할 때 UAC 프롬프트를 승인합니다.
4. 설정 후 설치된 실행 파일은 다음 위치에서 시작됩니다:

```text
%LOCALAPPDATA%\SystemTransparency\SystemTransparency.exe
```

이후 앱은 시스템 트레이에서 실행되며 다음 로그인부터 자동으로 시작됩니다.

## 사용법

트레이 아이콘을 좌클릭하면 대시보드를 엽니다. 우클릭하면 기존 간편 메뉴를 엽니다.

- `설정 > 프리셋 > 사용자 지정 투명도` 하위 메뉴 안에서 세로 슬라이더를 조절합니다. 위로 올리면 불투명해지고 아래로 내리면 투명해집니다. 변경은 즉시 저장됩니다. 위·아래 방향키로 미세 조절하고 Home·End로 양 끝값을 선택할 수 있습니다.
- `설정 > 단축키` 하위 메뉴 안에서 현재 조합을 클릭한 뒤 보조 키를 누른 채 중간 클릭(적용·복원) 또는 휠 조작(조절)을 하면 바로 저장됩니다. 적용과 복원에 같은 조합을 지정할 수 없습니다. 조합을 다시 누르거나 Esc를 누르면 기록을 취소합니다.
- 슬라이더 조절과 단축키 기록 중에도 우클릭 메뉴가 유지됩니다. 바깥을 클릭하면 메뉴가 닫힙니다. Esc는 녹화를 먼저 취소한 뒤 상위 메뉴로 돌아갑니다. 별도 설정 창은 열리지 않습니다.
- 하위 메뉴는 왼쪽으로 이어지면서 살짝 위에 열리는 배치를 우선합니다. 클릭한 모니터 안에서 위치를 보정하며, 마우스를 대각선으로 옮길 때는 다른 행으로 즉시 전환하지 않고 기존 하위 메뉴를 잠시 유지합니다.

- `설정 > Explorer 자동 투명화`: 지원되는 Explorer 창의 자동 투명도를 켜거나 끕니다.
- `설정 > 게임 자동 보호`: 인식한 게임을 창 투명화에서 제외합니다. 대시보드의 **설정** 탭에서도 같은 스위치를 바꿀 수 있습니다.
- `설정 > 시작 시 실행`: 시작 예약 작업을 켜거나 끕니다.
- `설정 > 단축키`: 수동 투명도 단축키에 사용할 보조 키를 녹화합니다.
- `설정 > 언어`: 시스템 기본값, English, 한국어 중 선택합니다.
- `설정 > 프리셋`: 자동 모드와 프리셋 적용 단축키에서 사용할 투명도 수준을 선택합니다.
- `설정 > 프리셋 > 사용자 지정 투명도`: Explorer·창의 알파를 **60–255**로 조절합니다. 위쪽은 255, 아래쪽은 60이며 위·아래 키로 1씩 바꿉니다.
- `설정 > 시스템 배경 투명도 > [영역]`: **작업표시줄**, **숨겨진 트레이 아이콘**, **시작 메뉴 / 검색**, **알림 센터 / 달력**, **빠른 설정**, **미디어 카드**를 각각 설정합니다. **투명화 사용**과 **완전 투명**(100%), **희미하게**(69%), **유리**(41%), **부드럽게**(22%), **불투명**(0%), **사용자 지정 투명도**(0–100%)를 제공합니다. 값을 고르면 해당 영역만 켜지며, 꺼도 마지막 값은 유지됩니다.
- 예: 작업표시줄은 **완전 투명**, 빠른 설정은 **불투명**, 미디어 카드는 **희미하게**로 각각 다르게 사용할 수 있습니다.
- `설정 > 제거`: 설치된 실행 파일, 시작 작업, 앱 레지스트리 설정, 포함된 인증서 등록을 제거합니다.
- `업데이트 확인`: 최신 GitHub Release를 수동으로 확인합니다.
- `로그 열기`: 업데이트 로그 파일을 엽니다.

릴리즈 기록: [전체 버전](../docs/releases/README.md).

## 게임 자동 보호

기본으로 켜집니다. Windows 게임 등록 기록, Steam·Epic·GOG·Ubisoft·Blizzard·Riot의 설치 정보, 지원하는 배급사의 Windows 제거 등록 정보를 읽습니다. 독립 런처 게임도 이 기록이 있으면 인식하며, 개별 게임 이름이나 NVIDIA 그래픽카드에 의존하지 않습니다. 설치 정보와 실행 파일 경로를 바탕으로 판별하므로 지원하지 않는 형식이나 등록되지 않은 게임은 놓칠 수 있고, 잘못된 설치 기록은 오인식을 일으킬 수 있습니다.

인식한 게임 창에는 Explorer·팝업 자동 투명화와 프리셋 적용·불투명 복원·휠 조절 단축키를 적용하지 않습니다. 해당 마우스 입력은 게임에 그대로 전달합니다. 이 앱이 이미 바꾼 창을 나중에 게임으로 인식하면 기록해 둔 원래 알파·layered 스타일·색상 키로 복원합니다. Java 등 공용 실행 환경은 지원하는 게임 렌더링 창 클래스도 함께 확인해, 같은 실행 환경을 사용하는 일반 앱까지 일괄 제외하지 않습니다.

**게임으로 인식된 앱만 보호**하며, 브라우저·동영상 등 일반 앱은 전체화면이어도 투명화 대상이 될 수 있습니다. 설치 기록은 백그라운드에서 30초마다 갱신하고 Windows 게임 등록 변경도 감시합니다. 마우스를 움직일 때마다 설치 폴더를 검사하지 않습니다. 게임 프로세스에 코드를 넣지 않으며, 모든 게임·안티치트 환경에서의 호환성을 보장하지는 않습니다.

![우클릭 메뉴의 게임 자동 보호](../docs/images/1.4.0/game-menu-ko.png)

인식 경로·검증 범위·제약은 [1.4.0 릴리즈 노트](../docs/releases/1.4.0.md)를 참고하세요.

## 대시보드와 PC 공유

Windows 기본 제목 표시줄을 없앤 작은 창입니다. 상단을 드래그해 이동하고 가장자리로 크기를 조절합니다. **×** 또는 Esc로 닫아도 트레이 앱은 유지합니다. **투명도**에서는 Explorer의 공통 창 투명도와 여섯 시스템 배경을 조절하고, **설정**에서는 자동 모드·시작·언어·단축키를 바꿉니다. Explorer·창은 설정창과 우클릭 메뉴 모두 **알파 60–255**로 표시하며 모든 정수값을 선택할 수 있습니다. **60은 가장 투명, 255는 불투명**입니다. 시스템 배경은 **0% 불투명 → 100% 완전 투명**으로 표시합니다.

설정창 자체도 Explorer와 같은 투명도를 사용합니다. 어느 쪽에서 프리셋이나 슬라이더를 바꿔도 탐색기·설정창·열린 트레이 메뉴가 바로 함께 바뀝니다. 기존 저장값은 유지합니다.

![Explorer 알파와 영역별 값을 적용한 미니멀 설정창](../docs/images/1.3.1/dashboard-values-ko.png)
![일반 설정·게임 자동 보호·단축키](../docs/images/1.4.0/settings-ko.png)
![가로 4대 배치](../docs/images/1.3.0/pc-row-ko.png)
![2×2 배치](../docs/images/1.3.0/pc-grid-ko.png)

1. 연결 수정이 적용되도록 공유할 PC를 **모두 1.3.2 이상으로 업데이트**하세요. 1.3.0–1.3.1에는 송신 TCP 연결에 성공해도 TLS를 시작하기 전에 연결을 닫는 버그가 있었습니다. 네 대 공유용 통신 방식은 1.2.x와 호환되지 않습니다. 같은 로컬 네트워크의 **개인** 프로필을 사용합니다.
2. 각 PC의 트레이 아이콘을 좌클릭하고 **PC 공유**에서 공유 사용을 켭니다.
3. 상대 타일을 선택해 **컴퓨터 이름**을 입력하고 **연결**을 누릅니다. 상대 PC는 최대 세 대까지 등록합니다. 수신 PC에서 요청한 이름·주소를 확인하고 **공유 허용**을 한 번 누릅니다. 비밀키 입력은 없습니다.
4. **가로 4대** 또는 **2×2**를 고르고 이 PC를 포함한 타일을 드래그해 배치합니다. 타일에 포커스를 두고 **Ctrl + 방향키**로도 옮길 수 있습니다. 배치와 위치는 PC마다 따로 저장합니다. 각 송신 PC에서 조작할 상대를 등록하며, 배치는 다른 PC에 자동 복사하지 않습니다.
5. 인접한 연결 타일 방향의 화면 경계를 넘으면 해당 PC를 조작합니다. 2×2에서는 위·아래 경계도 사용합니다. 반대로 돌아오거나 **Ctrl + Alt + F12**로 복귀합니다. 수신 PC는 한 번에 한 송신 PC의 조작만 받습니다.
6. 송신 PC에서 **마우스 감도 25–300%**를 조절합니다. Raw Input 이동량의 소수 잔여분을 보존하므로 낮은 감도에서도 작은 움직임이 누적됩니다.
7. **자동 재연결**은 처음 연결을 시작한 쪽에서 일정 간격으로 다시 시도합니다. 연결별로 따로 재시도합니다. **연결 해제**는 선택한 PC의 송신 재시도를 연결 버튼·공유 재활성화·앱 재시작까지 멈춥니다. 자동 재연결만 꺼도 이미 연결된 PC는 유지합니다.
8. 타일에서 PC별 상태와 재시도 남은 시간을 확인합니다. 트레이 툴팁에는 네 대 중 연결된 수와 현재 조작 중인 PC가 표시됩니다.
9. **Ctrl + Alt + Win** 또는 **화면 경계 넘김**으로 경계 넘김을 켜고 끕니다. 끄면 이 PC로 복귀하고 연결은 유지합니다. 설정은 PC마다 저장되며 양쪽 모두 켜져 있어야 넘어갑니다.

단축키는 PC 공유의 **경계 넘김 단축키 녹화** 또는 **우클릭 → 설정 → 단축키**의 같은 항목에서 바꿀 수 있습니다. 원하는 조합을 누르고 모두 떼면 저장합니다. 보조 키 두 개 이상만 사용하거나 `Ctrl + Shift + K`처럼 보조 키와 일반 키를 함께 사용할 수 있습니다. Esc 또는 같은 항목을 다시 누르면 취소합니다. 우클릭 메뉴를 연 채 녹화할 수 있으며, 양쪽 화면에 같은 저장된 조합을 표시합니다. 우클릭 설정에는 **화면 경계 넘김** 스위치와 **PC 공유 설정** 바로가기도 있습니다.

![우클릭 단축키 메뉴](../docs/images/1.2.3/shortcut-menu-ko.png)
![메뉴에서 경계 넘김 단축키 녹화](../docs/images/1.2.3/shortcut-recording-ko.png)

**지우기**는 선택한 PC 타일의 등록을 지웁니다. **허용 기록 지우기**는 이 PC에 저장된 허용 정보를 지우고 연결을 종료합니다. 이 PC와 상대 세 대까지 로그인된 일반 바탕화면의 키보드·마우스 입력을 공유합니다. 클립보드·파일 전송, 잠금 화면·UAC 보안 바탕화면, IPv6 전용 네트워크는 지원 범위에 포함되지 않습니다.

Windows 암호화 기능으로 기기 인증 정보를 자동 생성하고 허용된 PC의 인증서를 기억합니다. 공유를 켤 때 실행 파일·**개인 네트워크**·**LocalSubnet**으로 제한한 TCP 49433 방화벽 규칙을 추가합니다. 공유를 끄면 수신 연결을 닫고 해당 규칙을 제거합니다. 공유를 한 번도 켜지 않았다면 네트워크 수신이나 기기 인증 정보 생성도 시작하지 않습니다.

실제 앱의 TCP 연결 함수와 Windows TLS를 사용해 첫 수신 허용, 두 PC의 동시 연결 요청, 양방향 조작, 상대 세 대 동시 연결, 가로·2×2 이동, 눌린 입력 해제, 연결별 재시도와 등록 한도를 검사합니다. 별도 데스크톱 UI 검사는 배치 드래그·감도·허용 창 자동 표시·단축키·Explorer와 설정창의 공통 투명도를 확인합니다. 사진은 저장된 오프라인 예시 이름이며 실제 연결을 뜻하지 않습니다. 물리 PC 네 대 검사는 아직 필요합니다. [1.3.2 릴리즈 노트](../docs/releases/1.3.2.md)를 참고하세요.

## 기능별 실제 화면

실제 Windows 11 셸과 앱 메뉴를 촬영했습니다. 투명한 부분을 구분하기 위해 임시 파란 격자 창을 뒤에 놓았습니다. 각 영역을 하나씩 조절했으며, 미디어 사진은 화면의 글자·이미지만 포함합니다.

| 영역 | Windows 기본 모습 | 영역별 투명화 |
| --- | --- | --- |
| Taskbar | ![Taskbar before](../docs/images/1.1.19/taskbar-before.png) | ![Taskbar clear](../docs/images/1.1.19/taskbar-clear.png) |
| Hidden tray icons | ![Hidden tray icons before](../docs/images/1.1.19/hidden-icons-before.png) | ![Icons with a clear popup background](../docs/images/1.1.19/hidden-icons-clear.png) |
| Start / Search | ![Start before](../docs/images/1.1.19/start-before.png) | ![Start clear with opaque icons and labels](../docs/images/1.1.19/start-clear.png) |
| Notifications / Calendar | ![Calendar before](../docs/images/1.1.19/notifications-before.png) | ![Calendar clear](../docs/images/1.1.19/notifications-clear.png) |
| Quick settings | ![Quick settings before](../docs/images/1.1.19/quick-settings-before.png) | ![Quick settings clear](../docs/images/1.1.19/quick-settings-clear.png) |
| Media card | ![Media card before](../docs/images/1.1.19/quick-settings-before.png) | ![Media card clear](../docs/images/1.1.19/media-clear.png) |

**서로 다른 값:** 미디어 카드 80, 빠른 설정 255.

<img src="../docs/images/1.1.19/media-independent.png" alt="Media card at 80 and quick settings at 255" width="390" />

**여섯 영역별 메뉴와 미디어 전용 슬라이더:**

![Independent background controls](../docs/images/1.1.19/settings-overview.png)
![Media opacity slider](../docs/images/1.1.19/media-slider.png)

<details>
<summary>창 투명도·단축키·언어 설정</summary>

![창 알파 슬라이더, 60–255](../docs/images/1.3.1/window-alpha-ko.png)
![Configurable shortcut combinations](../docs/images/1.1.19/hotkeys.png)
![Language options](../docs/images/1.1.19/language.png)

</details>

[1.1.19 릴리즈 노트](../docs/releases/1.1.19.md)에서 변경 사항과 검증 내용을 확인할 수 있습니다.

## 업데이트

System Transparency는 GitHub Releases를 확인하고 새 버전의 `SystemTransparency.exe`가 있으면 설치합니다.

업데이트 과정은 단일 exe 배포 모델에 맞춰 설계되었습니다. 실행 중인 앱이 릴리즈 asset을 다운로드하고, 설치된 실행 파일 교체를 예약한 뒤, 업데이트된 버전으로 다시 시작합니다.

## 빌드

이 프로젝트는 GCC/MinGW와 Windows resource compiler를 사용합니다.

```powershell
.\build.ps1
```

먼저 `ShellTap.dll`을 만들어 실행 파일에 포함합니다. 기존 실행 파일을 그대로 두려면 `-OutputPath build/SystemTransparency.check.exe`를 지정합니다.

## 참고

- 보호된 창, 게임 창, GPU 가속 창, 보안에 민감한 창은 투명도 변경을 거부할 수 있습니다.
- 앱은 Windows Explorer와 일반적인 셸 창에 최적화되어 있습니다.
- 작업표시줄, 시작 메뉴, 알림 센터를 투명하게 하려고, 이를 그리는 Windows 셸 프로세스에 작은 DLL을 불러옵니다. 앱을 종료하면 원래 모습으로 돌아옵니다. 제거할 때 아직 사용 중인 DLL은 다음에 Windows를 다시 시작할 때 삭제됩니다.
- Windows 10에서는 작업표시줄 항목만 쓸 수 있습니다.
- TranslucentTB나 Windhawk의 시작 메뉴·알림 센터 스타일러 같은 도구도 같은 배경을 바꿉니다. 영역마다 한 가지 도구만 사용하세요.
- 첫 실행 설정, 인증서 등록, 최고 권한 시작 작업 등록에는 관리자 권한이 필요합니다.

## 라이선스

Copyright (c) 2025-2026 Kim Sun Woo (sunwookim05).

MIT License. [LICENSE](../LICENSE)를 참고하세요.

이 프로젝트는 MIT License로 배포되는 [Object-Oriented-C-Language](https://github.com/sunwookim05/Object-Oriented-C-Language)의 소스 코드와 구조적 패턴을 일부 포함합니다.

## 제작자

- GitHub: [sunwookim05](https://github.com/sunwookim05)
- Repository: [sunwookim05/Transparent-window](https://github.com/sunwookim05/Transparent-window)
