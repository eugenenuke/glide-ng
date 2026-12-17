/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * obs_cli.h - Shared CLI Parser, Portable Timing & Non-Blocking Key Polling
 * for The Amber & Chrome Observatory Glide Demo Anthology.
 *
 * Wraps tools/common/glide_tool_platform.h cleanly across Linux (POSIX),
 * Windows (MinGW/Win32), and DOS/32 (Open Watcom v2 + CauseWay).
 */
#ifndef OBS_CLI_H
#define OBS_CLI_H

#include "glide_tool_platform.h"

#if defined(__unix__) && !defined(__APPLE__) && defined(OBS_USE_SDL2)
#include <SDL2/SDL.h>
#endif

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ObsCliConfig {
  int    res_width;    /* 640, 800, 1024, or 1280 */
  int    res_height;   /* 480, 600, 768, or 1024 */
  int    max_frames;   /* 0 = unlimited */
  double max_seconds;  /* 0.0 = unlimited */
  int    auto_tour;    /* 1 = automated deterministic camera tour */
  int    headless;     /* 1 = headless validation mode */
  int    lowpoly;      /* 1 = reduced geometry budget (e.g., SST-1/DOS) */
  int    show_help;    /* 1 = caller should print usage & exit 0 */
} ObsCliConfig;

static inline void obs_cli_set_res(ObsCliConfig* cfg, int res) {
  if (!cfg) return;
  if (res == 800) {
    cfg->res_width = 800;
    cfg->res_height = 600;
  } else if (res == 1024) {
    cfg->res_width = 1024;
    cfg->res_height = 768;
  } else if (res == 1280) {
    cfg->res_width = 1280;
    cfg->res_height = 1024;
  } else {
    cfg->res_width = 640;
    cfg->res_height = 480;
  }
}

static inline void obs_cli_defaults(ObsCliConfig* cfg) {
  const char* hl;
  if (!cfg) return;
  cfg->res_width   = 640;
  cfg->res_height  = 480;
  cfg->max_frames  = 0;
  cfg->max_seconds = 0.0;
  cfg->auto_tour   = 0;
  cfg->headless    = 0;
  cfg->lowpoly     = 0;
  cfg->show_help   = 0;

  hl = getenv("GLIDE_NG_HEADLESS");
  if (hl && hl[0] == '1') {
    cfg->headless = 1;
  }
}

static inline void obs_cli_print_usage(const char* prog_name,
                                       const char* demo_title) {
  printf("%s\n", demo_title ? demo_title : "The Amber & Chrome Observatory");
  printf("Usage: %s [options]\n", prog_name ? prog_name : "demo");
  printf("  --res 640|800|1024|1280   Screen resolution (default: 640)\n");
  printf("  --frames N                Exit after N rendered frames\n");
  printf("  --seconds S               Exit after S seconds\n");
  printf("  --auto                    Run automated deterministic camera tour\n");
  printf("  --headless                Run non-interactive headless validation\n");
  printf("  --lowpoly                 Use reduced polygon budget (SST-1/DOS)\n");
  printf("  --help, -h                Show this help message\n");
}

/* Parses standard Observatory CLI flags.
 * Returns 1 on success, 0 on invalid/unknown argument.
 */
static inline int obs_cli_parse(int argc, char** argv, ObsCliConfig* cfg) {
  int i;
  if (!cfg) return 0;
  obs_cli_defaults(cfg);

  for (i = 1; i < argc; ++i) {
    const char* arg = argv[i];
    if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
      cfg->show_help = 1;
      return 1;
    } else if (strcmp(arg, "--auto") == 0) {
      cfg->auto_tour = 1;
    } else if (strcmp(arg, "--headless") == 0) {
      cfg->headless = 1;
    } else if (strcmp(arg, "--lowpoly") == 0) {
      cfg->lowpoly = 1;
    } else if (strcmp(arg, "--res") == 0 && i + 1 < argc) {
      int r = atoi(argv[++i]);
      if (r != 640 && r != 800 && r != 1024 && r != 1280) {
        return 0;
      }
      obs_cli_set_res(cfg, r);
    } else if (strcmp(arg, "--frames") == 0 && i + 1 < argc) {
      int n = atoi(argv[++i]);
      if (n < 0) return 0;
      cfg->max_frames = n;
    } else if (strcmp(arg, "--seconds") == 0 && i + 1 < argc) {
      double s = atof(argv[++i]);
      if (s < 0.0) return 0;
      cfg->max_seconds = s;
    } else {
      return 0;
    }
  }
  return 1;
}

/* Portable timing & non-blocking key wrappers over glide_tool_platform.h */
static inline double obs_time_sec(void) {
  return gtool_time_sec();
}

static inline void obs_input_begin(void) {
  gtool_console_begin();
}

static inline void obs_input_end(void) {
  gtool_console_end();
}

/* Request Voodoo5 (VSA-100) card profile by default for Glide 3.x VSA-100
 * showcase demos, without overriding an explicit user GLIDE_NG_CARD_MODEL. */
static inline void obs_request_vsa100_default(void) {
#if defined(_WIN32)
  if (getenv("GLIDE_NG_CARD_MODEL") == NULL) {
    _putenv("GLIDE_NG_CARD_MODEL=Voodoo5");
  }
#elif defined(__unix__) && !defined(__APPLE__)
  setenv("GLIDE_NG_CARD_MODEL", "Voodoo5", 0);
#endif
}

static inline int obs_poll_key(void) {
#if defined(__unix__) && !defined(__APPLE__) && defined(OBS_USE_SDL2)
  if (SDL_WasInit(SDL_INIT_VIDEO) != 0) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) {
        return 'q';
      }
      if (ev.type == SDL_WINDOWEVENT &&
          ev.window.event == SDL_WINDOWEVENT_CLOSE) {
        return 'q';
      }
      if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
        SDL_Keycode sym = ev.key.keysym.sym;
        if (sym == SDLK_ESCAPE) return 27;
        if (sym == SDLK_SPACE) return ' ';
        if (sym >= SDLK_F1 && sym <= SDLK_F8) {
          return '1' + (int)(sym - SDLK_F1);
        }
        if (sym >= 32 && sym < 127) {
          return (int)sym;
        }
      }
    }
  }
#elif defined(_WIN32)
  {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) {
        return 'q';
      }
      if (msg.message == WM_KEYDOWN && ((msg.lParam & (1L << 30)) == 0)) {
        WPARAM vk = msg.wParam;
        if (vk == VK_ESCAPE) return 27;
        if (vk == VK_SPACE) return ' ';
        if (vk >= VK_F1 && vk <= VK_F8) {
          return '1' + (int)(vk - VK_F1);
        }
        if (vk >= 'A' && vk <= 'Z') {
          return 'a' + (int)(vk - 'A');
        }
        if (vk >= '0' && vk <= '9') {
          return (int)vk;
        }
      }
      TranslateMessage(&msg);
      DispatchMessageA(&msg);
    }
  }
#endif
  return gtool_poll_key();
}

static inline int obs_should_stop(const ObsCliConfig* cfg, int frame_idx,
                                  double elapsed_sec) {
  if (!cfg) return 0;
  if (cfg->max_frames > 0 && frame_idx >= cfg->max_frames) return 1;
  if (cfg->max_seconds > 0.0 && elapsed_sec >= cfg->max_seconds) return 1;
  return 0;
}

#ifdef __cplusplus
}
#endif

#endif /* OBS_CLI_H */
