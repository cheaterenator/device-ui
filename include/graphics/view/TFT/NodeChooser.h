#pragma once

#include "graphics/common/NodeStore.h"
#include "lvgl.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace fwplus
{

// Fills `dropdown` with the own node ("* " first) and the named nodes heard most recently (at most
// `limit`), keeping `preferred` in the list and selected when given. `choices` receives the node of
// each entry; returns the selected node (0 when the list is empty).
uint32_t fillNodeDropdown(lv_obj_t *dropdown, const NodeStore &store, uint32_t ownNode, uint32_t preferred,
                          std::vector<uint32_t> &choices, size_t limit = 100);

// short name, or "!abcd" from the node number when it has none
void nodeShortName(char *buf, size_t len, const NodeStore &store, uint32_t id);

} // namespace fwplus
