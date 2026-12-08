#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

#include "graphics/view/TFT/NodeDetailsPanel.h"
#include "graphics/common/ViewController.h"
#include "graphics/view/TFT/FwPlusFormat.h"
#include "graphics/view/TFT/FwPlusWidgets.h"
#include "graphics/view/TFT/NodeChooser.h"
#include "graphics/view/TFT/OnDemandPanel.h"
#include "graphics/view/TFT/TFTView_320x240.h"
#include "lv_i18n.h"
#include "styles.h"
#include "ui.h"
#include "util/ILog.h"
#include <cmath>
#include <cstdio>

using namespace fwplus;

namespace
{
constexpr int32_t firstColumnWidth = 110;
constexpr uint32_t redrawPeriodMs = 2000;

const char *roleName(meshtastic_Config_DeviceConfig_Role role)
{
    switch (role) {
    case meshtastic_Config_DeviceConfig_Role_CLIENT:
        return "Client";
    case meshtastic_Config_DeviceConfig_Role_CLIENT_MUTE:
        return "Client mute";
    case meshtastic_Config_DeviceConfig_Role_ROUTER:
        return "Router";
    case meshtastic_Config_DeviceConfig_Role_ROUTER_CLIENT:
        return "Router client";
    case meshtastic_Config_DeviceConfig_Role_REPEATER:
        return "Repeater";
    case meshtastic_Config_DeviceConfig_Role_TRACKER:
        return "Tracker";
    case meshtastic_Config_DeviceConfig_Role_SENSOR:
        return "Sensor";
    case meshtastic_Config_DeviceConfig_Role_TAK:
        return "TAK";
    case meshtastic_Config_DeviceConfig_Role_CLIENT_HIDDEN:
        return "Client hidden";
    case meshtastic_Config_DeviceConfig_Role_LOST_AND_FOUND:
        return "Lost and found";
    case meshtastic_Config_DeviceConfig_Role_TAK_TRACKER:
        return "TAK tracker";
    case meshtastic_Config_DeviceConfig_Role_ROUTER_LATE:
        return "Router late";
    case meshtastic_Config_DeviceConfig_Role_CLIENT_BASE:
        return "Client base";
    default:
        return "?";
    }
}

// great-circle distance in meters between two positions in 1e-7 degrees
double distanceMeters(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2)
{
    const double toRad = M_PI / 180.0 * 1e-7;
    const double dLat = (lat2 - lat1) * toRad, dLon = (lon2 - (double)lon1) * toRad;
    const double a = sin(dLat / 2) * sin(dLat / 2) + cos(lat1 * toRad) * cos(lat2 * toRad) * sin(dLon / 2) * sin(dLon / 2);
    return 6371000.0 * 2 * atan2(sqrt(a), sqrt(1 - a));
}

void formatDistance(char *buf, size_t len, double meters)
{
    if (meters < 1000)
        snprintf(buf, len, "%.0f m", meters);
    else
        snprintf(buf, len, "%.1f km", meters / 1000);
}

void heading(TableWriter &t, const char *title, uint32_t tick)
{
    char age[32] = "";
    if (tick)
        formatTickAge(age, sizeof(age), tick);
    t.row(title, age);
}
} // namespace

