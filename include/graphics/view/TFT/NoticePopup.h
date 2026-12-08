#pragma once

#include "lvgl.h"
#include <functional>
#include <string>
#include <vector>

namespace fwplus
{

// Modal message box over everything else (lv_layer_top), closed with its OK button. Notices arriving
// while one is shown wait in a short queue; the focus returns to where it was once all are closed.
void showNotice(const char *title, const char *text, lv_color_t accent);

struct DialogButton {
    std::string label;
    // called after the dialog closed, with what was typed into its number field (empty without one)
    std::function<void(const std::string &input)> action;
};

// Like showNotice(), with the given buttons instead of OK and, when numberInput, a digits-only field with
// its own keypad (the screen's keyboard lies below lv_layer_top).
void showDialog(const char *title, const char *text, lv_color_t accent, bool numberInput, std::vector<DialogButton> buttons);

} // namespace fwplus
