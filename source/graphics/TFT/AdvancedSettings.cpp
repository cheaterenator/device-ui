#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

#include "graphics/view/TFT/AdvancedSettings.h"
#include "fonts.h"
#include "graphics/common/ViewController.h"
#include "graphics/view/TFT/FwPlusWidgets.h"
#include "graphics/view/TFT/TFTView_320x240.h"
#include "lv_i18n.h"
#include "styles.h"
#include "ui.h"
#include "util/ILog.h"
#include <cstring>
#include <vector>

using namespace fwplus;

#ifndef VALID_TIME
#define VALID_TIME(T) (T > 1000000 && T < UINT32_MAX)
#endif

struct AdvancedSettings::Section {
    const char *title; // translated when shown
    bool module;       // a ModuleConfig variant, else a Config one
    pb_size_t tag;     // its payload variant tag
    const Field *fields;
    size_t count;
    // checks and completes an edited copy before it is kept (outgoing = false), then adjusts the copy that
    // goes to the node (outgoing = true); false with `error` rejects the edit
    bool (*fixup)(void *values, bool outgoing, std::string &error);
};

namespace
{
using Device = meshtastic_Config_DeviceConfig;
using Position = meshtastic_Config_PositionConfig;
using Power = meshtastic_Config_PowerConfig;
using Network = meshtastic_Config_NetworkConfig;
using LoRa = meshtastic_Config_LoRaConfig;
using Bluetooth = meshtastic_Config_BluetoothConfig;
using Security = meshtastic_Config_SecurityConfig;
using Telemetry = meshtastic_ModuleConfig_TelemetryConfig;

const Choice roles[] = {
    {meshtastic_Config_DeviceConfig_Role_CLIENT, "Client"},
    {meshtastic_Config_DeviceConfig_Role_CLIENT_MUTE, "Client mute"},
    {meshtastic_Config_DeviceConfig_Role_CLIENT_HIDDEN, "Client hidden"},
    {meshtastic_Config_DeviceConfig_Role_CLIENT_BASE, "Client base"},
    {meshtastic_Config_DeviceConfig_Role_TRACKER, "Tracker"},
    {meshtastic_Config_DeviceConfig_Role_LOST_AND_FOUND, "Lost and found"},
    {meshtastic_Config_DeviceConfig_Role_SENSOR, "Sensor"},
    {meshtastic_Config_DeviceConfig_Role_TAK, "TAK"},
    {meshtastic_Config_DeviceConfig_Role_TAK_TRACKER, "TAK tracker"},
    {meshtastic_Config_DeviceConfig_Role_ROUTER, "Router"},
    {meshtastic_Config_DeviceConfig_Role_ROUTER_LATE, "Router late"},
    {meshtastic_Config_DeviceConfig_Role_ROUTER_CLIENT, "Router client"},
    {meshtastic_Config_DeviceConfig_Role_REPEATER, "Repeater"},
};

const Choice rebroadcastModes[] = {
    {meshtastic_Config_DeviceConfig_RebroadcastMode_ALL, "All"},
    {meshtastic_Config_DeviceConfig_RebroadcastMode_ALL_SKIP_DECODING, "All, skip decoding"},
    {meshtastic_Config_DeviceConfig_RebroadcastMode_LOCAL_ONLY, "Local only"},
    {meshtastic_Config_DeviceConfig_RebroadcastMode_KNOWN_ONLY, "Known only"},
    {meshtastic_Config_DeviceConfig_RebroadcastMode_CORE_PORTNUMS_ONLY, "Core ports only"},
    {meshtastic_Config_DeviceConfig_RebroadcastMode_NONE, "None"},
};

const Choice buzzerModes[] = {
    {meshtastic_Config_DeviceConfig_BuzzerMode_ALL_ENABLED, "All"},
    {meshtastic_Config_DeviceConfig_BuzzerMode_NOTIFICATIONS_ONLY, "Notifications only"},
    {meshtastic_Config_DeviceConfig_BuzzerMode_DIRECT_MSG_ONLY, "Direct messages only"},
    {meshtastic_Config_DeviceConfig_BuzzerMode_SYSTEM_ONLY, "System only"},
    {meshtastic_Config_DeviceConfig_BuzzerMode_DISABLED, "Off"},
};

const Choice gpsModes[] = {
    {meshtastic_Config_PositionConfig_GpsMode_ENABLED, "On"},
    {meshtastic_Config_PositionConfig_GpsMode_DISABLED, "Off"},
    {meshtastic_Config_PositionConfig_GpsMode_NOT_PRESENT, "Not present"},
};

const Choice addressModes[] = {
    {meshtastic_Config_NetworkConfig_AddressMode_DHCP, "DHCP"},
    {meshtastic_Config_NetworkConfig_AddressMode_STATIC, "Static"},
};

const Choice pairingModes[] = {
    {meshtastic_Config_BluetoothConfig_PairingMode_RANDOM_PIN, "Random PIN"},
    {meshtastic_Config_BluetoothConfig_PairingMode_FIXED_PIN, "Fixed PIN"},
    {meshtastic_Config_BluetoothConfig_PairingMode_NO_PIN, "No PIN"},
};

const Choice signaturePolicies[] = {
    {meshtastic_Config_SecurityConfig_PacketSignaturePolicy_PACKET_SIGNATURE_POLICY_COMPATIBLE, "Compatible"},
    {meshtastic_Config_SecurityConfig_PacketSignaturePolicy_PACKET_SIGNATURE_POLICY_BALANCED, "Balanced"},
    {meshtastic_Config_SecurityConfig_PacketSignaturePolicy_PACKET_SIGNATURE_POLICY_STRICT, "Strict"},
};

const Choice femLnaModes[] = {
    {meshtastic_Config_LoRaConfig_FEM_LNA_Mode_AUTO, "Auto"},
    {meshtastic_Config_LoRaConfig_FEM_LNA_Mode_ENABLED, "On"},
    {meshtastic_Config_LoRaConfig_FEM_LNA_Mode_DISABLED, "Off"},
    {meshtastic_Config_LoRaConfig_FEM_LNA_Mode_NOT_PRESENT, "Not present"},
};

// kHz as the firmware takes them; 31, 62, 812 and 1625 stand for 31.25, 62.5, 812.5 and 1625
const Choice bandwidths[] = {
    {0, "From preset"}, {31, "31.25 kHz"}, {62, "62.5 kHz"},   {125, "125 kHz"},
    {250, "250 kHz"},   {500, "500 kHz"},  {812, "812.5 kHz"}, {1625, "1625 kHz"},
};

const Field loraFields[] = {
    F_HEADER("Radio"),
    F_BOOL(LoRa, tx_enabled, "Transmit"),
    F_NUMBER(LoRa, tx_power, "TX power (0 = default)", 0, 30, "dBm"),
    F_NUMBER(LoRa, hop_limit, "Hop limit", 0, 7, nullptr),
    F_BOOL(LoRa, sx126x_rx_boosted_gain, "RX boosted gain"),
    F_BOOL(LoRa, override_duty_cycle, "Ignore duty cycle limit"),
    F_CHOICE(LoRa, fem_lna_mode, "FEM LNA", femLnaModes),
    F_FLOAT(LoRa, frequency_offset, "Frequency offset", "MHz"),
    F_FLOAT(LoRa, override_frequency, "Override frequency (0 = off)", "MHz"),
    F_HEADER("MQTT"),
    F_BOOL(LoRa, ignore_mqtt, "Ignore packets from MQTT"),
    F_BOOL(LoRa, config_ok_to_mqtt, "OK to uplink to MQTT"),
    F_HEADER("Custom modem"),
    F_BOOL(LoRa, use_preset, "Use modem preset"),
    F_CHOICE(LoRa, bandwidth, "Bandwidth", bandwidths),
    F_NUMBER(LoRa, spread_factor, "Spreading factor", 7, 12, nullptr),
    F_NUMBER(LoRa, coding_rate, "Coding rate 4/", 5, 8, nullptr),
};

const Field deviceFields[] = {
    F_CHOICE(Device, role, "Role", roles),
    F_CHOICE(Device, rebroadcast_mode, "Rebroadcast", rebroadcastModes),
    F_INTERVAL(Device, node_info_broadcast_secs, "Node info every", 3600, 1),
    F_CHOICE(Device, buzzer_mode, "Buzzer", buzzerModes),
    F_BOOL(Device, led_heartbeat_disabled, "Disable LED heartbeat"),
    F_BOOL(Device, double_tap_as_button_press, "Double tap as button press"),
    F_BOOL(Device, disable_triple_click, "Disable triple click"),
    F_TEXT(Device, tzdef, "Time zone (POSIX TZ)"),
    F_HEADER("GPIO"),
    F_NUMBER(Device, button_gpio, "Button GPIO (0 = default)", 0, 255, nullptr),
    F_NUMBER(Device, buzzer_gpio, "Buzzer GPIO (0 = default)", 0, 255, nullptr),
};

const Field positionFields[] = {
    F_CHOICE(Position, gps_mode, "GPS", gpsModes),
    F_INTERVAL(Position, gps_update_interval, "GPS update every", 30, 1),
    F_INTERVAL(Position, position_broadcast_secs, "Broadcast every", 60, 1),
    F_BOOL(Position, position_broadcast_smart_enabled, "Smart broadcast"),
    F_NUMBER(Position, broadcast_smart_minimum_distance, "Smart: min. distance (0 = default)", 0, 100000, "m"),
    F_INTERVAL(Position, broadcast_smart_minimum_interval_secs, "Smart: min. interval", 15, 1),
    F_HEADER("Sent with the position"),
    F_FLAG(Position, position_flags, "Altitude", meshtastic_Config_PositionConfig_PositionFlags_ALTITUDE),
    F_FLAG(Position, position_flags, "Altitude MSL", meshtastic_Config_PositionConfig_PositionFlags_ALTITUDE_MSL),
    F_FLAG(Position, position_flags, "Geoidal separation", meshtastic_Config_PositionConfig_PositionFlags_GEOIDAL_SEPARATION),
    F_FLAG(Position, position_flags, "DOP", meshtastic_Config_PositionConfig_PositionFlags_DOP),
    F_FLAG(Position, position_flags, "HDOP / VDOP", meshtastic_Config_PositionConfig_PositionFlags_HVDOP),
    F_FLAG(Position, position_flags, "Satellites in view", meshtastic_Config_PositionConfig_PositionFlags_SATINVIEW),
    F_FLAG(Position, position_flags, "Sequence number", meshtastic_Config_PositionConfig_PositionFlags_SEQ_NO),
    F_FLAG(Position, position_flags, "Timestamp", meshtastic_Config_PositionConfig_PositionFlags_TIMESTAMP),
    F_FLAG(Position, position_flags, "Heading", meshtastic_Config_PositionConfig_PositionFlags_HEADING),
    F_FLAG(Position, position_flags, "Speed", meshtastic_Config_PositionConfig_PositionFlags_SPEED),
};

const Field fixedPositionFields[] = {
    F_COORD(meshtastic_Position, latitude_i, "Latitude", -90, 90),
    F_COORD(meshtastic_Position, longitude_i, "Longitude", -180, 180),
    F_NUMBER(meshtastic_Position, altitude, "Altitude", -500, 9000, "m"),
};

const Field powerFields[] = {
    F_BOOL(Power, is_power_saving, "Power saving"),
    F_INTERVAL(Power, on_battery_shutdown_after_secs, "Shut down on battery after", 60, 2),
    F_INTERVAL(Power, wait_bluetooth_secs, "Bluetooth idle before sleep", 15, 1),
    F_INTERVAL(Power, ls_secs, "Light sleep", 60, 1),
    F_INTERVAL(Power, sds_secs, "Super deep sleep", 60, 1),
    F_INTERVAL(Power, min_wake_secs, "Minimum wake time", 15, 1),
    F_FLOAT(Power, adc_multiplier_override, "ADC multiplier (0 = default)", nullptr),
    // fw+: +128 inverts the charging indication, +32 reads voltage only
    F_NUMBER(Power, device_battery_ina_address, "INA battery address (+128 inverted, +32 voltage only)", 0, 255, nullptr),
};

const Field networkFields[] = {
    F_HEADER("Wi-Fi"),
    F_BOOL(Network, wifi_enabled, "Wi-Fi"),
    F_TEXT(Network, wifi_ssid, "SSID"),
    F_SECRET(Network, wifi_psk, "Password"),
    F_HEADER("Ethernet / IP"),
    F_BOOL(Network, eth_enabled, "Ethernet"),
    F_BOOL(Network, ipv6_enabled, "IPv6"),
    F_CHOICE(Network, address_mode, "Addressing", addressModes),
    F_IPV4(Network, ipv4_config.ip, "IP address"),
    F_IPV4(Network, ipv4_config.gateway, "Gateway"),
    F_IPV4(Network, ipv4_config.subnet, "Subnet mask"),
    F_IPV4(Network, ipv4_config.dns, "DNS server"),
    F_HEADER("Services"),
    F_FLAG(Network, enabled_protocols, "Mesh over LAN (UDP)", meshtastic_Config_NetworkConfig_ProtocolFlags_UDP_BROADCAST),
    F_TEXT(Network, ntp_server, "NTP server"),
    F_TEXT(Network, rsyslog_server, "Syslog server"),
};

const Field bluetoothFields[] = {
    F_BOOL(Bluetooth, enabled, "Bluetooth"),
    F_CHOICE(Bluetooth, mode, "Pairing", pairingModes),
    F_NUMBER(Bluetooth, fixed_pin, "Fixed PIN", 0, 999999, nullptr),
};

const Field securityFields[] = {
    F_CHOICE(Security, packet_signature_policy, "Packet signatures", signaturePolicies),
    F_BOOL(Security, serial_enabled, "Serial console"),
    F_BOOL(Security, debug_log_api_enabled, "Debug log to API clients"),
    F_BOOL(Security, admin_channel_enabled, "Legacy admin channel"),
    F_BOOL(Security, is_managed, "Managed (admin messages only)"),
    F_HEADER("Admin keys"),
    F_KEY(Security, admin_key[0], "Admin key 1"),
    F_KEY(Security, admin_key[1], "Admin key 2"),
    F_KEY(Security, admin_key[2], "Admin key 3"),
};

const Field telemetryFields[] = {
    F_HEADER("Device"),
    F_BOOL(Telemetry, device_telemetry_enabled, "Send device metrics"),
    F_INTERVAL(Telemetry, device_update_interval, "Every", 60, 1),
    F_HEADER("Environment"),
    F_BOOL(Telemetry, environment_measurement_enabled, "Measure"),
    F_INTERVAL(Telemetry, environment_update_interval, "Every", 60, 1),
    F_BOOL(Telemetry, environment_screen_enabled, "Show on screen"),
    F_BOOL(Telemetry, environment_display_fahrenheit, "Fahrenheit"),
    F_HEADER("Air quality"),
    F_BOOL(Telemetry, air_quality_enabled, "Measure"),
    F_INTERVAL(Telemetry, air_quality_interval, "Every", 60, 1),
    F_BOOL(Telemetry, air_quality_screen_enabled, "Show on screen"),
    F_HEADER("Power"),
    F_BOOL(Telemetry, power_measurement_enabled, "Measure"),
    F_INTERVAL(Telemetry, power_update_interval, "Every", 60, 1),
    F_BOOL(Telemetry, power_screen_enabled, "Show on screen"),
    F_HEADER("Health"),
    F_BOOL(Telemetry, health_measurement_enabled, "Measure"),
    F_INTERVAL(Telemetry, health_update_interval, "Every", 60, 1),
    F_BOOL(Telemetry, health_screen_enabled, "Show on screen"),
};

bool fixupNetwork(void *values, bool outgoing, std::string &)
{
    auto &n = *static_cast<Network *>(values);
    if (!outgoing)
        n.has_ipv4_config = n.address_mode == meshtastic_Config_NetworkConfig_AddressMode_STATIC || n.ipv4_config.ip ||
                            n.ipv4_config.gateway || n.ipv4_config.subnet || n.ipv4_config.dns;
    return true;
}

bool fixupBluetooth(void *values, bool outgoing, std::string &error)
{
    auto &b = *static_cast<Bluetooth *>(values);
    if (!outgoing && b.mode == meshtastic_Config_BluetoothConfig_PairingMode_FIXED_PIN && b.fixed_pin < 100000) {
        error = _("A fixed PIN needs 6 digits.");
        return false;
    }
    return true;
}

bool fixupSecurity(void *values, bool outgoing, std::string &)
{
    auto &s = *static_cast<Security *>(values);
    if (!outgoing) {
        // set keys first, in order; the count is what the firmware reads
        pb_size_t n = 0;
        for (pb_size_t i = 0; i < 3; i++) {
            if (s.admin_key[i].size == 32) {
                if (i != n)
                    s.admin_key[n] = s.admin_key[i];
                n++;
            }
        }
        for (pb_size_t i = n; i < 3; i++)
            s.admin_key[i] = meshtastic_Config_SecurityConfig_admin_key_t{};
        s.admin_key_count = n;
    } else {
        // never send the keypair: without it the firmware keeps its own
        s.private_key = meshtastic_Config_SecurityConfig_private_key_t{};
        s.public_key = meshtastic_Config_SecurityConfig_public_key_t{};
    }
    return true;
}

#define SECTION(title, module, tag, fields, fixup) {title, module, tag, fields, sizeof(fields) / sizeof((fields)[0]), fixup}

const AdvancedSettings::Section sections[] = {
    SECTION("LoRa", false, meshtastic_Config_lora_tag, loraFields, nullptr),
    SECTION("Device", false, meshtastic_Config_device_tag, deviceFields, nullptr),
    SECTION("Position", false, meshtastic_Config_position_tag, positionFields, nullptr),
    SECTION("Power", false, meshtastic_Config_power_tag, powerFields, nullptr),
    SECTION("Network", false, meshtastic_Config_network_tag, networkFields, fixupNetwork),
    SECTION("Bluetooth", false, meshtastic_Config_bluetooth_tag, bluetoothFields, fixupBluetooth),
    SECTION("Security", false, meshtastic_Config_security_tag, securityFields, fixupSecurity),
    SECTION("Telemetry", true, meshtastic_ModuleConfig_telemetry_tag, telemetryFields, nullptr),
};

#undef SECTION
} // namespace