void NodeDetailsPanel::init(void)
{
    GroupGuard guard(view.defaultPanelGroup);
    createToolButton(_("Node details"), onOpen, this);
    topPanel = createTopPanel(_("Node details"));
    panel = createContentPanel();

    nodeDropdown = lv_dropdown_create(panel);
    lv_obj_set_size(nodeDropdown, LV_PCT(100), LV_SIZE_CONTENT);
    add_style_drop_down_style(nodeDropdown);
    lv_obj_set_style_pad_top(nodeDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(nodeDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_dropdown_set_options(nodeDropdown, "");
    lv_obj_add_event_cb(nodeDropdown, onNodeSelected, LV_EVENT_VALUE_CHANGED, this);

    actions = createRow(panel);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(actions, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    favoriteButton = createButton(actions, _("Favorite"), 86, onFavorite, this);
    ignoreButton = createButton(actions, _("Ignore"), 86, onIgnore, this);
    createButton(actions, _("Telemetry"), 90, onTelemetry, this);
    mapButton = createButton(actions, _("Map"), 86, onMap, this);
    messageButton = createButton(actions, _("Message"), 90, onMessage, this);
    verifyButton = createButton(actions, _("Verify key"), 120, onVerify, this);

    statusLabel = createLabel(panel, "");
    lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);

    const int32_t widths[] = {firstColumnWidth};
    table = createTable(panel, 2, widths, TFTView_320x240::ui_event_statistics_table);
    lv_timer_create(onTimer, redrawPeriodMs, this);
}

void NodeDetailsPanel::open(uint32_t node)
{
    uint32_t preferred = node ? node : (TFTView_320x240::currentNode ? TFTView_320x240::currentNode : shown);
    if (!preferred)
        preferred = view.ownNode;
    shown = fillNodeDropdown(nodeDropdown, view.nodeStore, view.ownNode, preferred, nodeChoices);
    lv_obj_add_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);
    view.ui_set_active(objects.settings_button, panel, topPanel);
    lv_group_focus_obj(nodeDropdown);
    render();
}

void NodeDetailsPanel::changed(uint32_t id)
{
    if (id == shown)
        dirty = true;
}

void NodeDetailsPanel::renderActions(void)
{
    const NodeRecord *node = view.nodeRecord(shown);
    const bool own = shown == view.ownNode;
    auto show = [](lv_obj_t *button, bool visible) { lv_obj_set_flag(button, LV_OBJ_FLAG_HIDDEN, !visible); };
    show(favoriteButton, node && !own);
    show(ignoreButton, node && !own);
    show(messageButton, node && !own && view.nodeIsMessagable(shown));
    show(mapButton, node && node->position.hasCoordinates());
    show(verifyButton, node && !own && node->hasKey && !node->hasBadKey);
    auto mark = [](lv_obj_t *button, bool on, lv_palette_t palette) {
        if (on)
            lv_obj_set_style_bg_color(button, lv_palette_main(palette), LV_PART_MAIN | LV_STATE_DEFAULT);
        else
            lv_obj_remove_local_style_prop(button, LV_STYLE_BG_COLOR, LV_PART_MAIN | LV_STATE_DEFAULT);
    };
    mark(favoriteButton, node && node->favorite, LV_PALETTE_AMBER);
    mark(ignoreButton, node && node->ignored, LV_PALETTE_GREY);
}

void NodeDetailsPanel::render(void)
{
    dirty = false;
    renderActions();
    TableWriter t(table);
    char buf[64];
    const NodeRecord *node = view.nodeRecord(shown);
    if (!node) {
        t.row(_("Node"), _("unknown"));
        t.finish();
        return;
    }

    // identity
    t.row(_("Name"), node->hasUser ? node->user.long_name : "-");
    char shortName[8];
    nodeShortName(shortName, sizeof(shortName), view.nodeStore, shown);
    t.rowf(_("Short / ID"), "%s  !%08x", shortName, (unsigned)shown);
    if (node->hasUser) {
        t.row(_("Role"), _(roleName(node->user.role)));
        t.rowf(_("Hardware"), "%d", (int)node->user.hw_model);
    }
    t.row(_("Public key"), node->hasBadKey                  ? _("mismatch")
                           : !node->hasKey                  ? _("no")
                           : verifiedKeys.count(shown) != 0 ? _("yes, verified")
                                                            : _("yes"));
    if (shown != view.ownNode && (node->favorite || node->ignored))
        t.row(_("Marked"), node->favorite ? _("favorite") : _("ignored"));
#ifdef HAS_FWPLUS_ONDEMAND
    auto pres = presences.find(shown);
    if (pres != presences.end()) {
        const meshtastic_Presence &p = pres->second.value;
        const char *state = p.state == meshtastic_Presence_State_ONLINE    ? _("online")
                            : p.state == meshtastic_Presence_State_OFFLINE ? _("offline")
                                                                           : _("not shared");
        char age[32];
        formatTickAge(age, sizeof(age), pres->second.tick);
        t.rowf(_("User"), "%s (%s)", state, age);
    }
#endif

    // radio
    if (shown != view.ownNode) {
        const time_t now = view.actTime;
        if (node->lastHeard && now > (time_t)node->lastHeard && now > 1000000) {
            formatSecsAgo(buf, sizeof(buf), (uint32_t)(now - node->lastHeard));
            t.row(_("Last heard"), buf);
        }
        if (node->hopsAway >= 0)
            t.rowf(_("Hops"), "%d", (int)node->hopsAway);
        if (node->signalDisplay == NodeSignalDisplayKind::Rssi)
            t.rowf(_("Signal"), "SNR %.1f dB, RSSI %d", node->snr, (int)node->rssi);
        t.rowf(_("Channel"), "%u", (unsigned)node->channel);
        if (node->viaMqtt)
            t.row(_("Via MQTT"), _("yes"));
    }

    // position
    if (node->position.hasCoordinates()) {
        t.rowf(_("Position"), "%.5f, %.5f", node->position.latitude * 1e-7, node->position.longitude * 1e-7);
        if (node->position.altitude)
            t.rowf(_("Altitude"), "%d m", (int)node->position.altitude);
        const NodeRecord *own = view.nodeRecord(view.ownNode);
        if (shown != view.ownNode && own && own->position.hasCoordinates()) {
            formatDistance(buf, sizeof(buf),
                           distanceMeters(own->position.latitude, own->position.longitude, node->position.latitude,
                                          node->position.longitude));
            t.row(_("Distance"), buf);
        }
    }

    // device metrics
    auto dev = device.find(shown);
    if (node->hasDeviceMetrics || dev != device.end()) {
        heading(t, _("Device metrics"), dev != device.end() ? dev->second.tick : 0);
        const auto &m = node->deviceMetrics;
        if (m.battery_level > 100)
            t.row(_("Battery"), _("powered"));
        else if (m.battery_level)
            t.rowf(_("Battery"), "%u %%", (unsigned)m.battery_level);
        if (m.voltage)
            t.rowf(_("Voltage"), "%.2f V", m.voltage);
        t.rowf(_("Channel util."), "%.1f %%", m.channel_utilization);
        t.rowf(_("Air util. TX"), "%.1f %%", m.air_util_tx);
        if (dev != device.end() && dev->second.value.has_uptime_seconds) {
            formatDuration(buf, sizeof(buf), dev->second.value.uptime_seconds);
            t.row(_("Uptime"), buf);
        }
    }

    // environment
    auto env = environment.find(shown);
    if (env != environment.end()) {
        const auto &e = env->second.value;
        heading(t, _("Environment"), env->second.tick);
        if (e.has_temperature)
            t.rowf(_("Temperature"), "%.1f °C", e.temperature);
        if (e.has_relative_humidity)
            t.rowf(_("Humidity"), "%.0f %%", e.relative_humidity);
        if (e.has_barometric_pressure)
            t.rowf(_("Pressure"), "%.1f hPa", e.barometric_pressure);
        if (e.has_gas_resistance)
            t.rowf(_("Gas resistance"), "%.1f MOhm", e.gas_resistance);
        if (e.has_iaq)
            t.rowf(_("IAQ"), "%u", (unsigned)e.iaq);
        if (e.has_lux)
            t.rowf(_("Light"), "%.0f lx", e.lux);
        if (e.has_uv_lux)
            t.rowf(_("UV"), "%.1f", e.uv_lux);
        if (e.has_wind_speed)
            t.rowf(_("Wind"), "%.1f m/s, %u°", e.wind_speed, (unsigned)e.wind_direction);
        if (e.has_wind_gust)
            t.rowf(_("Gusts"), "%.1f m/s", e.wind_gust);
        if (e.has_rainfall_1h)
            t.rowf(_("Rain 1 h"), "%.1f mm", e.rainfall_1h);
        if (e.has_rainfall_24h)
            t.rowf(_("Rain 24 h"), "%.1f mm", e.rainfall_24h);
        if (e.has_soil_moisture)
            t.rowf(_("Soil moisture"), "%u %%", (unsigned)e.soil_moisture);
        if (e.has_soil_temperature)
            t.rowf(_("Soil temperature"), "%.1f °C", e.soil_temperature);
        if (e.has_radiation)
            t.rowf(_("Radiation"), "%.2f uR/h", e.radiation);
        if (e.has_distance)
            t.rowf(_("Distance sensor"), "%.0f mm", e.distance);
        if (e.has_weight)
            t.rowf(_("Weight"), "%.2f kg", e.weight);
        if (e.has_voltage)
            t.rowf(_("Voltage"), "%.2f V", e.voltage);
        if (e.has_current)
            t.rowf(_("Current"), "%.0f mA", e.current);
    }

    // air quality
    auto air = airQuality.find(shown);
    if (air != airQuality.end()) {
        const auto &a = air->second.value;
        heading(t, _("Air quality"), air->second.tick);
        if (a.has_pm10_standard)
            t.rowf("PM1.0", "%u ug/m3", (unsigned)a.pm10_standard);
        if (a.has_pm25_standard)
            t.rowf("PM2.5", "%u ug/m3", (unsigned)a.pm25_standard);
        if (a.has_pm100_standard)
            t.rowf("PM10", "%u ug/m3", (unsigned)a.pm100_standard);
        if (a.has_co2)
            t.rowf("CO2", "%u ppm", (unsigned)a.co2);
        if (a.has_pm_voc_idx)
            t.rowf("VOC", "%.0f", a.pm_voc_idx);
        if (a.has_pm_nox_idx)
            t.rowf("NOx", "%.0f", a.pm_nox_idx);
    }

    // power
    auto pow = power.find(shown);
    if (pow != power.end()) {
        const auto &p = pow->second.value;
        heading(t, _("Power"), pow->second.tick);
        const bool has[] = {p.has_ch1_voltage, p.has_ch2_voltage, p.has_ch3_voltage, p.has_ch4_voltage};
        const float volts[] = {p.ch1_voltage, p.ch2_voltage, p.ch3_voltage, p.ch4_voltage};
        const float amps[] = {p.ch1_current, p.ch2_current, p.ch3_current, p.ch4_current};
        for (int i = 0; i < 4; i++) {
            if (has[i]) {
                char name[24];
                snprintf(name, sizeof(name), _("Power ch%d"), i + 1);
                t.rowf(name, "%.2f V, %.0f mA", volts[i], amps[i]);
            }
        }
    }

#ifdef HAS_FWPLUS_ONDEMAND
    // fw+ NodeStats, from its periodic broadcast or an OnDemand answer
    auto fs = fwplusStats.find(shown);
    if (fs != fwplusStats.end()) {
        heading(t, _("fw+ node stats"), fs->second.tick);
        writeNodeStats(t, fs->second.value);
    }
#endif

    // neighbors
    auto nb = neighbors.find(shown);
    if (nb != neighbors.end()) {
        const auto &n = nb->second.value;
        heading(t, _("Neighbors"), nb->second.tick);
        if (!n.neighbors_count)
            t.row(_("none"), "");
        for (pb_size_t i = 0; i < n.neighbors_count; i++) {
            char name[48], neighborShort[8];
            const NodeRecord *neighbor = view.nodeRecord(n.neighbors[i].node_id);
            nodeShortName(neighborShort, sizeof(neighborShort), view.nodeStore, n.neighbors[i].node_id);
            snprintf(name, sizeof(name), "%s %s", neighborShort, neighbor && neighbor->hasUser ? neighbor->user.long_name : "");
            t.rowf(name, "SNR %.1f dB", n.neighbors[i].snr);
        }
    }
    t.finish();
}

void NodeDetailsPanel::report(const char *text, bool error)
{
    lv_label_set_text(statusLabel, text);
    lv_obj_set_style_text_color(statusLabel, lv_palette_main(error ? LV_PALETTE_RED : LV_PALETTE_GREEN),
                                LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_remove_flag(statusLabel, LV_OBJ_FLAG_HIDDEN);
}

void NodeDetailsPanel::setFavorite(bool favorite)
{
    const NodeRecord *node = view.nodeRecord(shown);
    if (!node || shown == view.ownNode)
        return;
    meshtastic_AdminMessage admin = meshtastic_AdminMessage_init_zero;
    if (favorite) {
        admin.which_payload_variant = meshtastic_AdminMessage_set_favorite_node_tag;
        admin.set_favorite_node = shown;
    } else {
        admin.which_payload_variant = meshtastic_AdminMessage_remove_favorite_node_tag;
        admin.remove_favorite_node = shown;
    }
    if (!view.controller->sendAdminMessage(admin, view.ownNode)) {
        report(_("Could not send to the node."), true);
        return;
    }
    // favorite and ignored exclude each other in the firmware
    view.requestNodeListPresentation(view.nodeStore.setFavoriteIgnored(shown, favorite, favorite ? false : node->ignored));
    report(favorite ? _("Marked as favorite.") : _("No longer a favorite."), false);
    render();
}

void NodeDetailsPanel::setIgnored(bool ignored)
{
    const NodeRecord *node = view.nodeRecord(shown);
    if (!node || shown == view.ownNode)
        return;
    meshtastic_AdminMessage admin = meshtastic_AdminMessage_init_zero;
    if (ignored) {
        admin.which_payload_variant = meshtastic_AdminMessage_set_ignored_node_tag;
        admin.set_ignored_node = shown;
    } else {
        admin.which_payload_variant = meshtastic_AdminMessage_remove_ignored_node_tag;
        admin.remove_ignored_node = shown;
    }
    if (!view.controller->sendAdminMessage(admin, view.ownNode)) {
        report(_("Could not send to the node."), true);
        return;
    }
    view.requestNodeListPresentation(view.nodeStore.setFavoriteIgnored(shown, ignored ? false : node->favorite, ignored));
    report(ignored ? _("Ignored: its packets are dropped.") : _("No longer ignored."), false);
    render();
}

void NodeDetailsPanel::requestTelemetry(void)
{
    if (!view.nodeRecord(shown))
        return;
    const bool own = shown == view.ownNode;
    const uint8_t ch = own ? 0 : view.nodeChannel(shown);
    const uint8_t hopLimit = own ? 0 : view.nodeHopLimit(shown, 3);
    bool sent = view.controller->requestTelemetry(shown, ch, hopLimit, meshtastic_Telemetry_device_metrics_tag);
    sent = view.controller->requestTelemetry(shown, ch, hopLimit, meshtastic_Telemetry_environment_metrics_tag) || sent;
    report(sent ? _("Telemetry requested; answers show up here.") : _("Could not send to the node."), !sent);
}

void NodeDetailsPanel::keyVerified(uint32_t id, bool verified)
{
    if (verified)
        verifiedKeys.insert(id);
    else
        verifiedKeys.erase(id);
    changed(id);
}

/**
 * @brief start a key verification with the shown node; the firmware then asks for the number the
 *        other node displays (TFTView_320x240::keyVerificationDialog)
 */
void NodeDetailsPanel::verifyKey(void)
{
    const NodeRecord *node = view.nodeRecord(shown);
    if (!node || shown == view.ownNode || !node->hasKey)
        return;
    view.keyVerificationTarget = shown;
    if (view.sendKeyVerification(meshtastic_KeyVerificationAdmin_MessageType_INITIATE_VERIFICATION, shown, 0))
        report(_("Verification started: the other node shows a number to enter here."), false);
    else
        report(_("Could not send to the node."), true);
}

void NodeDetailsPanel::onVerify(lv_event_t *e)
{
    static_cast<NodeDetailsPanel *>(lv_event_get_user_data(e))->verifyKey();
}

void NodeDetailsPanel::onOpen(lv_event_t *e)
{
    static_cast<NodeDetailsPanel *>(lv_event_get_user_data(e))->open();
}

void NodeDetailsPanel::onNodeSelected(lv_event_t *e)
{
    NodeDetailsPanel *self = static_cast<NodeDetailsPanel *>(lv_event_get_user_data(e));
    uint32_t index = lv_dropdown_get_selected(self->nodeDropdown);
    if (index < self->nodeChoices.size()) {
        self->shown = self->nodeChoices[index];
        lv_obj_add_flag(self->statusLabel, LV_OBJ_FLAG_HIDDEN);
        self->render();
    }
}

void NodeDetailsPanel::onFavorite(lv_event_t *e)
{
    NodeDetailsPanel *self = static_cast<NodeDetailsPanel *>(lv_event_get_user_data(e));
    const NodeRecord *node = self->view.nodeRecord(self->shown);
    if (node)
        self->setFavorite(!node->favorite);
}

void NodeDetailsPanel::onIgnore(lv_event_t *e)
{
    NodeDetailsPanel *self = static_cast<NodeDetailsPanel *>(lv_event_get_user_data(e));
    const NodeRecord *node = self->view.nodeRecord(self->shown);
    if (node)
        self->setIgnored(!node->ignored);
}

void NodeDetailsPanel::onTelemetry(lv_event_t *e)
{
    static_cast<NodeDetailsPanel *>(lv_event_get_user_data(e))->requestTelemetry();
}

void NodeDetailsPanel::onMap(lv_event_t *e)
{
    NodeDetailsPanel *self = static_cast<NodeDetailsPanel *>(lv_event_get_user_data(e));
    self->view.nodePositionClicked(self->shown);
}

void NodeDetailsPanel::onMessage(lv_event_t *e)
{
    NodeDetailsPanel *self = static_cast<NodeDetailsPanel *>(lv_event_get_user_data(e));
    if (self->view.nodeIsMessagable(self->shown))
        self->view.showMessages(self->shown);
}

void NodeDetailsPanel::onTimer(lv_timer_t *timer)
{
    NodeDetailsPanel *self = static_cast<NodeDetailsPanel *>(lv_timer_get_user_data(timer));
    if (self->dirty && !lv_obj_has_flag(self->panel, LV_OBJ_FLAG_HIDDEN))
        self->render();
}

// TFTView_320x240 side

void TFTView_320x240::nodeDetailsInit(void)
{
    nodeDetails = new NodeDetailsPanel(*this);
    nodeDetails->init();
}

void TFTView_320x240::updateNodeFlags(uint32_t nodeNum, bool favorite, bool ignored, bool keyVerified)
{
    requestNodeListPresentation(nodeStore.setFavoriteIgnored(nodeNum, favorite, ignored));
    if (nodeDetails)
        nodeDetails->keyVerified(nodeNum, keyVerified);
}

void TFTView_320x240::updateNeighborInfo(uint32_t nodeNum, const meshtastic_NeighborInfo &info)
{
    if (nodeDetails)
        nodeDetails->neighborInfo(nodeNum, info);
}

#endif
