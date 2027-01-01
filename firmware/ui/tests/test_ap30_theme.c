/* Run the AP30 Theme row through the real Settings screen and key dispatcher. */
#include "test_util.h"
#include "ui.h"
#include "screens/screens.h"
#include "startup/apx.h"
#include "drivers/font12.h"
#include "../../theme/theme.h"
#include "mock_display.h"
#include "mock_services.h"

int test_checks;
int test_failures;

/* The test uses the built-in font and leaves the SD extension unloaded. */
unsigned char g_font12;
unsigned char g_apx_ok;

int font_cells(const char *text) { return (int)strlen(text); }

const ui_screen_t bluetooth_screen = {0};
const ui_screen_t controls_screen = {0};
const ui_screen_t eq_screen = {0};

void apx_missing(void) { CHECK(0 && "Theme should work without an SD extension"); }
void x_bm_toggle(void) { CHECK(0 && "Unexpected bookmark command"); }
const char *x_bm_value(void) { return ""; }
void fs_set_hide_dot(int on) { (void)on; }

static void tap(input_key_t key)
{
    input_event_t event = { .type = key, .kind = INPUT_PRESS };
    ui_handle_event(&event);
    event.kind = INPUT_RELEASE;
    ui_handle_event(&event);
}

static void boot_settings(void)
{
    ui_init();
    CHECK_EQ_INT(theme_load_named("Mono"), 0);
    settings_screen_reload();
    settings_screen_restore_palette();
}

static void open_theme_row(void)
{
    CHECK(ui_push_screen(&settings_screen));
    tap(KEY_DOWN);      /* Bluetooth -> Playback */
    tap(KEY_DOWN);      /* Playback -> Interface */
    tap(KEY_SELECT);
    CHECK_EQ_INT(ui_stack_depth(), 2);
    CHECK_STR_EQ(settings_group_model()->title, "Interface");
    tap(KEY_DOWN);
    tap(KEY_DOWN);
    CHECK_EQ_INT(settings_group_view()->cursor, 2);
    CHECK_STR_EQ(settings_group_model()->items[2].label, "Theme");
}

static void test_cycle(void)
{
    const char *const expected[] = { "Classic", "Paper", "Night", "Mono" };
    rechord_settings_t saved;

    mock_services_reset();
    boot_settings();
    CHECK_STR_EQ(theme_get()->name, "Mono");
    open_theme_row();

    for (unsigned i = 0; i < sizeof expected / sizeof expected[0]; ++i) {
        ui_render();
        CHECK(!ui_is_dirty());
        mock_display_reset();

        tap(KEY_SELECT);
        CHECK_STR_EQ(theme_get()->name, expected[i]);
        CHECK_EQ_INT(mock_settings_save_count(), i + 1);
        mock_settings_get(&saved);
        CHECK_STR_EQ(saved.theme, expected[i]);

        /* No extra event should be needed to repaint the selected palette. */
        CHECK(ui_is_dirty());
        ui_render();
        CHECK(mock_display_flush_count() > 0);
        CHECK(mock_display_text_find(expected[i]) >= 0);
        CHECK_EQ_INT(mock_display_clear_color(), theme_get()->background);
    }

    tap(KEY_SELECT);
    boot_settings();
    CHECK_STR_EQ(settings_screen_get()->theme, "Classic");
    CHECK_STR_EQ(theme_get()->name, "Classic");
}

static void test_boot_fallback(void)
{
    rechord_settings_t stored;

    mock_services_reset();
    settings_view_defaults(&stored);
    snprintf(stored.theme, sizeof stored.theme, "%s", "unknown-theme");
    mock_settings_set(&stored);
    boot_settings();
    CHECK_STR_EQ(settings_screen_get()->theme, "unknown-theme");
    CHECK_STR_EQ(theme_get()->name, "Mono");

    snprintf(stored.theme, sizeof stored.theme, "%s", "Night");
    mock_settings_set(&stored);
    mock_settings_set_load_rc(-1);
    boot_settings();
    CHECK_STR_EQ(settings_screen_get()->theme, "");
    CHECK_STR_EQ(theme_get()->name, "Mono");
}

int main(void)
{
    test_cycle();
    test_boot_fallback();
    printf("AP30 Theme: %d checks, %d failures\n", test_checks, test_failures);
    return test_failures != 0;
}
