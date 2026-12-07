#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

#include "graphics/view/TFT/FwPlusWidgets.h"
#include "images.h"
#include "styles.h"
#include "ui.h"

namespace fwplus
{

lv_obj_t *createToolButton(const char *text, lv_event_cb_t cb, void *userData)
{
    return createMenuButton(lv_obj_get_parent(objects.tools_statistics_button), text, cb, userData);
}

lv_obj_t *createMenuButton(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *userData)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_size(button, LV_PCT(95), 30);
    lv_obj_add_flag(button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_remove_flag(button, LV_OBJ_FLAG_SCROLL_WITH_ARROW);
    add_style_settings_button_style(button);
    lv_obj_set_style_align(button, LV_ALIGN_TOP_MID, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x4db270), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(button, lv_color_hex(0x015114), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_t *label = lv_label_create(button);
    lv_obj_set_size(label, LV_PCT(100), LV_SIZE_CONTENT);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_align(label, LV_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(label, text);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, userData);
    return button;
}

lv_obj_t *createTopPanel(const char *title)
{
    lv_obj_t *top = lv_obj_create(lv_obj_get_parent(objects.top_statistics_panel));
    lv_obj_set_pos(top, LV_PCT(12), 0);
    lv_obj_set_size(top, LV_PCT(80), LV_PCT(10));
    lv_obj_add_flag(top, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(top, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(top, LV_SCROLLBAR_MODE_OFF);
    add_style_top_panel_style(top);
    lv_obj_set_style_align(top, LV_ALIGN_TOP_LEFT, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_t *image = lv_image_create(top);
    lv_obj_set_pos(image, -5, 0);
    lv_obj_set_size(image, 24, 24);
    add_style_top_image_style(image);
    lv_obj_set_style_bg_image_src(image, &img_top_chart_image, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_align(image, LV_ALIGN_LEFT_MID, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_t *label = lv_label_create(top);
    lv_obj_set_pos(label, 25, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_align(label, LV_ALIGN_LEFT_MID, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(label, title);
    return top;
}

lv_obj_t *createContentPanel(void)
{
    lv_obj_t *panel = lv_obj_create(lv_obj_get_parent(objects.tools_statistics_panel));
    lv_obj_set_pos(panel, LV_PCT(12), LV_PCT(10));
    lv_obj_set_size(panel, LV_PCT(88), LV_PCT(90));
    lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(panel, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLL_ELASTIC | LV_OBJ_FLAG_SCROLL_WITH_ARROW));
    lv_obj_set_scroll_dir(panel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_ACTIVE);
    add_style_panel_style(panel);
    lv_obj_set_style_border_width(panel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(panel, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(panel, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(panel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    return panel;
}

lv_obj_t *createBox(lv_obj_t *parent)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box); // no theme style: text color etc. come from the panel
    lv_obj_set_size(box, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_remove_flag(box, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    return box;
}

lv_obj_t *createRow(lv_obj_t *parent)
{
    lv_obj_t *row = createBox(parent);
    lv_obj_set_style_pad_column(row, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return row;
}

lv_obj_t *createButton(lv_obj_t *parent, const char *text, int32_t width, lv_event_cb_t cb, void *userData)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_size(button, width, 30);
    add_style_settings_button_style(button);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x4db270), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_t *label = lv_label_create(button);
    lv_obj_center(label);
    lv_label_set_text(label, text);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, userData);
    return button;
}

lv_obj_t *createTable(lv_obj_t *parent, uint32_t columns, const int32_t *widths, lv_event_cb_t drawCb)
{
    lv_obj_t *table = lv_table_create(parent);
    lv_group_remove_obj(table); // read-only; the panel scrolls, not the table
    lv_obj_set_size(table, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_remove_flag(table, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE));
    add_style_statistics_table_style(table);
    lv_obj_set_style_pad_top(table, 1, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(table, 1, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(table, 3, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(table, 3, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(table, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_table_set_column_count(table, columns);
    // content panel: 88% of the screen less its own padding and the table border
    int32_t left = lv_display_get_horizontal_resolution(nullptr) * 88 / 100 - 12;
    for (uint32_t c = 0; c + 1 < columns; c++) {
        lv_table_set_column_width(table, c, widths[c]);
        left -= widths[c];
    }
    lv_table_set_column_width(table, columns - 1, left);
    if (drawCb) {
        lv_obj_add_event_cb(table, drawCb, LV_EVENT_DRAW_TASK_ADDED, nullptr);
        lv_obj_add_flag(table, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
    }
    return table;
}

lv_obj_t *createLabel(lv_obj_t *parent, const char *text)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_label_set_text(label, text);
    return label;
}

} // namespace fwplus

#endif
