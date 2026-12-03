/* Unit tests for the pure-logic parts of gmk67ctl (no hardware needed).
 *
 * The tested modules are included directly so their static functions
 * (text_to_events, build_macro_area) are visible; the hardware functions
 * they reference are stubbed out. The state tests run against a temp
 * XDG_CONFIG_HOME so they never touch the real config dir. */
#include "gmk67ctl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

/* stubs for the hardware functions referenced by the included modules */
int send(const uint8_t payload[], int len)
{
    (void)payload;
    (void)len;
    return 0;
}
int send_pages(uint8_t cmd, const uint8_t area[AREA])
{
    (void)cmd;
    (void)area;
    return 0;
}

#include "../src/data.c"
#include "../src/macro.c"
#include "../src/state.c"
#include "../src/config.c"
#include "../src/help.c"
#include "../src/common.c"
#include "../src/export.c"

/* ---- harness ---- */
static int tests_run = 0;
static int tests_failed = 0;

#define TEST(cond)                                             \
    do {                                                       \
        tests_run++;                                           \
        if (!(cond)) {                                         \
            tests_failed++;                                    \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__,      \
                    __LINE__, #cond);                          \
        }                                                      \
    } while (0)

/* ---- data.c ---- */

static void test_parse_color(void)
{
    int rgb[3];

    TEST(parse_color("red", rgb) == 0 &&
         rgb[0] == 255 && rgb[1] == 0 && rgb[2] == 0);
    TEST(parse_color("blue", rgb) == 0 &&
         rgb[0] == 0 && rgb[1] == 162 && rgb[2] == 255);
    TEST(parse_color("#ff0000", rgb) == 0 &&
         rgb[0] == 255 && rgb[1] == 0 && rgb[2] == 0);
    TEST(parse_color("#f00", rgb) == 0 &&
         rgb[0] == 255 && rgb[1] == 0 && rgb[2] == 0);
    TEST(parse_color("#fff", rgb) == 0 &&
         rgb[0] == 255 && rgb[1] == 255 && rgb[2] == 255);
    TEST(parse_color("255,0,0", rgb) == 0 &&
         rgb[0] == 255 && rgb[1] == 0 && rgb[2] == 0);
    TEST(parse_color("1,2,3", rgb) == 0 &&
         rgb[0] == 1 && rgb[1] == 2 && rgb[2] == 3);
    TEST(parse_color("0,0,0", rgb) == 0 &&
         rgb[0] == 0 && rgb[1] == 0 && rgb[2] == 0);

    TEST(parse_color("zzz", rgb) == -1);
    TEST(parse_color("#12", rgb) == -1);
    TEST(parse_color("#12345", rgb) == -1);
    TEST(parse_color("300,0,0", rgb) == -1);
    TEST(parse_color("-1,0,0", rgb) == -1);
    TEST(parse_color("1,2", rgb) == -1);
}

static void test_key_index(void)
{
    TEST(key_index("esc") == 1);
    TEST(key_index("a") == 56);
    TEST(key_index("caps") == 55);
    TEST(key_index("backspace") == 103);
    TEST(key_index("ESC") == 1); /* case-insensitive */
    TEST(key_index("xyz") == -1);
    TEST(key_index("") == -1);
}

static void test_key_name_by_index(void)
{
    TEST(strcmp(key_name_by_index(56), "a") == 0);
    TEST(strcmp(key_name_by_index(1), "esc") == 0);
    TEST(key_name_by_index(999) == NULL);
}

static void test_effect_by_name(void)
{
    TEST(effect_by_name("static") != NULL &&
         effect_by_name("static")->id == 1);
    TEST(effect_by_name("breath") != NULL &&
         effect_by_name("breath")->id == 7);
    TEST(effect_by_name("off") != NULL && effect_by_name("off")->id == 0);
    TEST(effect_by_name("xyz") == NULL);
}

static void test_effect_name_by_id(void)
{
    TEST(strcmp(effect_name_by_id(1), "static") == 0);
    TEST(strcmp(effect_name_by_id(7), "breath") == 0);
    TEST(strcmp(effect_name_by_id(0), "off") == 0);
    TEST(effect_name_by_id(999) == NULL);
}

