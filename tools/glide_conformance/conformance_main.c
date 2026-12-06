/*
 * conformance_main.c - Clean-room 3dfx Glide 2.x / 3.x Conformance Runner
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define GLIDE_TOOL_LOADER_IMPLEMENTATION 1
#include "conformance.h"

#define CONF_MAX_TESTS     192
#define CONF_MAX_BLOCKLIST 64

typedef struct ConfBlockEntry {
  char id[64];
  char reason[192];
} ConfBlockEntry;

static ConfBlockEntry g_blocklist[CONF_MAX_BLOCKLIST];
static int g_blocklist_count = 0;

static void add_blocklist_entry(const char* id, const char* reason) {
  if (!id || id[0] == '\0' || g_blocklist_count >= CONF_MAX_BLOCKLIST) {
    return;
  }
  snprintf(g_blocklist[g_blocklist_count].id,
           sizeof(g_blocklist[g_blocklist_count].id), "%s", id);
  snprintf(g_blocklist[g_blocklist_count].reason,
           sizeof(g_blocklist[g_blocklist_count].reason), "%s",
           (reason && reason[0]) ? reason : "known crash/hang in target wrapper");
  g_blocklist_count++;
}

static void parse_fail_tests_csv(const char* csv) {
  const char* p = csv;
  if (!p) return;
  while (*p) {
    char tok[64];
    size_t n = 0;
    while (*p == ' ' || *p == '\t' || *p == ',') p++;
    while (*p && *p != ',' && n + 1 < sizeof(tok)) {
      tok[n++] = *p++;
    }
    while (n > 0 && (tok[n - 1] == ' ' || tok[n - 1] == '\t')) n--;
    tok[n] = '\0';
    if (n > 0) {
      add_blocklist_entry(tok, "known crash/hang in target wrapper");
    }
    while (*p && *p != ',') p++;
  }
}

static int load_blocklist_file(const char* path) {
  FILE* fp = fopen(path, "r");
  char line[320];
  if (!fp) {
    fprintf(stderr, "ERROR: Failed to open blocklist file: %s\n", path);
    return 0;
  }
  while (fgets(line, (int)sizeof(line), fp) != NULL) {
    char* s = line;
    char* colon;
    size_t len;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '\0' || *s == '\n' || *s == '\r' || *s == '#') continue;
    len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' ||
                       s[len - 1] == ' '  || s[len - 1] == '\t')) {
      s[--len] = '\0';
    }
    colon = strchr(s, ':');
    if (colon) {
      char* r = colon + 1;
      *colon = '\0';
      len = strlen(s);
      while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t')) s[--len] = '\0';
      while (*r == ' ' || *r == '\t') r++;
      add_blocklist_entry(s, r);
    } else {
      add_blocklist_entry(s, "known crash/hang in target wrapper");
    }
  }
  fclose(fp);
  return 1;
}

static const char* find_blocklist_reason(const char* id) {
  int i;
  if (!id) return NULL;
  for (i = 0; i < g_blocklist_count; ++i) {
    if (strcmp(g_blocklist[i].id, id) == 0) {
      return g_blocklist[i].reason;
    }
  }
  return NULL;
}

static void json_write_escaped(FILE* fp, const char* s) {
  fputc('"', fp);
  if (s) {
    while (*s) {
      unsigned char c = (unsigned char)*s++;
      if (c == '"' || c == '\\') {
        fputc('\\', fp);
        fputc((int)c, fp);
      } else if (c == '\n') {
        fputs("\\n", fp);
      } else if (c == '\r') {
        fputs("\\r", fp);
      } else if (c == '\t') {
        fputs("\\t", fp);
      } else if (c < 0x20u) {
        fprintf(fp, "\\u%04x", (unsigned)c);
      } else {
        fputc((int)c, fp);
      }
    }
  }
  fputc('"', fp);
}

static int str_contains_ci(const char* hay, const char* needle) {
  size_t nlen;
  if (!needle || needle[0] == '\0') return 1;
  if (!hay) return 0;
  nlen = strlen(needle);
  while (*hay) {
    if (gtool_strncasecmp(hay, needle, nlen) == 0) return 1;
    hay++;
  }
  return 0;
}

static int suite_matches(const char* suite_arg, const char* test_suite) {
  const char* p;
  if (!suite_arg || suite_arg[0] == '\0' || gtool_strcasecmp(suite_arg, "all") == 0) {
    return 1;
  }
  p = suite_arg;
  while (*p) {
    const char* comma = strchr(p, ',');
    size_t len = comma ? (size_t)(comma - p) : strlen(p);
    if (len == strlen(test_suite) && gtool_strncasecmp(p, test_suite, len) == 0) {
      return 1;
    }
    if (!comma) break;
    p = comma + 1;
  }
  return 0;
}

static int collect_all_tests(const ConfTestCase* out[CONF_MAX_TESTS]) {
  int total = 0;
  int n = 0;
  int i;
  int pass;
  const ConfTestCase* arr;

  /* 1. Raster preflight must run first to establish LFB readback capability */
  arr = conf_get_raster_tests(&n);
  if (n > 0 && strcmp(arr[0].id, "lfb.readback_preflight") == 0) {
    if (total < CONF_MAX_TESTS) out[total++] = &arr[0];
  }

  /* 2. Collect non-destructive tests first (pass=0), then destructive reopen tests last (pass=1) */
  for (pass = 0; pass < 2; ++pass) {
    arr = conf_get_abi_tests(&n);
    for (i = 0; i < n && total < CONF_MAX_TESTS; ++i) {
      if ((arr[i].is_destructive_reopen ? 1 : 0) == pass) {
        out[total++] = &arr[i];
      }
    }

    arr = conf_get_gu_tests(&n);
    for (i = 0; i < n && total < CONF_MAX_TESTS; ++i) {
      if ((arr[i].is_destructive_reopen ? 1 : 0) == pass) {
        out[total++] = &arr[i];
      }
    }

    arr = conf_get_raster_tests(&n);
    for (i = 0; i < n && total < CONF_MAX_TESTS; ++i) {
      if (strcmp(arr[i].id, "lfb.readback_preflight") == 0) continue;
      if ((arr[i].is_destructive_reopen ? 1 : 0) == pass) {
        out[total++] = &arr[i];
      }
    }

    arr = conf_get_combine_fog_tests(&n);
    for (i = 0; i < n && total < CONF_MAX_TESTS; ++i) {
      if ((arr[i].is_destructive_reopen ? 1 : 0) == pass) {
        out[total++] = &arr[i];
      }
    }

    arr = conf_get_tex_lfb_tests(&n);
    for (i = 0; i < n && total < CONF_MAX_TESTS; ++i) {
      if ((arr[i].is_destructive_reopen ? 1 : 0) == pass) {
        out[total++] = &arr[i];
      }
    }

    arr = conf_get_vsa100_tests(&n);
    for (i = 0; i < n && total < CONF_MAX_TESTS; ++i) {
      if ((arr[i].is_destructive_reopen ? 1 : 0) == pass) {
        out[total++] = &arr[i];
      }
    }
  }

  return total;
}

