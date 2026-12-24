# System Transparency 1.1.18

Adds adjustable transparency for the Windows 11 taskbar, Start menu and notification center.

## New

- Fade the backgrounds of the taskbar, Start menu and notification center from the tray menu: `Setting > Taskbar / Start / Notifications`.
- Set one opacity for all three, from 0 (completely clear) to 255. Pick a preset or use the slider. It is separate from the window opacity.
- Icons and text stay fully opaque.
- Search, the calendar, quick settings and notification banners follow the same opacity.
- Switch each area on or off. All three are off until you choose an opacity, and the normal look returns when the app exits.

## Improvements and fixes

- Track more than 256 windows, and tell a new window apart from a closed one that used the same handle.
- Show why setup failed instead of continuing silently, and keep the existing startup task if it cannot be replaced.
- Do not start a second copy when the app is opened again while it is running as administrator.

## Good to know

- To reach these backgrounds, the app loads a small DLL into the Windows shell processes that draw them.
- On Windows 10 only the taskbar option is available.
- Similar tools, such as TranslucentTB or the Windhawk Start menu and notification center stylers, change the same backgrounds. Use only one of them for each area.

## 한국어

- Windows 11 작업표시줄, 시작 메뉴, 알림 센터의 배경을 투명하게 할 수 있습니다. 트레이 메뉴의 `설정 > 작업표시줄 / 시작 / 알림 센터`에서 조절합니다.
- 불투명도는 0(완전 투명)부터 255까지이고 세 영역에 함께 적용됩니다. 창 투명도와는 별개이며, 아이콘과 글자는 투명해지지 않습니다.
- 검색, 달력, 빠른 설정, 알림 배너에도 같은 불투명도가 적용됩니다.
- 영역마다 켜고 끌 수 있습니다. 불투명도를 고르기 전에는 모두 꺼져 있고, 앱을 종료하면 원래 모습으로 돌아옵니다.
- 창을 256개 넘게 추적하고, 닫힌 창과 핸들이 같은 새 창을 구분합니다.
- 설치에 실패하면 이유를 표시하고, 시작 작업을 바꾸지 못하면 기존 작업을 그대로 둡니다.
- 관리자 권한으로 실행 중일 때 앱을 다시 열어도 하나 더 실행되지 않습니다.
- Windows 10에서는 작업표시줄 항목만 쓸 수 있습니다. TranslucentTB나 Windhawk 스타일러도 같은 배경을 바꾸므로 영역마다 한 가지 도구만 사용하세요.

## Validation

- On Windows 11 build 26300, the taskbar, Start, Search, notification center and calendar backgrounds were read back from the running shell at the chosen opacity, and at full opacity again after the app stopped. The panels that hold icons and text stayed opaque.
- Menu navigation, the 0–255 slider and the area switches passed in English and Korean. All settings kept their values after saving and loading.
- Window tracking, setup failure handling and the startup update check passed their regression checks. The existing tray interactions passed with simulated input.
- Not checked yet: Windows 10, and the quick settings panel while it is open.

Existing installations check for the update on the next app start. To update immediately, choose **Check for Updates** from the tray menu.