static void test_usage_by_name(void)
{
    TEST(usage_by_name("esc") != NULL &&
         usage_by_name("esc")->usage == 0x29);
    TEST(usage_by_name("a") != NULL && usage_by_name("a")->usage == 0x04);
    TEST(usage_by_name("volup") != NULL &&
         usage_by_name("volup")->usage == 0xe9 &&
         usage_by_name("volup")->media == 1);
    TEST(usage_by_name("xyz") == NULL);
}

static void test_color_name_by_rgb(void)
{
    TEST(strcmp(color_name_by_rgb(255, 0, 0), "red") == 0);
    TEST(strcmp(color_name_by_rgb(0, 162, 255), "blue") == 0);
    TEST(color_name_by_rgb(99, 99, 99) == NULL);
}

/* ---- macro.c ---- */

static int events_equal(uint8_t ev[1024][2], int n,
                        const uint8_t expected[][2], int en)
{
    if (n != en)
        return 0;
    for (int i = 0; i < en; i++)
        if (ev[i][0] != expected[i][0] || ev[i][1] != expected[i][1])
            return 0;
    return 1;
}

static void test_text_to_events(void)
{
    uint8_t ev[1024][2];
    int n;

    /* empty text */
    TEST(text_to_events("", ev, &n) == 0 && n == 0);

    /* one lowercase letter */
    const uint8_t one_a[][2] = { { 0x04, 0xb0 }, { 0x04, 0x30 } };
    TEST(text_to_events("a", ev, &n) == 0 &&
         events_equal(ev, n, one_a, 2));

    /* uppercase = shift held */
    const uint8_t upper_a[][2] = {
        { 0xe1, 0xb0 }, { 0x04, 0xb0 }, { 0x04, 0x30 }, { 0xe1, 0x30 },
    };
    TEST(text_to_events("A", ev, &n) == 0 &&
         events_equal(ev, n, upper_a, 4));

    /* digit */
    const uint8_t one_1[][2] = { { 0x1e, 0xb0 }, { 0x1e, 0x30 } };
    TEST(text_to_events("1", ev, &n) == 0 &&
         events_equal(ev, n, one_1, 2));

    /* 'a {ENTER} b' */
    const uint8_t mixed[][2] = {
        { 0x04, 0xb0 }, { 0x04, 0x30 },   /* a */
        { 0x2c, 0xb0 }, { 0x2c, 0x30 },   /* space */
        { 0x28, 0xb0 }, { 0x28, 0x30 },   /* {ENTER} */
        { 0x2c, 0xb0 }, { 0x2c, 0x30 },   /* space */
        { 0x05, 0xb0 }, { 0x05, 0x30 },   /* b */
    };
    TEST(text_to_events("a {ENTER} b", ev, &n) == 0 &&
         events_equal(ev, n, mixed, 10));

    /* unknown token fails */
    TEST(text_to_events("{FOO}", ev, &n) == -1);
}

static void test_build_macro_area(void)
{
    uint8_t area[AREA];
    const char *texts[64];
    int delays[64];

    /* one macro "a", no delay (falls back to MIN_DELAY).
     * Layout: offset at 0..1, then at MACRO_BASE: items byte,
     * event, delay (6 bytes), event. */
    texts[0] = "a";
    delays[0] = 0;
    TEST(build_macro_area(area, texts, delays, 1) == 0);
    TEST(area[0] == (MACRO_BASE & 0xff) &&
         area[1] == ((MACRO_BASE >> 8) & 0xff));  /* offset -> 400 */
    TEST(area[MACRO_BASE] == 3);                  /* 3 items */
    TEST(area[MACRO_BASE + 1] == 0x04 &&
         area[MACRO_BASE + 2] == 0xb0);           /* a down */
    TEST(area[MACRO_BASE + 3] == MIN_DELAY &&
         area[MACRO_BASE + 4] == 0 &&
         area[MACRO_BASE + 5] == 0 &&
         area[MACRO_BASE + 6] == 0x50);           /* delay */
    TEST(area[MACRO_BASE + 9] == 0x04 &&
         area[MACRO_BASE + 10] == 0x30);          /* a up */
    TEST(area[AREA - 2] == 0xaa && area[AREA - 1] == 0x55);

    /* empty macro */
    texts[0] = "";
    TEST(build_macro_area(area, texts, delays, 1) == 0);
    TEST(area[MACRO_BASE] == 0);                  /* 0 items */
    TEST(area[AREA - 2] == 0xaa && area[AREA - 1] == 0x55);

    /* too long: 22 chars needs more than the 174-byte body */
    texts[0] = "aaaaaaaaaaaaaaaaaaaaaa";          /* 22 a's */
    TEST(build_macro_area(area, texts, delays, 1) == -1);
}

