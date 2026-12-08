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
    bool numberInput = false;
    std::vector<DialogButton> buttons; // empty: a plain notice with OK
};

constexpr size_t maxQueued = 5; // older notices beyond this are dropped

std::deque<Notice> queued;
lv_obj_t *backdrop = nullptr;      // shown notice, or nullptr
lv_obj_t *input = nullptr;         // its number field, if any
lv_obj_t *focusBefore = nullptr;   // focused object when the first notice opened
lv_group_t *groupBefore = nullptr; // and its group

void showFront(void);

void onButton(lv_event_t *e)
{
    const size_t index = (size_t)(uintptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
    Notice notice = queued.front();
    const std::string typed = input ? lv_textarea_get_text(input) : "";
    lv_obj_delete(backdrop);
    backdrop = nullptr;
    input = nullptr;
    queued.pop_front();
    if (!queued.empty()) {
        showFront();
    } else {
        if (groupBefore && focusBefore && lv_obj_is_valid(focusBefore))
            lv_group_focus_obj(focusBefore);
        focusBefore = nullptr;
        groupBefore = nullptr;
    }
    // after closing: the action may well open the next dialog
    if (index < notice.buttons.size() && notice.buttons[index].action)
        notice.buttons[index].action(typed);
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
    lv_obj_set_width(box, LV_PCT(92));
    lv_obj_set_height(box, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(box, LV_PCT(96), LV_PART_MAIN | LV_STATE_DEFAULT);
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

    lv_group_t *group = groupBefore ? groupBefore : lv_group_get_default();
    if (notice.numberInput) {
        input = lv_textarea_create(box);
        lv_obj_set_size(input, LV_PCT(100), LV_SIZE_CONTENT);
        lv_textarea_set_one_line(input, true);
        lv_textarea_set_accepted_chars(input, "0123456789");
        lv_textarea_set_max_length(input, 6);
        lv_obj_t *keypad = lv_keyboard_create(box);
        lv_keyboard_set_mode(keypad, LV_KEYBOARD_MODE_NUMBER);
        lv_keyboard_set_textarea(keypad, input);
        lv_obj_set_size(keypad, LV_PCT(100), 100);
        if (group) {
            lv_group_add_obj(group, input);
            lv_group_remove_obj(keypad);
        }
    }

    lv_obj_t *row = createRow(box);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    std::vector<lv_obj_t *> buttons;
    if (notice.buttons.empty()) {
        buttons.push_back(createButton(row, "OK", 70, onButton, nullptr));
    } else {
        for (size_t i = 0; i < notice.buttons.size(); i++) {
            lv_obj_t *button = createButton(row, notice.buttons[i].label.c_str(), 96, onButton, nullptr);
            lv_obj_set_user_data(button, (void *)(uintptr_t)i);
            buttons.push_back(button);
        }
    }

    // keys and encoders go to the dialog while it is up
    if (group) {
        for (lv_obj_t *button : buttons)
            lv_group_add_obj(group, button);
        lv_group_focus_obj(input ? input : buttons.back());
    }
}

void enqueue(Notice &&notice)
{
    if (notice.buttons.empty() && !queued.empty() && queued.back().buttons.empty() && queued.back().text == notice.text)
        return; // the firmware repeating itself
    if (queued.size() >= maxQueued) {
        // keep the one on screen, drop the oldest waiting one
        queued.erase(queued.begin() + 1);
    }
    queued.push_back(std::move(notice));
    if (backdrop)
        return;
    groupBefore = lv_group_get_default();
    focusBefore = groupBefore ? lv_group_get_focused(groupBefore) : nullptr;
    showFront();
}
} // namespace

void showNotice(const char *title, const char *text, lv_color_t accent)
{
    enqueue(Notice{title, text, accent});
}

void showDialog(const char *title, const char *text, lv_color_t accent, bool numberInput, std::vector<DialogButton> buttons)
{
    enqueue(Notice{title, text, accent, numberInput, std::move(buttons)});
}

} // namespace fwplus

#endif