static void print_usage(const char* argv0) {
  printf("Usage: %s [options]\n", argv0 ? argv0 : "glide_conformance");
  printf("3dfx Glide %d.x Conformance Test Suite (%s)\n\n",
         GLIDE_VERSION, gtool_platform_name());
  printf("Options:\n");
  printf("  --suite <list>         Comma-separated suites: all, abi, gu, state, lfb, raster,\n");
  printf("                         depth, alpha, combine, fog, tex, ext (default: all)\n");
  printf("  --filter <substr>      Run only tests whose ID contains <substr>\n");
  printf("  --fail-tests <list>    Comma-separated test IDs to mark FAIL without running\n");
  printf("  --blocklist <file>     File of 'test_id[: reason]' lines to mark FAIL safely\n");
  printf("  --json <file>          Write structured JSON conformance report\n");
  printf("  --md <file>            Write Markdown conformance report\n");
  printf("  --strict               Treat WARN outcomes as FAIL\n");
  printf("  --dump-fail-ppm [dir]  Dump 640x480 backbuffer PPM on pixel test failures\n");
  printf("  --list                 List all registered tests and exit\n");
  printf("  --pause                Wait for keypress before exiting\n");
  printf("  -v, --verbose          Print extra per-test details\n");
  printf("  -h, --help             Show this help message\n");
}

