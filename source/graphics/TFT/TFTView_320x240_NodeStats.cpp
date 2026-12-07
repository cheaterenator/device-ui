#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

// Tools > Node Stats: the LocalStats (and, on fw+ firmware, LocalStatsExtended) telemetry the
// own node and others report, one node at a time, with a button to ask the node for fresh ones.

#include "graphics/common/ViewController.h"
#include "graphics/view/TFT/FwPlusFormat.h"
#include "graphics/view/TFT/FwPlusWidgets.h"
#include "graphics/view/TFT/TFTView_320x240.h"
#include "lv_i18n.h"
#include "styles.h"
#include "ui.h"
#include "util/ILog.h"
#include <algorithm>
#include <cstdio>
#include <string>

#define THIS TFTView_320x240::instance()

namespace
{
constexpr size_t maxNodeStats = 64;              // nodes remembered; the stalest one goes first
constexpr uint32_t requestTimeoutMs = 60 * 1000; // stop showing "waiting" after this
constexpr uint32_t refreshPeriodMs = 5 * 1000;   // re-render ages while the panel is shown
constexpr int32_t firstColumnWidth = 118;
} // namespace

using namespace fwplus;

void TFTView_320x240::nodeStatsInit(void)
{
    GroupGuard guard(defaultPanelGroup);
    nodeStatsButton = createToolButton(_("Node Stats"), ui_event_node_stats, nullptr);
    nodeStatsTopPanel = createTopPanel(_("Node Stats"));
    nodeStatsPanel = createContentPanel();

    // node chooser + refresh button, then a name/value table
    lv_obj_t *bar = createRow(nodeStatsPanel);
    nodeStatsDropdown = lv_dropdown_create(bar);
    lv_obj_set_height(nodeStatsDropdown, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(nodeStatsDropdown, 1);
    add_style_drop_down_style(nodeStatsDropdown);
    lv_obj_set_style_pad_top(nodeStatsDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(nodeStatsDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_dropdown_set_options(nodeStatsDropdown, "");
    lv_obj_add_event_cb(nodeStatsDropdown, ui_event_node_stats_dropdown, LV_EVENT_VALUE_CHANGED, nullptr);
    nodeStatsRefreshButton = createButton(bar, _("Refresh"), 80, ui_event_node_stats_refresh, nullptr);

    const int32_t widths[] = {firstColumnWidth};
    // same zebra rows as the packet statistics table
    nodeStatsTable = createTable(nodeStatsPanel, 2, widths, ui_event_statistics_table);

    lv_timer_create(timer_event_node_stats, refreshPeriodMs, nullptr);
    nodeStatsRender();
}

/**
 * @brief make sure a node that reported stats has an entry, evicting the stalest other one when full
 */
void TFTView_320x240::nodeStatsTouch(NodeId id)
{
    if (nodeStats.count(id) || nodeStats.size() < maxNodeStats) {
        nodeStats[id];
        return;
    }
    auto stalest = nodeStats.end();
    for (auto it = nodeStats.begin(); it != nodeStats.end(); ++it) {
        if (it->first == ownNode || it->first == nodeStatsShown)
            continue;
        if (stalest == nodeStats.end() || lv_tick_elaps(it->second.lastTick) > lv_tick_elaps(stalest->second.lastTick))
            stalest = it;
    }
    if (stalest != nodeStats.end())
        nodeStats.erase(stalest);
    nodeStats[id];
}

void TFTView_320x240::updateLocalStats(uint32_t nodeNum, const meshtastic_LocalStats &stats)
{
    nodeStatsTouch(nodeNum);
    NodeStatsEntry &entry = nodeStats[nodeNum];
    entry.stats = stats;
    entry.statsTick = entry.lastTick = lv_tick_get() | 1; // never 0, which means "none yet"
    if (nodeNum == nodeStatsShown)
        nodeStatsRequestTick = 0;
    nodeStatsRefreshChoices();
    if (nodeNum == nodeStatsShown)
        nodeStatsRender();
}

#ifdef meshtastic_Telemetry_local_stats_extended_tag
void TFTView_320x240::updateLocalStatsExtended(uint32_t nodeNum, const meshtastic_LocalStatsExtended &stats)
{
    nodeStatsTouch(nodeNum);
    NodeStatsEntry &entry = nodeStats[nodeNum];
    entry.extended = stats;
    entry.extendedTick = entry.lastTick = lv_tick_get() | 1;
    if (nodeNum == nodeStatsShown)
        nodeStatsRequestTick = 0;
    nodeStatsRefreshChoices();
    if (nodeNum == nodeStatsShown)
        nodeStatsRender();
}
#endif

/**
 * @brief rebuild the dropdown: own node first, then the others newest report first
 */
void TFTView_320x240::nodeStatsRefreshChoices(void)
{
    if (!nodeStatsDropdown || lv_dropdown_is_open(nodeStatsDropdown))
        return;

    std::vector<NodeId> choices;
    if (ownNode)
        choices.push_back(ownNode);
    for (const auto &it : nodeStats)
        if (it.first != ownNode)
            choices.push_back(it.first);
    std::sort(choices.begin() + (ownNode ? 1 : 0), choices.end(),
              [this](NodeId a, NodeId b) { return lv_tick_elaps(nodeStats[a].lastTick) < lv_tick_elaps(nodeStats[b].lastTick); });
    if (!nodeStatsShown && !choices.empty())
        nodeStatsShown = choices.front();
    if (choices == nodeStatsChoices)
        return;
    nodeStatsChoices = choices;

    std::string options;
    uint32_t selected = 0;
    for (size_t i = 0; i < choices.size(); i++) {
        const NodeRecord *node = nodeRecord(choices[i]);
        char line[64];
        if (node && node->hasUser)
            snprintf(line, sizeof(line), "%s  %s", node->user.short_name, node->user.long_name);
        else
            snprintf(line, sizeof(line), "!%08x", (unsigned)choices[i]);
        if (i)
            options += '\n';
        options += line;
        if (choices[i] == nodeStatsShown)
            selected = i;
    }
    lv_dropdown_set_options(nodeStatsDropdown, options.c_str());
    lv_dropdown_set_selected(nodeStatsDropdown, selected);
}

void TFTView_320x240::nodeStatsRender(void)
{
    if (!nodeStatsTable)
        return;
    TableWriter t(nodeStatsTable);
    char buf[48];

    if (nodeStatsRequestTick && lv_tick_elaps(nodeStatsRequestTick) > requestTimeoutMs)
        nodeStatsRequestTick = 0;
    if (nodeStatsRequestTick)
        t.row(_("Status"), _("Requested..."));

    auto found = nodeStats.find(nodeStatsShown);
    const NodeStatsEntry *entry = found == nodeStats.end() ? nullptr : &found->second;
    if (!entry || !entry->statsTick) {
        t.row(_("Local stats"), _("none yet"));
    } else {
        const meshtastic_LocalStats &s = entry->stats;
        formatTickAge(buf, sizeof(buf), entry->statsTick);
        t.row(_("Local stats"), buf);
        formatDuration(buf, sizeof(buf), s.uptime_seconds);
        t.row(_("Uptime"), buf);
        t.rowf(_("Channel util."), "%.1f %%", s.channel_utilization);
        t.rowf(_("Air util. TX"), "%.1f %%", s.air_util_tx);
        if (s.noise_floor)
            t.rowf(_("Noise floor"), "%d dBm", (int)s.noise_floor);
        t.rowf(_("Nodes online"), "%u / %u", (unsigned)s.num_online_nodes, (unsigned)s.num_total_nodes);
        t.rowf(_("Packets TX"), "%u", (unsigned)s.num_packets_tx);
        t.rowf(_("Packets RX"), "%u", (unsigned)s.num_packets_rx);
        t.rowf(_("RX bad"), "%u", (unsigned)s.num_packets_rx_bad);
        t.rowf(_("RX duplicate"), "%u", (unsigned)s.num_rx_dupe);
        t.rowf(_("Relayed"), "%u", (unsigned)s.num_tx_relay);
        t.rowf(_("Relay canceled"), "%u", (unsigned)s.num_tx_relay_canceled);
        t.rowf(_("TX dropped"), "%u", (unsigned)s.num_tx_dropped);
        formatFreeOfTotal(buf, sizeof(buf), s.heap_free_bytes, s.heap_total_bytes);
        t.row(_("Heap free"), buf);
    }

#ifdef meshtastic_Telemetry_local_stats_extended_tag
    if (!entry || !entry->extendedTick) {
        t.row(_("Extended stats"), _("none yet"));
    } else {
        const meshtastic_LocalStatsExtended &x = entry->extended;
        formatTickAge(buf, sizeof(buf), entry->extendedTick);
        t.row(_("Extended stats"), buf);
        t.rowf(_("CPU"), "%u %%", (unsigned)x.cpu_usage_percent);
        formatFreeOfTotal(buf, sizeof(buf), x.memory_free_cheap, x.memory_total);
        t.row(_("Memory free"), buf);
        if (x.memory_psram_total) {
            formatFreeOfTotal(buf, sizeof(buf), x.memory_psram_free, x.memory_psram_total);
            t.row(_("PSRAM free"), buf);
        }
        if (x.flash_total_bytes) {
            char used[16], total[16];
            formatBytes(used, sizeof(used), x.flash_used_bytes);
            formatBytes(total, sizeof(total), x.flash_total_bytes);
            t.rowf(_("Flash used"), "%s / %s", used, total);
        }
        if (x.wifi_rssi)
            t.rowf(_("Wi-Fi RSSI"), "%d dBm", (int)x.wifi_rssi);
        if (x.wifi_drops)
            t.rowf(_("Wi-Fi drops"), "%u (%s %u)", (unsigned)x.wifi_drops, _("reason"), (unsigned)x.wifi_drop_reason);
        if (x.ble_rssi)
            t.rowf(_("BLE RSSI"), "%d dBm", (int)x.ble_rssi);
    }
#endif
    t.finish();
}

/**
 * @brief ask a node for its stats; the own node answers through the API without using the radio
 */
void TFTView_320x240::nodeStatsRequest(NodeId id)
{
    if (!id)
        return;
    const bool own = id == ownNode;
    const uint8_t ch = own ? 0 : nodeChannel(id);
    const uint8_t hopLimit = own ? 0 : nodeHopLimit(id, 3);
    bool sent = controller->requestTelemetry(id, ch, hopLimit, meshtastic_Telemetry_local_stats_tag);
#ifdef meshtastic_Telemetry_local_stats_extended_tag
    sent = controller->requestTelemetry(id, ch, hopLimit, meshtastic_Telemetry_local_stats_extended_tag) || sent;
#endif
    if (sent) {
        nodeStatsRequestTick = lv_tick_get() | 1;
        nodeStatsRender();
    }
}

void TFTView_320x240::ui_event_node_stats(lv_event_t *e)
{
    THIS->nodeStatsRefreshChoices();
    THIS->ui_set_active(objects.settings_button, THIS->nodeStatsPanel, THIS->nodeStatsTopPanel);
    lv_group_focus_obj(THIS->nodeStatsDropdown);
    // the own node answers locally and at once, so its figures are always fresh on opening
    if (THIS->nodeStatsShown == THIS->ownNode)
        THIS->nodeStatsRequest(THIS->ownNode);
    else
        THIS->nodeStatsRender();
}

void TFTView_320x240::ui_event_node_stats_dropdown(lv_event_t *e)
{
    uint32_t index = lv_dropdown_get_selected(THIS->nodeStatsDropdown);
    if (index >= THIS->nodeStatsChoices.size())
        return;
    THIS->nodeStatsShown = THIS->nodeStatsChoices[index];
    THIS->nodeStatsRequestTick = 0;
    if (THIS->nodeStatsShown == THIS->ownNode)
        THIS->nodeStatsRequest(THIS->ownNode);
    else
        THIS->nodeStatsRender();
}

void TFTView_320x240::ui_event_node_stats_refresh(lv_event_t *e)
{
    THIS->nodeStatsRequest(THIS->nodeStatsShown);
}

void TFTView_320x240::timer_event_node_stats(lv_timer_t *timer)
{
    if (THIS->nodeStatsPanel && !lv_obj_has_flag(THIS->nodeStatsPanel, LV_OBJ_FLAG_HIDDEN)) {
        THIS->nodeStatsRefreshChoices();
        THIS->nodeStatsRender();
    }
}

#endif
