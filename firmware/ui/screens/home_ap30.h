#ifndef RECHORD_UI_HOME_AP30_H
#define RECHORD_UI_HOME_AP30_H

#include "../ui.h"

typedef struct {
    void (*now_playing)(void);
    void (*library)(void);
    void (*files)(void);
    void (*settings)(void);
    void (*games)(void);
    void (*bluetooth)(void);       /* grid home only */
    const char *(*status)(void);   /* right side of the status strip */
} home_ap30_actions_t;

extern const ui_screen_t home_ap30_screen;

void home_ap30_set_actions(const home_ap30_actions_t *a);

/* A valid icon set (home_icons.h) turns the home into a 3x2 grid; NULL
 * brings the rows back. The caller keeps the buffer alive. */
void home_ap30_set_icons(const uint8_t *set);
int home_ap30_is_grid(void);

/* home_grid_ap30.c (aerogel.apx): touch neither without apx_ok(). */
extern uint8_t g_home_icons[];   /* HOME_ICONS_BYTES + 1, the loaded set */
void home_grid_draw(const uint8_t *set, int cursor, const char *const *label,
                    int top);

#endif
