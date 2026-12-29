/*
 * settings_screen.c — config schema bound to a categorized menu.
 *
 * Top level: one row per category (Playing, Interface) plus System. Selecting a category
 * pushes settings_group_screen, which lists that category's schema keys (and
 * the live Theme picker/Equalizer/Controls/Bluetooth/DAC-filter rows). The
 * categories only decide what the user sees and in what order; the on-disk
 * key=value format is owned by services/settings.c and the view adapters.
 *
 * Playing:   Volume, Shuffle, Repeat, Resume, Fade, Auto-off, ReplayGain,
 *            Equalizer, DAC filter, Bluetooth level
 * Interface: Brightness, Theme, Controls (BRNOMT-107)
 *
 * System (index maintenance + diagnostics) is the last row of the category
 * list; it opens the System screen through a callback the app registers (it is
 * not a configuration group). BACK on a group returns to the category list; BACK
 * on the category list saves and pops, exactly as before.
 */
#include <stdio.h>
#include <string.h>

#include "screens.h"
#include "vol_range.h"
#include "theme_ui.h"
#include "../theme.h"
#include "../../theme/theme_runtime.h"
#include "../../services/rechord_files.h"
#include "../../services/eq_profile.h"
#include "../../player/player.h"
#include "../../services/bt_link.h"
#include "../../audio/dac_filter.h"
#include "../internal/hal.h"
#ifdef BOARD_AP30
#include "../../startup/apx.h"
#include "../../services/fs.h"
#include "../../services/folder_sort.h"
#endif

static rechord_settings_t s_settings;

/* Where packages are installed. A variable rather than the RECHORD_THEMES_DIR
 * macro so host tests can point it at a temporary tree and exercise the real
 * apply path (the target never changes it). */
static const char *s_themes_root = RECHORD_THEMES_DIR;

void settings_screen_set_themes_root(const char *root)
{
    s_themes_root = (root != 0 && root[0] != '\0') ? root : RECHORD_THEMES_DIR;
}

/* ---- per-key callbacks (indexed by the schema table) -------------------- */

/* value_text callbacks must return stable storage. One shared slot is enough:
 * menu_draw() consumes it immediately per row, and set_value() copies it. */
static char s_value_buf[32];

static const char *value_text_for(int k)
{
    settings_format(&setting_schema[k], &s_settings,
                    s_value_buf, (int)sizeof s_value_buf);
    return s_value_buf;
}

#define VALUE_TEXT(n) \
    static const char *value_text_##n(void) { return value_text_for(n); }
VALUE_TEXT(0)
VALUE_TEXT(1)
VALUE_TEXT(2)
VALUE_TEXT(3)
VALUE_TEXT(4)
VALUE_TEXT(5)
VALUE_TEXT(6)
VALUE_TEXT(7)
VALUE_TEXT(8)
VALUE_TEXT(9)
VALUE_TEXT(10)
VALUE_TEXT(11)
VALUE_TEXT(12)
VALUE_TEXT(13)
VALUE_TEXT(14)
VALUE_TEXT(15)
#undef VALUE_TEXT

/* The active theme's name (from theme.c, no scratch buffer needed). */
static const char *value_text_theme(void) { return theme_get()->name; }

/* Active EQ profile label (BRNOMT-76; the curve itself lives in eq_profile). */
static const char *value_text_eq(void) { return eq_profile_name(); }

static void on_select_eq(void)
{
    ui_push_screen(&eq_screen);
}

static void on_select_controls(void)
{
#ifdef BOARD_AP30
    if (!apx_ok()) {              /* the screen lives in aerogel.apx */
        apx_missing();
        ui_invalidate_all();
        return;
    }
#endif
    ui_push_screen(&controls_screen);
}

static void on_select_bt(void)
{
#ifdef BOARD_AP30
    if (!apx_ok()) {              /* the screen lives in aerogel.apx */
        apx_missing();
        ui_invalidate_all();
        return;
    }
#endif
    ui_push_screen(&bluetooth_screen);
}

/* DAC filter and Bluetooth level are persisted in the same cfg file but are
 * not enum/int schema rows: their values come from small helpers and the
 * changes are applied through the player (which forwards to the audio HAL). */
static const char *value_text_filter(void)
{
    return dac_filter_get(s_settings.dac_filter)->name;
}

static const char *value_text_bt_level(void)
{
    return s_settings.bt_level ? "Louder" : "Standard";
}

static void on_select_filter(void)
{
    s_settings.dac_filter =
        (dac_filter_clamp(s_settings.dac_filter) + 1) % DAC_FILTER_COUNT;
    player_set_dac_filter(s_settings.dac_filter);       /* apply live */
}

static void on_select_bt_level(void)
{
    s_settings.bt_level = s_settings.bt_level ? 0 : 1;
    player_set_bluetooth_level(s_settings.bt_level);   /* apply live */
}

#ifdef BOARD_AP30
/* Bookmarks live in aerogel.apx (apx/x_pl.c), with their on/off state. */
const char *x_bm_value(void);
void x_bm_toggle(void);

static const char *value_text_bm(void)
{
    return apx_ok() ? x_bm_value() : "Needs SD files";
}

static void on_select_bm(void)
{
    if (apx_ok())
        x_bm_toggle();
    else
        apx_missing();
}

#endif

/* AP30 headphone gain (CS43198 full scale 1 V / 2 V). */
static const char *value_text_gain(void)
{
    return s_settings.hp_gain ? "High" : "Low";
}

static void on_select_gain(void)
{
    s_settings.hp_gain = s_settings.hp_gain ? 0 : 1;
    player_set_gain(s_settings.hp_gain);               /* apply live */
}

static const char *(*const s_value_text_fn[SETTING_KEY_COUNT])(void) = {
    value_text_0,  value_text_1,  value_text_2,  value_text_3,
    value_text_4,  value_text_5,  value_text_6,  value_text_7,
    value_text_8,  value_text_9,  value_text_10, value_text_11,
    value_text_12, value_text_13, value_text_14, value_text_15,
};

