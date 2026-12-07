#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

#include "graphics/view/TFT/OnDemandPanel.h"

#ifdef HAS_FWPLUS_ONDEMAND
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
#include <cstring>
#include <iterator>
#include <string>

using namespace fwplus;

namespace
{
constexpr uint32_t ownTimeoutMs = 5 * 1000;
constexpr uint32_t remoteTimeoutMs = 90 * 1000;
constexpr size_t maxNodeChoices = 100; // most recently heard first
constexpr int32_t firstColumnWidth = 118;

enum : uint8_t { kOwnOnly = 1, kAdmin = 2 };

struct RequestKind {
    meshtastic_OnDemandType type;
    const char *label; // translated when shown
    uint8_t flags;
};

const RequestKind kinds[] = {
    {meshtastic_OnDemandType_REQUEST_PING, "Ping", 0},
    {meshtastic_OnDemandType_REQUEST_PING_ACK, "Ping with ACK", 0},
    {meshtastic_OnDemandType_REQUEST_NODE_STATS, "Node stats", 0},
    {meshtastic_OnDemandType_REQUEST_NODES_ONLINE, "Nodes online", 0},
    {meshtastic_OnDemandType_REQUEST_LAN_STATS, "LAN / MQTT", 0},
    {meshtastic_OnDemandType_REQUEST_PRESENCE, "User presence", 0},
    {meshtastic_OnDemandType_REQUEST_FW_PLUS_VERSION, "fw+ version", 0},
    {meshtastic_OnDemandType_REQUEST_PACKET_RX_HISTORY, "Packets per 10 min", 0},
    {meshtastic_OnDemandType_REQUEST_RX_AVG_TIME, "RX airtime per 10 min", 0},
    {meshtastic_OnDemandType_REQUEST_AIR_ACTIVITY_HISTORY, "Air activity per 10 min", 0},
    {meshtastic_OnDemandType_REQUEST_PORT_COUNTER_HISTORY, "Packets per port", 0},
    {meshtastic_OnDemandType_REQUEST_PACKET_EXCHANGE_HISTORY, "Recent exchanges", 0},
    {meshtastic_OnDemandType_REQUEST_ROUTING_ERRORS, "Routing errors", 0},
    {meshtastic_OnDemandType_REQUEST_FAVORITE_IGNORED_NODES, "Favorite / ignored", kAdmin},
    {meshtastic_OnDemandType_REQUEST_LOCAL_STATS_BROADCAST_CONFIG, "Local stats broadcast", 0},
    {meshtastic_OnDemandType_REQUEST_NODE_STATS_BROADCAST_CONFIG, "Node stats broadcast", 0},
    {meshtastic_OnDemandType_REQUEST_PRESENCE_CONFIG, "Presence sharing", 0},
    {meshtastic_OnDemandType_REQUEST_SNIFFER_STATE, "Sniffer (own node)", kOwnOnly},
};

// broadcast intervals offered by the editors; 0 lets the node pick its default
const uint32_t intervalPresets[] = {0, 1800, 3600, 7200, 10800, 21600, 43200, 86400, 172800, 604800, 2592000};

// answered only for the attached client or an admin key, so sent PKI-encrypted to a remote node
bool needsAdminKey(meshtastic_OnDemandType type)
{
    return type == meshtastic_OnDemandType_REQUEST_FAVORITE_IGNORED_NODES ||
           type == meshtastic_OnDemandType_REQUEST_SET_LOCAL_STATS_BROADCAST_CONFIG ||
           type == meshtastic_OnDemandType_REQUEST_SET_PRESENCE_CONFIG;
}

void formatInterval(char *buf, size_t len, uint32_t secs)
{
    if (secs == 0)
        snprintf(buf, len, "%s", _("default"));
    else if (secs % 86400 == 0)
        snprintf(buf, len, "%u d", (unsigned)(secs / 86400));
    else if (secs % 3600 == 0)
        snprintf(buf, len, "%u h", (unsigned)(secs / 3600));
    else
        snprintf(buf, len, "%u min", (unsigned)(secs / 60));
}

const char *portName(uint32_t port)
{
    switch (port) {
    case 1:
        return "text";
    case 2:
        return "remote hw";
    case 3:
        return "position";
    case 4:
        return "node info";
    case 5:
        return "routing";
    case 6:
        return "admin";
    case 7:
        return "text (zip)";
    case 8:
        return "waypoint";
    case 9:
        return "audio";
    case 10:
        return "detection";
    case 11:
        return "alert";
    case 12:
        return "key verify";
    case 32:
        return "reply";
    case 33:
        return "ip tunnel";
    case 34:
        return "paxcounter";
    case 64:
        return "serial";
    case 65:
        return "store&fwd";
    case 66:
        return "range test";
    case 67:
        return "telemetry";
    case 68:
        return "ZPS";
    case 69:
        return "simulator";
    case 70:
        return "traceroute";
    case 71:
        return "neighbors";
    case 72:
        return "ATAK";
    case 73:
        return "map report";
    case 74:
        return "power stress";
    case 256:
        return "private";
    case 257:
        return "ATAK fwd";
    case 354:
        return "fw+";
    default:
        return nullptr;
    }
}

const char *routingErrorName(uint32_t error)
{
    switch (error) {
    case meshtastic_Routing_Error_NONE:
        return "NONE";
    case meshtastic_Routing_Error_NO_ROUTE:
        return "NO_ROUTE";
    case meshtastic_Routing_Error_GOT_NAK:
        return "GOT_NAK";
    case meshtastic_Routing_Error_TIMEOUT:
        return "TIMEOUT";
    case meshtastic_Routing_Error_NO_INTERFACE:
        return "NO_INTERFACE";
    case meshtastic_Routing_Error_MAX_RETRANSMIT:
        return "MAX_RETRANSMIT";
    case meshtastic_Routing_Error_NO_CHANNEL:
        return "NO_CHANNEL";
    case meshtastic_Routing_Error_TOO_LARGE:
        return "TOO_LARGE";
    case meshtastic_Routing_Error_NO_RESPONSE:
        return "NO_RESPONSE";
    case meshtastic_Routing_Error_DUTY_CYCLE_LIMIT:
        return "DUTY_CYCLE_LIMIT";
    case meshtastic_Routing_Error_BAD_REQUEST:
        return "BAD_REQUEST";
    case meshtastic_Routing_Error_NOT_AUTHORIZED:
        return "NOT_AUTHORIZED";
    case meshtastic_Routing_Error_PKI_FAILED:
        return "PKI_FAILED";
    case meshtastic_Routing_Error_PKI_UNKNOWN_PUBKEY:
        return "PKI_UNKNOWN_PUBKEY";
    case meshtastic_Routing_Error_ADMIN_BAD_SESSION_KEY:
        return "ADMIN_BAD_SESSION_KEY";
    case meshtastic_Routing_Error_ADMIN_PUBLIC_KEY_UNAUTHORIZED:
        return "ADMIN_KEY_UNAUTHORIZED";
    case meshtastic_Routing_Error_RATE_LIMIT_EXCEEDED:
        return "RATE_LIMIT_EXCEEDED";
    case meshtastic_Routing_Error_PKI_SEND_FAIL_PUBLIC_KEY:
        return "PKI_SEND_FAIL_PUBLIC_KEY";
    default:
        return nullptr;
    }
}

const char *yesNo(bool value)
{
    return value ? _("yes") : _("no");
}
} // namespace

