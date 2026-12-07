#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

// Tools > Node Stats: the LocalStats (and, on fw+ firmware, LocalStatsExtended) telemetry the
// own node and others report, one node at a time, with a button to ask the node for fresh ones.
// Built in code rather than in the EEZ project so the generated screens stay as upstream has them.

#include "graphics/common/ViewController.h"
#include "graphics/view/TFT/TFTView_320x240.h"
#include "images.h"
#include "lv_i18n.h"
#include "styles.h"
#include "ui.h"
#include "util/ILog.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <string>

#define THIS TFTView_320x240::instance()

namespace
{
constexpr size_t maxNodeStats = 64;              // nodes remembered; the stalest one goes first
constexpr uint32_t requestTimeoutMs = 60 * 1000; // stop showing "waiting" after this
constexpr uint32_t refreshPeriodMs = 5 * 1000;   // re-render ages while the panel is shown
constexpr int32_t firstColumnWidth = 118;

void formatAge(char *buf, size_t len, uint32_t tick)
{
    uint32_t secs = lv_tick_elaps(tick) / 1000;
    if (secs < 60)
        snprintf(buf, len, _("%us ago"), (unsigned)secs);
    else if (secs < 3600)
        snprintf(buf, len, _("%um ago"), (unsigned)(secs / 60));
    else if (secs < 86400)
        snprintf(buf, len, _("%uh %um ago"), (unsigned)(secs / 3600), (unsigned)(secs % 3600 / 60));
    else
        snprintf(buf, len, _("%ud %uh ago"), (unsigned)(secs / 86400), (unsigned)(secs % 86400 / 3600));
}

void formatUptime(char *buf, size_t len, uint32_t secs)
{
    if (secs >= 86400)
        snprintf(buf, len, "%ud %uh %um", (unsigned)(secs / 86400), (unsigned)(secs % 86400 / 3600),
                 (unsigned)(secs % 3600 / 60));
    else
        snprintf(buf, len, "%uh %um %us", (unsigned)(secs / 3600), (unsigned)(secs % 3600 / 60), (unsigned)(secs % 60));
}

void formatBytes(char *buf, size_t len, uint32_t bytes)
{
    if (bytes >= 10 * 1024 * 1024)
        snprintf(buf, len, "%u MB", (unsigned)(bytes / (1024 * 1024)));
    else if (bytes >= 10 * 1024)
        snprintf(buf, len, "%u kB", (unsigned)(bytes / 1024));
    else
        snprintf(buf, len, "%u B", (unsigned)bytes);
}

// "free / total" for a memory pair, "-" when the node does not report it
void formatFreeOfTotal(char *buf, size_t len, uint32_t free, uint32_t total)
{
    if (total == 0) {
        snprintf(buf, len, "-");
        return;
    }
    char f[16], t[16];
    formatBytes(f, sizeof(f), free);
    formatBytes(t, sizeof(t), total);
    snprintf(buf, len, "%s / %s", f, t);
}

class TableWriter
{
  public:
    explicit TableWriter(lv_obj_t *table) : table(table) {}

    void row(const char *name, const char *value)
    {
        lv_table_set_cell_value(table, rows, 0, name);
        lv_table_set_cell_value(table, rows, 1, value);
        rows++;
    }

    __attribute__((format(printf, 3, 4))) void rowf(const char *name, const char *fmt, ...)
    {
        char buf[48];
        va_list args;
        va_start(args, fmt);
        vsnprintf(buf, sizeof(buf), fmt, args);
        va_end(args);
        row(name, buf);
    }

    void finish() { lv_table_set_row_count(table, rows ? rows : 1); }

  private:
    lv_obj_t *table;
    uint32_t rows = 0;
};
} // namespace