static void on_select_0(void)  { settings_cycle(&setting_schema[0],  &s_settings, +1); }
static void on_select_1(void) {
    settings_cycle(&setting_schema[1], &s_settings, +1);
    display_set_brightness(s_settings.brightness);   /* live backlight PWM */
}
static void on_select_2(void)  { settings_cycle(&setting_schema[2],  &s_settings, +1); }
static void on_select_3(void)  { settings_cycle(&setting_schema[3],  &s_settings, +1); }
static void on_select_4(void)  { settings_cycle(&setting_schema[4],  &s_settings, +1); }
static void on_select_5(void)  { settings_cycle(&setting_schema[5],  &s_settings, +1); }
static void on_select_6(void)  { settings_cycle(&setting_schema[6],  &s_settings, +1); }
static void on_select_7(void)  { settings_cycle(&setting_schema[7],  &s_settings, +1); }
static void on_select_8(void)  { settings_cycle(&setting_schema[8],  &s_settings, +1); }
static void on_select_9(void) {
    settings_cycle(&setting_schema[9], &s_settings, +1);
    player_set_volume(s_settings.volume_db);     /* apply while playing too */
}
static void on_select_10(void) { settings_cycle(&setting_schema[10], &s_settings, +1); }
static void on_select_11(void) { settings_cycle(&setting_schema[11], &s_settings, +1); }
static void on_select_12(void) {
    settings_cycle(&setting_schema[12], &s_settings, +1);
    player_set_shuffle(s_settings.shuffle);      /* BRNOMT-90: apply now */
}
static void on_select_13(void) {
    settings_cycle(&setting_schema[13], &s_settings, +1);
    player_set_repeat(s_settings.repeat_mode);
}
static void on_select_14(void) {
    settings_cycle(&setting_schema[14], &s_settings, +1);
    player_set_fade_ms(s_settings.fade_ms);      /* BRNOMT-67: apply now */
}
static void on_select_15(void) {
    settings_cycle(&setting_schema[15], &s_settings, +1);
    player_set_replaygain_mode(s_settings.replaygain_mode);  /* BRNOMT-106 */
}

static void (*const s_on_select_fn[SETTING_KEY_COUNT])(void) = {
    on_select_0,  on_select_1,  on_select_2,  on_select_3,
    on_select_4,  on_select_5,  on_select_6,  on_select_7,
    on_select_8,  on_select_9,  on_select_10, on_select_11,
    on_select_12, on_select_13, on_select_14, on_select_15,
};

/* ---- list source shared by the category and group screens -------------- */

static const menu_item_t *s_list_items;   /* whichever list is on top     */
static int                s_list_count;   /* rows in the list being drawn */
static int                s_use_skin;
static unsigned           s_flush_at_ms;  /* volume flush deadline        */
static int                s_volume_dirty; /* a volume save is pending     */

static const char *set_label(int index, char *buf, int cap)
{
    if (s_list_items == 0 || index < 0 || index >= s_list_count)
        return "";
    snprintf(buf, (size_t)cap, "%s", s_list_items[index].label);
    return buf;
}

static const char *set_value(int index, char *buf, int cap)
{
    const char *v = "";

    if (s_list_items == 0 || index < 0 || index >= s_list_count)
        return "";
    if (s_list_items[index].value_text != 0)
        v = s_list_items[index].value_text();
    snprintf(buf, (size_t)cap, "%s", v != 0 ? v : "");
    return buf;
}

static theme_skin_list_source_t s_source = { 0, set_label, set_value };

/* The app registers this so a live theme change can swap the home renderer
 * under the open Settings screen without leaving it (BRNOMT-69). */
static void (*s_theme_applied)(void);

void settings_screen_set_theme_applied(void (*cb)(void))
{
    s_theme_applied = cb;
}

#ifdef BOARD_AP30
void settings_screen_restore_palette(void)
{
    /* Unknown names and absent settings keep the default boot palette. */
    (void)theme_load_named(s_settings.theme);
}

/* AP30 keeps the built-in layout and switches only the palette. */
static void on_select_theme(void)
{
    int count = theme_count();
    int next = 0;

    for (int i = 0; i < count; ++i) {
        if (strcmp(theme_get()->name, theme_name(i)) == 0) {
            next = (i + 1 == count) ? 0 : i + 1;
            break;
        }
    }
    if (theme_load_named(theme_name(next)) == 0) {
        strcpy(s_settings.theme, theme_name(next));
        settings_screen_store();
        ui_invalidate_all();
    }
}
#else
/* BRNOMT-69: cycle the installed packages (not just the compiled palettes).
 * A package is applied atomically (palette + layout + home renderer). The
 * choice is written to RECHORD.CFG like every other visible setting, then the app syncs
 * the home screen that the new package declares. */
static void on_select_theme(void)
{
    static theme_pkg_info_t themes[THEME_PKG_MAX];
    const char *active = theme_pkg_active_id();
    int n, i, cur = -1;

    n = theme_pkg_scan(s_themes_root, themes, THEME_PKG_MAX);
    log_printf("theme: scan %d active '%s'", n, active);
    if (n <= 0)
        return;

    for (i = 0; i < n; i++) {
        if (strcmp(themes[i].id, active) == 0) {
            cur = i;
            break;
        }
    }

    for (i = 1; i <= n; i++) {
        int idx = (cur + i + n) % n;

        if (theme_pkg_apply(s_themes_root, themes[idx].id) != 0) {
            log_printf("theme: apply '%s' failed", themes[idx].id);
            continue;                 /* broken package: try the next one */
        }
        snprintf(s_settings.theme, sizeof s_settings.theme, "%s",
                 themes[idx].id);
        settings_screen_store();
        log_printf("theme: applied '%s' home %d opt_lines %d rejected %d",
                   themes[idx].id, theme_layout()->home,
                   theme_layout()->opt_count, theme_opt_rejected());
        if (s_theme_applied != 0)
            s_theme_applied();
        /* The settings screen is still on top: load the new theme's settings
         * skin (if any) instead of drawing the previous one. */
        s_use_skin = theme_ui_load(THEME_UI_SETTINGS);
        s_source.count = s_list_count;
        if (s_use_skin)
            theme_ui_list(&s_source);
        ui_invalidate_all();
        return;
    }
}

#endif

/* ---- categories --------------------------------------------------------- */

typedef enum {
    GROUP_KEY = 0,     /* schema key in `key`                                */
    GROUP_THEME,       /* live theme picker                                  */
    GROUP_EQ,          /* Equalizer screen (BRNOMT-76)                       */
    GROUP_CONTROLS,    /* volume-key mapping (BRNOMT-107)                    */
    GROUP_BT,          /* Bluetooth screen (devices + pairing)               */
    GROUP_FILTER,      /* DAC reconstruction filter 1..5                     */
    GROUP_BT_LEVEL,    /* Bluetooth Standard / Louder                        */
    GROUP_GAIN,        /* AP30 headphone gain Low / High                     */
    GROUP_BOOKMARKS    /* AP30 bookmarks on/off (state kept by aerogel.apx)  */
} setting_group_kind_t;

