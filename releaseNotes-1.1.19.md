# System Transparency 1.1.19

Independently control six Windows 11 backgrounds, including hidden tray icons and the media card.

## New

- Open `Setting > System Backgrounds` to configure **Taskbar**, **Hidden Tray Icons**, **Start / Search**, **Notifications / Calendar**, **Quick Settings**, and **Media Card** separately.
- Every area has its own switch, Clear / Ghost / Glass / Soft / Solid presets, and a live 0–255 slider. Selecting a value enables only that area. Disabling an area restores the Windows appearance and keeps its saved value.
- Clear the hidden-icons popup background and border while keeping icons visible and clickable. General popup transparency no longer fades the entire hidden-icons window.
- Adjust the media card separately from quick settings. Album art, labels, and playback controls remain visible.
- Fade each panel's own brushes, even when Windows shares an underlying brush resource with another panel. Full-clear mode also removes the target's XAML shadow.
- Upgrade existing shared settings automatically: taskbar and hidden icons inherit the old taskbar switch; quick settings and media inherit the old notification switch. All inherit the previous shell opacity unless an individual value is already saved.

## Screenshots

Real Windows 11 captures. A temporary blue grid window behind the shell makes transparent areas easy to see. 17 PNGs cover feature-by-feature examples and settings; no media audio is included.

| Feature | Before | After |
| --- | --- | --- |
| Taskbar | ![Taskbar before](docs/images/1.1.19/taskbar-before.png) | ![Clear taskbar](docs/images/1.1.19/taskbar-clear.png) |
| Hidden tray icons | ![Popup before](docs/images/1.1.19/hidden-icons-before.png) | ![Icons on a clear background](docs/images/1.1.19/hidden-icons-clear.png) |
| Start / Search | ![Start before](docs/images/1.1.19/start-before.png) | ![Start after](docs/images/1.1.19/start-clear.png) |
| Notifications / Calendar | ![Calendar before](docs/images/1.1.19/notifications-before.png) | ![Calendar after](docs/images/1.1.19/notifications-clear.png) |
| Quick settings | ![Quick settings before](docs/images/1.1.19/quick-settings-before.png) | ![Quick settings after](docs/images/1.1.19/quick-settings-clear.png) |
| Media card | ![Media before](docs/images/1.1.19/quick-settings-before.png) | ![Media after](docs/images/1.1.19/media-clear.png) |

**Independent opacity:** media card at 80 while quick settings remains 255.

<img src="docs/images/1.1.19/media-independent.png" alt="Independent media and quick settings opacity" width="390" />

![All six background options](docs/images/1.1.19/settings-overview.png)
![Media card slider](docs/images/1.1.19/media-slider.png)

## 한국어

- `설정 > 시스템 배경 투명도`에서 **작업표시줄**, **숨겨진 트레이 아이콘**, **시작 메뉴 / 검색**, **알림 센터 / 달력**, **빠른 설정**, **미디어 카드**를 각각 설정합니다.
- 각 영역에 켜기·끄기, 프리셋, 0–255 슬라이더가 있습니다. 값을 바꾸면 선택한 영역만 켜지고 다른 영역은 유지됩니다. 꺼도 마지막 값은 저장됩니다.
- 숨겨진 트레이 아이콘의 배경·테두리를 투명하게 만들고, 완전 투명일 때 대상의 XAML 그림자를 제거합니다. 아이콘은 그대로 보이고 클릭할 수 있습니다.
- 미디어 카드는 빠른 설정과 별도로 조절합니다. 앨범 이미지·글자·재생 버튼을 유지합니다.
- Windows가 배경 브러시를 공유해도 다른 영역의 불투명도까지 바뀌지 않도록 분리합니다.
- 기존 공통 설정은 영역별 설정으로 자동 이전합니다.

## Validation

- GCC/MinGW build with `-Wall -Wextra`.
- Registry mock checks: setting types, sizes, ranges, legacy migration, individual zero/off overrides, and save/load round trips.
- Actual mouse input regression: navigation, slider dragging, shortcut recording, menu dismissal, and restoration.
- Production menus in English and Korean: six independent sliders, presets, keyboard controls, switches, and separation from window opacity.
- Real XAML pixel tests: 0–255 levels, solid/acrylic brushes, opaque icons, new/reinserted content, theme brush replacement, shadow restoration, normal restoration, and recovery after the owner disappears.
- Multiple surfaces in one process: distinct opacity values and independent disabling, including shared solid and acrylic brush resources.
- Shell process discovery, suspension, restarts, retry intervals, and per-area message delivery using system API mocks.

## Compatibility

- Windows 11 shell element names vary by build; unmatched elements retain the Windows appearance.
- Windows 10 supports the taskbar only. Other areas are disabled in the menu.
- Normal application exit restores the system appearance. Use one background styling utility per area.