/* ---- state.c ---- */

#define STATE_DIR "/tmp/gmk67ctl-test"

static void state_cleanup(void)
{
    char p[512];
    snprintf(p, sizeof p, STATE_DIR "/gmk67ctl/perkey");
    unlink(p);
    snprintf(p, sizeof p, STATE_DIR "/gmk67ctl/effect");
    unlink(p);
    snprintf(p, sizeof p, STATE_DIR "/gmk67ctl/config");
    unlink(p);
    rmdir(STATE_DIR "/gmk67ctl");
    rmdir(STATE_DIR);
}

static void test_perkey_roundtrip(void)
{
    int colors[NPERKEY][3] = { 0 }, have[NPERKEY] = { 0 };
    int brightness = 8, base[3] = { 0, 255, 0 };

    TEST(save_perkey(colors, have, brightness, base) == 0);

    int c2[NPERKEY][3] = { 0 }, have2[NPERKEY] = { 0 }, pb = 15;
    int has_base = 0, base2[3] = { 0 };
    TEST(load_perkey(c2, have2, &pb, &has_base, base2) == 0);
    TEST(pb == brightness && has_base == 1);
    TEST(base2[0] == base[0] && base2[1] == base[1] && base2[2] == base[2]);

    /* set a couple of keys and round-trip them */
    colors[56][0] = 255; colors[56][1] = 0; colors[56][2] = 0; /* a = red */
    have[56] = 1;
    colors[39][0] = 0; colors[39][1] = 255; colors[39][2] = 0; /* w = green */
    have[39] = 1;
    TEST(save_perkey(colors, have, brightness, base) == 0);

    memset(c2, 0, sizeof c2);
    memset(have2, 0, sizeof have2);
    TEST(load_perkey(c2, have2, &pb, &has_base, base2) == 2);
    TEST(have2[56] == 1 && c2[56][0] == 255 && c2[56][1] == 0 &&
         c2[56][2] == 0);
    TEST(have2[39] == 1 && c2[39][0] == 0 && c2[39][1] == 255 &&
         c2[39][2] == 0);
    TEST(have2[57] == 0);

    /* save leaves no temp file behind (atomic write) */
    char p[320];
    snprintf(p, sizeof p, STATE_DIR "/gmk67ctl/perkey.tmp%d", (int)getpid());
    TEST(access(p, F_OK) != 0);
}

static void test_perkey_edge_cases(void)
{
    int colors[NPERKEY][3] = { 0 }, have[NPERKEY] = { 0 };
    int brightness = 15, has_base = 0, base[3] = { 0 };

    /* missing file */
    unlink(STATE_DIR "/gmk67ctl/perkey");
    TEST(load_perkey(colors, have, &brightness, &has_base, base) == -1);

    /* only a brightness line */
    FILE *f = fopen(STATE_DIR "/gmk67ctl/perkey", "w");
    if (f) {
        fprintf(f, "brightness 12\n");
        fclose(f);
    }
    TEST(load_perkey(colors, have, &brightness, &has_base, base) == 0);
    TEST(brightness == 12 && has_base == 0);

    /* out-of-range index is ignored */
    f = fopen(STATE_DIR "/gmk67ctl/perkey", "w");
    if (f) {
        fprintf(f, "brightness 12\nbase 1 2 3\n999 1 2 3\n56 4 5 6\n");
        fclose(f);
    }
    memset(colors, 0, sizeof colors);
    memset(have, 0, sizeof have);
    TEST(load_perkey(colors, have, &brightness, &has_base, base) == 1);
    TEST(has_base == 1 && base[0] == 1 && base[1] == 2 && base[2] == 3);
    TEST(have[56] == 1 && colors[56][0] == 4 && colors[56][1] == 5 &&
         colors[56][2] == 6);

    /* empty file: nothing set, defaults apply */
    f = fopen(STATE_DIR "/gmk67ctl/perkey", "w");
    if (f)
        fclose(f);
    memset(colors, 0, sizeof colors);
    memset(have, 0, sizeof have);
    TEST(load_perkey(colors, have, &brightness, &has_base, base) == 0);
    TEST(brightness == 15 && has_base == 0);

    /* malformed lines are skipped, valid ones still load */
    f = fopen(STATE_DIR "/gmk67ctl/perkey", "w");
    if (f) {
        fprintf(f, "garbage\n56 4 5\nbrightness 9\nbase 1 2\n56 7 8 9\n");
        fclose(f);
    }
    memset(colors, 0, sizeof colors);
    memset(have, 0, sizeof have);
    TEST(load_perkey(colors, have, &brightness, &has_base, base) == 1);
    TEST(brightness == 9 && has_base == 0);
    TEST(have[56] == 1 && colors[56][0] == 7 && colors[56][1] == 8 &&
         colors[56][2] == 9);
}