static void probe_hardware_caps(ConfContext* ctx) {
  ConfCaps* c = &ctx->caps;
  c->glide_api_major = GLIDE_VERSION;
  c->max_tex_size = 256;

#if GLIDE_VERSION == 3
  {
    const char* s;
    FxI32 v = 0;
    s = grGetString(GR_VERSION);
    if (s) snprintf(c->version_str, sizeof(c->version_str), "%s", s);
    s = grGetString(GR_HARDWARE);
    if (s) snprintf(c->hardware_str, sizeof(c->hardware_str), "%s", s);
    s = grGetString(GR_RENDERER);
    if (s) snprintf(c->renderer_str, sizeof(c->renderer_str), "%s", s);
    s = grGetString(GR_VENDOR);
    if (s) snprintf(c->vendor_str, sizeof(c->vendor_str), "%s", s);
    s = grGetString(GR_EXTENSION);
    if (s) snprintf(c->extensions_str, sizeof(c->extensions_str), "%s", s);

    if (grGet(GR_NUM_BOARDS, sizeof(v), &v) > 0) c->num_boards = (int)v;
    if (c->num_boards > 0) {
      grSstSelect(0);
    }
    if (grGet(GR_NUM_TMU, sizeof(v), &v) > 0) c->num_tmu = (int)v;
    if (grGet(GR_MEMORY_FB, sizeof(v), &v) > 0) c->fb_ram_kb = (int)(v / 1024);
    if (grGet(GR_MEMORY_TMU, sizeof(v), &v) > 0) c->tmu_ram_kb = (int)(v / 1024);
    if (grGet(GR_MAX_TEXTURE_SIZE, sizeof(v), &v) > 0 && v > 0) c->max_tex_size = (int)v;

    c->has_ext_texfmt      = str_contains_ci(c->extensions_str, "TEXFMT");
    c->has_ext_combine     = str_contains_ci(c->extensions_str, "COMBINE");
    c->has_ext_pixext      = str_contains_ci(c->extensions_str, "PIXEXT");
    c->has_ext_texbuf      = str_contains_ci(c->extensions_str, "TEXTUREBUFFER");
    c->has_ext_texuma      = str_contains_ci(c->extensions_str, "TEXUMA");
    c->has_ext_getgamma    = str_contains_ci(c->extensions_str, "GETGAMMA");
    c->has_ext_chromarange = str_contains_ci(c->extensions_str, "CHROMARANGE");
    c->has_ext_texchroma   = str_contains_ci(c->extensions_str, "TEXCHROMA");
    c->has_ext_fogcoord    = str_contains_ci(c->extensions_str, "FOGCOORD");
    c->has_ext_pal6666     = str_contains_ci(c->extensions_str, "PALETTE6666");
  }
#else
  {
    GrHwConfiguration hw;
    char ver[80];
    const char* s;
    memset(ver, 0, sizeof(ver));
    grGlideGetVersion(ver);
    snprintf(c->version_str, sizeof(c->version_str), "%s", ver);

    s = gtool_glide2_try_get_string(GR_RENDERER);
    if (s) snprintf(c->renderer_str, sizeof(c->renderer_str), "%s", s);
    s = gtool_glide2_try_get_string(GR_VENDOR);
    if (s) snprintf(c->vendor_str, sizeof(c->vendor_str), "%s", s);

    memset(&hw, 0, sizeof(hw));
    if (grSstQueryHardware(&hw)) {
      c->num_boards = hw.num_sst;
      if (hw.num_sst > 0) {
        grSstSelect(0);
        if (hw.SSTs[0].type == GR_SSTTYPE_VOODOO) {
          if (hw.SSTs[0].sstBoard.VoodooConfig.fbiRev >= 0x10000) {
            snprintf(c->hardware_str, sizeof(c->hardware_str), "Voodoo3 / VSA-100 (H3+)");
          } else if (hw.SSTs[0].sstBoard.VoodooConfig.fbiRev >= 0x100) {
            snprintf(c->hardware_str, sizeof(c->hardware_str), "Voodoo2 (CVG)");
          } else {
            snprintf(c->hardware_str, sizeof(c->hardware_str), "Voodoo Graphics (SST-1)");
          }
          c->num_tmu    = hw.SSTs[0].sstBoard.VoodooConfig.nTexelfx;
          c->fb_ram_kb  = hw.SSTs[0].sstBoard.VoodooConfig.fbRam * 1024;
          c->tmu_ram_kb = hw.SSTs[0].sstBoard.VoodooConfig.tmuConfig[0].tmuRam * 1024;
        } else if (hw.SSTs[0].type == GR_SSTTYPE_SST96) {
          snprintf(c->hardware_str, sizeof(c->hardware_str), "Voodoo Rush (SST-96)");
          c->num_tmu    = hw.SSTs[0].sstBoard.SST96Config.nTexelfx;
          c->fb_ram_kb  = hw.SSTs[0].sstBoard.SST96Config.fbRam * 1024;
          c->tmu_ram_kb = hw.SSTs[0].sstBoard.SST96Config.tmuConfig.tmuRam * 1024;
        } else if (hw.SSTs[0].type == GR_SSTTYPE_Voodoo2) {
          snprintf(c->hardware_str, sizeof(c->hardware_str), "Voodoo2 (CVG)");
          c->num_tmu    = hw.SSTs[0].sstBoard.Voodoo2Config.nTexelfx;
          c->fb_ram_kb  = hw.SSTs[0].sstBoard.Voodoo2Config.fbRam * 1024;
          c->tmu_ram_kb = hw.SSTs[0].sstBoard.Voodoo2Config.tmuConfig[0].tmuRam * 1024;
        } else {
          snprintf(c->hardware_str, sizeof(c->hardware_str), "3dfx SST type=%d", (int)hw.SSTs[0].type);
          c->num_tmu    = 1;
          c->fb_ram_kb  = 4096;
          c->tmu_ram_kb = 4096;
        }
      }
    }
  }
#endif
}

