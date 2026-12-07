#pragma once

// Widgets of the fw+ tool panels (Node Stats, OnDemand), built in code next to the ones the EEZ
// project generates and styled like them, so the generated screens stay as upstream has them.

#include "lvgl.h"
#include <cstdint>

namespace fwplus
{

// button at the end of the Tools tab, styled like its siblings
lv_obj_t *createToolButton(const char *text, lv_event_cb_t cb, void *userData);

// full-width button in a list of such (Tools, Settings), styled like the generated ones
lv_obj_t *createMenuButton(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *userData);

// hidden title bar for a tool panel, a copy of the "Packet Statistics" one
lv_obj_t *createTopPanel(const char *title);

// hidden, vertically scrolling content panel in the place of the packet statistics one
lv_obj_t *createContentPanel(void);

// unstyled full-width container that takes its text color from the panel
lv_obj_t *createBox(lv_obj_t *parent);

// createBox() laying out its children in a row, for controls inside a content panel
lv_obj_t *createRow(lv_obj_t *parent);

// small button with a centered label
lv_obj_t *createButton(lv_obj_t *parent, const char *text, int32_t width, lv_event_cb_t cb, void *userData);

// read-only table with the packet statistics look (zebra rows via drawCb); widths in pixels, the
// last column takes what is left of the content panel's width
lv_obj_t *createTable(lv_obj_t *parent, uint32_t columns, const int32_t *widths, lv_event_cb_t drawCb);

// plain wrapping text line
lv_obj_t *createLabel(lv_obj_t *parent, const char *text);

} // namespace fwplus
