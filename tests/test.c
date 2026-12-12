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

/* Controllable HID stubs: area.c is included below, so its transaction
 * logic (send_light_page, write_area, read_perkey_area) runs against
 * these. The *_fail_at counters inject a failure at the Nth call
 * (0-based) so the "close the transaction even on failure" path can be
 * exercised; -1 means never fail. Every other test runs with the
 * defaults (all calls succeed). */
int hid_send_calls = 0;
int hid_send_fail_at = -1;
int txn_begin_calls = 0;
int txn_end_calls = 0;
int report_set_calls = 0;
int report_set_fail_at = -1;
int report_get_calls = 0;
int report_get_fail_at = -1;

int hid_send(const uint8_t payload[], int len)
{
    (void)payload;
    (void)len;
    return (hid_send_calls++ == hid_send_fail_at) ? -1 : 0;
}
int txn_begin(void) { txn_begin_calls++; return 0; }
int txn_end(void)   { txn_end_calls++; return 0; }
int report_set(const uint8_t r[RS])
{
    (void)r;
    return (report_set_calls++ == report_set_fail_at) ? -1 : 0;
}
int report_get(uint8_t r[RS])
{
    (void)r;
    return (report_get_calls++ == report_get_fail_at) ? -1 : 0;
}

/* device.c is not included (it reads sysfs): stub its entry points so the
 * included modules (status.c, reset.c) link; no keyboard is ever opened in
 * the tests. open_keyboard_calls lets the full-reset test assert that no
 * device is opened when none is found. */
struct found_dev g_devs[16];
int g_ndevs = 0;
int open_keyboard_calls = 0;
int open_keyboard(const char *forced)
{
    (void)forced;
    open_keyboard_calls++;
    return -1;
}
int open_dev(const char *path)
{
    (void)path;
    return -1;
}
void for_each_hidraw(void (*cb)(const char *name, int iface))
{
    (void)cb;
}
void cb_hidraw(const char *name, int iface)
{
    (void)name;
    (void)iface;
}

#include "../src/data.c"
#include "../src/area.c"
#include "../src/macro.c"
#include "../src/state.c"
#include "../src/config.c"
#include "../src/help.c"
#include "../src/common.c"
#include "../src/export.c"
#include "../src/light.c"
#include "../src/perkey.c"
#include "../src/remap.c"
#include "../src/status.c"
#include "../src/reset.c"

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
    /* trailing garbage after the third component is rejected */
    TEST(parse_color("255,0,0abc", rgb) == -1);
    TEST(parse_color("1,2,3,", rgb) == -1);
    TEST(parse_color("1,2,3 4", rgb) == -1);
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