typedef struct {
    const char *label;
    const char *key;   /* schema key; NULL for the special rows */
    setting_group_kind_t kind;
} setting_group_item_t;

#ifdef BOARD_AP30
/* AP30: units on the labels; the headphone gain switch next to the volume.
 * Bluetooth is its own Settings category (build_categories). */
static const setting_group_item_t s_playback_items[] = {
    { "Volume (dB)", "volume", GROUP_KEY },
    { "Gain",    0, GROUP_GAIN },
    { "Volume knob", 0, GROUP_CONTROLS },   /* shown as dB / %, step size */
    { "Equalizer", 0, GROUP_EQ },
    { "Bluetooth level", 0, GROUP_BT_LEVEL },
    { "Shuffle", "shuffle", GROUP_KEY },
    { "Repeat",  "repeat_mode", GROUP_KEY },
    { "Resume",  "resume", GROUP_KEY },
    { "Bookmarks", 0, GROUP_BOOKMARKS },
    { "Fade (ms)", "fade", GROUP_KEY },
    { "Auto-off (min)", "auto_off", GROUP_KEY },
    { "ReplayGain", "replaygain", GROUP_KEY },
    { "DAC filter", 0, GROUP_FILTER },
    { 0, 0, GROUP_KEY },
};

static const setting_group_item_t s_interface_items[] = {
    { "Brightness", "brightness", GROUP_KEY },
    { "Screen off (s)", "screen_off", GROUP_KEY },
    { "Theme", 0, GROUP_THEME },
    { 0, 0, GROUP_KEY },
};
#else
/* Playback keeps the controls and the two audio features together. */
static const setting_group_item_t s_playback_items[] = {
    { "Volume",  "volume", GROUP_KEY },
    { "Shuffle", "shuffle", GROUP_KEY },
    { "Repeat",  "repeat_mode", GROUP_KEY },
    { "Resume",  "resume", GROUP_KEY },
    { "Fade",    "fade", GROUP_KEY },
    { "Auto-off", "auto_off", GROUP_KEY },
    { "ReplayGain", "replaygain", GROUP_KEY },
    { "Equalizer", 0, GROUP_EQ },
    { "DAC filter", 0, GROUP_FILTER },
    { "Bluetooth level", 0, GROUP_BT_LEVEL },
    { 0, 0, GROUP_KEY },
};

/* Interface: live backlight brightness, the screen timeout, the theme picker
 * and the volume-key mapping. */
static const setting_group_item_t s_interface_items[] = {
    { "Brightness", "brightness", GROUP_KEY },
    { "Screen off (s)", "screen_off", GROUP_KEY },
    { "Theme", 0, GROUP_THEME },
    { "Controls", 0, GROUP_CONTROLS },
    { "Bluetooth", 0, GROUP_BT },
    { 0, 0, GROUP_KEY },
};
#endif

static const setting_group_item_t *const s_group_items_spec[] = {
    s_playback_items, s_interface_items,
};
static const char *const s_group_titles[] = { "Playback", "Interface" };
#define SETTING_GROUP_COUNT 2

#ifdef BOARD_AP30
#define SETTING_CAT_COUNT (SETTING_GROUP_COUNT + 2)   /* + Bluetooth, System */
#else
#define SETTING_CAT_COUNT (SETTING_GROUP_COUNT + 1)   /* + System */
#endif

static void (*s_open_system)(void);

void settings_screen_set_system_opener(void (*cb)(void))
{
    s_open_system = cb;
}

static void open_system_row(void)
{
    if (s_open_system != 0)
        s_open_system();
}

static menu_item_t s_cat_items[SETTING_CAT_COUNT];
static menu_view_t s_view;
static menu_model_t s_model = { "Settings", s_cat_items, SETTING_CAT_COUNT, NULL };

static menu_item_t s_group_items[13];  /* AP30 Playback has 13 rows */
static menu_model_t s_group_model = { "Playback", s_group_items, 0, NULL };
static menu_view_t s_group_view;
static int         s_group;
static int         s_filter_row = -1;   /* "DAC filter" row in this group */

static void open_playing(void);
static void open_interface(void);

static void build_categories(void)
{
    int n = 0;

#ifdef BOARD_AP30
    /* Bluetooth first, as a category of its own with the live status. */
    s_cat_items[n].label = "Bluetooth";
    s_cat_items[n].value_text = bt_link_status_text;
    s_cat_items[n++].on_select = on_select_bt;
#endif
    s_cat_items[n].label = "Playback";
    s_cat_items[n].value_text = 0;
    s_cat_items[n++].on_select = open_playing;
    s_cat_items[n].label = "Interface";
    s_cat_items[n].value_text = 0;
    s_cat_items[n++].on_select = open_interface;
    s_cat_items[n].label = "System";
    s_cat_items[n].value_text = 0;
    s_cat_items[n++].on_select = open_system_row;
    s_model.item_count = n;
}

static void build_group_items(void)
{
    const setting_group_item_t *spec = s_group_items_spec[s_group];
    int n = 0;

    s_filter_row = -1;
    while (spec[n].label != 0 && n < (int)(sizeof s_group_items /
                                           sizeof s_group_items[0])) {
        menu_item_t *it = &s_group_items[n];

        it->label = spec[n].label;
        if (spec[n].kind == GROUP_THEME) {
            it->value_text = value_text_theme;
            it->on_select = on_select_theme;
        } else if (spec[n].kind == GROUP_EQ) {
            it->value_text = value_text_eq;
            it->on_select = on_select_eq;
        } else if (spec[n].kind == GROUP_CONTROLS) {
            it->value_text = 0;
            it->on_select = on_select_controls;
        } else if (spec[n].kind == GROUP_BT) {
            it->value_text = bt_link_status_text;
            it->on_select = on_select_bt;
        } else if (spec[n].kind == GROUP_FILTER) {
            it->value_text = value_text_filter;
            it->on_select = on_select_filter;
            s_filter_row = n;
        } else if (spec[n].kind == GROUP_BT_LEVEL) {
            it->value_text = value_text_bt_level;
            it->on_select = on_select_bt_level;
        } else if (spec[n].kind == GROUP_GAIN) {
            it->value_text = value_text_gain;
            it->on_select = on_select_gain;
#ifdef BOARD_AP30
        } else if (spec[n].kind == GROUP_BOOKMARKS) {
            it->value_text = value_text_bm;
            it->on_select = on_select_bm;
#endif
        } else {
            const setting_schema_t *sch = settings_schema_find(spec[n].key);
            int k = (sch != 0) ? (int)(sch - setting_schema) : -1;

            it->value_text = (k >= 0) ? s_value_text_fn[k] : 0;
            it->on_select = (k >= 0) ? s_on_select_fn[k] : 0;
        }
        n++;
    }
    s_group_model.title = s_group_titles[s_group];
    s_group_model.item_count = n;
}