static void test_perkey_all_keys(void)
{
    /* Saving all keys is the worst-case file size; it used to overflow
     * the old 2048-byte buffer in save_perkey. */
    int colors[NPERKEY][3] = { 0 }, have[NPERKEY] = { 0 };
    for (int i = 0; i < NPERKEY; i++) {
        colors[i][0] = 2147483647;
        colors[i][1] = 2147483647;
        colors[i][2] = 2147483647;
        have[i] = 1;
    }
    int base[3] = { 0, 0, 0 };
    TEST(save_perkey(colors, have, 15, base) == 0);

    int c2[NPERKEY][3] = { 0 }, have2[NPERKEY] = { 0 };
    int pb = 15, has_base = 0, base2[3] = { 0 };
    TEST(load_perkey(c2, have2, &pb, &has_base, base2) == NPERKEY);
    for (int i = 0; i < NPERKEY; i++)
        TEST(have2[i] == 1 && c2[i][0] == 2147483647 &&
             c2[i][1] == 2147483647 && c2[i][2] == 2147483647);
}

static void test_config(void)
{
    /* no config file: a template is created, everything unset */
    unlink(STATE_DIR "/gmk67ctl/config");
    config_load();
    const struct config *c = config();
    TEST(access(STATE_DIR "/gmk67ctl/config", F_OK) == 0);
    TEST(!c->have_device && !c->have_effect && !c->have_color &&
         !c->have_random && !c->have_brightness && !c->have_speed &&
         !c->have_direction);

    /* all keys, with comments, blank lines and surrounding whitespace */
    FILE *f = fopen(STATE_DIR "/gmk67ctl/config", "w");
    if (f) {
        fprintf(f,
                "# comment line\n"
                "\n"
                "  device  =  /dev/hidraw5  \n"
                "effect = breath\n"
                "color = #dbaa52\n"
                "random = 1\n"
                "brightness = 3\n"
                "speed = 1\n"
                "direction = 2\n");
        fclose(f);
    }
    config_load();
    c = config();
    TEST(c->have_device && strcmp(c->device, "/dev/hidraw5") == 0);
    TEST(c->have_effect && c->effect == 7); /* breath */
    TEST(c->have_color && c->rgb[0] == 0xdb && c->rgb[1] == 0xaa &&
         c->rgb[2] == 0x52);
    TEST(c->have_random && c->random == 1);
    TEST(c->have_brightness && c->brightness == 3);
    TEST(c->have_speed && c->speed == 1);
    TEST(c->have_direction && c->direction == 2);

    /* effect by id, color by name; out-of-range and unknown values are
     * rejected (earlier valid values keep their meaning), malformed and
     * unknown lines are ignored */
    f = fopen(STATE_DIR "/gmk67ctl/config", "w");
    if (f) {
        fprintf(f,
                "effect = 12\n"
                "color = red\n"
                "random = 1\n"
                "brightness = 8\n"
                "speed = 4\n"
                "direction = 0\n"
                "garbage\n"
                "brightness = 99\n"
                "speed = 17\n"
                "direction = 5\n"
                "effect = 99\n"
                "color = zzz\n"
                "random = 2\n"
                "nope = 1\n");
        fclose(f);
    }
    config_load();
    c = config();
    TEST(c->have_effect && c->effect == 12);
    TEST(c->have_color && c->rgb[0] == 255 && c->rgb[1] == 0 &&
         c->rgb[2] == 0);
    TEST(c->have_random && c->random == 1);
    TEST(c->have_brightness && c->brightness == 8);
    TEST(c->have_speed && c->speed == 4);
    TEST(c->have_direction && c->direction == 0);
    TEST(!c->have_device);
}

