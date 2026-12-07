#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

#include "graphics/view/TFT/NoticePopup.h"
#include "fonts.h"
#include "graphics/view/TFT/FwPlusWidgets.h"
#include "lv_i18n.h"
#include "styles.h"
#include "ui.h"
#include <deque>
#include <string>

namespace fwplus
{
namespace
{
struct Notice {
    std::string title;
    std::string text;
    lv_color_t accent;
};

constexpr size_t maxQueued = 5; // older notices beyond this are dropped

std::deque<Notice> queued;
lv_obj_t *backdrop = nullptr;      // shown notice, or nullptr
lv_obj_t *focusBefore = nullptr;   // focused object when the first notice opened
lv_group_t *groupBefore = nullptr; // and its group

void showFront(void);

void onOk(lv_event_t *e)
{
    lv_obj_delete(backdrop);
    backdrop = nullptr;
    queued.pop_front();
    if (!queued.empty()) {
        showFront();
        return;
    }
    if (groupBefore && focusBefore && lv_obj_is_valid(focusBefore))
        lv_group_focus_obj(focusBefore);
    focusBefore = nullptr;
    groupBefore = nullptr;
}

void showFront(void)
{
    const Notice &notice = queued.front();

    // dimmed full-screen layer that swallows touches meant for the screen below
    backdrop = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(backdrop);
    lv_obj_set_size(backdrop, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(backdrop, lv_color_black(), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(backdrop, LV_OPA_50, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_add_flag(backdrop, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *box = lv_obj_create(backdrop);
    add_style_panel_style(box);
    lv_obj_set_width(box, LV_PCT(88));
    lv_obj_set_height(box, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(box, LV_PCT(85), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_center(box);
    lv_obj_set_style_border_width(box, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(box, notice.accent, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(box, 7, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(box, 6, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(box, 6, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(box, LV_DIR_VER);

    lv_obj_t *title = createLabel(box, notice.title.c_str());
    lv_obj_set_style_text_color(title, notice.accent, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(title, &ui_font_montserrat_16, LV_PART_MAIN | LV_STATE_DEFAULT);
    createLabel(box, notice.text.c_str());

    lv_obj_t *row = createRow(box);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *ok = createButton(row, "OK", 70, onOk, nullptr);

    // keys and encoders go to the OK button while the notice is up
    lv_group_t *group = groupBefore ? groupBefore : lv_group_get_default();
    if (group) {
        lv_group_add_obj(group, ok);
        lv_group_focus_obj(ok);
    }
}
} // namespace

void showNotice(const char *title, const char *text, lv_color_t accent)
{
    if (!queued.empty() && queued.back().text == text)
        return; // the firmware repeating itself
    if (queued.size() >= maxQueued) {
        // keep the one on screen, drop the oldest waiting one
        queued.erase(queued.begin() + 1);
    }
    queued.push_back(Notice{title, text, accent});
    if (backdrop)
        return;
    groupBefore = lv_group_get_default();
    focusBefore = groupBefore ? lv_group_get_focused(groupBefore) : nullptr;
    showFront();
}

} // namespace fwplus

#endif