/* ---- persistence ------------------------------------------------------- */

/* vol_range.h: how the level is shown and how far one step moves it. */
int vol_show_pct;
int vol_step_db = 1;

void settings_screen_reload(void)
{
    settings_view_defaults(&s_settings);
    if (settings_view_load(&s_settings) != 0) {
        log_printf("settings: load failed, using defaults");
        settings_view_defaults(&s_settings);
    }
    vol_show_pct = s_settings.vol_pct;
    vol_step_db = s_settings.vol_step;
    menu_view_init(&s_view);          /* a fresh visit starts at the top */
}

void settings_screen_store(void)
{
    /* This save covers any pending runtime-state write (volume), otherwise a
     * later flush would write the same values a second time. */
    s_volume_dirty = 0;
    s_flush_at_ms = 0;
    if (settings_view_save(&s_settings) != 0)
        log_printf("settings: save failed");
}

/* BRNOMT-107: Controls values are persisted like the theme (outside the
 * schema table). The Controls screen calls these and they save immediately,
 * so leaving via power-off cannot lose the choice. */
void settings_screen_set_vol_orient(int swapped)
{
    s_settings.vol_orient = swapped ? VOL_ORIENT_SWAPPED : VOL_ORIENT_NORMAL;
    settings_screen_store();
}

void settings_screen_set_hold_vol(int seek)
{
    s_settings.hold_vol = seek ? HOLD_VOL_SEEK : HOLD_VOL_SKIP;
    settings_screen_store();
}

/* GitHub issue #2: volume shown in dB or %, and 1 / 5 / 10 dB per step. */
void settings_screen_set_vol_show(int pct)
{
    s_settings.vol_pct = vol_show_pct = pct ? 1 : 0;
    settings_screen_store();
}

void settings_screen_set_vol_step(int db)
{
    s_settings.vol_step = vol_step_db = (db == 5 || db == 10) ? db : 1;
    settings_screen_store();
}

#ifdef BOARD_AP30
/* System > Hidden files: dot-named and hidden-attribute entries in the file
 * lists. The filter sits in fs_list_dir, so the browser's paging stays right. */
void settings_screen_set_hidden(int hide)
{
    s_settings.hide_dot = hide ? 1 : 0;
    fs_set_hide_dot(s_settings.hide_dot);
    settings_screen_store();
}

/* System > Sort files: A-Z, or the order the card stores. */
void settings_screen_set_files_sort(int on)
{
    s_settings.files_sort = on != 0;
    fsort_off = !on;
    settings_screen_store();
}

/* System > Battery: the title row shows the icon and/or the percentage. */
void settings_screen_set_batt_show(int mode)
{
    s_settings.batt_show = mode >= 0 && mode <= 2 ? mode : 0;
    settings_screen_store();
}

void settings_screen_set_scrobble(int on)
{
    s_settings.scrobble = on != 0;
    settings_screen_store();
}

void settings_screen_set_clock_bar(int on)
{
    s_settings.clock_bar = on != 0;
    settings_screen_store();
}

void settings_screen_set_lr_page(int on)
{
    s_settings.lr_page = on != 0;
    settings_screen_store();
}
#endif

/* vol_range.h. Percent uses the volume bars' scale, rounded: -inf = 0 %,
 * -90 dB = 1 %, 0 dB = 100 %. 92 whole-dB levels cannot show every percent,
 * so the level nearest each multiple of 5 shows that multiple exactly (it is
 * the level vol_add() lands on); the rest round. Still strictly increasing:
 * the nudge is under half a level (1 dB = 1.1 %). */
int vol_pct_of(int db)
{
    int a = db - VOL_OFF_DB, m;

    if (db <= VOL_OFF_DB)
        return 0;
    if (db >= 0)
        return 100;
    m = (a * 200 / -VOL_OFF_DB + 5) / 10 * 5;   /* nearest multiple of 5 */
    if ((m * -VOL_OFF_DB + 50) / 100 == a)
        return m;
    return (a * 200 / -VOL_OFF_DB + 1) / 2;
}

void vol_text(char *b, size_t n, int db)
{
    if (vol_show_pct)
        snprintf(b, n, "%d%%", vol_pct_of(db));
    else if (db <= VOL_OFF_DB)
        snprintf(b, n, "-\xE2\x88\x9E dB");
    else
        snprintf(b, n, "%d dB", db);
}

/* One wheel / key move of `steps` (+ = louder) in the unit shown (dB or %),
 * vol_step_db per step, landing on a multiple of the step: with 5, 73 % goes
 * up to 75 then 80, down to 70 then 65; -23 dB goes to -20 / -25. A step
 * down stops at the -90 dB floor before -inf. */
int vol_add(int db, int steps)
{
    int u = vol_step_db, to;

    if (steps == 0)
        return db;
    if (db > 0)
        db = 0;
    if (vol_show_pct) {
        int p = vol_pct_of(db);

        p = (steps > 0 ? p / u : (p + u - 1) / u) * u + steps * u;
        if (p <= 0)
            return VOL_OFF_DB;
        if (p >= 100)
            return 0;
        to = (p * -VOL_OFF_DB + 50) / 100 + VOL_OFF_DB;
        if (to == db)                   /* 1 % is finer than 1 dB: move */
            to += steps > 0 ? 1 : -1;
    } else {
        int a = -db;                    /* attenuation; 91 = -inf */

        a = (steps > 0 ? (a + u - 1) / u : a / u) * u - steps * u;
        if (steps < 0 && db > VOL_FLOOR_DB && a > -VOL_FLOOR_DB)
            a = -VOL_FLOOR_DB;
        to = -a;
    }
    if (to < VOL_OFF_DB)
        to = VOL_OFF_DB;
    if (to > 0)
        to = 0;
    return to;
}

/* ---- theme options ----------------------------------------------------- */

/* The theme module owns the option FORMAT but not the storage; the cfg value
 * `theme_opts` is one text blob shared by every package:
 *
 *     theme_opts=glifo:10;oscilloscope:01;
 *
 * This file owns it because it owns s_settings (and therefore the save).
 * theme_pkg_apply() asks for a theme's digits through this provider. */
static void theme_options_provider(const char *id, int *out, int max)
{
    (void)theme_opts_decode(s_settings.theme_opts, id, out, max);
}

void settings_screen_theme_options_init(void)
{
    theme_pkg_set_option_provider(theme_options_provider);
}

