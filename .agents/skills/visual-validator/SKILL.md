---
name: visual-validator
description: Headless QA capture, RLE frame dumps, timed stdin-piping, and cross-backend visual regression validator.
---

# Workspace Skill: Visual Validator & QA Specialist

Activate this skill when running visual regression suites, capturing cross-backend parity screenshots, or testing interactive 3dfx SDK tests inside [tests/](../../../tests/) or [demos/](../../../demos/).

## 1. Targeted Verification Map

| Modified Component | Target Verification Tests / Demos |
| :--- | :--- |
| **State Reset & Combiners** (`glide2_entry.cpp`, `glide3_entry.cpp`) | `Glide2xWrapperTests`, `Glide3xWrapperTests`, `glide3_state`, `glide2_fog` |
| **Vertex Decoding & Layouts** (`src/core/VertexLayout.cpp`) | `Glide3xWrapperTests`, `glide3_cube`, `glide3_gears` |
| **LFB & Texture Parsing** (`LfbManager.cpp`, `3dfParser.cpp`) | `Glide3xWrapperTests`, `glide3_envtest`, `glide2_mipmap` |
| **Splash & Banner Animation** (`src/core/GlideSplashAnimator.cpp`) | `Glide2xWrapperTests`, `glide2_cube` |
| **Gamma LUT & Blending** (`VulkanBackend.cpp`, `OpenGLESBackend.cpp`) | `glide2_gamma`, `glide3_extensions`, `glide2_fog` |
| **Windowing / Child Surface Injection** (`NativeSurfaceHost.cpp`) | `Glide3xWrapperTests "[NativeSurfaceHost]"`, DOSBox-X (windowed + fullscreen), SVN DOSBox (`dosbox-0`) |

## 2. Timed Stdin Piping for Interactive Legacy Tests

Many legacy 3dfx SDK tests cycle modes via keyboard (`F`, `SPACE`, etc.). Automate them headlessly using a subshell pipe:

```bash
(sleep 7.0; echo -n "f"; sleep 10.0) | ./test34.exe
```

> [!WARNING]
> Always keep a trailing `sleep` (`>= 10.0`s) in the input subshell! Closing the pipe write-end puts `tlKbHit()` into a permanent EOF-readable state, causing the test loop to spin at 100% CPU.

## 3. Capture Methods & Wayland vs. XWayland Caveats

1. **Preferred Headless / Wayland-Safe Method (`FX_GLIDE_SNAPSHOT`)**:
   - Capture exact backbuffer frames directly from any backend (Vulkan, OpenGL ES, Software) independent of X11/Wayland compositors using `FX_GLIDE_SNAPSHOT=/tmp/snap.ppm@<frame>` (writes uncompressed binary `P6` `.ppm` before `grBufferSwap`), or run `glide2_envtest`/`glide3_envtest --verify`.
2. **X11 / XWayland Window Capture (`import`)**:
   - Dynamically resolve runtime directory and Mutter XWayland auth (**never** hardcode a numeric UID):
     ```bash
     export DISPLAY="${DISPLAY:-:0}"
     export WAYLAND_DISPLAY="${WAYLAND_DISPLAY:-wayland-0}"
     export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
     MUTTER_AUTH=$(ps aux | grep -o '/run/user/[0-9]*/\.mutter-Xwaylandauth\.[a-zA-Z0-9]*' | head -n 1)
     if [ -n "$MUTTER_AUTH" ]; then export XAUTHORITY="$MUTTER_AUTH"; fi
     ```
   - Always guard `import` with `timeout 5s`:
     ```bash
     timeout 5s import -window "$WIN_TITLE" "$OUTPUT_PNG"
     ```
   - **Important Caveat**: ImageMagick `import -window` only sees X11/XWayland top-level windows. On native Wayland, or when embedded as a native child surface inside DOSBox, the top-level window title belongs to DOSBox (not the wrapper) and Wayland subsurfaces cannot be scraped via X11 `import`. Use `FX_GLIDE_SNAPSHOT`, `-d` dumps, or live visual confirmation on native Wayland / fullscreen DOSBox runs.
3. **Headless Wayland-Safe DOSBox Automation & Bounds Check (`dos_diag.py`)**:
   - Use [`scripts/dos_diag.py`](../../../scripts/dos_diag.py) `dosbox-run` (spawns an isolated `Xvfb` display with `WAYLAND_DISPLAY` stripped, runs `xdotool` input steps, and captures frames via `ffmpeg`/`import`) and `img-analyze` (reports non-black %, pixel bounding boxes for offset/quarter-screen viewport bugs, solid/black checks, color buckets, and frame diffs).
