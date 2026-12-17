/* The fixed scene: a label, a button with a label, a bar, an arc and a line chart. No animations,
 * no input, fixed data, so the same LVGL build and config give the same pixels on any host. */
#include "scene.h"

void scene_build(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "LVGL on MSPM0G3519");
    lv_obj_set_pos(title, 4, 2);

    lv_obj_t *btn = lv_button_create(scr);
    lv_obj_set_size(btn, 80, 28);
    lv_obj_set_pos(btn, 4, 24);
    lv_obj_t *bl = lv_label_create(btn);
    lv_label_set_text(bl, "Press me");
    lv_obj_center(bl);

    lv_obj_t *bar = lv_bar_create(scr);
    lv_obj_set_size(bar, 110, 10);
    lv_obj_set_pos(bar, 4, 60);
    lv_bar_set_range(bar, 0, 100);
    lv_bar_set_value(bar, 65, LV_ANIM_OFF);

    lv_obj_t *arc = lv_arc_create(scr);
    lv_obj_set_size(arc, 70, 70);
    lv_obj_set_pos(arc, 160, 24);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, 40);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *chart = lv_chart_create(scr);
    lv_obj_set_size(chart, 110, 52);
    lv_obj_set_pos(chart, 4, 78);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, 8);
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_chart_series_t *s = lv_chart_add_series(chart, lv_palette_main(LV_PALETTE_RED), LV_CHART_AXIS_PRIMARY_Y);
    static const int32_t v[8] = {10, 40, 25, 80, 55, 90, 30, 60};
    for (int i = 0; i < 8; i++) lv_chart_set_next_value(chart, s, v[i]);
    lv_chart_refresh(chart);
}