/* Persist the ACTIVE package's selections. Called after a long-press cycle on
 * the Theme options screen. */
int settings_screen_theme_option_save(void)
{
    int vals[THEME_OPT_MAX];
    int n = theme_layout()->opt_count;

    if (n <= 0)
        return 0;
    theme_opts_values(vals, THEME_OPT_MAX);
    if (theme_opts_encode_entry(s_settings.theme_opts,
                                (int)sizeof s_settings.theme_opts,
                                theme_pkg_active_id(), vals, n) < 0) {
        log_printf("theme: opt save full");
        return -1;
    }
    settings_screen_store();
    return 0;
}

/* Re-apply the active package so its skin picks up a new selection, then let
 * the app resync the visible screen. The theme ID does not change. */
int settings_screen_theme_option_apply(void)
{
    const char *id = theme_pkg_active_id();

    if (id[0] == '\0')
        return -1;
    if (theme_pkg_apply(s_themes_root, id) != 0) {
        log_printf("theme: opt reapply '%s' failed", id);
        return -1;
    }
    if (s_theme_applied != 0)
        s_theme_applied();
    s_use_skin = theme_ui_load(THEME_UI_SETTINGS);
    s_source.count = s_list_count;
    if (s_use_skin)
        theme_ui_list(&s_source);
    ui_invalidate_all();
    return 0;
}

const theme_layout_t *settings_screen_theme_layout(void)
{
    return theme_layout();
}
/* Quick settings applies these immediately and persists them (the Settings
 * screen's own rows defer the write until BACK). */
void settings_screen_set_shuffle(int on)
{
    s_settings.shuffle = on ? 1 : 0;
    player_set_shuffle(s_settings.shuffle);
    settings_screen_store();
}

void settings_screen_set_repeat(int mode)
{
    if (mode < 0 || mode > 2)
        mode = 0;
    s_settings.repeat_mode = mode;
    player_set_repeat(mode);
    settings_screen_store();
}

/*
 * Runtime-state writes (volume). The value is adopted immediately — the view
 * is what the config file is written from — but the save is armed instead of
 * executed, so holding vol+/- writes once when the keys go quiet.
 */
void settings_screen_volume_changed(int volume_db, unsigned now_ms)
{
    if (volume_db < -91)          /* vol_range.h VOL_OFF_DB (-inf) */
        volume_db = -91;
    if (volume_db > 20)
        volume_db = 20;
    s_settings.volume_db = volume_db;
    s_flush_at_ms = now_ms + SETTINGS_FLUSH_QUIET_MS;
    s_volume_dirty = 1;
}

/* Headphone gain flipped outside the Settings screen (USB DAC card, B key).
 * Applied live; the save is deferred like the volume so the polled USB loop
 * never waits on the SD card. */
void settings_screen_set_gain(int high, unsigned now_ms)
{
    s_settings.hp_gain = high ? 1 : 0;
    player_set_gain(s_settings.hp_gain);
    s_flush_at_ms = now_ms + SETTINGS_FLUSH_QUIET_MS;
    s_volume_dirty = 1;
}

void settings_screen_flush_pending(unsigned now_ms)
{
    if (!s_volume_dirty)
        return;
    /* `now_ms - s_flush_at_ms` wraps correctly even past the 32-bit ms wrap,
     * and a zero deadline means the caller's clock is not usable: save now. */
    if (s_flush_at_ms == 0 ||
        (int)(now_ms - s_flush_at_ms) >= 0) {
        s_volume_dirty = 0;
        settings_screen_store();
    }
}

/* ---- category screen --------------------------------------------------- */

static void settings_screen_on_enter(void)
{
    build_categories();
    s_list_items = s_cat_items;
    s_list_count = s_model.item_count;
    s_use_skin = theme_ui_load(THEME_UI_SETTINGS);
    s_source.count = s_list_count;
    if (s_use_skin)
        theme_ui_list(&s_source);
}

static void settings_screen_on_exit(void)
{
    settings_screen_store();
}

static void settings_screen_draw(void)
{
    s_list_items = s_cat_items;
    s_list_count = s_model.item_count;
    if (s_use_skin) {
        theme_skin_state_t st;

        s_source.count = s_list_count;
        theme_ui_list(&s_source);
        theme_ui_fill_state(&st, "Settings");
        theme_ui_draw(&st, s_view.cursor, s_view.top);
        return;
    }
    menu_draw(&s_model, &s_view);
}

static void settings_screen_handle_event(const input_event_t *ev)
{
    int nav;
    int rows;

    if (ev->kind == INPUT_LONG || ev->kind == INPUT_RELEASE)
        return;                       /* listings act on PRESS/REPEAT only */

    if (s_use_skin) {
        theme_ui_note_input();
        s_source.count = s_model.item_count;
        theme_ui_list(&s_source);
        rows = theme_ui_rows();
        if (rows <= 0)
            rows = menu_page_size();
        nav = theme_ui_nav(ev->type);
        if (nav == THEME_SKIN_PREV || nav == THEME_SKIN_NEXT) {
            menu_view_move(&s_view, nav == THEME_SKIN_PREV ? -1 : +1,
                           s_model.item_count, rows);
            ui_invalidate_all();
        } else if (nav == THEME_SKIN_SELECT) {
            if (s_view.cursor >= 0 && s_view.cursor < s_model.item_count &&
                s_cat_items[s_view.cursor].on_select != 0)
                s_cat_items[s_view.cursor].on_select();
            ui_invalidate_all();
        } else if (nav == THEME_SKIN_BACK) {
            ui_pop_screen();   /* on_exit saves */
        }
        return;
    }

    switch (ev->type) {
    case KEY_UP:
        menu_view_move(&s_view, -1, s_model.item_count, menu_page_size());
        ui_invalidate_all();
        break;
    case KEY_DOWN:
        menu_view_move(&s_view, +1, s_model.item_count, menu_page_size());
        ui_invalidate_all();
        break;
    case KEY_SELECT:
        if (s_view.cursor >= 0 && s_view.cursor < s_model.item_count &&
            s_cat_items[s_view.cursor].on_select != 0)
            s_cat_items[s_view.cursor].on_select();
        ui_invalidate_all();
        break;
    case KEY_BACK:
        ui_pop_screen();   /* on_exit saves */
        break;
    default:
        break;
    }
}

const ui_screen_t settings_screen = {
    "settings",
    settings_screen_on_enter,
    settings_screen_on_exit,
    settings_screen_draw,
    settings_screen_handle_event,
    1,
};