static void test_config_save(void)
{
    char buf[1024];

    /* save into a missing file: keys are written */
    unlink(STATE_DIR "/gmk67ctl/config");
    config_load();
    struct config s = { 0 };
    s.have_effect = 1;
    snprintf(s.effect_str, sizeof s.effect_str, "%s", "breath");
    s.have_brightness = 1;
    s.brightness = 3;
    TEST(config_save(&s) == 2);
    TEST(state_read("config", buf, sizeof buf) >= 0);
    TEST(strstr(buf, "effect = breath\n") != NULL);
    TEST(strstr(buf, "brightness = 3\n") != NULL);

    /* saving again replaces the existing lines, keeps the others */
    FILE *f = fopen(STATE_DIR "/gmk67ctl/config", "w");
    if (f) {
        fprintf(f, "# comment\neffect = static\nspeed = 11\n# effect = old\n");
        fclose(f);
    }
    s = (struct config){ 0 };
    s.have_effect = 1;
    snprintf(s.effect_str, sizeof s.effect_str, "%s", "rotating");
    s.have_speed = 1;
    s.speed = 5;
    TEST(config_save(&s) == 2);
    TEST(state_read("config", buf, sizeof buf) >= 0);
    TEST(strstr(buf, "effect = rotating\n") != NULL);
    TEST(strstr(buf, "speed = 5\n") != NULL);
    TEST(strstr(buf, "# comment\n") != NULL);
    TEST(strstr(buf, "# effect = old\n") != NULL);
    TEST(strstr(buf, "effect = static") == NULL);

    /* a new key is appended; a file without a trailing newline is kept
     * intact */
    f = fopen(STATE_DIR "/gmk67ctl/config", "w");
    if (f) {
        fprintf(f, "speed = 11");
        fclose(f);
    }
    s = (struct config){ 0 };
    s.have_effect = 1;
    snprintf(s.effect_str, sizeof s.effect_str, "%s", "breath");
    TEST(config_save(&s) == 1);
    TEST(state_read("config", buf, sizeof buf) >= 0);
    TEST(strstr(buf, "speed = 11\neffect = breath\n") != NULL);

    /* nothing set: nothing is written */
    s = (struct config){ 0 };
    TEST(config_save(&s) == 0);
    TEST(state_read("config", buf, sizeof buf) >= 0);
    TEST(strstr(buf, "effect = breath\n") != NULL);
}

