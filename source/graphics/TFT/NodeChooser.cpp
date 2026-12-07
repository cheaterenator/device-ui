#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

#include "graphics/view/TFT/NodeChooser.h"
#include "lv_i18n.h"
#include <algorithm>
#include <cstdio>
#include <string>

namespace fwplus
{

uint32_t fillNodeDropdown(lv_obj_t *dropdown, const NodeStore &store, uint32_t ownNode, uint32_t preferred,
                          std::vector<uint32_t> &choices, size_t limit)
{
    std::vector<const NodeRecord *> others;
    for (const auto &it : store.records())
        if (it.first != ownNode && it.second.hasUser)
            others.push_back(&it.second);
    std::sort(others.begin(), others.end(), [](const NodeRecord *a, const NodeRecord *b) { return a->lastHeard > b->lastHeard; });
    if (others.size() > limit)
        others.resize(limit);

    choices.clear();
    if (ownNode)
        choices.push_back(ownNode);
    for (const NodeRecord *node : others)
        choices.push_back(node->id);
    if (preferred && std::find(choices.begin(), choices.end(), preferred) == choices.end())
        choices.push_back(preferred); // chosen before it dropped off the recent list

    std::string options;
    uint32_t selected = 0;
    for (size_t i = 0; i < choices.size(); i++) {
        char line[64], name[8];
        const NodeRecord *node = store.find(choices[i]);
        nodeShortName(name, sizeof(name), store, choices[i]);
        snprintf(line, sizeof(line), "%s%s  %s", choices[i] == ownNode ? "* " : "", name,
                 node && node->hasUser ? node->user.long_name : "");
        if (i)
            options += '\n';
        options += line;
        if (choices[i] == preferred)
            selected = i;
    }
    lv_dropdown_set_options(dropdown, options.c_str());
    lv_dropdown_set_selected(dropdown, selected);
    return choices.empty() ? 0 : choices[selected];
}

void nodeShortName(char *buf, size_t len, const NodeStore &store, uint32_t id)
{
    const NodeRecord *node = store.find(id);
    if (id == UINT32_MAX)
        snprintf(buf, len, "%s", _("all"));
    else if (node && node->hasUser && node->user.short_name[0])
        snprintf(buf, len, "%s", node->user.short_name);
    else
        snprintf(buf, len, "!%04x", (unsigned)(id & 0xffff));
}

} // namespace fwplus

#endif