/* ---- group screen ------------------------------------------------------ */

static void settings_group_on_enter(void)
{
    build_group_items();
    menu_view_init(&s_group_view);
    s_list_items = s_group_items;
    s_list_count = s_group_model.item_count;
    s_use_skin = theme_ui_load(THEME_UI_SETTINGS);
    s_source.count = s_list_count;
    if (s_use_skin)
        theme_ui_list(&s_source);
}

/* Row geometry for the built-in list or the active settings skin: the first
 * row's y, the row height and the visible row count. All bundled settings
 * skins use a vertical list, which keeps the calculation exact. */
static int filter_row_geometry(int *y, int *row_h, int *rows)
{
    if (s_use_skin) {
        int list_y = 0, list_h = 0;

        if (theme_skin_list_bounds(&list_y, &list_h) != 0 || list_h <= 0)
            return -1;
        *rows = theme_ui_rows();
        if (*rows <= 0)
            return -1;
        *row_h = list_h / *rows;
        if (*row_h <= 0)
            return -1;
        *y = list_y;
        return 0;
    }
    *rows = menu_page_size();
    *row_h = THEME_ITEM_H;
    *y = THEME_MENU_TOP;
    return 0;
}

/* The impulse glyph sits between the label and the right-aligned value on
 * the "DAC filter" row: 24x8 pixels, one display_bitmap1() call, no DSP.
 * Drawn after the list, so it works for both the built-in renderer and a
 * theme's settings skin. */
static void draw_filter_preview(void)
{
    const dac_filter_t *f;
    int y0, row_h, rows, row, top, n, x, y, value_w, label_w;
    uint16_t fg, bg;

    if (s_group != 0 || s_filter_row < 0)
        return;
    if (filter_row_geometry(&y0, &row_h, &rows) != 0)
        return;
    /* Match the renderer's effective top: the skin list clamps it so the
     * last page stays full. */
    n = s_use_skin ? theme_ui_count() : s_group_model.item_count;
    top = s_group_view.top;
    if (top > n - rows)
        top = n - rows;
    if (top < 0)
        top = 0;
    row = s_filter_row - top;
    if (row < 0 || row >= rows)
        return;                           /* scrolled off the page */
    if (row_h < DAC_FILTER_GLYPH_H + 2)
        return;                           /* row too short for the glyph */
    f = dac_filter_get(s_settings.dac_filter);
    value_w = THEME_TEXT_W(font_cells(f->name));
    label_w = THEME_TEXT_W(font_cells(s_group_items[s_filter_row].label));
    x = DISPLAY_W - THEME_PAD - value_w - 6 - DAC_FILTER_GLYPH_W;
    if (x < THEME_PAD + label_w + 8)
        return;                           /* not enough room between them */
    y = y0 + row * row_h + (row_h - DAC_FILTER_GLYPH_H) / 2;
    if (s_group_view.cursor == s_filter_row) {
        fg = THEME_COLOR_BG;              /* punched out of the selection */
        bg = THEME_COLOR_FG;
    } else {
        fg = THEME_COLOR_DIM;
        bg = THEME_COLOR_BG;
    }
    display_bitmap1(x, y, DAC_FILTER_GLYPH_W, DAC_FILTER_GLYPH_H,
                    DAC_FILTER_GLYPH_STRIDE, f->glyph, fg, bg);
}

/* One line of character text under the list while the DAC filter row is
 * selected. Drawn only when the list leaves a full text line free, so it can
 * never overlap or clip the last visible row. */
static void draw_filter_hint(void)
{
    const dac_filter_t *f;
    int page, last, end_y, y;

    /* Skins place their own footer on the bottom line; the glyph still shows
     * the character there, so only the built-in list gets the hint line. */
    if (s_use_skin || s_group != 0 || s_filter_row < 0 ||
        s_group_view.cursor != s_filter_row)
        return;
    page = menu_page_size();
    last = s_group_view.top + page;
    if (last > s_group_model.item_count)
        last = s_group_model.item_count;
    end_y = THEME_MENU_TOP + (last - s_group_view.top) * THEME_ITEM_H;
    y = DISPLAY_H - THEME_LINE_H - 2;
    if (end_y + THEME_LINE_H + 2 > DISPLAY_H)
        return;                           /* the list fills the panel */
    f = dac_filter_get(s_settings.dac_filter);
    display_draw_text(THEME_PAD, y + THEME_TEXT_YOFF, f->hint,
                      THEME_COLOR_DIM, THEME_COLOR_BG);
}

static void settings_group_draw(void)
{
    s_list_items = s_group_items;
    s_list_count = s_group_model.item_count;
    if (s_use_skin) {
        theme_skin_state_t st;

        s_source.count = s_list_count;
        theme_ui_list(&s_source);
        theme_ui_fill_state(&st, s_group_model.title);
        theme_ui_draw(&st, s_group_view.cursor, s_group_view.top);
        draw_filter_preview();
        return;
    }
    menu_draw(&s_group_model, &s_group_view);
    draw_filter_preview();
    draw_filter_hint();
}

/* Activate the row under the cursor (short press / SELECT). */
static void activate_group_row(void)
{
    if (s_group_view.cursor >= 0 &&
        s_group_view.cursor < s_group_model.item_count &&
        s_group_items[s_group_view.cursor].on_select != 0)
        s_group_items[s_group_view.cursor].on_select();
    ui_invalidate_all();
}

#ifndef BOARD_AP30
static int group_row_is_theme(void)
{
    return s_group_view.cursor >= 0 &&
           s_group_view.cursor < s_group_model.item_count &&
           s_group_items[s_group_view.cursor].on_select == on_select_theme;
}

#endif

/* Side effects of a schema key change (the on_select_N handlers' tails). */
static void apply_key(int k)
{
    const char *n = setting_schema[k].name;

    if (strcmp(n, "brightness") == 0)
        display_set_brightness(s_settings.brightness);
    else if (strcmp(n, "volume") == 0)
        player_set_volume(s_settings.volume_db);
    else if (strcmp(n, "shuffle") == 0)
        player_set_shuffle(s_settings.shuffle);
    else if (strcmp(n, "repeat_mode") == 0)
        player_set_repeat(s_settings.repeat_mode);
    else if (strcmp(n, "fade") == 0)
        player_set_fade_ms(s_settings.fade_ms);
    else if (strcmp(n, "replaygain") == 0)
        player_set_replaygain_mode(s_settings.replaygain_mode);
}

/* D-pad LEFT / RIGHT on a settings row: step the value down / up, stopping
 * at the ends (no wrap: Left at -60 dB must never jump to 0 dB). Rows that
 * open a screen (Equalizer, Controls) open on RIGHT; LEFT does nothing. Only
 * B leaves the list. */
