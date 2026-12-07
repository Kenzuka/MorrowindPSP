#ifndef MWPSP_UI_HUD_BOXES_H
#define MWPSP_UI_HUD_BOXES_H

/*
 * OpenMW HUD weapon/spell box geometry from files/data/mygui/openmw_hud.layout.
 * OpenMW positions are left/bottom anchored in 480x272 logical units.
 */
typedef struct mw_hud_rect {
    float x;
    float y;
    float width;
    float height;
} mw_hud_rect;

typedef struct mw_hud_weapon_spell_layout {
    mw_hud_rect weapon_box;
    mw_hud_rect spell_box;
    mw_hud_rect name_box;
} mw_hud_weapon_spell_layout;

/* Convert OpenMW's bottom-left layout to top-left PSP pixel coordinates. */
void mw_hud_calculate_weapon_spell_layout(mw_hud_weapon_spell_layout *layout,
                                int screen_width, int screen_height);

#endif