void TFTView_320x240::nodeStatsInit(void)
{
    GroupGuard guard(defaultPanelGroup);

    // Tools tab entry, appended below "Packet Log" and styled like its siblings
    lv_obj_t *tools = lv_obj_get_parent(objects.tools_statistics_button);
    nodeStatsButton = lv_button_create(tools);
    lv_obj_set_size(nodeStatsButton, LV_PCT(95), 30);
    lv_obj_add_flag(nodeStatsButton, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_remove_flag(nodeStatsButton, LV_OBJ_FLAG_SCROLL_WITH_ARROW);
    add_style_settings_button_style(nodeStatsButton);
    lv_obj_set_style_align(nodeStatsButton, LV_ALIGN_TOP_MID, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(nodeStatsButton, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(nodeStatsButton, lv_color_hex(0x4db270), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(nodeStatsButton, lv_color_hex(0x015114), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_t *label = lv_label_create(nodeStatsButton);
    lv_obj_set_size(label, LV_PCT(100), LV_SIZE_CONTENT);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_align(label, LV_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(label, _("Node Stats"));
    lv_obj_add_event_cb(nodeStatsButton, ui_event_node_stats, LV_EVENT_CLICKED, nullptr);

    // title bar, a copy of the "Packet Statistics" one
    nodeStatsTopPanel = lv_obj_create(lv_obj_get_parent(objects.top_statistics_panel));
    lv_obj_set_pos(nodeStatsTopPanel, LV_PCT(12), 0);
    lv_obj_set_size(nodeStatsTopPanel, LV_PCT(80), LV_PCT(10));
    lv_obj_add_flag(nodeStatsTopPanel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(nodeStatsTopPanel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(nodeStatsTopPanel, LV_SCROLLBAR_MODE_OFF);
    add_style_top_panel_style(nodeStatsTopPanel);
    lv_obj_set_style_align(nodeStatsTopPanel, LV_ALIGN_TOP_LEFT, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_t *image = lv_image_create(nodeStatsTopPanel);
    lv_obj_set_pos(image, -5, 0);
    lv_obj_set_size(image, 24, 24);
    add_style_top_image_style(image);
    lv_obj_set_style_bg_image_src(image, &img_top_chart_image, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_align(image, LV_ALIGN_LEFT_MID, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_t *title = lv_label_create(nodeStatsTopPanel);
    lv_obj_set_pos(title, 25, 0);
    lv_label_set_long_mode(title, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_align(title, LV_ALIGN_LEFT_MID, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(title, _("Node Stats"));

    // content: node chooser + refresh button, then a name/value table
    nodeStatsPanel = lv_obj_create(lv_obj_get_parent(objects.tools_statistics_panel));
    lv_obj_set_pos(nodeStatsPanel, LV_PCT(12), LV_PCT(10));
    lv_obj_set_size(nodeStatsPanel, LV_PCT(88), LV_PCT(90));
    lv_obj_add_flag(nodeStatsPanel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(nodeStatsPanel, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLL_ELASTIC | LV_OBJ_FLAG_SCROLL_WITH_ARROW));
    lv_obj_set_scroll_dir(nodeStatsPanel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(nodeStatsPanel, LV_SCROLLBAR_MODE_ACTIVE);
    add_style_panel_style(nodeStatsPanel);
    lv_obj_set_style_border_width(nodeStatsPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(nodeStatsPanel, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(nodeStatsPanel, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(nodeStatsPanel, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(nodeStatsPanel, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *bar = lv_obj_create(nodeStatsPanel);
    lv_obj_set_size(bar, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(bar, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(bar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(bar, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(bar, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    nodeStatsDropdown = lv_dropdown_create(bar);
    lv_obj_set_height(nodeStatsDropdown, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(nodeStatsDropdown, 1);
    add_style_drop_down_style(nodeStatsDropdown);
    lv_obj_set_style_pad_top(nodeStatsDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(nodeStatsDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_dropdown_set_options(nodeStatsDropdown, "");
    lv_obj_add_event_cb(nodeStatsDropdown, ui_event_node_stats_dropdown, LV_EVENT_VALUE_CHANGED, nullptr);

    nodeStatsRefreshButton = lv_button_create(bar);
    lv_obj_set_size(nodeStatsRefreshButton, 80, 30);
    add_style_settings_button_style(nodeStatsRefreshButton);
    lv_obj_set_style_shadow_width(nodeStatsRefreshButton, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(nodeStatsRefreshButton, lv_color_hex(0x4db270), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_t *refresh = lv_label_create(nodeStatsRefreshButton);
    lv_obj_center(refresh);
    lv_label_set_text(refresh, _("Refresh"));
    lv_obj_add_event_cb(nodeStatsRefreshButton, ui_event_node_stats_refresh, LV_EVENT_CLICKED, nullptr);

    nodeStatsTable = lv_table_create(nodeStatsPanel);
    lv_group_remove_obj(nodeStatsTable); // read-only; the panel scrolls, not the table
    lv_obj_set_size(nodeStatsTable, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_remove_flag(nodeStatsTable, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE));
    add_style_statistics_table_style(nodeStatsTable);
    lv_obj_set_style_pad_top(nodeStatsTable, 1, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(nodeStatsTable, 1, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(nodeStatsTable, 3, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(nodeStatsTable, 3, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(nodeStatsTable, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_table_set_column_count(nodeStatsTable, 2);
    lv_table_set_column_width(nodeStatsTable, 0, firstColumnWidth);
    lv_table_set_column_width(nodeStatsTable, 1,
                              lv_display_get_horizontal_resolution(nullptr) * 88 / 100 - firstColumnWidth - 12);
    // same zebra rows as the packet statistics table
    lv_obj_add_event_cb(nodeStatsTable, ui_event_statistics_table, LV_EVENT_DRAW_TASK_ADDED, nullptr);
    lv_obj_add_flag(nodeStatsTable, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);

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
        formatAge(buf, sizeof(buf), entry->statsTick);
        t.row(_("Local stats"), buf);
        formatUptime(buf, sizeof(buf), s.uptime_seconds);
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
        formatAge(buf, sizeof(buf), entry->extendedTick);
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
