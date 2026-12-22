# System Transparency 1.1.17

Performance and robustness improvements that preserve the tray controls and menu behavior introduced in 1.1.16.

## Improvements and fixes

- Skip keyboard sampling and target-window lookup for mouse events that cannot trigger a shortcut.
- Avoid repeated settings writes, window enumeration, and repainting when the custom opacity has not changed.
- Reuse stock GDI brushes and pens instead of creating them for each menu shape, while preserving the rendered pixels.
- Grow download buffers geometrically and release partial buffers on read or allocation failure, with size-overflow checks.
- Validate registry value types, lengths, and supported ranges; reject truncated installation paths.
- Preserve application shutdown messages when an uninstall confirmation window is open.
- Remove fixed-size intermediate buffers from the standalone formatted-output helpers.
- Add build.ps1 and link only the modules used by the application, reducing executable size by approximately 14% in the comparison build.
- Include the public certificate resource needed by clean source builds.

## 한국어

- 마우스 이동과 같은 불필요한 입력 조회, 동일 슬라이더 값의 중복 저장·갱신을 줄였습니다.
- 메뉴 렌더링 자원을 재사용하고 다운로드 버퍼의 재할당과 실패 시 메모리 정리를 개선했습니다.
- 설정값·설치 경로 검증, 확인창 종료 처리, 긴 문자열 출력을 보완했습니다.
- 사용하지 않는 지원 모듈을 실행 파일에서 제외했습니다. 기존 메뉴·단축키·자동 업데이트 사용 방식은 유지됩니다.

## Validation

- 60,000 irrelevant mouse events performed zero key-state or target-window queries.
- 10,000 duplicate opacity inputs caused zero additional saves or window updates.
- 512 buffer appends required five reallocations; mocked read and allocation failures cleaned up correctly.
- Menu shape rendering matched the previous implementation pixel for pixel.
- Registry-format, path-length, long-output, shutdown-message, cascade-layout, and real mouse/keyboard tray interaction regression checks passed.

Existing installations check for the update on the next app start. To update immediately, choose **Check for Updates** from the tray menu.
