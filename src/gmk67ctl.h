/* gmk67ctl - CLI control for the Zuoya GMK67 keyboard (USB 05ac:024f) on Linux.
 *
 * Protocol reverse-engineered from the vendor driver traffic by
 * bitten-security/zuoya-gmk67 and yasasgit/gmk67-openrgb, and verified on
 * hardware. Transport: 64-byte HID feature reports (no report id) on
 * interface 0; every command is SET_REPORT followed by GET_REPORT (the
 * reply echoes the command). Wired USB only.
 *
 * Shared types, constants and cross-module prototypes. */
#ifndef GMK67CTL_H
#define GMK67CTL_H

#include <stdint.h>
#include <stddef.h>

/* protocol / sizing constants */
#define VID 0x05ac
#define PID 0x024f
#define RS 64
#define AREA 576     /* 9 pages of RS: one effect/layer/per-key/macro area */
#define NPERKEY 143  /* per-key slots 0..142; slot 143 is the aa 55 trailer */
#define STATE_MAX 8192 /* saved-state buffers; worst case content ~5.4k */

/* types */
struct light_state {
    int effect;
    int rgb[3];
    int random;
    int brightness;
    int speed;
    int direction;
};
struct found_dev {
    char path[64];
    char product[64];
    int iface;
};
struct config {
    int have_device;
    char device[64];
    int have_effect;
    int effect;
    char effect_str[64]; /* raw CLI value, for --save */
    int have_color;
    int rgb[3];
    char color_str[64]; /* raw CLI value, for --save */
    int have_random;
    int random;
    int have_brightness;
    int brightness;
    int have_speed;
    int speed;
    int have_direction;
    int direction;
};
struct effect_def { const char *name; int id; };
struct usage_def { const char *name; int usage; int media; };
struct color_def { const char *name; int rgb[3]; };
struct key_def { const char *name; int idx; };

/* shared globals (fd and g_quiet defined in common.c, g_devs/g_ndevs in device.c) */
extern int fd;
extern int g_quiet;
extern struct found_dev g_devs[16];
extern int g_ndevs;

/* tables (defined in data.c; USAGES/NUSAGES stay private to data.c) */
extern const struct key_def KEYS[];
extern const int NKEYS;
extern const struct effect_def EFFECTS[];
extern const int NEFFECTS;
extern const struct color_def COLORS[];
extern const int NCOLORS;
extern const struct light_state LIGHT_FACTORY;

/* device (device.c) */
void for_each_hidraw(void (*cb)(const char *name, int iface));
void cb_hidraw(const char *name, int iface);
int open_dev(const char *path);
int open_keyboard(const char *forced);

/* transport (hid.c) */
int report_set(const uint8_t r[RS]);
int report_get(uint8_t r[RS]);
int send(const uint8_t payload[], int len);
int txn_begin(void);
int txn_end(void);

/* protocol / area I/O (area.c) */
int send_light_page(const uint8_t page[RS]);
int send_pages(uint8_t cmd, const uint8_t area[AREA]);
int write_area(uint8_t cmd, uint8_t area[AREA]);
int write_perkey_area(uint8_t area[AREA]);
int read_perkey_area(uint8_t area[AREA]);

/* host-side state (state.c) */
int save_light_state(const struct light_state *s);
void clear_effect(void);
int load_light_state(struct light_state *s);
int save_perkey(const int colors[NPERKEY][3], const int have[NPERKEY],
                int brightness, const int base_rgb[3]);
int load_perkey(int colors[NPERKEY][3], int have[NPERKEY], int *brightness,
                int *has_base, int base_rgb[3]);
int state_write(const char *name, const char *val);
void state_path(char *buf, size_t n, const char *name);
int state_read(const char *name, char *buf, size_t n);
void state_unlink(const char *name);
void state_rmdir(void);

/* configuration (config.c): defaults read from
 * $XDG_CONFIG_HOME/gmk67ctl/config (KEY=VALUE lines) */
int config_load(void);
int config_save(const struct config *cfg);
const struct config *config(void);

/* tables + lookups + color parsing (data.c) */
int key_index(const char *name);
const char *key_name_by_index(int idx);
const struct effect_def *effect_by_name(const char *name);
const char *effect_name_by_id(int id);
int parse_effect(const char *s, int *out);
const struct usage_def *usage_by_name(const char *name);
const char *color_name_by_rgb(int r, int g, int b);
int parse_color(const char *s, int rgb[3]);

/* commands */
int cmd_light(const struct light_state *s);
int cmd_perkey(int colors[NPERKEY][3], int have[NPERKEY], int brightness,
               const int base_rgb[3]);
int cmd_remap(int fn_layer, const char *pairs[], int np);
int write_layer(int cmd_byte, uint8_t table[AREA]);
int cmd_macro(const char *texts[64], int delays[64], int nslots);
int cmd_reset(void);
int cmd_restore(int perkey);
int cmd_info(void);
int cmd_status(const char *dev);
void cmd_list(void);
void cmd_keys(void);
void cmd_effects(void);
void cmd_colors(void);
int cmd_export(const char *path);
int cmd_import(const char *path);

/* help (help.c) */
void usage(void);
void cmd_help(const char *cmd);
void perkey_help(void);
int is_command(const char *c);

/* cli helpers (common.c) */
void say(const char *fmt, ...);
const char *opt_value(int *i, int argc, char **argv, const char *opt);
int is_opt(const char *arg, const char *short_form, const char *long_form);
int opt_int(int *i, int argc, char **argv, const char *opt);
int parse_int(const char *s, int *out);
int clampi(int v, int lo, int hi);
int bad_opt(const char *cmd, const char *arg);
void unknown_key(const char *key);

#endif
