# Anime Studio AI

Anime Studio AI is a local-first Linux editor for 2D anime production, including scenes, character rigs, dialogue, audio, lip sync, AI-assisted media generation and video export. The application uses C++20, Qt 6 Widgets and CMake. Python is used for the optional model download worker.

## Build and run

Install Qt 6.8+ development components (Core, GUI, Widgets, Multimedia, MultimediaWidgets, SQL/SQLite, Concurrent and Test), CMake, a C++20 compiler and FFmpeg. Rhubarb, stable-diffusion.cpp, Python 3 and eSpeak NG are optional external tools. On Ubuntu with a compatible Qt version:

```sh
sudo apt install cmake ninja-build g++ qt6-base-dev qt6-multimedia-dev libqt6sql6-sqlite ffmpeg python3
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/anime-studio
```

With a Qt SDK outside the system installation, use its `qt-cmake` or set `CMAKE_PREFIX_PATH` to the SDK. Open the top-level `CMakeLists.txt` in Qt Creator.

For a configured development environment, `./scripts/build.sh` configures, builds and runs CTest. `./scripts/run.sh` launches the application and `./scripts/doctor.sh` checks local media tools and hardware.

## Architecture

- `src/app` — executable entry point
- `src/domain` — portable JSON, project/scene/asset/clip state, undo and SQLite index
- `src/services` — FFmpeg inspection, media import, capabilities and process queue
- `src/rendering` — common QImage compositor, speaker cue evaluation and FFmpeg export
- `src/ui` — native Qt Widgets pages, inspector and QGraphicsView timeline
- `resources` — native Qt stylesheet
- `workers` — Python HTTPS download worker, invoked through QProcess
- `tests` — Qt Test domain and cue tests

## Workflow

Create a project, import media, add a character rig, and place assets or speaker-specific dialogue into tracks. Edit clip transforms through the inspector, drag or trim clips in the timeline, add keyframes, and preview. Use Lip Sync to run Rhubarb or enter manual cue ranges. Export the current scene to MP4 or WebM. Use Settings to configure external executable paths; engine/model availability is local and independent of the core editor.

Model download requires the repository, pinned commit, license and SHA-256. Downloads are explicit and no third-party code is executed. For local diffusion, supply a compatible checkpoint and an engine whose help advertises the required flags. Actual model inference, audio hardware, and Radeon 740M performance require target-machine testing. The editor supports imported footage if inference is unavailable.

## Implementation and verification status

The desktop interface uses a graphite and lavender design with dedicated editing workspaces. Projects, scene editing, assets, character profiles, script, image/video generation, Audio Studio, Lip Sync, job queue, model manager, export and settings each have a dedicated native workspace. The dark graphite/lavender theme, line icons, cards, model/asset previews and timeline controls use Qt Widgets and QPainter.

| Specification | Implemented editor path |
| --- | --- |
| F01 Projects and assets | Recent projects, atomic JSON, SQLite index, recovery, duplicate/open/save, image/video/audio metadata, thumbnails, search/type filters, attribution and relink |
| F02 Character animation | Character profile, reference portraits, palette, export/import rig package, body/head/eye/mouth layers, parent transforms, blink, breathing, interpolation and keyframes |
| F03 Image AI | Local engine capability probe, registered weights, prompt controls, seeded jobs, verified outputs, result history and reusing settings |
| F04 Video AI | Text/reference modes, dimensions and frame checks, matching component inputs, low memory options, result playback and FFmpeg normalization |
| F05 Audio and script | Burmese/English dialogue, per-speaker audio links, PCM capture, live input meter, trim/pad/normalize/noise reduction, WAV export and optional installed TTS |
| F06 Lip sync | Rhubarb integration, mouth mapping/fallbacks, anchor and layer editor, original and manual cues, isolated speaker preview, waveform and derived mouth-cue lanes |
| F07 Timeline | Frame positions, drag/trim/track reorder, snapping, split/undo/redo, keyframe preservation, speaker isolation, audio waveforms, visibility/lock/mute/solo |
| F08 Model and queue | Pinned Wan VACE component catalog, source/revision/license/SHA-256, verified resumable downloads, local model registration, job logs/cancel/retry, physical GPU/Vulkan and RAM diagnostics |
| F09 Export | Scene/whole-project range, preview and render compositor, MP4/WebM, audio gain/fades/offsets, temporary encoding and atomic verified output |

The `resources/model-manifest.json` catalog records pinned public model component metadata retrieved from Hugging Face on 2026-12-19. Model bytes are only downloaded after the user chooses Install Model and confirms the license and transfer. Compatible engine/model inference is still experimental until tested with real model files on the target machine. Rhubarb and sd-cli must be installed separately. Burmese speech quality and microphone capture require actual local device/provider testing; core editing remains usable offline.

### Verification

```sh
./scripts/build.sh
QT_QPA_PLATFORM=offscreen ./scripts/run.sh --ui-smoke /tmp/anime-studio-ui-check
./scripts/doctor.sh
```

CTest includes a native UI smoke test of all 13 pages with isolated synthetic test media and project state. Domain tests exercise save/reopen, exact clip split and undo/redo, timeline bounds, cue override and speaker isolation, AI argument validation, process cancellation/retry and verified 15-second 24 FPS MP4/AAC export with fades. The test screenshots are temporary and contain synthetic test media, not project assets supplied by a user.

### Linux packaging

CMake can stage the native executable, desktop entry and original app icon using `cmake --install build --prefix <directory>`. CPack can produce a TGZ package containing these application files. A production distribution requires the target machine's Qt 6 runtime, FFmpeg and optional engines/models. Dedicated AppImage bundling and target-machine inference benchmarks remain to be validated.

### Run the locally built application

The launch and build scripts support a local Qt SDK at `build/qt-sdk/usr` or an SDK path supplied through `ANIME_QT_SDK_ROOT`. The SDK, application executable, downloaded model weights, generated project media and local configuration are excluded from version control. Clone the repository and build locally with a compatible Qt development installation.