static void test_parse_effect(void)
{
    int e;

    TEST(parse_effect("1", &e) == 0 && e == 1);
    TEST(parse_effect("19", &e) == 0 && e == 19);
    TEST(parse_effect("0", &e) == 0 && e == 0); /* off */
    TEST(parse_effect("static", &e) == 0 && e == 1);
    TEST(parse_effect("breath", &e) == 0 && e == 7);
    TEST(parse_effect("off", &e) == 0 && e == 0);
    TEST(parse_effect("12abc", &e) == -1); /* no partial numbers */
    TEST(parse_effect("20", &e) == -1);
    TEST(parse_effect("99", &e) == -1);
    TEST(parse_effect("-1", &e) == -1);
    TEST(parse_effect("zzz", &e) == -1);
    TEST(parse_effect("", &e) == -1);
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

/* ---- common.c ---- */

static void test_parse_int(void)
{
    int v;

    TEST(parse_int("0", &v) == 0 && v == 0);
    TEST(parse_int("16", &v) == 0 && v == 16);
    TEST(parse_int("-5", &v) == 0 && v == -5);
    TEST(parse_int("2147483647", &v) == 0 && v == 2147483647);
    TEST(parse_int("12abc", &v) == -1); /* no partial numbers */
    TEST(parse_int("abc", &v) == -1);
    TEST(parse_int("1.5", &v) == -1);
    TEST(parse_int("12 3", &v) == -1);
    TEST(parse_int("", &v) == -1);
    TEST(parse_int("2147483648", &v) == -1); /* int overflow */
    TEST(parse_int("99999999999999999999", &v) == -1); /* long overflow */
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

    /* a lone '{' is still a token error, not a literal */
    TEST(text_to_events("{", ev, &n) == -1);

    /* \{ types a literal brace (shift+[) */
    const uint8_t brace[][2] = {
        { 0xe1, 0xb0 }, { 0x2f, 0xb0 }, { 0x2f, 0x30 }, { 0xe1, 0x30 },
    };
    TEST(text_to_events("\\{", ev, &n) == 0 &&
         events_equal(ev, n, brace, 4));
}

static void test_build_macro_area(void)
{
    uint8_t area[AREA];
    const char *texts[64];
    int delays[64];

    /* one macro "a", no delay (falls back to MIN_DELAY).
     * Layout: offset at 0..1, then at MACRO_BASE: items byte, 9 zero
     * bytes, event, delay (6 bytes), event. */
    texts[0] = "a";
    delays[0] = 0;
    TEST(build_macro_area(area, texts, delays, 1) == 0);
    TEST(area[0] == (MACRO_BASE & 0xff) &&
         area[1] == ((MACRO_BASE >> 8) & 0xff));  /* offset -> 400 */
    TEST(area[MACRO_BASE] == 3);                  /* 3 items */
    for (int k = 1; k < 10; k++)
        TEST(area[MACRO_BASE + k] == 0);          /* reserved bytes */
    TEST(area[MACRO_BASE + 10] == 0x04 &&
         area[MACRO_BASE + 11] == 0xb0);           /* a down */
    TEST(area[MACRO_BASE + 12] == MIN_DELAY &&
         area[MACRO_BASE + 13] == 0 &&
         area[MACRO_BASE + 14] == 0 &&
         area[MACRO_BASE + 15] == 0x50 &&
         area[MACRO_BASE + 16] == 0 &&
         area[MACRO_BASE + 17] == 0);             /* delay */
    TEST(area[MACRO_BASE + 18] == 0x04 &&
         area[MACRO_BASE + 19] == 0x30);          /* a up */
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

    /* a malformed brightness line is ignored (default kept); an
     * out-of-range one is clamped */
    f = fopen(STATE_DIR "/gmk67ctl/perkey", "w");
    if (f) {
        fprintf(f, "brightness abc\n56 7 8 9\n");
        fclose(f);
    }
    memset(colors, 0, sizeof colors);
    memset(have, 0, sizeof have);
    TEST(load_perkey(colors, have, &brightness, &has_base, base) == 1);
    TEST(brightness == 15);
    TEST(have[56] == 1);

    f = fopen(STATE_DIR "/gmk67ctl/perkey", "w");
    if (f) {
        fprintf(f, "brightness 99\n");
        fclose(f);
    }
    TEST(load_perkey(colors, have, &brightness, &has_base, base) == 0);
    TEST(brightness == 16);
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
                "brightness = 12abc\n"
                "speed = 4abc\n"
                "effect = 12abc\n"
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

    /* random is saved as given (0 clears a previously saved 1), and
     * duplicate lines for a saved key are removed */
    f = fopen(STATE_DIR "/gmk67ctl/config", "w");
    if (f) {
        fprintf(f, "random = 1\nrandom = 1\neffect = static\n");
        fclose(f);
    }
    s = (struct config){ 0 };
    s.have_random = 1;
    s.random = 0;
    TEST(config_save(&s) == 1);
    TEST(state_read("config", buf, sizeof buf) >= 0);
    TEST(strstr(buf, "random = 0\n") != NULL);
    TEST(strstr(buf, "random = 1") == NULL);
    TEST(strstr(buf, "effect = static\n") != NULL);

    /* --save with -c records random = 0 alongside the color */
    unlink(STATE_DIR "/gmk67ctl/config");
    struct light_state ls = LIGHT_FACTORY;
    TEST(save_cli_config("", "red", 0, 1, 0, 0, 0, 0, &ls) == 2);
    TEST(state_read("config", buf, sizeof buf) >= 0);
    TEST(strstr(buf, "color = red\n") != NULL);
    TEST(strstr(buf, "random = 0\n") != NULL);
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
    TEST(export_state(path) == 0);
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
    TEST(import_state(path) == 0);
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
    TEST(export_state(path) == 0);
    TEST(read_file(path, buf, sizeof buf) == 0);
    TEST(strstr(buf, "[config]\n[effect]\n[perkey]\n") != NULL);
    TEST(import_state(path) == 0);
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
    TEST(import_state(path) == 1);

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

    /* out-of-range values in a hand-edited file are clamped, not trusted */
    f = fopen(STATE_DIR "/gmk67ctl/effect", "w");
    if (f) {
        fprintf(f, "12 999 -1 300 2 17 18 5\n");
        fclose(f);
    }
    TEST(load_light_state(&out) == 0);
    TEST(out.effect == 12);
    TEST(out.rgb[0] == 255 && out.rgb[1] == 0 && out.rgb[2] == 255);
    TEST(out.random == 1 && out.brightness == 16 && out.speed == 16 &&
         out.direction == 3);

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

static void test_command_table(void)
{
    TEST(ncommands > 0);
    for (int i = 0; i < ncommands; i++) {
        TEST(commands[i].name[0] != 0);
        TEST(commands[i].summary[0] == ' '); /* usage block */
        TEST(commands[i].help != NULL);
        TEST(commands[i].run != NULL);
        TEST(is_command(commands[i].name) == 1);
        TEST(command_by_name(commands[i].name) == &commands[i]);
    }
    TEST(command_by_name("status") == NULL);
    TEST(command_by_name("") == NULL);
}

/* ---- completion files: must stay in sync with the command table ---- */

static int read_completion_file(const char *path, char *buf, size_t n)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    size_t len = fread(buf, 1, n - 1, f);
    fclose(f);
    buf[len] = 0;
    return (int)len;
}

/* True when word appears in buf as a whole name: not part of a longer
 * identifier (a hyphen is part of a name, so "reset" does not match
 * "full-reset"). */
static int buf_has_word(const char *buf, size_t n, const char *word)
{
    size_t wlen = strlen(word);
    for (size_t i = 0; i + wlen <= n; i++) {
        if (memcmp(buf + i, word, wlen) != 0)
            continue;
        int pre_ok = i == 0 ||
            !strchr("abcdefghijklmnopqrstuvwxyz0123456789_-", buf[i - 1]);
        int post_ok = i + wlen >= n ||
            !strchr("abcdefghijklmnopqrstuvwxyz0123456789_-", buf[i + wlen]);
        if (pre_ok && post_ok)
            return 1;
    }
    return 0;
}

static void test_completions_consistency(void)
{
    static const char *files[3] = {
        "completions/bash/gmk67ctl",
        "completions/zsh/_gmk67ctl",
        "completions/fish/gmk67ctl.fish",
    };
    char buf[65536] = { 0 };
    for (int i = 0; i < ncommands; i++) {
        const char *name = commands[i].name;
        for (int f = 0; f < 3; f++) {
            if (read_completion_file(files[f], buf, sizeof buf) < 0)
                TEST(0);
            else
                TEST(buf_has_word(buf, strlen(buf), name));
        }
    }
}

/* bash: the command list in the first COMPREPLY must be exactly the table
 * names plus the global flags. */
static void test_bash_completion_commands(void)
{
    char buf[65536] = { 0 };
    if (read_completion_file("completions/bash/gmk67ctl", buf, sizeof buf) < 0)
        TEST(0);
    const char *start = strstr(buf, "\"list keys");
    if (!start) {
        TEST(0);
        return;
    }
    start++;
    const char *end = strchr(start, '"');
    if (!end) {
        TEST(0);
        return;
    }
    int n = 0;
    const char *p = start;
    while (p < end) {
        while (p < end && (*p == ' ' || *p == '\n'))
            p++;
        if (p >= end)
            break;
        if (*p == '\\') {
            /* shell line continuation: not part of the runtime string */
            p++;
            if (*p == '\n')
                p++;
            continue;
        }
        const char *tok = p;
        while (p < end && *p != ' ' && *p != '\n' && *p != '\\')
            p++;
        size_t len = (size_t)(p - tok);
        char name[64] = { 0 };
        if (len >= sizeof name) {
            TEST(0);
            break;
        }
        memcpy(name, tok, len);
        int ok = command_by_name(name) != NULL ||
            !strcmp(name, "-d") || !strcmp(name, "--device") ||
            !strcmp(name, "-q") || !strcmp(name, "--quiet") ||
            !strcmp(name, "-h") || !strcmp(name, "--help");
        TEST(ok);
        n++;
    }
    TEST(n == ncommands + 6);
}

/* zsh: every 'name:description' entry of the _describe block is a table
 * name. */
static void test_zsh_completion_commands(void)
{
    char buf[65536] = { 0 };
    if (read_completion_file("completions/zsh/_gmk67ctl", buf, sizeof buf) < 0)
        TEST(0);
    const char *p = strstr(buf, "_describe -t commands");
    if (!p) {
        TEST(0);
        return;
    }
    p += strlen("_describe -t commands");
    int n = 0;
    while (*p) {
        /* the title entry ('gmk67ctl command') is on the same line as
         * _describe; skip to the next line, then parse one entry per line
         * (each line: whitespace, then 'name:desc') until the block ends */
        while (*p && *p != '\n')
            p++;
        if (!*p)
            break;
        p++;
        while (*p && (*p == ' ' || *p == '\t'))
            p++;
        if (*p != '\'')
            break; /* end of the _describe block */
        p++;
        const char *colon = strchr(p, ':');
        if (!colon)
            break;
        size_t len = (size_t)(colon - p);
        char name[64] = { 0 };
        if (len >= sizeof name) {
            TEST(0);
            break;
        }
        memcpy(name, p, len);
        name[len] = 0;
        TEST(command_by_name(name) != NULL);
        n++;
    }
    TEST(n == ncommands);
}

/* fish: every subcommand line's -a name is a table name. */
static void test_fish_completion_commands(void)
{
    char buf[65536] = { 0 };
    if (read_completion_file("completions/fish/gmk67ctl.fish", buf,
                             sizeof buf) < 0)
        TEST(0);
    static const char prefix[] =
        "complete -c gmk67ctl -n \"__fish_use_subcommand\" -f -a ";
    int n = 0;
    const char *p = buf;
    while ((p = strstr(p, prefix)) != NULL) {
        const char *name = p + strlen(prefix);
        size_t len = 0;
        while (name[len] && !strchr(" \t", name[len]))
            len++;
        char cmd[64] = { 0 };
        if (len >= sizeof cmd) {
            TEST(0);
            break;
        }
        memcpy(cmd, name, len);
        TEST(command_by_name(cmd) != NULL);
        n++;
        p += strlen(prefix);
    }
    TEST(n == ncommands);
}

/* ---- CLI parsing (light.c / perkey.c / remap.c / macro.c) ---- */

/* area.c transaction logic: the end-of-transaction report must be sent
 * even when a report inside the transaction failed (the fix), and the
 * happy path must open and close cleanly. */
static void test_area_txn_failure(void)
{
    uint8_t page[RS] = { 0 };
    uint8_t area[AREA] = { 0 };

    /* send_light_page: a failing report still closes the transaction */
    hid_send_calls = 0; hid_send_fail_at = 0;   /* the header report fails */
    txn_begin_calls = 0; txn_end_calls = 0;
    TEST(send_light_page(page) == 1);
    TEST(txn_begin_calls == 1);
    TEST(txn_end_calls == 1);   /* pre-fix code returned here, no txn_end */

    /* happy path: opened and closed, returns 0 */
    hid_send_calls = 0; hid_send_fail_at = -1;
    txn_begin_calls = 0; txn_end_calls = 0;
    TEST(send_light_page(page) == 0);
    TEST(txn_begin_calls == 1 && txn_end_calls == 1);

    /* write_area: a failing page send still closes the transaction */
    hid_send_calls = 0; hid_send_fail_at = 4;   /* 5th of 9 pages */
    txn_begin_calls = 0; txn_end_calls = 0;
    TEST(write_area(0x11, area) == 1);
    TEST(txn_end_calls == 1);

    /* read_perkey_area: a failing page read still closes the transaction */
    hid_send_calls = 0; hid_send_fail_at = -1;
    report_get_calls = 0; report_get_fail_at = 3;
    txn_begin_calls = 0; txn_end_calls = 0;
    TEST(read_perkey_area(area) == 1);
    TEST(txn_end_calls == 1);
    report_get_fail_at = -1;
}

static void test_cmd_full_reset(void)
{
    char *argv[] = { "full-reset" };

    /* no keyboard reachable: enumerate, find nothing, and do NOT try to
     * open a device (the pre-fix code called open_keyboard unconditionally,
     * printing a false "no GMK67 found" error); the saved state is still
     * removed and the command succeeds. */
    g_ndevs = 0;
    open_keyboard_calls = 0;
    TEST(cmd_full_reset(NULL, 1, argv) == 0);
    TEST(open_keyboard_calls == 0);
    /* a forced device that cannot be opened is a hard error, and it is
     * opened (unlike the no-device case) */
    open_keyboard_calls = 0;
    TEST(cmd_full_reset("/dev/hidrawX", 1, argv) == 1);
    TEST(open_keyboard_calls == 1);
}

static void test_parse_light_args(void)
{
    struct light_opts o;

    memset(&o, 0, sizeof o);
    char *a[] = { "light", "-e", "breath", "-b", "3" };
    TEST(parse_light_args(5, a, &o) == 0);
    TEST(o.set_e && o.set_b);
    TEST(o.ls.brightness == 3);
    TEST(o.ls.effect == effect_by_name("breath")->id);
    TEST(!o.set_s && !o.set_d && !o.set_r && !o.have_color);
    TEST(strcmp(o.effect_str, "breath") == 0);

    /* out-of-range values are hard errors, not clamps */
    memset(&o, 0, sizeof o);
    char *b[] = { "light", "-b", "17" };
    TEST(parse_light_args(3, b, &o) == 1);
    char *c[] = { "light", "-b", "-1" };
    TEST(parse_light_args(3, c, &o) == 1);
    char *d[] = { "light", "-s", "17" };
    TEST(parse_light_args(3, d, &o) == 1);
    char *e[] = { "light", "-d", "4" };
    TEST(parse_light_args(3, e, &o) == 1);
    char *f[] = { "light", "-s", "abc" };
    TEST(parse_light_args(3, f, &o) == 1);
    char *g[] = { "light", "-b" };
    TEST(parse_light_args(2, g, &o) == 1);
    char *h[] = { "light", "-x" };
    TEST(parse_light_args(2, h, &o) == 1);
    char *i2[] = { "light", "-e", "nope" };
    TEST(parse_light_args(3, i2, &o) == 1);
    char *j[] = { "light", "-c", "nope" };
    TEST(parse_light_args(3, j, &o) == 1);

    /* -c wins over -r regardless of order: a color means solid */
    memset(&o, 0, sizeof o);
    char *k[] = { "light", "-c", "red", "-r" };
    TEST(parse_light_args(4, k, &o) == 0);
    TEST(o.ls.random == 0);
    char *l[] = { "light", "-r", "-c", "red" };
    TEST(parse_light_args(4, l, &o) == 0);
    TEST(o.ls.random == 0);
}

static void test_parse_perkey_args(void)
{
    struct perkey_opts o;
    const int ia = key_index("a");
    const int is_ = key_index("s");

    memset(&o, 0, sizeof o);
    char *a[] = { "per-key", "-k", "a=red" };
    TEST(parse_perkey_args(3, a, &o) == 0);
    TEST(o.new_keys == 1);
    TEST(o.have[ia]);
    TEST(o.colors[ia][0] == 255 && o.colors[ia][1] == 0 &&
         o.colors[ia][2] == 0);

    /* a ','-separated key list shares one color */
    memset(&o, 0, sizeof o);
    char *b[] = { "per-key", "-k", "a,s=blue" };
    TEST(parse_perkey_args(3, b, &o) == 0);
    TEST(o.new_keys == 2);
    TEST(o.have[ia] && o.have[is_]);

    /* --all */
    memset(&o, 0, sizeof o);
    char *c[] = { "per-key", "--all", "white" };
    TEST(parse_perkey_args(3, c, &o) == 0);
    TEST(o.new_keys == 1);
    TEST(o.have[ia]);

    /* multiple -k arguments, tokens spread across the command line */
    memset(&o, 0, sizeof o);
    char *d[] = { "per-key", "-k", "a=red", "s=blue" };
    TEST(parse_perkey_args(4, d, &o) == 0);
    TEST(o.new_keys == 2);
    TEST(o.have[ia] && o.have[is_]);

    /* errors */
    memset(&o, 0, sizeof o);
    char *e[] = { "per-key", "-b", "17" };
    TEST(parse_perkey_args(3, e, &o) == 1);
    char *f[] = { "per-key", "-k", "nope=red" };
    TEST(parse_perkey_args(3, f, &o) == 1);
    char *g[] = { "per-key", "-k", "a=zzz" };
    TEST(parse_perkey_args(3, g, &o) == 1);
    char *h[] = { "per-key", "-k" };
    TEST(parse_perkey_args(2, h, &o) == 1);
    char *i2[] = { "per-key", "-x" };
    TEST(parse_perkey_args(2, i2, &o) == 1);
    /* an empty key name is rejected, not silently skipped */
    char *j[] = { "per-key", "-k", "=red" };
    TEST(parse_perkey_args(3, j, &o) == 1);
    char *k[] = { "per-key", "-k", "a,=red" };
    TEST(parse_perkey_args(3, k, &o) == 1);

    /* the '-' key is a valid key name even though its token starts
     * with '-': it contains '=', so it is a token, not an option */
    const int im = key_index("-");
    memset(&o, 0, sizeof o);
    char *l[] = { "per-key", "-k", "-=red" };
    TEST(parse_perkey_args(3, l, &o) == 0);
    TEST(o.new_keys == 1);
    TEST(o.have[im]);
    TEST(o.colors[im][0] == 255 && o.colors[im][1] == 0 &&
         o.colors[im][2] == 0);

    /* a real option still ends the token list */
    memset(&o, 0, sizeof o);
    char *m[] = { "per-key", "-k", "a=red", "-b", "5" };
    TEST(parse_perkey_args(5, m, &o) == 0);
    TEST(o.new_keys == 1);
    TEST(o.have[ia] && o.have_bright && o.brightness == 5);

    /* an over-long -k argument is an error, not a silent truncation */
    char big[1100];
    snprintf(big, sizeof big, "a=red%*s", 1019, "");
    TEST(strlen(big) == 1024);
    char *n[] = { "per-key", "-k", big };
    TEST(parse_perkey_args(3, n, &o) == 1);
}

static void test_parse_remap_args(void)
{
    struct remap_opts o;

    memset(&o, 0, sizeof o);
    char *a[] = { "remap", "-l", "fn", "-k", "a=b" };
    TEST(parse_remap_args(5, a, &o) == 0);
    TEST(o.fn_layer == 1 && o.np == 1);
    TEST(strcmp(o.pairs[0], "a=b") == 0);

    memset(&o, 0, sizeof o);
    char *b[] = { "remap", "-l", "top", "-k", "a=b", "-k", "c=none" };
    TEST(parse_remap_args(7, b, &o) == 0);
    TEST(o.fn_layer == 0 && o.np == 2);

    memset(&o, 0, sizeof o);
    char *c[] = { "remap", "-l", "zzz", "-k", "a=b" };
    TEST(parse_remap_args(5, c, &o) == 1);
    char *d[] = { "remap", "-k" };
    TEST(parse_remap_args(2, d, &o) == 1);
    char *e[] = { "remap", "-x", "a=b" };
    TEST(parse_remap_args(3, e, &o) == 1);
}

/* macro:<slot> must stay within the slots `macro` can create (0..63):
 * higher slots would bind to an always-zero offset (garbage body). */
static void test_send_remap_macro_slots(void)
{
    const char *ok[] = { "a=macro:63" };
    const char *hi[] = { "a=macro:64" };
    const char *old[] = { "a=macro:199" };
    const char *neg[] = { "a=macro:-1" };
    TEST(send_remap(0, ok, 1) == 0);
    TEST(send_remap(0, hi, 1) == 1);
    TEST(send_remap(0, old, 1) == 1);
    TEST(send_remap(0, neg, 1) == 1);
}

static void test_parse_macro_args(void)
{
    struct macro_opts o;

    memset(&o, 0, sizeof o);
    char *a[] = { "macro", "-k", "a", "-t", "hello", "-d", "100" };
    TEST(parse_macro_args(7, a, &o) == 0);
    TEST(o.nslots == 1);
    TEST(strcmp(o.texts[0], "hello") == 0);
    TEST(o.delays[0] == 100);

    /* two slots in order */
    memset(&o, 0, sizeof o);
    char *b[] = { "macro",
                  "-k", "a", "-t", "hi",
                  "-k", "b", "-t", "bye", "-d", "50" };
    TEST(parse_macro_args(11, b, &o) == 0);
    TEST(o.nslots == 2);
    TEST(strcmp(o.texts[1], "bye") == 0);
    TEST(o.delays[1] == 50);

    /* errors */
    memset(&o, 0, sizeof o);
    char *c[] = { "macro", "-t", "hello" };
    TEST(parse_macro_args(3, c, &o) == 1);
    char *d[] = { "macro", "-d", "100" };
    TEST(parse_macro_args(3, d, &o) == 1);
    char *e[] = { "macro", "-k", "a", "-t", "hi", "-d", "70000" };
    TEST(parse_macro_args(7, e, &o) == 1);
    char *f[] = { "macro", "-k", "nope", "-t", "hi" };
    TEST(parse_macro_args(5, f, &o) == 1);
    char *g[] = { "macro", "-k", "a" };
    TEST(parse_macro_args(3, g, &o) == 1);
    /* unknown options and stray arguments are rejected */
    char *h[] = { "macro", "-k", "a", "-t", "hi", "--bogus" };
    TEST(parse_macro_args(6, h, &o) == 1);
    char *j[] = { "macro", "hello" };
    TEST(parse_macro_args(2, j, &o) == 1);
}

/* ---- light.c / perkey.c / remap.c: exact HID page & area encoding ----
 * Verify the bytes the commands actually send, without a keyboard (the same
 * layout the LD_PRELOAD shim captured). */

static void test_build_light_page(void)
{
    uint8_t page[RS];

    /* the effect-12 saved state */
    struct light_state s = {
        .effect = 12, .rgb = { 219, 170, 82 }, .random = 0,
        .brightness = 3, .speed = 1, .direction = 1
    };
    memset(page, 0, sizeof page);
    build_light_page(&s, page);
    TEST(page[0] == 12);
    TEST(page[1] == 219 && page[2] == 170 && page[3] == 82);
    TEST(page[8] == 0);                   /* random off */
    TEST(page[9] == 3);                   /* brightness */
    TEST(page[10] == 1);                  /* speed */
    TEST(page[11] == 1);                  /* direction */
    TEST(page[14] == 0xaa && page[15] == 0x55);
    TEST(page[4] == 0 && page[7] == 0 && page[12] == 0);  /* untouched */

    /* random on */
    s.random = 1;
    build_light_page(&s, page);
    TEST(page[8] == 1);

    /* factory-default white, as applied by reset_perkey */
    build_light_page(&LIGHT_FACTORY, page);
    TEST(page[0] == 1 && page[1] == 0xff && page[2] == 0xff &&
         page[3] == 0xff);
    TEST(page[9] == 16 && page[10] == 11 && page[11] == 0);
}

static void test_build_perkey_area(void)
{
    int colors[NPERKEY][3] = { 0 }, have[NPERKEY] = { 0 };
    int base[3] = { 255, 255, 255 };        /* white base */
    uint8_t area[AREA];

    colors[56][0] = 255; colors[56][1] = 0; colors[56][2] = 0;  /* a = red */
    have[56] = 1;

    build_perkey_area(colors, have, base, area);

    /* slot 56 = 'a' = red */
    TEST(area[56 * 4] == 56 && area[56 * 4 + 1] == 0xff &&
         area[56 * 4 + 2] == 0 && area[56 * 4 + 3] == 0);
    /* unlisted slots get the base color */
    TEST(area[0] == 0 && area[1] == 0xff && area[2] == 0xff && area[3] == 0xff);
    TEST(area[142 * 4] == 142 && area[142 * 4 + 1] == 0xff &&
         area[142 * 4 + 2] == 0xff && area[142 * 4 + 3] == 0xff);
    /* bytes past the 143 slots are zeroed (trailer added later) */
    TEST(area[572] == 0 && area[573] == 0 && area[574] == 0 && area[575] == 0);
}

static void test_build_perkey_mode_page(void)
{
    uint8_t page[RS];
    memset(page, 0, sizeof page);
    build_perkey_mode_page(5, page);        /* brightness 5 */
    TEST(page[0] == 0x80);                  /* per-key custom mode */
    TEST(page[8] == 1);
    TEST(page[9] == 5);                     /* brightness */
    TEST(page[10] == 0x0f);                 /* speed */
    TEST(page[14] == 0xaa && page[15] == 0x55);
    TEST(page[1] == 0 && page[2] == 0 && page[3] == 0);
}

static void test_fill_table(void)
{
    uint8_t table[AREA] = { 0 };

    /* key->key: a -> esc (type 2, a=0, b=usage 0x29) */
    fill_table(table, 56, 2, 0, 0x29);
    TEST(table[56 * 4] == 2 && table[56 * 4 + 1] == 0 &&
         table[56 * 4 + 2] == 0x29 && table[56 * 4 + 3] == 0);
    /* unlisted slots stay zeroed (default) */
    TEST(table[0] == 0 && table[1] == 0 && table[2] == 0 && table[3] == 0);

    /* media (type 3, a/b = low/high bytes of the usage) */
    fill_table(table, 57, 3, 0x04, 0x04);
    TEST(table[57 * 4] == 3 && table[57 * 4 + 1] == 0x04 &&
         table[57 * 4 + 2] == 0x04 && table[57 * 4 + 3] == 0);

    /* macro (type 6, slot in b) */
    fill_table(table, 58, 6, 0, 0);
    TEST(table[58 * 4] == 6 && table[58 * 4 + 1] == 0 &&
         table[58 * 4 + 2] == 0 && table[58 * 4 + 3] == 0);
}

/* ---- status.c ---- */

/* Run list_devices() with stdout redirected to a pipe and return its
 * output (NUL-terminated) in buf; -1 on failure. */
static int capture_list_devices(char *buf, int cap)
{
    int fds[2], saved, n;

    fflush(stdout);
    if (pipe(fds))
        return -1;
    saved = dup(STDOUT_FILENO);
    dup2(fds[1], STDOUT_FILENO);
    close(fds[1]);
    list_devices();
    fflush(stdout);
    dup2(saved, STDOUT_FILENO);
    close(saved);
    n = (int)read(fds[0], buf, cap - 1);
    close(fds[0]);
    if (n >= 0)
        buf[n] = 0;
    return n;
}

static void test_list_devices(void)
{
    char out[1024];

    g_ndevs = 0;
    TEST(capture_list_devices(out, sizeof out) > 0 &&
         strcmp(out, "no GMK67 devices found\n") == 0);

    /* one line per device, and no blank line when the product is
     * unknown (the sysfs product attribute may not exist) */
    g_ndevs = 2;
    snprintf(g_devs[0].path, sizeof g_devs[0].path, "/dev/hidraw6");
    g_devs[0].iface = 1;
    g_devs[0].product[0] = 0;
    snprintf(g_devs[1].path, sizeof g_devs[1].path, "/dev/hidraw5");
    g_devs[1].iface = 0;
    g_devs[1].product[0] = 0;
    TEST(capture_list_devices(out, sizeof out) > 0 &&
         strcmp(out, "/dev/hidraw6  (interface 1)\n"
                     "/dev/hidraw5  (interface 0, vendor channel)\n") == 0);

    /* a known product follows the interface info on the same line */
    snprintf(g_devs[1].product, sizeof g_devs[1].product, "GMK67");
    TEST(capture_list_devices(out, sizeof out) > 0 &&
         strcmp(out, "/dev/hidraw6  (interface 1)\n"
                     "/dev/hidraw5  (interface 0, vendor channel)  GMK67\n") == 0);

    /* an interface number that could not be read is "unknown" and
     * never mistaken for the vendor channel (interface 0) */
    g_ndevs = 1;
    snprintf(g_devs[0].path, sizeof g_devs[0].path, "/dev/hidraw7");
    g_devs[0].iface = -1;
    g_devs[0].product[0] = 0;
    TEST(capture_list_devices(out, sizeof out) > 0 &&
         strcmp(out, "/dev/hidraw7  (interface unknown)\n") == 0);

    g_ndevs = 0;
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
    test_parse_effect();
    test_usage_by_name();
    test_color_name_by_rgb();
    test_parse_int();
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
    test_command_table();
    test_completions_consistency();
    test_bash_completion_commands();
    test_zsh_completion_commands();
    test_fish_completion_commands();
    test_parse_light_args();
    test_parse_perkey_args();
    test_parse_remap_args();
    test_send_remap_macro_slots();
    test_parse_macro_args();
    test_area_txn_failure();
    test_cmd_full_reset();
    test_build_light_page();
    test_build_perkey_area();
    test_build_perkey_mode_page();
    test_fill_table();
    test_list_devices();

    state_cleanup();

    printf("ran %d tests, %d failed\n", tests_run, tests_failed);
    return tests_failed ? 1 : 0;
}
