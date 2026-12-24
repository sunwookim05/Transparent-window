# System Transparency 1.1.16

## Improvements and fixes

- Adjust opacity and record shortcuts directly inside the tray context menu, without opening separate settings windows or dismissing the menu while editing.
- Open the menu after Explorer finishes its notification, and ignore duplicate tray events so right-clicking reliably opens the menu.
- Position the menu from the click-time cursor location, keep it inside the selected monitor, and display it above the hidden-icons panel.
- Keep Explorer opacity updates from stealing focus or mouse capture during slider drags.
- Prefer a consistent leftward cascade with a gentle upward offset, preserve a direct path into short submenus, and protect diagonal pointer movement from accidental row changes.
- Retain immediate saving, shortcut conflict checks, Escape cancellation, keyboard navigation, and outside-click dismissal.

## 한국어

- 트레이 우클릭 메뉴 안에서 투명도 슬라이더와 단축키 녹화가 유지됩니다.
- 메뉴가 안 열리거나 숨김 아이콘 목록 뒤에 가려지는 문제, 슬라이더 조절 시 메뉴가 닫히는 문제를 수정했습니다.
- 하위 메뉴 배치와 대각선 마우스 이동을 개선하고 화면 경계에 맞춰 위치를 보정합니다.

## Validation

Passed context-menu mouse and keyboard interaction tests, opacity updates against an Explorer test window while preserving foreground and capture, shortcut recording and cancellation, cascade layout on positive and negative monitor coordinates, and diagonal pointer intent checks.

Existing installations check for this release automatically on the next app start. To update immediately, choose **Check for Updates** from the tray menu.