static void write_json_report(const char* path, const ConfContext* ctx,
                              const ConfTestResult* results, int count,
                              int n_pass, int n_warn, int n_fail,
                              int n_skip, int n_blocked, double score_pct) {
  FILE* fp = fopen(path, "w");
  int i;
  if (!fp) {
    fprintf(stderr, "ERROR: Failed to write JSON report to %s\n", path);
    return;
  }
  fprintf(fp, "{\n");
  fprintf(fp, "  \"tool\": \"glide_conformance\",\n");
  fprintf(fp, "  \"glide_api\": %d,\n", ctx->caps.glide_api_major);
  fprintf(fp, "  \"platform\": "); json_write_escaped(fp, gtool_platform_name()); fprintf(fp, ",\n");
  fprintf(fp, "  \"loader_source\": "); json_write_escaped(fp, ctx->caps.loader_source); fprintf(fp, ",\n");
  fprintf(fp, "  \"version\": "); json_write_escaped(fp, ctx->caps.version_str); fprintf(fp, ",\n");
  fprintf(fp, "  \"hardware\": "); json_write_escaped(fp, ctx->caps.hardware_str); fprintf(fp, ",\n");
  fprintf(fp, "  \"renderer\": "); json_write_escaped(fp, ctx->caps.renderer_str); fprintf(fp, ",\n");
  fprintf(fp, "  \"vendor\": "); json_write_escaped(fp, ctx->caps.vendor_str); fprintf(fp, ",\n");
  fprintf(fp, "  \"caps\": {\n");
  fprintf(fp, "    \"num_boards\": %d,\n", ctx->caps.num_boards);
  fprintf(fp, "    \"num_tmu\": %d,\n", ctx->caps.num_tmu);
  fprintf(fp, "    \"fb_ram_kb\": %d,\n", ctx->caps.fb_ram_kb);
  fprintf(fp, "    \"tmu_ram_kb\": %d,\n", ctx->caps.tmu_ram_kb);
  fprintf(fp, "    \"lfb_read_region_ok\": %s,\n", ctx->caps.lfb_read_region_ok ? "true" : "false");
  fprintf(fp, "    \"lfb_lock_read_ok\": %s,\n", ctx->caps.lfb_lock_read_ok ? "true" : "false");
  fprintf(fp, "    \"aux_readback_ok\": %s\n", ctx->caps.aux_readback_ok ? "true" : "false");
  fprintf(fp, "  },\n");
  fprintf(fp, "  \"summary\": {\n");
  fprintf(fp, "    \"total\": %d,\n", count);
  fprintf(fp, "    \"pass\": %d,\n", n_pass);
  fprintf(fp, "    \"warn\": %d,\n", n_warn);
  fprintf(fp, "    \"fail\": %d,\n", n_fail);
  fprintf(fp, "    \"skip\": %d,\n", n_skip);
  fprintf(fp, "    \"blocked\": %d,\n", n_blocked);
  fprintf(fp, "    \"conformance_pct\": %.2f\n", score_pct);
  fprintf(fp, "  },\n");
  fprintf(fp, "  \"tests\": [\n");
  for (i = 0; i < count; ++i) {
    fprintf(fp, "    {\"id\": "); json_write_escaped(fp, results[i].id);
    fprintf(fp, ", \"suite\": "); json_write_escaped(fp, results[i].suite);
    fprintf(fp, ", \"status\": "); json_write_escaped(fp, conf_status_str(results[i].status));
    fprintf(fp, ", \"elapsed_ms\": %.2f", results[i].elapsed_ms);
    fprintf(fp, ", \"probe_sig\": \"0x%08lx\"", (unsigned long)results[i].probe_sig);
    fprintf(fp, ", \"detail\": "); json_write_escaped(fp, results[i].detail);
    fprintf(fp, ", \"observed\": "); json_write_escaped(fp, results[i].detail);
    fprintf(fp, ", \"expected\": "); json_write_escaped(fp, results[i].expected);
    fprintf(fp, ", \"source_of_truth\": "); json_write_escaped(fp, results[i].source_of_truth);
    fprintf(fp, "}%s\n", (i + 1 < count) ? "," : "");
  }
  fprintf(fp, "  ]\n");
  fprintf(fp, "}\n");
  fclose(fp);
}

