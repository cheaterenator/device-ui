#pragma once

#include "lvgl.h"

namespace fwplus
{

// Modal message box over everything else (lv_layer_top), closed with its OK button. Notices arriving
// while one is shown wait in a short queue; the focus returns to where it was once all are closed.
void showNotice(const char *title, const char *text, lv_color_t accent);

} // namespace fwplus
