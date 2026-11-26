# Third-Party Notices & Attributions

`glide-ng` is licensed under the **GNU General Public License v3.0 or later** (`GPL-3.0-or-later`; see [LICENSE](LICENSE)).

This repository includes the following third-party protocol definitions under a GPL-compatible permissive license:

---

## Wayland `viewporter` Protocol (`wp_viewporter` v1 / `wp_viewport` v1)

- **Location**: `src/core/NativeSurfaceHost.cpp` (minimal client-side `wl_interface` / `wl_message` bindings)
- **Upstream**: `wayland-protocols` (`stable/viewporter/viewporter.xml`)
- **License**: MIT / Expat (GPL-3.0-or-later compatible)

```text
Copyright © 2013-2016 Collabora, Ltd.

Permission is hereby granted, free of charge, to any person obtaining a
copy of this software and associated documentation files (the "Software"),
to deal in the Software without restriction, including without limitation
the rights to use, copy, modify, merge, publish, distribute, sublicense,
and/or sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice (including the
next paragraph) shall be included in all copies or substantial portions
of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
DEALINGS IN THE SOFTWARE.
```

---

## Hyllian's CRT Shader (`crt-hyllian`) & CRT Phosphor Masks

- **Locations**: `src/core/CrtPresets.h`, `src/backends/vulkan/shaders/present_crt.frag`, `src/backends/opengl_es/OpenGLESShaders.cpp` (`crtFsSource`)
- **Upstream**:
  - DOSBox Staging (`resources/shaders/crt/crt-hyllian.glsl` and `resources/shaders/crt/vga-*.preset` / `arcade-*.preset`), adapted from Libretro's `crt-hyllian.glslp` by Tyrells and Hyllian.
  - CRT phosphor mask weights (`mask_weights`) by `hunterk` (dedicated to the Public Domain; adapted from `cgwg`'s `crt-geom-deluxe` LUTs).
- **License**: MIT License (GPL-3.0-or-later compatible) + Public Domain (`mask_weights`).

```text
Copyright (c) 2020-2026 The DOSBox Staging Team
Copyright (c) 2020-2021 Hyllian <sergiogdb@gmail.com>
Copyright (c) 2020 Tyrells

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

> Note: The `mask_weights()` function embedded in the ported CRT shaders is by `hunterk` and released to the Public Domain.

---

## Trademark Notice

`3dfx`, `Voodoo`, `Voodoo2`, `Voodoo3`, `Voodoo4`, `Voodoo5`, `Voodoo Banshee`, `Voodoo Rush`, and `Glide` are trademarks or historical marks of their respective owners. `glide-ng` is an independent clean-room open-source compatibility project and is not affiliated with or endorsed by 3dfx Interactive or NVIDIA.