static void write_md_report(const char* path, const ConfContext* ctx,
                            const ConfTestResult* results, int count,
                            int n_pass, int n_warn, int n_fail,
                            int n_skip, int n_blocked, double score_pct) {
  FILE* fp = fopen(path, "w");
  int i;
  if (!fp) {
    fprintf(stderr, "ERROR: Failed to write Markdown report to %s\n", path);
    return;
  }
  fprintf(fp, "# Glide %d.x Conformance Report\n\n", ctx->caps.glide_api_major);
  fprintf(fp, "- **Platform:** %s\n", gtool_platform_name());
  fprintf(fp, "- **Library:** `%s`\n", ctx->caps.loader_source);
  fprintf(fp, "- **Version:** `%s`\n", ctx->caps.version_str);
  fprintf(fp, "- **Hardware:** `%s`\n", ctx->caps.hardware_str);
  if (ctx->caps.renderer_str[0]) {
    fprintf(fp, "- **Renderer:** `%s`\n", ctx->caps.renderer_str);
  }
  fprintf(fp, "- **Score:** **%.1f%%** (%d PASS, %d WARN, %d FAIL, %d SKIP, %d BLOCKED)\n\n",
          score_pct, n_pass, n_warn, n_fail, n_skip, n_blocked);

  fprintf(fp, "| Test ID | Suite | Status | Time (ms) | Detail |\n");
  fprintf(fp, "| :--- | :--- | :---: | ---: | :--- |\n");
  for (i = 0; i < count; ++i) {
    fprintf(fp, "| `%s` | %s | **%s** | %.1f | %s |\n",
            results[i].id, results[i].suite,
            conf_status_str(results[i].status),
            results[i].elapsed_ms, results[i].detail);
  }
  if (n_fail > 0 || n_warn > 0 || n_blocked > 0) {
    fprintf(fp, "\n## Discrepancy Audit (Expected vs. Observed)\n\n");
    for (i = 0; i < count; ++i) {
      if (results[i].status == CONF_FAIL ||
          results[i].status == CONF_WARN ||
          results[i].status == CONF_BLOCKED) {
        fprintf(fp, "### `[%s]` `%s` — %s\n",
                conf_status_str(results[i].status), results[i].id, results[i].title);
        fprintf(fp, "- **Expected:** %s\n", results[i].expected ? results[i].expected : "-");
        fprintf(fp, "- **Observed:** %s\n", results[i].detail);
        fprintf(fp, "- **Source of Truth:** %s\n\n",
                results[i].source_of_truth ? results[i].source_of_truth : "-");
      }
    }
  }
  fclose(fp);
}