static void step_group_row(int dir)
{
    const setting_group_item_t *spec;
    int c = s_group_view.cursor;

    if (c < 0 || c >= s_group_model.item_count)
        return;
    spec = &s_group_items_spec[s_group][c];
    switch (spec->kind) {
    case GROUP_KEY: {
        const setting_schema_t *sch = settings_schema_find(spec->key);
        int *v, i, cur = -1;

        if (sch == 0)
            return;
        v = (int *)((char *)&s_settings + sch->offset);
        if (sch->kind == SETTING_KIND_INT) {
            int nv = *v + dir * sch->u.r.step;

            if (nv < sch->u.r.min || nv > sch->u.r.max)
                return;
            *v = nv;
        } else if (sch->kind == SETTING_KIND_ENUM) {
            for (i = 0; i < sch->u.e.count; i++)
                if (sch->u.e.opts[i].value == *v)
                    cur = i;
            if (cur < 0)
                cur = 0;
            else if (cur + dir < 0 || cur + dir >= sch->u.e.count)
                return;
            else
                cur += dir;
            *v = sch->u.e.opts[cur].value;
        } else {
            return;
        }
        apply_key((int)(sch - setting_schema));
        break;
    }
    case GROUP_GAIN:
        if (s_settings.hp_gain != (dir > 0))
            on_select_gain();
        break;
    case GROUP_FILTER: {
        int f = dac_filter_clamp(s_settings.dac_filter) + dir;

        if (f < 0 || f >= DAC_FILTER_COUNT)
            return;
        s_settings.dac_filter = f;
        player_set_dac_filter(f);
        break;
    }
    case GROUP_BT_LEVEL:
        if (s_settings.bt_level != (dir > 0))
            on_select_bt_level();
        break;
    default:
        if (dir > 0)
            activate_group_row();
        return;
    }
    ui_invalidate_all();
}

static void settings_group_handle_event(const input_event_t *ev)
{
    int nav;
    int rows;

    if (ev->type == KEY_LEFT || ev->type == KEY_RIGHT) {
        if (ev->kind == INPUT_PRESS || ev->kind == INPUT_REPEAT)
            step_group_row(ev->type == KEY_RIGHT ? +1 : -1);
        return;
    }

#ifndef BOARD_AP30
    /* The key driver emits PRESS when the key goes down and LONG only ~500 ms
     * later (services/input.c). Every Settings row acts on PRESS; the Theme
     * row cannot, because a hold would then cycle the package and open the
     * options of the theme it just switched TO (the reported bug). So only
     * the Theme row defers its short action to the release; rows without a
     * long action keep the press behaviour untouched.
     *
     * Stateless on purpose: the release of a hold that OPENED the options
     * screen is delivered to that screen, never here, so any "was held" flag
     * would stay set and misfire on the next row. The cursor tells us all we
     * need. */
    if (ev->type == KEY_SELECT && group_row_is_theme()) {
        if (ev->kind == INPUT_PRESS)
            return;                   /* swallowed: the short action is below */
        if (ev->kind == INPUT_LONG) {
            if (!theme_options_open())
                log_printf("theme: '%s' has no options",
                           theme_pkg_active_id());
            return;
        }
        if (ev->kind == INPUT_RELEASE) {
            if (!ev->long_press)
                activate_group_row(); /* short press: cycle the theme */
            return;
        }
    }
#endif
    if (ev->kind == INPUT_LONG || ev->kind == INPUT_RELEASE)
        return;                       /* listings act on PRESS/REPEAT only */

    if (s_use_skin) {
        theme_ui_note_input();
        s_source.count = s_group_model.item_count;
        theme_ui_list(&s_source);
        rows = theme_ui_rows();
        if (rows <= 0)
            rows = menu_page_size();
        nav = theme_ui_nav(ev->type);
        if (nav == THEME_SKIN_PREV || nav == THEME_SKIN_NEXT) {
            menu_view_move(&s_group_view, nav == THEME_SKIN_PREV ? -1 : +1,
                           s_group_model.item_count, rows);
            ui_invalidate_all();
        } else if (nav == THEME_SKIN_SELECT) {
            activate_group_row();
        } else if (nav == THEME_SKIN_BACK) {
            ui_pop_screen();   /* back to the category list */
        }
        return;
    }

    switch (ev->type) {
    case KEY_UP:
        menu_view_move(&s_group_view, -1, s_group_model.item_count,
                       menu_page_size());
        ui_invalidate_all();
        break;
    case KEY_DOWN:
        menu_view_move(&s_group_view, +1, s_group_model.item_count,
                       menu_page_size());
        ui_invalidate_all();
        break;
    case KEY_SELECT:
        activate_group_row();
        break;
    case KEY_BACK:
        ui_pop_screen();   /* back to the category list */
        break;
    default:
        break;
    }
}

const ui_screen_t settings_group_screen = {
    "settings-group",
    settings_group_on_enter,
    NULL,
    settings_group_draw,
    settings_group_handle_event,
    1,
};

static void open_group(int group)
{
    s_group = group;
    ui_push_screen(&settings_group_screen);
}

static void open_playing(void)   { open_group(0); }
static void open_interface(void) { open_group(1); }

/* ---- Theme options screen ----------------------------------------------
 * Long press on the Theme row. Lists the active package's declared options
 * (label + current choice). A short press on a row cycles that option and
 * re-applies the package, so the home/screen skins redraw with the new
 * `opt_<id>` value: a live preview without leaving Settings.
 *
 * It is skinnable through the same `skin_settings` path as the rest of
 * Settings (menu list + heading), and falls back to the built-in list when the
 * package has no settings skin. A package without options never opens it. */

static menu_item_t s_opt_items[THEME_OPT_MAX];
static menu_view_t s_opt_view;
static menu_model_t s_opt_model = { "Theme options", s_opt_items, 0, NULL };

static const char *opt_label(int i, char *buf, int cap)
{
    const theme_layout_t *l = theme_layout();

    if (i < 0 || i >= l->opt_count)
        return "";
    snprintf(buf, (size_t)cap, "%s", l->opts[i].label);
    return buf;
}

static const char *opt_value(int i, char *buf, int cap)
{
    const theme_layout_t *l = theme_layout();

    if (i < 0 || i >= l->opt_count)
        return "";
    snprintf(buf, (size_t)cap, "%s", l->opts[i].choice[l->opts[i].value]);
    return buf;
}