void AdvancedSettings::init(void)
{
    GroupGuard guard(view.defaultPanelGroup);
    // in the Settings tab, so it shares the tab's PIN lock
    createMenuButton(objects.tab_page_basic_settings, _("Advanced"), onOpen, this);
    topPanel = createTopPanel(_("Advanced settings"));
    panel = createContentPanel();

    menu = createBox(panel);
    lv_obj_set_style_pad_row(menu, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(menu, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(menu, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    for (const Section &section : sections) {
        lv_obj_t *button = createMenuButton(menu, _(section.title), onSection, this);
        lv_obj_set_user_data(button, (void *)&section);
    }

    page = createBox(panel);
    lv_obj_set_style_pad_row(page, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
}

void AdvancedSettings::open(void)
{
    showMenu();
    view.ui_set_active(objects.settings_button, panel, topPanel);
    if (lv_obj_t *first = lv_obj_get_child(menu, 0))
        lv_group_focus_obj(first);
}

void AdvancedSettings::showMenu(void)
{
    keyboard(nullptr, false);
    form.clear();
    fixedForm.clear();
    lv_obj_clean(page);
    status = nullptr;
    fixedStatus = nullptr;
    current = nullptr;
    lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(menu, LV_OBJ_FLAG_HIDDEN);
    lv_obj_scroll_to_y(panel, 0, LV_ANIM_OFF);
}

void *AdvancedSettings::values(const Section &section, size_t &size, bool &received) const
{
    meshtastic_LocalConfig &config = view.db.config;
    meshtastic_LocalModuleConfig &modules = view.db.module_config;
#define KEEP(owner, name)                                                                                                        \
    size = sizeof(owner.name);                                                                                                   \
    received = owner.has_##name;                                                                                                 \
    return &owner.name
    if (!section.module) {
        switch (section.tag) {
        case meshtastic_Config_device_tag:
            KEEP(config, device);
        case meshtastic_Config_position_tag:
            KEEP(config, position);
        case meshtastic_Config_power_tag:
            KEEP(config, power);
        case meshtastic_Config_network_tag:
            KEEP(config, network);
        case meshtastic_Config_lora_tag:
            KEEP(config, lora);
        case meshtastic_Config_bluetooth_tag:
            KEEP(config, bluetooth);
        case meshtastic_Config_security_tag:
            size = sizeof(config.security);
            // a client the firmware has not authorized gets the security config blanked: editing that would
            // wipe the admin keys, so it counts as not received
            received = config.has_security && config.security.public_key.size == 32;
            return &config.security;
        }
    } else {
        switch (section.tag) {
        case meshtastic_ModuleConfig_telemetry_tag:
            KEEP(modules, telemetry);
        }
    }
#undef KEEP
    size = 0;
    received = false;
    return nullptr;
}

void AdvancedSettings::showSection(const Section &section)
{
    GroupGuard guard(view.defaultPanelGroup);
    current = &section;
    lv_obj_add_flag(menu, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(page, LV_OBJ_FLAG_HIDDEN);
    fixedForm.clear();
    lv_obj_clean(page);

    size_t size;
    bool received;
    const void *stored = values(section, size, received);
    lv_obj_t *focus = nullptr;
    if (stored && received) {
        form.build(page, section.fields, section.count, stored,
                   [this](lv_obj_t *textarea, bool numeric) { keyboard(textarea, numeric); });
    } else {
        form.clear();
        createLabel(page, _("The node has not sent this configuration to this screen."));
    }

    lv_obj_t *row = createRow(page);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *back = createButton(row, _("Back"), 80, onBack, this);
    if (stored && received)
        createButton(row, _("Apply"), 90, onApply, this);
    status = createLabel(page, "");
    fixedStatus = nullptr;
    if (!section.module && section.tag == meshtastic_Config_position_tag && received)
        addFixedPosition();
    lv_obj_scroll_to_y(panel, 0, LV_ANIM_OFF);

    for (uint32_t i = 0; i < lv_obj_get_child_count(page) && !focus; i++) {
        lv_obj_t *child = lv_obj_get_child(page, i);
        // the first control of the form: in a row, after the label
        for (uint32_t j = 0; j < lv_obj_get_child_count(child) && !focus; j++)
            if (lv_obj_get_group(lv_obj_get_child(child, j)))
                focus = lv_obj_get_child(child, j);
    }
    lv_group_focus_obj(focus ? focus : back);
}

void AdvancedSettings::apply(void)
{
    if (!current)
        return;
    keyboard(nullptr, false);
    size_t size;
    bool received;
    void *stored = values(*current, size, received);
    if (!stored || !received)
        return;

    std::vector<uint8_t> edited((const uint8_t *)stored, (const uint8_t *)stored + size);
    std::string error;
    if (!form.read(edited.data(), error) || (current->fixup && !current->fixup(edited.data(), false, error))) {
        setStatus(error.c_str(), true);
        return;
    }
    std::vector<uint8_t> outgoing(edited);
    if (current->fixup)
        current->fixup(outgoing.data(), true, error);

    meshtastic_AdminMessage admin = meshtastic_AdminMessage_init_zero;
    if (current->module) {
        admin.which_payload_variant = meshtastic_AdminMessage_set_module_config_tag;
        admin.set_module_config.which_payload_variant = current->tag;
        memcpy(&admin.set_module_config.payload_variant, outgoing.data(), size);
    } else {
        admin.which_payload_variant = meshtastic_AdminMessage_set_config_tag;
        admin.set_config.which_payload_variant = current->tag;
        memcpy(&admin.set_config.payload_variant, outgoing.data(), size);
    }
    if (!view.controller->sendAdminMessage(admin, view.ownNode)) {
        setStatus(_("Could not send to the node."), true);
        return;
    }
    memcpy(stored, edited.data(), size);
    ILOG_INFO("advanced settings: %s sent", current->title);
    setStatus(_("Saved. The node restarts if the change needs it."), false);
}

/**
 * @brief fixed position editor under the Position form, filled with where the node is now
 */
void AdvancedSettings::addFixedPosition(void)
{
    lv_obj_t *header = createLabel(page, _("Fixed position"));
    lv_obj_set_style_text_font(header, &ui_font_montserrat_16, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(header, lv_palette_main(LV_PALETTE_GREEN), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(header, 8, LV_PART_MAIN | LV_STATE_DEFAULT);
    createLabel(page, view.db.config.position.fixed_position ? _("The node uses a fixed position.")
                                                             : _("The node uses its GPS or no position."));

    fixedValues = meshtastic_Position_init_zero;
    const NodeRecord *own = view.nodeRecord(view.ownNode);
    if (own && own->position.known) {
        fixedValues.latitude_i = own->position.latitude;
        fixedValues.longitude_i = own->position.longitude;
        fixedValues.altitude = own->position.altitude;
    }
    fixedForm.build(page, fixedPositionFields, sizeof(fixedPositionFields) / sizeof(fixedPositionFields[0]), &fixedValues,
                    [this](lv_obj_t *textarea, bool numeric) { keyboard(textarea, numeric); });

    lv_obj_t *row = createRow(page);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    createButton(row, _("Remove"), 90, onFixedRemove, this);
    createButton(row, _("Set"), 90, onFixedSet, this);
    fixedStatus = createLabel(page, "");
}

void AdvancedSettings::fixedPosition(bool set)
{
    keyboard(nullptr, false);
    auto report = [this](const char *text, bool error) {
        lv_label_set_text(fixedStatus, text);
        lv_obj_set_style_text_color(fixedStatus, lv_palette_main(error ? LV_PALETTE_RED : LV_PALETTE_GREEN),
                                    LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_scroll_to_view(fixedStatus, LV_ANIM_ON);
    };

    if (!set) {
        meshtastic_AdminMessage admin = meshtastic_AdminMessage_init_zero;
        admin.which_payload_variant = meshtastic_AdminMessage_remove_fixed_position_tag;
        admin.remove_fixed_position = true;
        if (!view.controller->sendAdminMessage(admin, view.ownNode)) {
            report(_("Could not send to the node."), true);
            return;
        }
        view.db.config.position.fixed_position = false;
        report(_("Fixed position removed."), false);
        return;
    }

    meshtastic_Position position = fixedValues;
    std::string error;
    if (!fixedForm.read(&position, error)) {
        report(error.c_str(), true);
        return;
    }
    if (position.latitude_i == 0 && position.longitude_i == 0) {
        report(_("Enter the coordinates first."), true);
        return;
    }
    // optional fields: without the has_ flags they are not sent at all
    position.has_latitude_i = true;
    position.has_longitude_i = true;
    position.has_altitude = true;
    position.time = VALID_TIME(view.actTime) ? (uint32_t)view.actTime : 0;
    position.location_source = meshtastic_Position_LocSource_LOC_MANUAL;
    if (!view.controller->sendConfig(meshtastic_Position{position}, view.ownNode)) {
        report(_("Could not send to the node."), true);
        return;
    }
    fixedValues = position;
    view.db.config.position.fixed_position = true;
    view.updatePosition(view.ownNode, position.latitude_i, position.longitude_i, position.altitude, 0, 0);
    report(_("Fixed position set."), false);
}

void AdvancedSettings::onFixedSet(lv_event_t *e)
{
    static_cast<AdvancedSettings *>(lv_event_get_user_data(e))->fixedPosition(true);
}

void AdvancedSettings::onFixedRemove(lv_event_t *e)
{
    static_cast<AdvancedSettings *>(lv_event_get_user_data(e))->fixedPosition(false);
}

void AdvancedSettings::setStatus(const char *text, bool error)
{
    if (!status)
        return;
    lv_label_set_text(status, text);
    lv_obj_set_style_text_color(status, lv_palette_main(error ? LV_PALETTE_RED : LV_PALETTE_GREEN),
                                LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_scroll_to_view(status, LV_ANIM_ON);
}

void AdvancedSettings::keyboard(lv_obj_t *textarea, bool numeric)
{
    static lv_obj_t *lastTextarea = nullptr;
    if (!textarea) {
        if (!objects.keyboard || lv_obj_has_flag(objects.keyboard, LV_OBJ_FLAG_HIDDEN))
            return;
        lv_keyboard_set_mode(objects.keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
        lv_obj_add_flag(objects.keyboard, LV_OBJ_FLAG_HIDDEN);
        // the keyboard's own handler moves the focus to the message input; bring it back afterwards
        if (lastTextarea && current)
            lv_async_call(
                [](void *ta) {
                    if (lv_obj_is_valid((lv_obj_t *)ta))
                        lv_group_focus_obj((lv_obj_t *)ta);
                },
                lastTextarea);
        return;
    }
    lastTextarea = textarea;
    lv_obj_scroll_to_view(textarea, LV_ANIM_OFF);
    lv_keyboard_set_mode(objects.keyboard, numeric ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_obj_remove_flag(objects.keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(objects.keyboard); // this panel was created after it and would cover it
    view.showKeyboard(textarea);
}

void AdvancedSettings::onOpen(lv_event_t *e)
{
    static_cast<AdvancedSettings *>(lv_event_get_user_data(e))->open();
}

void AdvancedSettings::onSection(lv_event_t *e)
{
    AdvancedSettings *self = static_cast<AdvancedSettings *>(lv_event_get_user_data(e));
    const Section *section = static_cast<const Section *>(lv_obj_get_user_data(lv_event_get_target_obj(e)));
    if (section)
        self->showSection(*section);
}

void AdvancedSettings::onApply(lv_event_t *e)
{
    static_cast<AdvancedSettings *>(lv_event_get_user_data(e))->apply();
}

void AdvancedSettings::onBack(lv_event_t *e)
{
    AdvancedSettings *self = static_cast<AdvancedSettings *>(lv_event_get_user_data(e));
    self->showMenu();
    if (lv_obj_t *first = lv_obj_get_child(self->menu, 0))
        lv_group_focus_obj(first);
}

// TFTView_320x240 side

void TFTView_320x240::advancedSettingsInit(void)
{
    advancedSettings = new AdvancedSettings(*this);
    advancedSettings->init();
}

#endif