static void test_export_import(void)
{
    char path[1024];
    char buf[1024];

    /* seed known state files */
    unlink(STATE_DIR "/gmk67ctl/config");
    unlink(STATE_DIR "/gmk67ctl/effect");
    unlink(STATE_DIR "/gmk67ctl/perkey");
    FILE *f = fopen(STATE_DIR "/gmk67ctl/config", "w");
    if (f) {
        fprintf(f, "# comment\neffect = breath\nbrightness = 3\n");
        fclose(f);
    }
    f = fopen(STATE_DIR "/gmk67ctl/effect", "w");
    if (f) {
        fprintf(f, "12 235 2 58 0 3 1 1\n");
        fclose(f);
    }
    f = fopen(STATE_DIR "/gmk67ctl/perkey", "w");
    if (f) {
        fprintf(f, "brightness 15\nbase 255 255 255\n56 255 0 0\n");
        fclose(f);
    }

    /* export: all three sections, each with its exact content */
    snprintf(path, sizeof path, STATE_DIR "/export.txt");
    TEST(cmd_export(path) == 0);
    TEST(read_file(path, buf, sizeof buf) == 0);
    TEST(strstr(buf, "[config]\n") != NULL);
    TEST(strstr(buf, "[effect]\n") != NULL);
    TEST(strstr(buf, "[perkey]\n") != NULL);
    TEST(strstr(buf, "# comment\n") != NULL);
    TEST(strstr(buf, "effect = breath\n") != NULL);
    TEST(strstr(buf, "12 235 2 58 0 3 1 1\n") != NULL);
    TEST(strstr(buf, "brightness 15\n") != NULL);
    TEST(strstr(buf, "56 255 0 0\n") != NULL);

    /* import into a clean dir restores the exact content */
    unlink(STATE_DIR "/gmk67ctl/config");
    unlink(STATE_DIR "/gmk67ctl/effect");
    unlink(STATE_DIR "/gmk67ctl/perkey");
    TEST(cmd_import(path) == 0);
    TEST(state_read("config", buf, sizeof buf) >= 0);
    TEST(strcmp(buf, "# comment\neffect = breath\nbrightness = 3\n") == 0);
    TEST(state_read("effect", buf, sizeof buf) >= 0);
    TEST(strcmp(buf, "12 235 2 58 0 3 1 1\n") == 0);
    TEST(state_read("perkey", buf, sizeof buf) >= 0);
    TEST(strcmp(buf, "brightness 15\nbase 255 255 255\n56 255 0 0\n") == 0);

    /* no state files: sections present but empty; import removes the files */
    unlink(STATE_DIR "/gmk67ctl/config");
    unlink(STATE_DIR "/gmk67ctl/effect");
    unlink(STATE_DIR "/gmk67ctl/perkey");
    TEST(cmd_export(path) == 0);
    TEST(read_file(path, buf, sizeof buf) == 0);
    TEST(strstr(buf, "[config]\n[effect]\n[perkey]\n") != NULL);
    TEST(cmd_import(path) == 0);
    TEST(state_read("config", buf, sizeof buf) < 0);
    TEST(state_read("effect", buf, sizeof buf) < 0);
    TEST(state_read("perkey", buf, sizeof buf) < 0);

    /* a file that is not an export is rejected */
    snprintf(path, sizeof path, STATE_DIR "/notexport.txt");
    f = fopen(path, "w");
    if (f) {
        fprintf(f, "hello world\n");
        fclose(f);
    }
    TEST(cmd_import(path) == 1);

    unlink(STATE_DIR "/export.txt");
    unlink(STATE_DIR "/notexport.txt");
}

static void test_light_state(void)
{
    struct light_state st = {
        .effect = 12, .rgb = { 0x20, 0x40, 0x60 }, .random = 1,
        .brightness = 10, .speed = 5, .direction = 2
    };
    TEST(save_light_state(&st) == 0);

    struct light_state out;
    TEST(load_light_state(&out) == 0);
    TEST(out.effect == 12 && out.random == 1 && out.brightness == 10 &&
         out.speed == 5 && out.direction == 2);
    TEST(out.rgb[0] == 0x20 && out.rgb[1] == 0x40 && out.rgb[2] == 0x60);

    /* old single-int format: only the effect id, rest are defaults */
    FILE *f = fopen(STATE_DIR "/gmk67ctl/effect", "w");
    if (f) {
        fprintf(f, "5\n");
        fclose(f);
    }
    TEST(load_light_state(&out) == 0);
    TEST(out.effect == 5);
    TEST(out.brightness == 16 && out.speed == 11 && out.direction == 0);

    /* bad effect id is rejected */
    f = fopen(STATE_DIR "/gmk67ctl/effect", "w");
    if (f) {
        fprintf(f, "99\n");
        fclose(f);
    }
    TEST(load_light_state(&out) == -1);

    clear_effect();
    TEST(load_light_state(&out) == -1);
}

/* ---- help.c ---- */

static void test_is_command(void)
{
    TEST(is_command("list") == 1);
    TEST(is_command("light") == 1);
    TEST(is_command("full-reset") == 1);
    TEST(is_command("restore") == 1);
    TEST(is_command("export") == 1);
    TEST(is_command("import") == 1);
    TEST(is_command("status") == 0); /* not a command */
    TEST(is_command("xyz") == 0);
    TEST(is_command("") == 0);
}

int main(void)
{
    setenv("XDG_CONFIG_HOME", STATE_DIR, 1);
    state_cleanup();

    test_parse_color();
    test_key_index();
    test_key_name_by_index();
    test_effect_by_name();
    test_effect_name_by_id();
    test_usage_by_name();
    test_color_name_by_rgb();
    test_text_to_events();
    test_build_macro_area();
    test_perkey_roundtrip();
    test_perkey_edge_cases();
    test_perkey_all_keys();
    test_config();
    test_config_save();
    test_export_import();
    test_light_state();
    test_is_command();

    state_cleanup();

    printf("ran %d tests, %d failed\n", tests_run, tests_failed);
    return tests_failed ? 1 : 0;
}