/* menu_item_t.value_text has no index argument, so each row gets a tiny
 * callback over a shared slot (menu_draw consumes it immediately). */
static char s_opt_value_buf[THEME_OPT_CHOICE_MAX];

static const char *opt_value_0(void) { return opt_value(0, s_opt_value_buf, (int)sizeof s_opt_value_buf); }
static const char *opt_value_1(void) { return opt_value(1, s_opt_value_buf, (int)sizeof s_opt_value_buf); }
static const char *opt_value_2(void) { return opt_value(2, s_opt_value_buf, (int)sizeof s_opt_value_buf); }
static const char *opt_value_3(void) { return opt_value(3, s_opt_value_buf, (int)sizeof s_opt_value_buf); }

static const char *(*const s_opt_value_text[THEME_OPT_MAX])(void) = {
    opt_value_0, opt_value_1, opt_value_2, opt_value_3,
};

static theme_skin_list_source_t s_opt_source = { 0, opt_label, opt_value };

/* The built-in renderer reads menu_item_t rows (label + value_text callback),
 * so the same declarations are mirrored into this fixed array on entry. The
 * pointers are the layout's own strings: stable for the life of the package. */
static void build_opt_items(void)
{
    const theme_layout_t *l = theme_layout();
    int i;

    for (i = 0; i < l->opt_count && i < THEME_OPT_MAX; i++) {
        s_opt_items[i].label = l->opts[i].label;
        s_opt_items[i].value_text = s_opt_value_text[i];
        s_opt_items[i].on_select = 0;
    }
}

/* Change option `i` to its next choice, persist it and re-apply the package so
 * the skins pick it up (live preview).
 *
 * ORDER MATTERS: theme_pkg_apply() re-reads theme.cfg, which re-initialises
 * every option to choice 0; the values then come back from the persisted
 * `theme_opts` text through the provider. So the new selection has to be
 * SAVED first — applying before saving restored the previous digits and the
 * press looked like it did nothing (the "20 fps never becomes 60 fps" bug). */
static void cycle_theme_option(int i)
{
    const theme_layout_t *l = theme_layout();
    int next;

    if (i < 0 || i >= l->opt_count)
        return;
    next = (l->opts[i].value + 1) % l->opts[i].count;
    theme_opt_set(l->opts[i].id, next);
    (void)settings_screen_theme_option_save();
    (void)settings_screen_theme_option_apply();
    /* apply() re-loaded the settings skin for the package; this screen's list
     * is the option rows, not the settings rows, so re-register it. */
    if (s_use_skin) {
        s_opt_source.count = theme_layout()->opt_count;
        theme_ui_list(&s_opt_source);
    }
    ui_invalidate_all();
}

static void theme_options_on_enter(void)
{
    const theme_layout_t *l = theme_layout();

    build_opt_items();
    menu_view_init(&s_opt_view);
    s_opt_model.item_count = l->opt_count;
    s_list_items = s_opt_items;
    s_list_count = s_opt_model.item_count;
    s_use_skin = theme_ui_load(THEME_UI_SETTINGS);
    s_opt_source.count = s_list_count;
    if (s_use_skin)
        theme_ui_list(&s_opt_source);
    ui_invalidate_all();
}

static void theme_options_draw(void)
{
    const theme_layout_t *l = theme_layout();

    build_opt_items();
    s_opt_model.item_count = l->opt_count;
    s_list_items = s_opt_items;
    s_list_count = s_opt_model.item_count;
    if (s_use_skin) {
        theme_skin_state_t st;

        s_opt_source.count = s_list_count;
        theme_ui_list(&s_opt_source);
        theme_ui_fill_state(&st, "Theme options");
        theme_ui_draw(&st, s_opt_view.cursor, s_opt_view.top);
        return;
    }
    menu_draw(&s_opt_model, &s_opt_view);
}

static void theme_options_handle_event(const input_event_t *ev)
{
    const theme_layout_t *l = theme_layout();
    int nav;
    int rows;

    /* A press that changes a value is deferred to the release: with a
     * 2-choice option, acting on PRESS + every REPEAT flipped the value back
     * and forth while PLAY was held. Movement and BACK keep the press
     * behaviour every other list uses. Stateless for the same reason as the
     * group screen: the cursor identifies the row. */
    if (ev->type == KEY_SELECT) {
        if (ev->kind == INPUT_PRESS || ev->kind == INPUT_LONG)
            return;
        if (ev->kind == INPUT_RELEASE) {
            if (!ev->long_press)
                cycle_theme_option(s_opt_view.cursor);
            return;
        }
    }
    if (ev->kind == INPUT_LONG || ev->kind == INPUT_RELEASE)
        return;

    if (s_use_skin) {
        theme_ui_note_input();
        s_opt_source.count = l->opt_count;
        theme_ui_list(&s_opt_source);
        rows = theme_ui_rows();
        if (rows <= 0)
            rows = menu_page_size();
        nav = theme_ui_nav(ev->type);
        if (nav == THEME_SKIN_PREV || nav == THEME_SKIN_NEXT) {
            menu_view_move(&s_opt_view, nav == THEME_SKIN_PREV ? -1 : +1,
                           l->opt_count, rows);
            ui_invalidate_all();
        } else if (nav == THEME_SKIN_BACK) {
            ui_pop_screen();
        }
        return;
    }

    switch (ev->type) {
    case KEY_UP:
        menu_view_move(&s_opt_view, -1, l->opt_count, menu_page_size());
        ui_invalidate_all();
        break;
    case KEY_DOWN:
        menu_view_move(&s_opt_view, +1, l->opt_count, menu_page_size());
        ui_invalidate_all();
        break;
    case KEY_BACK:
        ui_pop_screen();
        break;
    default:
        break;               /* KEY_SELECT was handled on RELEASE above */
    }
}

const ui_screen_t theme_options_screen = {
    "theme-options",
    theme_options_on_enter,
    NULL,
    theme_options_draw,
    theme_options_handle_event,
    1,
};

int theme_options_open(void)
{
    if (theme_layout()->opt_count <= 0)
        return 0;
    ui_push_screen(&theme_options_screen);
    return 1;
}

/* ---- accessors --------------------------------------------------------- */

const rechord_settings_t *settings_screen_get(void)
{
    return &s_settings;
}

const menu_model_t *settings_screen_model(void)
{
    build_categories();
    return &s_model;
}

const menu_view_t *settings_screen_view(void)
{
    return &s_view;
}

const menu_model_t *settings_group_model(void)
{
    build_group_items();
    return &s_group_model;
}

const menu_view_t *settings_group_view(void)
{
    return &s_group_view;
}