void OnDemandPanel::init(void)
{
    GroupGuard guard(view.defaultPanelGroup);
    createToolButton(_("OnDemand"), onOpen, this);
    topPanel = createTopPanel(_("OnDemand"));
    panel = createContentPanel();

    nodeDropdown = lv_dropdown_create(panel);
    lv_obj_set_size(nodeDropdown, LV_PCT(100), LV_SIZE_CONTENT);
    add_style_drop_down_style(nodeDropdown);
    lv_obj_set_style_pad_top(nodeDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(nodeDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_dropdown_set_options(nodeDropdown, "");
    lv_obj_add_event_cb(nodeDropdown, onNodeSelected, LV_EVENT_VALUE_CHANGED, this);

    lv_obj_t *bar = createRow(panel);
    typeDropdown = lv_dropdown_create(bar);
    lv_obj_set_height(typeDropdown, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(typeDropdown, 1);
    add_style_drop_down_style(typeDropdown);
    lv_obj_set_style_pad_top(typeDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(typeDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    std::string options;
    for (const RequestKind &kind : kinds) {
        if (!options.empty())
            options += '\n';
        options += _(kind.label);
    }
    lv_dropdown_set_options(typeDropdown, options.c_str());
    createButton(bar, _("Send"), 64, onSend, this);

    statusLabel = createLabel(panel, "");

    result = createBox(panel);
    lv_obj_set_style_pad_row(result, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(result, LV_FLEX_FLOW_COLUMN);

    lv_timer_create(onTimer, 1000, this);
    updateStatus();
}

void OnDemandPanel::open(void)
{
    refreshNodeChoices();
    view.ui_set_active(objects.settings_button, panel, topPanel);
    lv_group_focus_obj(nodeDropdown);
    updateStatus();
}

/**
 * @brief own node first, then the nodes heard most recently; keeps the chosen node selected
 */
void OnDemandPanel::refreshNodeChoices(void)
{
    if (lv_dropdown_is_open(nodeDropdown))
        return;
    const uint32_t ownNode = view.ownNode;
    if (!target) {
        // start with the node picked in the node list, if any
        target = TFTView_320x240::currentNode ? TFTView_320x240::currentNode : ownNode;
    }

    std::vector<const NodeRecord *> others;
    for (const auto &it : view.nodeStore.records())
        if (it.first != ownNode && it.second.hasUser)
            others.push_back(&it.second);
    std::sort(others.begin(), others.end(), [](const NodeRecord *a, const NodeRecord *b) { return a->lastHeard > b->lastHeard; });
    if (others.size() > maxNodeChoices)
        others.resize(maxNodeChoices);

    nodeChoices.clear();
    if (ownNode)
        nodeChoices.push_back(ownNode);
    for (const NodeRecord *node : others)
        nodeChoices.push_back(node->id);
    if (target && std::find(nodeChoices.begin(), nodeChoices.end(), target) == nodeChoices.end())
        nodeChoices.push_back(target); // chosen before it dropped off the recent list

    std::string options;
    uint32_t selected = 0;
    for (size_t i = 0; i < nodeChoices.size(); i++) {
        char line[64], name[8];
        const NodeRecord *node = view.nodeRecord(nodeChoices[i]);
        nodeName(name, sizeof(name), nodeChoices[i]);
        snprintf(line, sizeof(line), "%s%s  %s", nodeChoices[i] == ownNode ? "* " : "", name,
                 node && node->hasUser ? node->user.long_name : "");
        if (i)
            options += '\n';
        options += line;
        if (nodeChoices[i] == target)
            selected = i;
    }
    lv_dropdown_set_options(nodeDropdown, options.c_str());
    lv_dropdown_set_selected(nodeDropdown, selected);
    if (!nodeChoices.empty())
        target = nodeChoices[selected];
}

void OnDemandPanel::sendSelected(void)
{
    uint32_t index = lv_dropdown_get_selected(typeDropdown);
    if (index >= sizeof(kinds) / sizeof(kinds[0]) || !target)
        return;
    const RequestKind &kind = kinds[index];
    if ((kind.flags & kOwnOnly) && target != view.ownNode) {
        phase = Phase::Failed;
        requestId = 0;
        snprintf(failure, sizeof(failure), "%s", _("only the own node answers this"));
        clearResult();
        updateStatus();
        return;
    }
    meshtastic_OnDemandRequest request = meshtastic_OnDemandRequest_init_zero;
    request.request_type = kind.type;
    send(target, request);
}

void OnDemandPanel::send(uint32_t to, const meshtastic_OnDemandRequest &request)
{
    const bool own = to == view.ownNode;
    const bool usePkc = !own && needsAdminKey(request.request_type) && view.nodeHasKey(to);
    const uint8_t ch = own || usePkc ? 0 : view.nodeChannel(to);
    const uint8_t hopLimit = own ? 0 : view.nodeHopLimit(to, 3);

    // an id from the generator every other device-ui request uses; the entry itself is not needed
    requestId = view.requests.addRequest(to, ResponseHandler::RemoteConfigRequest);
    view.requests.removeRequest(requestId);
    requestTarget = to;
    requestType = request.request_type;
    sentTick = lv_tick_get();
    answerTick = 0;
    failure[0] = '\0';
    segmentsSeen.clear();
    segmentsReceived = 0;
    nodes.clear();
    favorites.clear();
    phase = Phase::Waiting;
    if (!view.controller->sendOnDemand(to, ch, hopLimit, requestId, request, usePkc)) {
        phase = Phase::Failed;
        snprintf(failure, sizeof(failure), "%s", _("could not send"));
    }
    clearResult();
    updateStatus();
}

/**
 * @brief send the SET request for the switches and intervals shown in the editor
 */
void OnDemandPanel::apply(void)
{
    auto switchOn = [](lv_obj_t *sw) { return sw && lv_obj_has_state(sw, LV_STATE_CHECKED); };
    auto interval = [this](int i) {
        uint32_t index = editInterval[i] ? lv_dropdown_get_selected(editInterval[i]) : 0;
        return index < editIntervalValues[i].size() ? editIntervalValues[i][index] : 0;
    };

    meshtastic_OnDemandRequest request = meshtastic_OnDemandRequest_init_zero;
    switch (editorType) {
    case meshtastic_OnDemandType_RESPONSE_NODE_STATS_BROADCAST_CONFIG:
        request.request_type = meshtastic_OnDemandType_REQUEST_SET_NODE_STATS_BROADCAST_CONFIG;
        request.has_node_stats_broadcast_config = true;
        request.node_stats_broadcast_config.enabled = switchOn(editSwitch[0]);
        request.node_stats_broadcast_config.interval_secs = interval(0);
        break;
    case meshtastic_OnDemandType_RESPONSE_LOCAL_STATS_BROADCAST_CONFIG:
        request.request_type = meshtastic_OnDemandType_REQUEST_SET_LOCAL_STATS_BROADCAST_CONFIG;
        request.has_local_stats_broadcast_config = true;
        request.local_stats_broadcast_config.local_stats_enabled = switchOn(editSwitch[0]);
        request.local_stats_broadcast_config.local_stats_interval_secs = interval(0);
        request.local_stats_broadcast_config.local_stats_extended_enabled = switchOn(editSwitch[1]);
        request.local_stats_broadcast_config.local_stats_extended_interval_secs = interval(1);
        break;
    case meshtastic_OnDemandType_RESPONSE_PRESENCE_CONFIG:
        request.request_type = meshtastic_OnDemandType_REQUEST_SET_PRESENCE_CONFIG;
        request.has_presence_config = true;
        request.presence_config.enabled = switchOn(editSwitch[0]);
        break;
    case meshtastic_OnDemandType_RESPONSE_SNIFFER_STATE:
        request.request_type = switchOn(editSwitch[0]) ? meshtastic_OnDemandType_REQUEST_SNIFFER_ENABLE
                                                       : meshtastic_OnDemandType_REQUEST_SNIFFER_DISABLE;
        break;
    default:
        return;
    }
    // to the node whose config is shown; its answer is that config as it now stands
    send(requestTarget, request);
}

void OnDemandPanel::handleOnDemand(const meshtastic_MeshPacket &p, const meshtastic_OnDemand &onDemand)
{
    // unsolicited broadcasts (presence, node stats) and answers to someone else's requests
    if (onDemand.which_variant != meshtastic_OnDemand_response_tag || !requestId || p.decoded.request_id != requestId)
        return;
    const meshtastic_OnDemandResponse &r = onDemand.variant.response;
    if (!answerTick)
        answerTick = lv_tick_get() | 1;

    if (r.response_type == meshtastic_OnDemandType_UNKNOWN_TYPE) {
        phase = Phase::Failed;
        snprintf(failure, sizeof(failure), "%s", _("the node's firmware does not know this request"));
        clearResult();
        updateStatus();
        return;
    }
    phase = Phase::Answered;

    // collect the packets of a split answer; a repeated one is counted once
    bool fresh = true;
    if (onDemand.has_packet_total && onDemand.packet_total > 0) {
        if (segmentsSeen.size() != onDemand.packet_total)
            segmentsSeen.assign(onDemand.packet_total, false);
        uint32_t index = onDemand.has_packet_index && onDemand.packet_index > 0 ? onDemand.packet_index - 1 : 0;
        if (index < segmentsSeen.size()) {
            fresh = !segmentsSeen[index];
            if (fresh) {
                segmentsSeen[index] = true;
                segmentsReceived++;
            }
        }
    }
    if (fresh && r.which_response_data == meshtastic_OnDemandResponse_node_list_tag) {
        const auto &list = r.response_data.node_list;
        nodes.insert(nodes.end(), list.node_list, list.node_list + list.node_list_count);
    } else if (fresh && r.which_response_data == meshtastic_OnDemandResponse_favorite_ignored_list_tag) {
        const auto &list = r.response_data.favorite_ignored_list;
        favorites.insert(favorites.end(), list.nodes, list.nodes + list.nodes_count);
    }

    render(p, r);
    updateStatus();
}

bool OnDemandPanel::handleRouting(uint32_t from, uint32_t id, const meshtastic_Routing &routing)
{
    if (!requestId || id != requestId)
        return false;
    if (routing.which_variant != meshtastic_Routing_error_reason_tag)
        return true;
    if (routing.error_reason == meshtastic_Routing_Error_NONE) {
        // an ACK from the node itself; our own node's implicit ACK only says it went out
        if (from == requestTarget && from != view.ownNode && phase == Phase::Waiting)
            phase = Phase::Acked;
    } else if (phase != Phase::Answered) {
        phase = Phase::Failed;
        const char *name = routingErrorName(routing.error_reason);
        if (name)
            snprintf(failure, sizeof(failure), "%s", name);
        else
            snprintf(failure, sizeof(failure), "routing error %d", (int)routing.error_reason);
    }
    updateStatus();
    return true;
}

void OnDemandPanel::updateStatus(void)
{
    if (!statusLabel)
        return;
    char buf[96];
    const uint32_t waited = lv_tick_elaps(sentTick) / 1000;
    switch (phase) {
    case Phase::Idle:
        snprintf(buf, sizeof(buf), "%s", _("Choose a node and a request, then Send."));
        break;
    case Phase::Waiting:
        snprintf(buf, sizeof(buf), _("Waiting for the answer... %us"), (unsigned)waited);
        break;
    case Phase::Acked:
        snprintf(buf, sizeof(buf), _("Delivered, waiting for the answer... %us"), (unsigned)waited);
        break;
    case Phase::Answered: {
        uint32_t ms = answerTick - sentTick;
        int n = snprintf(buf, sizeof(buf), _("Answer after %u.%u s"), (unsigned)(ms / 1000), (unsigned)(ms % 1000 / 100));
        if (segmentsSeen.size() > 1 && n > 0 && (size_t)n < sizeof(buf))
            snprintf(buf + n, sizeof(buf) - n, _(" (%u of %u packets)"), (unsigned)segmentsReceived,
                     (unsigned)segmentsSeen.size());
        break;
    }
    case Phase::Failed:
        snprintf(buf, sizeof(buf), _("Failed: %s"), failure);
        break;
    case Phase::TimedOut:
        if (requestType == meshtastic_OnDemandType_REQUEST_NODES_ONLINE)
            snprintf(buf, sizeof(buf), "%s", _("No answer. Older fw+ nodes send none when no node is online."));
        else
            snprintf(buf, sizeof(buf), "%s", _("No answer."));
        break;
    }
    lv_label_set_text(statusLabel, buf);
}

void OnDemandPanel::clearResult(void)
{
    lv_obj_clean(result);
    editorType = meshtastic_OnDemandType_UNKNOWN_TYPE;
    editSwitch[0] = editSwitch[1] = nullptr;
    editInterval[0] = editInterval[1] = nullptr;
    editIntervalValues[0].clear();
    editIntervalValues[1].clear();
}

lv_obj_t *OnDemandPanel::table(uint32_t columns, const int32_t *widths)
{
    return createTable(result, columns, widths, TFTView_320x240::ui_event_statistics_table);
}

void OnDemandPanel::nodeName(char *buf, size_t len, uint32_t id) const
{
    const NodeRecord *node = view.nodeRecord(id);
    if (id == UINT32_MAX)
        snprintf(buf, len, "%s", _("all"));
    else if (node && node->hasUser && node->user.short_name[0])
        snprintf(buf, len, "%s", node->user.short_name);
    else
        snprintf(buf, len, "!%04x", (unsigned)(id & 0xffff));
}

void OnDemandPanel::render(const meshtastic_MeshPacket &p, const meshtastic_OnDemandResponse &r)
{
    GroupGuard guard(view.defaultPanelGroup);
    clearResult();
    const auto &d = r.response_data;
    switch (r.which_response_data) {
    case meshtastic_OnDemandResponse_ping_tag:
        renderPing(p, d.ping);
        break;
    case meshtastic_OnDemandResponse_node_stats_tag:
        renderNodeStats(d.node_stats);
        break;
    case meshtastic_OnDemandResponse_node_list_tag:
        renderNodes();
        break;
    case meshtastic_OnDemandResponse_favorite_ignored_list_tag:
        renderFavorites();
        break;
    case meshtastic_OnDemandResponse_lan_stats_tag:
        renderLan(d.lan_stats);
        break;
    case meshtastic_OnDemandResponse_presence_tag:
        renderPresence(d.presence);
        break;
    case meshtastic_OnDemandResponse_fw_plus_version_tag: {
        const int32_t widths[] = {firstColumnWidth};
        TableWriter t(table(2, widths));
        t.rowf(_("fw+ version"), "%u", (unsigned)d.fw_plus_version.version_number);
        t.finish();
        break;
    }
    case meshtastic_OnDemandResponse_rx_packet_history_tag: {
        const uint32_t *series[] = {d.rx_packet_history.rx_packet_history};
        renderWindows(series, 1, d.rx_packet_history.rx_packet_history_count, _("packets"));
        break;
    }
    case meshtastic_OnDemandResponse_rx_avg_time_history_tag: {
        const uint32_t *series[] = {d.rx_avg_time_history.rx_avg_history};
        renderWindows(series, 1, d.rx_avg_time_history.rx_avg_history_count, "ms");
        break;
    }
    case meshtastic_OnDemandResponse_air_activity_history_tag: {
        const auto &h = d.air_activity_history;
        uint32_t tx[10], rx[10], bad[10];
        uint32_t n = std::min<uint32_t>(h.air_activity_history_count, 10);
        for (uint32_t i = 0; i < n; i++) {
            tx[i] = h.air_activity_history[i].tx_time;
            rx[i] = h.air_activity_history[i].rx_time;
            bad[i] = h.air_activity_history[i].rxBad_time;
        }
        const uint32_t *series[] = {tx, rx, bad};
        renderWindows(series, 3, n, "ms");
        break;
    }
    case meshtastic_OnDemandResponse_port_counter_history_tag:
        renderPortCounters(d.port_counter_history);
        break;
    case meshtastic_OnDemandResponse_exchange_packet_log_tag:
        renderExchanges(d.exchange_packet_log);
        break;
    case meshtastic_OnDemandResponse_routing_errors_tag:
        renderRoutingErrors(d.routing_errors);
        break;
    case meshtastic_OnDemandResponse_local_stats_broadcast_config_tag:
    case meshtastic_OnDemandResponse_node_stats_broadcast_config_tag:
    case meshtastic_OnDemandResponse_presence_config_tag:
    case meshtastic_OnDemandResponse_sniffer_state_tag:
        renderConfigEditor(r.response_type, r);
        break;
    default:
        createLabel(result, _("Answer without data."));
        break;
    }
}

void OnDemandPanel::renderPing(const meshtastic_MeshPacket &p, const meshtastic_Ping &ping)
{
    const int32_t widths[] = {firstColumnWidth};
    TableWriter t(table(2, widths));
    const uint32_t ms = answerTick - sentTick;
    t.rowf(_("Round trip"), "%u.%u s", (unsigned)(ms / 1000), (unsigned)(ms % 1000 / 100));
    if (ping.has_hop_count)
        t.rowf(_("Hops there"), "%u", (unsigned)ping.hop_count);
    if (ping.has_rx_rssi || ping.has_snr)
        t.rowf(_("Heard there"), "%d dBm, %.1f dB", (int)ping.rx_rssi, ping.snr);
    if (p.hop_start > 0)
        t.rowf(_("Hops back"), "%u", (unsigned)(p.hop_start - p.hop_limit));
    if (p.hop_start > 0 && p.hop_start == p.hop_limit && (p.rx_rssi || p.rx_snr))
        t.rowf(_("Heard here"), "%d dBm, %.1f dB", (int)p.rx_rssi, p.rx_snr);
    t.finish();
}

void OnDemandPanel::renderNodeStats(const meshtastic_NodeStats &s)
{
    const int32_t widths[] = {firstColumnWidth};
    TableWriter t(table(2, widths));
    char buf[48];
    if (s.has_firmware_version)
        t.row(_("Firmware"), s.firmware_version);
    if (s.has_fw_plus_version)
        t.rowf(_("fw+ version"), "%u", (unsigned)s.fw_plus_version);
    if (s.has_uptime_seconds) {
        formatDuration(buf, sizeof(buf), s.uptime_seconds);
        t.row(_("Uptime"), buf);
    }
    if (s.has_reboots)
        t.rowf(_("Reboots"), "%u", (unsigned)s.reboots);
    if (s.has_battery_level && s.battery_level > 100)
        t.row(_("Battery"), _("powered"));
    else if (s.has_battery_level)
        t.rowf(_("Battery"), "%u %%", (unsigned)s.battery_level);
    if (s.has_voltage)
        t.rowf(_("Voltage"), "%.2f V", s.voltage);
    if (s.has_channel_utilization)
        t.rowf(_("Channel util."), "%.1f %%", s.channel_utilization);
    if (s.has_air_util_tx)
        t.rowf(_("Air util. TX"), "%.1f %%", s.air_util_tx);
    if (s.has_num_online_nodes || s.has_num_total_nodes)
        t.rowf(_("Nodes online"), "%u / %u", (unsigned)s.num_online_nodes, (unsigned)s.num_total_nodes);
    if (s.has_num_packets_tx)
        t.rowf(_("Packets TX"), "%u", (unsigned)s.num_packets_tx);
    if (s.has_num_packets_rx)
        t.rowf(_("Packets RX"), "%u", (unsigned)s.num_packets_rx);
    if (s.has_num_packets_rx_bad)
        t.rowf(_("RX bad"), "%u", (unsigned)s.num_packets_rx_bad);
    if (s.has_num_rx_dupe)
        t.rowf(_("RX duplicate"), "%u", (unsigned)s.num_rx_dupe);
    if (s.has_num_tx_relay)
        t.rowf(_("Relayed"), "%u", (unsigned)s.num_tx_relay);
    if (s.has_num_tx_relay_canceled)
        t.rowf(_("Relay canceled"), "%u", (unsigned)s.num_tx_relay_canceled);
    if (s.has_flood_counter)
        t.rowf(_("Flood routed"), "%u", (unsigned)s.flood_counter);
    if (s.has_nexthop_counter)
        t.rowf(_("Next-hop routed"), "%u", (unsigned)s.nexthop_counter);
    if (s.has_blocked_by_hoplimit)
        t.rowf(_("Hop limit drops"), "%u", (unsigned)s.blocked_by_hoplimit);
    if (s.has_rx_total_bytes) {
        formatBytes(buf, sizeof(buf), s.rx_total_bytes);
        t.row(_("RX bytes"), buf);
    }
    if (s.has_tx_total_bytes) {
        formatBytes(buf, sizeof(buf), s.tx_total_bytes);
        t.row(_("TX bytes"), buf);
    }
    if (s.has_cpu_usage_percent)
        t.rowf(_("CPU"), "%u %%", (unsigned)s.cpu_usage_percent);
    if (s.has_memory_total) {
        formatFreeOfTotal(buf, sizeof(buf), s.memory_free_cheap, s.memory_total);
        t.row(_("Memory free"), buf);
    }
    if (s.has_memory_psram_total && s.memory_psram_total) {
        formatFreeOfTotal(buf, sizeof(buf), s.memory_psram_free, s.memory_psram_total);
        t.row(_("PSRAM free"), buf);
    }
    if (s.has_flash_total_bytes && s.flash_total_bytes) {
        char used[16], total[16];
        formatBytes(used, sizeof(used), s.flash_used_bytes);
        formatBytes(total, sizeof(total), s.flash_total_bytes);
        t.rowf(_("Flash used"), "%s / %s", used, total);
    }
    const float volts[] = {s.ch1_voltage, s.ch2_voltage, s.ch3_voltage};
    const float amps[] = {s.ch1_current, s.ch2_current, s.ch3_current};
    const bool hasPower[] = {s.has_ch1_voltage || s.has_ch1_current, s.has_ch2_voltage || s.has_ch2_current,
                             s.has_ch3_voltage || s.has_ch3_current};
    for (int i = 0; i < 3; i++) {
        if (hasPower[i]) {
            char name[24];
            snprintf(name, sizeof(name), _("Power ch%d"), i + 1);
            t.rowf(name, "%.2f V, %.0f mA", volts[i], amps[i]);
        }
    }
    if (s.has_wifi_rssi)
        t.rowf(_("Wi-Fi RSSI"), "%d dBm", (int)s.wifi_rssi);
    if (s.has_wifi_drops)
        t.rowf(_("Wi-Fi drops"), "%u (%s %u)", (unsigned)s.wifi_drops, _("reason"), (unsigned)s.wifi_drop_reason);
    if (s.has_ble_rssi)
        t.rowf(_("BLE RSSI"), "%d dBm", (int)s.ble_rssi);
    if (!t.count())
        t.row(_("Node stats"), _("empty"));
    t.finish();
}

void OnDemandPanel::renderNodes(void)
{
    if (nodes.empty()) {
        createLabel(result, _("No nodes online."));
        return;
    }
    std::vector<meshtastic_NodeEntry> sorted(nodes);
    std::sort(sorted.begin(), sorted.end(), [](const meshtastic_NodeEntry &a, const meshtastic_NodeEntry &b) {
        return a.hops != b.hops ? a.hops < b.hops : a.last_heard < b.last_heard;
    });
    const int32_t widths[] = {62, 92, 62};
    TableWriter t(table(4, widths));
    t.row(_("Node"), _("Heard"), _("SNR"), _("Hops"));
    for (const auto &n : sorted) {
        char name[8], heard[24], snr[16], hops[8];
        if (n.short_name[0])
            snprintf(name, sizeof(name), "%s", n.short_name);
        else
            nodeName(name, sizeof(name), n.node_id);
        formatSecsAgo(heard, sizeof(heard), n.last_heard);
        if (n.hops == 0)
            snprintf(snr, sizeof(snr), "%.1f", n.snr);
        else
            snprintf(snr, sizeof(snr), "-");
        snprintf(hops, sizeof(hops), "%u", (unsigned)n.hops);
        t.row(name, heard, snr, hops);
    }
    t.finish();
}

void OnDemandPanel::renderFavorites(void)
{
    if (favorites.empty()) {
        createLabel(result, _("No favorite or ignored nodes."));
        return;
    }
    const int32_t widths[] = {150, 60};
    TableWriter t(table(3, widths));
    t.row(_("Node"), _("Favorite"), _("Ignored"));
    for (const auto &f : favorites) {
        char name[48], shortName[8];
        const NodeRecord *node = view.nodeRecord(f.node_id);
        nodeName(shortName, sizeof(shortName), f.node_id);
        snprintf(name, sizeof(name), "%s %s", shortName, node && node->hasUser ? node->user.long_name : "");
        t.row(name, f.favorite ? LV_SYMBOL_OK : "", f.ignored ? LV_SYMBOL_OK : "");
    }
    t.finish();
}

void OnDemandPanel::renderLan(const meshtastic_LanStats &lan)
{
    const int32_t widths[] = {firstColumnWidth};
    TableWriter t(table(2, widths));
    const char *link = lan.link == meshtastic_LanStats_Link_WIFI       ? "Wi-Fi"
                       : lan.link == meshtastic_LanStats_Link_ETHERNET ? "Ethernet"
                                                                       : _("none");
    t.row(_("Link"), link);
    if (lan.has_ip_address)
        t.rowf(_("IP address"), "%u.%u.%u.%u", (unsigned)(lan.ip_address & 0xff), (unsigned)(lan.ip_address >> 8 & 0xff),
               (unsigned)(lan.ip_address >> 16 & 0xff), (unsigned)(lan.ip_address >> 24));
    t.row(_("UDP multicast"), yesNo(lan.udp_enabled));
    t.row(_("MQTT enabled"), yesNo(lan.mqtt_enabled));
    t.row(_("MQTT connected"), yesNo(lan.mqtt_connected));
    t.finish();
}

void OnDemandPanel::renderPresence(const meshtastic_Presence &presence)
{
    const int32_t widths[] = {firstColumnWidth};
    TableWriter t(table(2, widths));
    const char *state = presence.state == meshtastic_Presence_State_ONLINE    ? _("online")
                        : presence.state == meshtastic_Presence_State_OFFLINE ? _("offline")
                                                                              : _("not shared");
    t.row(_("User"), state);
    if (presence.has_secs_since_change) {
        char buf[32];
        formatDuration(buf, sizeof(buf), presence.secs_since_change);
        t.row(_("For"), buf);
    }
    t.finish();
}

void OnDemandPanel::renderPortCounters(const meshtastic_PortCountersHistory &h)
{
    if (!h.port_counter_history_count) {
        createLabel(result, _("No packets counted yet."));
        return;
    }
    std::vector<meshtastic_PortCounterEntry> entries(h.port_counter_history,
                                                     h.port_counter_history + h.port_counter_history_count);
    std::sort(entries.begin(), entries.end(),
              [](const meshtastic_PortCounterEntry &a, const meshtastic_PortCounterEntry &b) { return a.count > b.count; });
    const int32_t widths[] = {firstColumnWidth + 30};
    TableWriter t(table(2, widths));
    t.row(_("Port"), _("Packets"));
    for (const auto &e : entries) {
        char port[24], count[16];
        const char *name = portName(e.port);
        if (name)
            snprintf(port, sizeof(port), "%s", name);
        else
            snprintf(port, sizeof(port), "%u", (unsigned)e.port);
        snprintf(count, sizeof(count), "%u", (unsigned)e.count);
        t.row(port, count);
    }
    t.finish();
}

void OnDemandPanel::renderExchanges(const meshtastic_ExchangeList &list)
{
    const int32_t widths[] = {70, 70};
    TableWriter t(table(3, widths));
    t.row(_("From"), _("To"), _("Port"));
    for (pb_size_t i = 0; i < list.exchange_list_count; i++) {
        const auto &e = list.exchange_list[i];
        if (!e.from_node && !e.to_node && !e.port_num)
            continue; // unused slot
        char from[8], to[8], port[16];
        nodeName(from, sizeof(from), e.from_node);
        nodeName(to, sizeof(to), e.to_node);
        const char *name = portName(e.port_num);
        if (name)
            snprintf(port, sizeof(port), "%s", name);
        else
            snprintf(port, sizeof(port), "%u", (unsigned)e.port_num);
        t.row(from, to, port);
    }
    if (t.count() == 1) {
        lv_obj_delete(lv_obj_get_child(result, 0));
        createLabel(result, _("No exchanges recorded yet."));
        return;
    }
    t.finish();
}

void OnDemandPanel::renderRoutingErrors(const meshtastic_RoutingErrorsHistory &h)
{
    const int32_t widths[] = {firstColumnWidth + 60};
    TableWriter t(table(2, widths));
    t.row(_("Error"), _("Count"));
    for (pb_size_t i = 0; i < h.routing_errors_count; i++) {
        const auto &e = h.routing_errors[i];
        if (!e.counter || e.num == meshtastic_Routing_Error_NONE)
            continue;
        char error[32], count[16];
        const char *name = routingErrorName(e.num);
        if (name)
            snprintf(error, sizeof(error), "%s", name);
        else
            snprintf(error, sizeof(error), "%u", (unsigned)e.num);
        snprintf(count, sizeof(count), "%u", (unsigned)e.counter);
        t.row(error, count);
    }
    if (t.count() == 1) {
        lv_obj_delete(lv_obj_get_child(result, 0));
        createLabel(result, _("No routing errors."));
        return;
    }
    t.finish();
}

/**
 * @brief bar chart of 10-minute windows, oldest on the left; several series stand side by side per window
 */
void OnDemandPanel::renderWindows(const uint32_t *const *series, uint32_t seriesCount, uint32_t windows, const char *unit)
{
    if (!windows) {
        createLabel(result, _("No history yet."));
        return;
    }
    static const lv_palette_t palette[] = {LV_PALETTE_GREEN, LV_PALETTE_BLUE, LV_PALETTE_RED};
    uint32_t maxValue = 0, last = 0;
    uint64_t total = 0;
    for (uint32_t s = 0; s < seriesCount; s++)
        for (uint32_t i = 0; i < windows; i++) {
            maxValue = std::max(maxValue, series[s][i]);
            total += series[s][i];
        }
    for (uint32_t s = 0; s < seriesCount; s++)
        last += series[s][windows - 1];

    const int32_t height = 90;
    const int32_t width = lv_display_get_horizontal_resolution(nullptr) * 88 / 100 - 12;
    const int32_t groupGap = seriesCount > 1 ? 3 : 0; // extra space between the windows of several series
    const int32_t barWidth =
        std::max<int32_t>(1, (width - groupGap * (int32_t)(windows - 1)) / (int32_t)(windows * seriesCount) - 1);

    lv_obj_t *chart = createBox(result);
    lv_obj_set_height(chart, height + 6);
    lv_obj_set_style_border_width(chart, 1, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(chart, lv_palette_main(LV_PALETTE_GREY), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_side(chart, LV_BORDER_SIDE_BOTTOM, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(chart, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(chart, 1, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(chart, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(chart, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    for (uint32_t i = 0; i < windows; i++) {
        for (uint32_t s = 0; s < seriesCount; s++) {
            uint32_t value = series[s][i];
            int32_t h = maxValue ? (int32_t)((uint64_t)value * height / maxValue) : 0;
            if (value && h < 1)
                h = 1;
            lv_obj_t *bar = lv_obj_create(chart);
            lv_obj_remove_style_all(bar);
            lv_obj_remove_flag(bar, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_size(bar, barWidth, h);
            lv_obj_set_style_bg_color(bar, lv_palette_main(palette[s % 3]), LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
            if (groupGap && s + 1 == seriesCount && i + 1 < windows)
                lv_obj_set_style_margin_right(bar, groupGap, LV_PART_MAIN | LV_STATE_DEFAULT);
        }
    }

    if (seriesCount == 3) {
        // legend of the air activity chart, in the bars' colors
        lv_obj_t *legend = createRow(result);
        const char *names[] = {"TX", "RX", _("RX bad")};
        for (uint32_t s = 0; s < 3; s++) {
            lv_obj_t *label = lv_label_create(legend);
            lv_label_set_text(label, names[s]);
            lv_obj_set_style_text_color(label, lv_palette_main(palette[s]), LV_PART_MAIN | LV_STATE_DEFAULT);
        }
    }

    char span[24];
    const uint32_t minutes = windows * 10;
    if (minutes >= 60)
        snprintf(span, sizeof(span), "%u h %02u min", (unsigned)(minutes / 60), (unsigned)(minutes % 60));
    else
        snprintf(span, sizeof(span), "%u min", (unsigned)minutes);
    const int32_t widths[] = {firstColumnWidth};
    TableWriter t(table(2, widths));
    t.row(_("Span"), span);
    t.rowf(_("Highest bar"), "%u %s", (unsigned)maxValue, unit);
    t.rowf(_("Last 10 min"), "%u %s", (unsigned)last, unit);
    if (seriesCount == 1 && strcmp(unit, "ms") != 0)
        t.rowf(_("Total"), "%u %s", (unsigned)total, unit);
    t.finish();
}

lv_obj_t *OnDemandPanel::addSwitchRow(const char *text, bool on)
{
    lv_obj_t *row = createRow(result);
    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, text);
    lv_obj_set_flex_grow(label, 1);
    lv_obj_t *sw = lv_switch_create(row);
    lv_obj_set_size(sw, 44, 22);
    if (on)
        lv_obj_add_state(sw, LV_STATE_CHECKED);
    return sw;
}

lv_obj_t *OnDemandPanel::addIntervalRow(const char *text, uint32_t secs, std::vector<uint32_t> &values)
{
    lv_obj_t *row = createRow(result);
    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, text);
    lv_obj_set_flex_grow(label, 1);
    lv_obj_t *dropdown = lv_dropdown_create(row);
    lv_obj_set_size(dropdown, 100, LV_SIZE_CONTENT);
    add_style_drop_down_style(dropdown);
    lv_obj_set_style_pad_top(dropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(dropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);

    values.assign(std::begin(intervalPresets), std::end(intervalPresets));
    if (std::find(values.begin(), values.end(), secs) == values.end())
        values.push_back(secs); // the node's own value, kept selectable
    std::string options;
    uint32_t selected = 0;
    for (size_t i = 0; i < values.size(); i++) {
        char buf[24];
        formatInterval(buf, sizeof(buf), values[i]);
        if (i)
            options += '\n';
        options += buf;
        if (values[i] == secs)
            selected = i;
    }
    lv_dropdown_set_options(dropdown, options.c_str());
    lv_dropdown_set_selected(dropdown, selected);
    return dropdown;
}

void OnDemandPanel::renderConfigEditor(meshtastic_OnDemandType type, const meshtastic_OnDemandResponse &r)
{
    editorType = type;
    const auto &d = r.response_data;
    switch (r.which_response_data) {
    case meshtastic_OnDemandResponse_node_stats_broadcast_config_tag:
        editSwitch[0] = addSwitchRow(_("Node stats broadcast"), d.node_stats_broadcast_config.enabled);
        editInterval[0] = addIntervalRow(_("Every"), d.node_stats_broadcast_config.interval_secs, editIntervalValues[0]);
        break;
    case meshtastic_OnDemandResponse_local_stats_broadcast_config_tag: {
        const auto &c = d.local_stats_broadcast_config;
        editSwitch[0] = addSwitchRow(_("Local stats broadcast"), c.local_stats_enabled);
        editInterval[0] = addIntervalRow(_("Every"), c.local_stats_interval_secs, editIntervalValues[0]);
        editSwitch[1] = addSwitchRow(_("Extended stats broadcast"), c.local_stats_extended_enabled);
        editInterval[1] = addIntervalRow(_("Every"), c.local_stats_extended_interval_secs, editIntervalValues[1]);
        break;
    }
    case meshtastic_OnDemandResponse_presence_config_tag:
        editSwitch[0] = addSwitchRow(_("Share user presence"), d.presence_config.enabled);
        break;
    case meshtastic_OnDemandResponse_sniffer_state_tag: {
        // The sniffer hands a phone app raw transit packets, other nodes' DMs and copies of our own TX,
        // which this UI would take for its own traffic: it can be switched off here, not on.
        const int32_t widths[] = {firstColumnWidth};
        TableWriter t(table(2, widths));
        t.row(_("Sniffer"), d.sniffer_state.enabled ? _("on") : _("off"));
        t.finish();
        createLabel(result, _("The sniffer is for phone apps; turn it on there."));
        if (!d.sniffer_state.enabled)
            return;
        lv_obj_t *row = createRow(result);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        createButton(row, _("Turn off"), 90, onApply, this); // no switch: apply() sends DISABLE
        return;
    }
    default:
        return;
    }
    lv_obj_t *row = createRow(result);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    createButton(row, _("Apply"), 80, onApply, this);
}

void OnDemandPanel::onOpen(lv_event_t *e)
{
    static_cast<OnDemandPanel *>(lv_event_get_user_data(e))->open();
}

void OnDemandPanel::onNodeSelected(lv_event_t *e)
{
    OnDemandPanel *self = static_cast<OnDemandPanel *>(lv_event_get_user_data(e));
    uint32_t index = lv_dropdown_get_selected(self->nodeDropdown);
    if (index < self->nodeChoices.size())
        self->target = self->nodeChoices[index];
}

void OnDemandPanel::onSend(lv_event_t *e)
{
    static_cast<OnDemandPanel *>(lv_event_get_user_data(e))->sendSelected();
}

void OnDemandPanel::onApply(lv_event_t *e)
{
    static_cast<OnDemandPanel *>(lv_event_get_user_data(e))->apply();
}

void OnDemandPanel::onTimer(lv_timer_t *timer)
{
    OnDemandPanel *self = static_cast<OnDemandPanel *>(lv_timer_get_user_data(timer));
    if (self->phase != Phase::Waiting && self->phase != Phase::Acked)
        return;
    const uint32_t timeout = self->requestTarget == self->view.ownNode ? ownTimeoutMs : remoteTimeoutMs;
    if (lv_tick_elaps(self->sentTick) > timeout)
        self->phase = Phase::TimedOut;
    self->updateStatus();
}

// TFTView_320x240 side: created from ui_events_init(), fed from the controller callbacks

void TFTView_320x240::onDemandInit(void)
{
    onDemandPanel = new OnDemandPanel(*this);
    onDemandPanel->init();
}

bool TFTView_320x240::onDemandRouting(uint32_t from, uint32_t id, const meshtastic_Routing &routing)
{
    return onDemandPanel && onDemandPanel->handleRouting(from, id, routing);
}

void TFTView_320x240::handleOnDemand(const meshtastic_MeshPacket &p, const meshtastic_OnDemand &onDemand)
{
    if (onDemandPanel)
        onDemandPanel->handleOnDemand(p, onDemand);
}

#else // firmware protobufs without OnDemand

#include "graphics/view/TFT/TFTView_320x240.h"

void TFTView_320x240::onDemandInit(void) {}

bool TFTView_320x240::onDemandRouting(uint32_t, uint32_t, const meshtastic_Routing &)
{
    return false;
}

#endif
#endif