int main(int argc, char** argv) {
  static const ConfTestCase* all_tests[CONF_MAX_TESTS];
  static ConfTestResult results[CONF_MAX_TESTS];
  static ConfContext ctx;
  int total_tests = 0;
  int ran_count = 0;
  int i;
  const char* suite_arg = "all";
  const char* filter_arg = NULL;
  const char* json_path = NULL;
  const char* md_path = NULL;
  int do_list = 0;
  int do_pause = 0;
  char err_buf[256];
  int n_pass = 0, n_warn = 0, n_fail = 0, n_skip = 0, n_blocked = 0;
  int applicable = 0;
  double score_pct = 0.0;

  memset(&ctx, 0, sizeof(ctx));
  memset(results, 0, sizeof(results));
  total_tests = collect_all_tests(all_tests);

  for (i = 1; i < argc; ++i) {
    if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
      print_usage(argv[0]);
      return 0;
    } else if (strcmp(argv[i], "--list") == 0) {
      do_list = 1;
    } else if (strcmp(argv[i], "--strict") == 0) {
      ctx.strict = 1;
    } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
      ctx.verbose = 1;
    } else if (strcmp(argv[i], "--pause") == 0) {
      do_pause = 1;
    } else if (strcmp(argv[i], "--suite") == 0 && i + 1 < argc) {
      suite_arg = argv[++i];
    } else if (strncmp(argv[i], "--suite=", 8) == 0) {
      suite_arg = argv[i] + 8;
    } else if (strcmp(argv[i], "--filter") == 0 && i + 1 < argc) {
      filter_arg = argv[++i];
    } else if (strncmp(argv[i], "--filter=", 9) == 0) {
      filter_arg = argv[i] + 9;
    } else if (strcmp(argv[i], "--fail-tests") == 0 && i + 1 < argc) {
      parse_fail_tests_csv(argv[++i]);
    } else if (strncmp(argv[i], "--fail-tests=", 13) == 0) {
      parse_fail_tests_csv(argv[i] + 13);
    } else if (strcmp(argv[i], "--blocklist") == 0 && i + 1 < argc) {
      if (!load_blocklist_file(argv[++i])) return 2;
    } else if (strncmp(argv[i], "--blocklist=", 12) == 0) {
      if (!load_blocklist_file(argv[i] + 12)) return 2;
    } else if (strcmp(argv[i], "--json") == 0 && i + 1 < argc) {
      json_path = argv[++i];
    } else if (strncmp(argv[i], "--json=", 7) == 0) {
      json_path = argv[i] + 7;
    } else if (strcmp(argv[i], "--md") == 0 && i + 1 < argc) {
      md_path = argv[++i];
    } else if (strncmp(argv[i], "--md=", 5) == 0) {
      md_path = argv[i] + 5;
    } else if (strcmp(argv[i], "--dump-fail-ppm") == 0) {
      ctx.dump_fail_ppm = 1;
    } else if (strncmp(argv[i], "--dump-fail-ppm=", 16) == 0) {
      ctx.dump_fail_ppm = 1;
      snprintf(ctx.ppm_dir, sizeof(ctx.ppm_dir), "%s", argv[i] + 16);
    } else {
      fprintf(stderr, "Unknown argument: %s\n", argv[i]);
      print_usage(argv[0]);
      return 2;
    }
  }

  if (do_list) {
    printf("Registered Glide %d.x conformance tests (%d):\n", GLIDE_VERSION, total_tests);
    for (i = 0; i < total_tests; ++i) {
      printf("  %-28s [%-7s] %s\n", all_tests[i]->id, all_tests[i]->suite, all_tests[i]->title);
    }
    return 0;
  }

  memset(err_buf, 0, sizeof(err_buf));
  if (!gtool_glide_load(ctx.caps.loader_source, sizeof(ctx.caps.loader_source),
                        err_buf, sizeof(err_buf))) {
    fprintf(stderr, "FATAL: Failed to load Glide %d.x library: %s\n",
            GLIDE_VERSION, err_buf[0] ? err_buf : "unknown error");
    if (do_pause) gtool_wait_keypress();
    return 2;
  }

  printf("===========================================================================\n");
  printf(" 3dfx Glide %d.x Conformance Test Suite (%s)\n",
         GLIDE_VERSION, gtool_platform_name());
  printf("===========================================================================\n");
  fflush(stdout);

  grGlideInit();
  probe_hardware_caps(&ctx);

  printf(" Library  : %s\n", ctx.caps.loader_source);
  printf(" Version  : %s\n", ctx.caps.version_str[0] ? ctx.caps.version_str : "(empty)");
  printf(" Hardware : %s (%d board(s), %d TMU, %d KB FB, %d KB TMU)\n",
         ctx.caps.hardware_str[0] ? ctx.caps.hardware_str : "(unknown)",
         ctx.caps.num_boards, ctx.caps.num_tmu,
         ctx.caps.fb_ram_kb, ctx.caps.tmu_ram_kb);
  if (ctx.caps.renderer_str[0]) {
    printf(" Renderer : %s\n", ctx.caps.renderer_str);
  }
  printf("---------------------------------------------------------------------------\n");
  fflush(stdout);

  if (ctx.caps.num_boards < 1) {
    fprintf(stderr, "FATAL: No 3dfx Glide boards detected.\n");
    grGlideShutdown();
    gtool_glide_unload();
    if (do_pause) gtool_wait_keypress();
    return 2;
  }

  if (!conf_open_window(&ctx, GR_ORIGIN_UPPER_LEFT)) {
    fprintf(stderr, "FATAL: grSstWinOpen(640x480) failed.\n");
    grGlideShutdown();
    gtool_glide_unload();
    if (do_pause) gtool_wait_keypress();
    return 2;
  }

  /* Always run LFB readback preflight internally if any pixel test is selected */
  for (i = 0; i < total_tests; ++i) {
    const ConfTestCase* tc = all_tests[i];
    int is_preflight = (strcmp(tc->id, "lfb.readback_preflight") == 0);
    int selected = suite_matches(suite_arg, tc->suite) && str_contains_ci(tc->id, filter_arg);
    ConfStatus st;
    double t0, t1;

    if (!selected && !is_preflight) {
      continue;
    }

    ctx.cur_detail[0] = '\0';
    ctx.cur_sig = 2166136261u;

    {
      const char* bl_reason = find_blocklist_reason(tc->id);
      if (bl_reason != NULL) {
        st = CONF_FAIL;
        conf_set_detail(&ctx, "blocklisted: %s", bl_reason);
        t0 = t1 = 0.0;
      } else if (tc->needs_lfb_readback && !ctx.caps.lfb_readback_ok) {
        st = CONF_BLOCKED;
        conf_set_detail(&ctx, "blocked: LFB readback preflight failed");
        t0 = t1 = 0.0;
      } else {
        t0 = gtool_time_sec();
        st = tc->fn(&ctx);
        t1 = gtool_time_sec();
        if (st == CONF_FAIL && tc->needs_lfb_readback) {
          conf_dump_backbuffer_ppm(&ctx, tc->id);
        }
      }
    }

    if (!selected) {
      /* Preflight ran silently to set caps.lfb_readback_ok */
      continue;
    }

    results[ran_count].id         = tc->id;
    results[ran_count].suite      = tc->suite;
    results[ran_count].title      = tc->title;
    conf_lookup_test_spec(tc->id, &results[ran_count].expected,
                          &results[ran_count].source_of_truth);
    results[ran_count].status     = st;
    results[ran_count].elapsed_ms = (t1 - t0) * 1000.0;
    results[ran_count].probe_sig  = ctx.cur_sig;
    snprintf(results[ran_count].detail, sizeof(results[ran_count].detail), "%s", ctx.cur_detail);
    ran_count++;

    switch (st) {
      case CONF_PASS:    n_pass++;    break;
      case CONF_WARN:    n_warn++;    break;
      case CONF_FAIL:    n_fail++;    break;
      case CONF_SKIP:    n_skip++;    break;
      case CONF_BLOCKED: n_blocked++; break;
    }

    printf(" [%-7s] %-28s (%5.1f ms)  %s\n",
           conf_status_str(st), tc->id, (t1 - t0) * 1000.0, ctx.cur_detail);
    if (ctx.verbose && (st == CONF_FAIL || st == CONF_WARN || st == CONF_BLOCKED)) {
      printf("           Expected : %s\n", results[ran_count - 1].expected);
      printf("           Source   : %s\n", results[ran_count - 1].source_of_truth);
    }
    fflush(stdout);
  }

  conf_close_window(&ctx);
  grGlideShutdown();
  gtool_glide_unload();
  conf_shutdown_platform();

  applicable = n_pass + n_warn + n_fail + n_blocked;
  score_pct = (applicable > 0) ? (100.0 * ((double)n_pass + 0.5 * (double)n_warn) / (double)applicable) : 0.0;

  printf("---------------------------------------------------------------------------\n");
  printf(" Summary: %d PASS | %d WARN | %d FAIL | %d SKIP | %d BLOCKED  (Total: %d)\n",
         n_pass, n_warn, n_fail, n_skip, n_blocked, ran_count);
  printf(" Conformance Score: %.1f%% (%d/%d applicable)\n",
         score_pct, n_pass, applicable);
  printf("===========================================================================\n");
  fflush(stdout);

  if (json_path) {
    write_json_report(json_path, &ctx, results, ran_count,
                      n_pass, n_warn, n_fail, n_skip, n_blocked, score_pct);
  }
  if (md_path) {
    write_md_report(md_path, &ctx, results, ran_count,
                    n_pass, n_warn, n_fail, n_skip, n_blocked, score_pct);
  }

  if (do_pause) {
    gtool_wait_keypress();
  }
  if (n_fail > 0 || n_blocked > 0 || (ctx.strict && n_warn > 0)) {
    return 1;
  }
  return 0;
}
