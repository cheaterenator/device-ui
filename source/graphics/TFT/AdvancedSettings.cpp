#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

#include "graphics/view/TFT/AdvancedSettings.h"
#include "fonts.h"
#include "graphics/common/ViewController.h"
#include "graphics/view/TFT/FwPlusFormat.h"
#include "graphics/view/TFT/FwPlusWidgets.h"
#include "graphics/view/TFT/NodeChooser.h"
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

using Mqtt = meshtastic_ModuleConfig_MQTTConfig;
using ExtNotification = meshtastic_ModuleConfig_ExternalNotificationConfig;
using StoreForward = meshtastic_ModuleConfig_StoreForwardConfig;
using RangeTest = meshtastic_ModuleConfig_RangeTestConfig;
using NeighborInfo = meshtastic_ModuleConfig_NeighborInfoConfig;
using Detection = meshtastic_ModuleConfig_DetectionSensorConfig;
using Canned = meshtastic_ModuleConfig_CannedMessageConfig;
using Serial = meshtastic_ModuleConfig_SerialConfig;
using Pax = meshtastic_ModuleConfig_PaxcounterConfig;
using Ambient = meshtastic_ModuleConfig_AmbientLightingConfig;
using RemoteHw = meshtastic_ModuleConfig_RemoteHardwareConfig;
using Traffic = meshtastic_ModuleConfig_TrafficManagementConfig;
using Status = meshtastic_ModuleConfig_StatusMessageConfig;
using Tak = meshtastic_ModuleConfig_TAKConfig;
using Beacon = meshtastic_ModuleConfig_MeshBeaconConfig;
using Audio = meshtastic_ModuleConfig_AudioConfig;

const Choice triggerTypes[] = {
    {meshtastic_ModuleConfig_DetectionSensorConfig_TriggerType_LOGIC_LOW, "Low level"},
    {meshtastic_ModuleConfig_DetectionSensorConfig_TriggerType_LOGIC_HIGH, "High level"},
    {meshtastic_ModuleConfig_DetectionSensorConfig_TriggerType_FALLING_EDGE, "Falling edge"},
    {meshtastic_ModuleConfig_DetectionSensorConfig_TriggerType_RISING_EDGE, "Rising edge"},
    {meshtastic_ModuleConfig_DetectionSensorConfig_TriggerType_EITHER_EDGE_ACTIVE_LOW, "Either edge, active low"},
    {meshtastic_ModuleConfig_DetectionSensorConfig_TriggerType_EITHER_EDGE_ACTIVE_HIGH, "Either edge, active high"},
};

const Choice serialBauds[] = {
    {meshtastic_ModuleConfig_SerialConfig_Serial_Baud_BAUD_DEFAULT, "Default"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Baud_BAUD_1200, "1200"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Baud_BAUD_2400, "2400"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Baud_BAUD_4800, "4800"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Baud_BAUD_9600, "9600"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Baud_BAUD_19200, "19200"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Baud_BAUD_38400, "38400"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Baud_BAUD_57600, "57600"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Baud_BAUD_115200, "115200"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Baud_BAUD_230400, "230400"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Baud_BAUD_460800, "460800"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Baud_BAUD_921600, "921600"},
};

const Choice serialModes[] = {
    {meshtastic_ModuleConfig_SerialConfig_Serial_Mode_DEFAULT, "Default"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Mode_SIMPLE, "Simple"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Mode_PROTO, "Protobuf"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Mode_TEXTMSG, "Text messages"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Mode_NMEA, "NMEA"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Mode_CALTOPO, "CalTopo"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Mode_WS85, "WS85"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Mode_VE_DIRECT, "VE.Direct"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Mode_MS_CONFIG, "MS config"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Mode_LOG, "Log"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Mode_LOGTEXT, "Log text"},
    {meshtastic_ModuleConfig_SerialConfig_Serial_Mode_MODBUS, "Modbus"},
};

const Choice audioBitrates[] = {
    {meshtastic_ModuleConfig_AudioConfig_Audio_Baud_CODEC2_DEFAULT, "Default"},
    {meshtastic_ModuleConfig_AudioConfig_Audio_Baud_CODEC2_3200, "3200"},
    {meshtastic_ModuleConfig_AudioConfig_Audio_Baud_CODEC2_2400, "2400"},
    {meshtastic_ModuleConfig_AudioConfig_Audio_Baud_CODEC2_1600, "1600"},
    {meshtastic_ModuleConfig_AudioConfig_Audio_Baud_CODEC2_1400, "1400"},
    {meshtastic_ModuleConfig_AudioConfig_Audio_Baud_CODEC2_1300, "1300"},
    {meshtastic_ModuleConfig_AudioConfig_Audio_Baud_CODEC2_1200, "1200"},
    {meshtastic_ModuleConfig_AudioConfig_Audio_Baud_CODEC2_700, "700"},
    {meshtastic_ModuleConfig_AudioConfig_Audio_Baud_CODEC2_700B, "700B"},
    {meshtastic_ModuleConfig_AudioConfig_Audio_Baud_CODEC2_700C, "700C"},
    {meshtastic_ModuleConfig_AudioConfig_Audio_Baud_CODEC2_450, "450"},
};

const Choice takTeams[] = {
    {meshtastic_Team_Unspecifed_Color, "Unspecified"},
    {meshtastic_Team_White, "White"},
    {meshtastic_Team_Yellow, "Yellow"},
    {meshtastic_Team_Orange, "Orange"},
    {meshtastic_Team_Magenta, "Magenta"},
    {meshtastic_Team_Red, "Red"},
    {meshtastic_Team_Maroon, "Maroon"},
    {meshtastic_Team_Purple, "Purple"},
    {meshtastic_Team_Dark_Blue, "Dark blue"},
    {meshtastic_Team_Blue, "Blue"},
    {meshtastic_Team_Cyan, "Cyan"},
    {meshtastic_Team_Teal, "Teal"},
    {meshtastic_Team_Green, "Green"},
    {meshtastic_Team_Dark_Green, "Dark green"},
    {meshtastic_Team_Brown, "Brown"},
};

const Choice takRoles[] = {
    {meshtastic_MemberRole_Unspecifed, "Unspecified"},
    {meshtastic_MemberRole_TeamMember, "Team member"},
    {meshtastic_MemberRole_TeamLead, "Team lead"},
    {meshtastic_MemberRole_HQ, "HQ"},
    {meshtastic_MemberRole_Sniper, "Sniper"},
    {meshtastic_MemberRole_Medic, "Medic"},
    {meshtastic_MemberRole_ForwardObserver, "Forward observer"},
    {meshtastic_MemberRole_RTO, "RTO"},
    {meshtastic_MemberRole_K9, "K9"},
};

const Field mqttFields[] = {
    F_BOOL(Mqtt, enabled, "MQTT"),
    F_TEXT(Mqtt, address, "Server"),
    F_TEXT(Mqtt, username, "User"),
    F_SECRET(Mqtt, password, "Password"),
    F_TEXT(Mqtt, root, "Root topic"),
    F_BOOL(Mqtt, encryption_enabled, "Encrypted uplink"),
    F_BOOL(Mqtt, json_enabled, "JSON"),
    F_BOOL(Mqtt, tls_enabled, "TLS"),
    F_BOOL(Mqtt, proxy_to_client_enabled, "Through the phone (proxy)"),
    F_HEADER("Map report"),
    F_BOOL(Mqtt, map_reporting_enabled, "Report to the map"),
    F_BOOL(Mqtt, map_report_settings.should_report_location, "Include location"),
    F_INTERVAL(Mqtt, map_report_settings.publish_interval_secs, "Every", 3600, 1),
    F_NUMBER(Mqtt, map_report_settings.position_precision, "Position precision (bits)", 0, 32, nullptr),
};

const Field extNotificationFields[] = {
    F_BOOL(ExtNotification, enabled, "External notification"),
    F_BOOL(ExtNotification, alert_message, "On message: output"),
    F_BOOL(ExtNotification, alert_message_buzzer, "On message: buzzer"),
    F_BOOL(ExtNotification, alert_message_vibra, "On message: vibration"),
    F_BOOL(ExtNotification, alert_bell, "On bell: output"),
    F_BOOL(ExtNotification, alert_bell_buzzer, "On bell: buzzer"),
    F_BOOL(ExtNotification, alert_bell_vibra, "On bell: vibration"),
    F_NUMBER(ExtNotification, output_ms, "Output on for", 0, 60000, "ms"),
    F_NUMBER(ExtNotification, nag_timeout, "Repeat for (0 = once)", 0, 3600, "s"),
    F_HEADER("Hardware"),
    F_BOOL(ExtNotification, active, "Output active high"),
    F_BOOL(ExtNotification, use_pwm, "Buzzer via PWM"),
    F_BOOL(ExtNotification, use_i2s_as_buzzer, "Buzzer via I2S"),
    F_NUMBER(ExtNotification, output, "Output GPIO", 0, 255, nullptr),
    F_NUMBER(ExtNotification, output_buzzer, "Buzzer GPIO", 0, 255, nullptr),
    F_NUMBER(ExtNotification, output_vibra, "Vibration GPIO", 0, 255, nullptr),
};

const Field storeForwardFields[] = {
    F_BOOL(StoreForward, enabled, "Store & forward"),
    F_BOOL(StoreForward, is_server, "Server"),
    F_BOOL(StoreForward, heartbeat, "Heartbeat"),
    F_NUMBER(StoreForward, records, "Records (0 = default)", 0, 100000, nullptr),
    F_NUMBER(StoreForward, history_return_max, "Max. returned (0 = default)", 0, 10000, nullptr),
    F_INTERVAL(StoreForward, history_return_window, "Return window", 60, 1),
};

const Field rangeTestFields[] = {
    F_BOOL(RangeTest, enabled, "Range test"),
    F_INTERVAL(RangeTest, sender, "Send every", 15, 2),
    F_BOOL(RangeTest, save, "Save to file"),
    F_BOOL(RangeTest, clear_on_reboot, "Clear file on reboot"),
};

const Field neighborInfoFields[] = {
    F_BOOL(NeighborInfo, enabled, "Neighbor info"),
    F_INTERVAL(NeighborInfo, update_interval, "Every", 14400, 1),
    F_BOOL(NeighborInfo, transmit_over_lora, "Send over LoRa"),
};

const Field detectionFields[] = {
    F_BOOL(Detection, enabled, "Detection sensor"),
    F_TEXT(Detection, name, "Name"),
    F_NUMBER(Detection, monitor_pin, "GPIO", 0, 255, nullptr),
    F_CHOICE(Detection, detection_trigger_type, "Trigger", triggerTypes),
    F_BOOL(Detection, use_pullup, "Pull-up"),
    F_BOOL(Detection, send_bell, "Send bell"),
    F_INTERVAL(Detection, minimum_broadcast_secs, "Min. between alerts", 15, 1),
    F_INTERVAL(Detection, state_broadcast_secs, "State every", 60, 2),
};

const Field cannedFields[] = {
    F_BOOL(Canned, enabled, "Canned messages"),
    F_BOOL(Canned, send_bell, "Send bell"),
    F_TEXT(Canned, allow_input_source, "Input source"),
    F_BOOL(Canned, rotary1_enabled, "Rotary encoder"),
    F_BOOL(Canned, updown1_enabled, "Up/down encoder"),
    F_NUMBER(Canned, inputbroker_pin_a, "Encoder pin A", 0, 255, nullptr),
    F_NUMBER(Canned, inputbroker_pin_b, "Encoder pin B", 0, 255, nullptr),
    F_NUMBER(Canned, inputbroker_pin_press, "Encoder press pin", 0, 255, nullptr),
};

const Field serialFields[] = {
    F_BOOL(Serial, enabled, "Serial module"),
    F_CHOICE(Serial, mode, "Mode", serialModes),
    F_CHOICE(Serial, baud, "Speed", serialBauds),
    F_BOOL(Serial, echo, "Echo"),
    F_NUMBER(Serial, timeout, "Timeout (0 = default)", 0, 60000, "ms"),
    F_NUMBER(Serial, rxd, "RX GPIO", 0, 255, nullptr),
    F_NUMBER(Serial, txd, "TX GPIO", 0, 255, nullptr),
    F_BOOL(Serial, override_console_serial_port, "Use the console port"),
};

const Field paxFields[] = {
    F_BOOL(Pax, enabled, "Paxcounter"),
    F_INTERVAL(Pax, paxcounter_update_interval, "Every", 60, 1),
    F_NUMBER(Pax, wifi_threshold, "Wi-Fi threshold (0 = default)", -120, 0, "dBm"),
    F_NUMBER(Pax, ble_threshold, "BLE threshold (0 = default)", -120, 0, "dBm"),
};

const Field ambientFields[] = {
    F_BOOL(Ambient, led_state, "LED on"),
    F_NUMBER(Ambient, current, "Current", 0, 31, "mA"),
    F_NUMBER(Ambient, red, "Red", 0, 255, nullptr),
    F_NUMBER(Ambient, green, "Green", 0, 255, nullptr),
    F_NUMBER(Ambient, blue, "Blue", 0, 255, nullptr),
};

const Field remoteHardwareFields[] = {
    F_BOOL(RemoteHw, enabled, "Remote hardware"),
    F_BOOL(RemoteHw, allow_undefined_pin_access, "Allow undefined pins"),
};

const Field trafficFields[] = {
    F_INTERVAL(Traffic, position_min_interval_secs, "Min. between positions", 15, 2),
    F_NUMBER(Traffic, nodeinfo_direct_response_max_hops, "Node info answer max. hops (0 = off)", 0, 7, nullptr),
    F_INTERVAL(Traffic, rate_limit_window_secs, "Rate limit window", 15, 2),
    F_NUMBER(Traffic, rate_limit_max_packets, "Max. packets per window", 0, 10000, nullptr),
    F_NUMBER(Traffic, unknown_packet_threshold, "Unknown packet threshold (0 = off)", 0, 10000, nullptr),
};

const Field statusFields[] = {
    F_TEXT(Status, node_status, "Node status"),
};

const Field takFields[] = {
    F_CHOICE(Tak, team, "Team", takTeams),
    F_CHOICE(Tak, role, "Role", takRoles),
};

const Field beaconFields[] = {
    F_FLAG(Beacon, flags, "Listen for beacons", meshtastic_ModuleConfig_MeshBeaconConfig_Flags_FLAG_LISTEN_ENABLED),
    F_FLAG(Beacon, flags, "Send beacons", meshtastic_ModuleConfig_MeshBeaconConfig_Flags_FLAG_BROADCAST_ENABLED),
    F_FLAG(Beacon, flags, "Legacy split", meshtastic_ModuleConfig_MeshBeaconConfig_Flags_FLAG_LEGACY_SPLIT),
    F_TEXT(Beacon, broadcast_message, "Message"),
    F_INTERVAL(Beacon, broadcast_interval_secs, "Every", 60, 1),
};

const Field audioFields[] = {
    F_BOOL(Audio, codec2_enabled, "Codec2 audio"),
    F_CHOICE(Audio, bitrate, "Bitrate", audioBitrates),
    F_NUMBER(Audio, ptt_pin, "PTT GPIO", 0, 255, nullptr),
    F_NUMBER(Audio, i2s_ws, "I2S WS GPIO", 0, 255, nullptr),
    F_NUMBER(Audio, i2s_sd, "I2S SD GPIO", 0, 255, nullptr),
    F_NUMBER(Audio, i2s_din, "I2S DIN GPIO", 0, 255, nullptr),
    F_NUMBER(Audio, i2s_sck, "I2S SCK GPIO", 0, 255, nullptr),
};

bool fixupMqtt(void *values, bool outgoing, std::string &)
{
    auto &m = *static_cast<Mqtt *>(values);
    if (!outgoing)
        m.has_map_report_settings = m.map_reporting_enabled || m.map_report_settings.publish_interval_secs ||
                                    m.map_report_settings.position_precision || m.map_report_settings.should_report_location;
    return true;
}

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
    SECTION("MQTT", true, meshtastic_ModuleConfig_mqtt_tag, mqttFields, fixupMqtt),
    SECTION("External notification", true, meshtastic_ModuleConfig_external_notification_tag, extNotificationFields, nullptr),
    SECTION("Neighbor info", true, meshtastic_ModuleConfig_neighbor_info_tag, neighborInfoFields, nullptr),
    SECTION("Store & forward", true, meshtastic_ModuleConfig_store_forward_tag, storeForwardFields, nullptr),
    SECTION("Range test", true, meshtastic_ModuleConfig_range_test_tag, rangeTestFields, nullptr),
    SECTION("Detection sensor", true, meshtastic_ModuleConfig_detection_sensor_tag, detectionFields, nullptr),
    SECTION("Canned messages", true, meshtastic_ModuleConfig_canned_message_tag, cannedFields, nullptr),
    SECTION("Serial", true, meshtastic_ModuleConfig_serial_tag, serialFields, nullptr),
    SECTION("Paxcounter", true, meshtastic_ModuleConfig_paxcounter_tag, paxFields, nullptr),
    SECTION("Ambient lighting", true, meshtastic_ModuleConfig_ambient_lighting_tag, ambientFields, nullptr),
    SECTION("Remote hardware", true, meshtastic_ModuleConfig_remote_hardware_tag, remoteHardwareFields, nullptr),
    SECTION("Traffic management", true, meshtastic_ModuleConfig_traffic_management_tag, trafficFields, nullptr),
    SECTION("Status message", true, meshtastic_ModuleConfig_statusmessage_tag, statusFields, nullptr),
    SECTION("TAK", true, meshtastic_ModuleConfig_tak_tag, takFields, nullptr),
    SECTION("Mesh beacon", true, meshtastic_ModuleConfig_mesh_beacon_tag, beaconFields, nullptr),
    SECTION("Audio", true, meshtastic_ModuleConfig_audio_tag, audioFields, nullptr),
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

    // which node the forms edit: the own one, or another one by remote administration
    createLabel(menu, _("Node"));
    targetDropdown = lv_dropdown_create(menu);
    lv_obj_set_size(targetDropdown, LV_PCT(95), LV_SIZE_CONTENT);
    add_style_drop_down_style(targetDropdown);
    lv_obj_set_style_pad_top(targetDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(targetDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_dropdown_set_options(targetDropdown, "");
    lv_obj_add_event_cb(targetDropdown, onTarget, LV_EVENT_VALUE_CHANGED, this);
    for (size_t i = 0; i < sizeof(sections) / sizeof(sections[0]); i++) {
        const Section &section = sections[i];
        if (i == 0 || section.module != sections[i - 1].module) {
            lv_obj_t *heading = createLabel(menu, section.module ? _("Modules") : _("Configuration"));
            lv_obj_set_style_text_color(heading, lv_palette_main(LV_PALETTE_GREEN), LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_pad_top(heading, i ? 6 : 0, LV_PART_MAIN | LV_STATE_DEFAULT);
        }
        lv_obj_t *button = createMenuButton(menu, _(section.title), onSection, this);
        lv_obj_set_user_data(button, (void *)&section);
    }

    page = createBox(panel);
    lv_obj_set_style_pad_row(page, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
    lv_timer_create(onTimer, 1000, this);
}

void AdvancedSettings::open(void)
{
    showMenu();
    refreshTargets();
    view.ui_set_active(objects.settings_button, panel, topPanel);
    lv_group_focus_obj(targetDropdown);
}

bool AdvancedSettings::remote(void) const
{
    return target && target != view.ownNode;
}

void AdvancedSettings::refreshTargets(void)
{
    if (lv_dropdown_is_open(targetDropdown))
        return;
    target = fillNodeDropdown(targetDropdown, view.nodeStore, view.ownNode, target ? target : view.ownNode, targetChoices);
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

void *AdvancedSettings::values(const Section &section, size_t &size, bool &received)
{
    bool *has = nullptr;
    void *stored = storage(section, size, has);
    received = has && *has;
    if (received && !section.module && section.tag == meshtastic_Config_security_tag) {
        // a client the firmware has not authorized gets the security config blanked: editing that would
        // wipe the admin keys, so it counts as not received
        received = static_cast<const meshtastic_Config_SecurityConfig *>(stored)->public_key.size == 32;
    }
    return stored;
}

/**
 * @brief where a section's values are kept: the own node's copy, or the target's when administering
 *        another node; `has` points at the matching has_ flag
 */
void *AdvancedSettings::storage(const Section &section, size_t &size, bool *&has)
{
    meshtastic_LocalConfig &config = remote() ? remoteConfig : view.db.config;
    meshtastic_LocalModuleConfig &modules = remote() ? remoteModules : view.db.module_config;
#define KEEP(owner, name)                                                                                                        \
    size = sizeof(owner.name);                                                                                                   \
    has = &owner.has_##name;                                                                                                     \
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
            KEEP(config, security);
        }
    } else {
        switch (section.tag) {
        case meshtastic_ModuleConfig_telemetry_tag:
            KEEP(modules, telemetry);
        case meshtastic_ModuleConfig_mqtt_tag:
            KEEP(modules, mqtt);
        case meshtastic_ModuleConfig_external_notification_tag:
            KEEP(modules, external_notification);
        case meshtastic_ModuleConfig_neighbor_info_tag:
            KEEP(modules, neighbor_info);
        case meshtastic_ModuleConfig_store_forward_tag:
            KEEP(modules, store_forward);
        case meshtastic_ModuleConfig_range_test_tag:
            KEEP(modules, range_test);
        case meshtastic_ModuleConfig_detection_sensor_tag:
            KEEP(modules, detection_sensor);
        case meshtastic_ModuleConfig_canned_message_tag:
            KEEP(modules, canned_message);
        case meshtastic_ModuleConfig_serial_tag:
            KEEP(modules, serial);
        case meshtastic_ModuleConfig_paxcounter_tag:
            KEEP(modules, paxcounter);
        case meshtastic_ModuleConfig_ambient_lighting_tag:
            KEEP(modules, ambient_lighting);
        case meshtastic_ModuleConfig_remote_hardware_tag:
            KEEP(modules, remote_hardware);
        case meshtastic_ModuleConfig_traffic_management_tag:
            KEEP(modules, traffic_management);
        case meshtastic_ModuleConfig_statusmessage_tag:
            KEEP(modules, statusmessage);
        case meshtastic_ModuleConfig_tak_tag:
            KEEP(modules, tak);
        case meshtastic_ModuleConfig_mesh_beacon_tag:
            KEEP(modules, mesh_beacon);
        case meshtastic_ModuleConfig_audio_tag:
            KEEP(modules, audio);
        }
    }
#undef KEEP
    size = 0;
    has = nullptr;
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
    } else if (stored && remote()) {
        form.clear();
        createLabel(page, _("Asking the node for this configuration..."));
        requestRemote(section);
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
    if (!section.module && section.tag == meshtastic_Config_position_tag && received && !remote())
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

    if (remote() && (!passkeyTick || lv_tick_elaps(passkeyTick) > 240 * 1000)) {
        // the node only takes changes with a session passkey younger than 300 s: renew it, then apply
        applyAfterSession = true;
        requestRemote(*current);
        setStatus(_("Renewing the admin session..."), false);
        return;
    }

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
    if (remote()) {
        admin.session_passkey = passkey;
        sendRemote(admin);
        memcpy(stored, edited.data(), size);
        setStatus(_("Sent to the node; waiting for its confirmation..."), false);
        return;
    }
    if (!view.controller->sendAdminMessage(admin, view.ownNode)) {
        setStatus(_("Could not send to the node."), true);
        return;
    }
    memcpy(stored, edited.data(), size);
    refreshView(*current, stored);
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

/**
 * @brief hand the applied values to the view as if the node had sent them, so the rest of the UI
 *        (home screen buttons, basic settings labels) shows them
 */
void AdvancedSettings::refreshView(const Section &section, const void *values)
{
    if (!section.module) {
        switch (section.tag) {
        case meshtastic_Config_device_tag:
            view.updateDeviceConfig(*static_cast<const meshtastic_Config_DeviceConfig *>(values));
            break;
        case meshtastic_Config_position_tag:
            view.updatePositionConfig(*static_cast<const meshtastic_Config_PositionConfig *>(values));
            break;
        case meshtastic_Config_power_tag:
            view.updatePowerConfig(*static_cast<const meshtastic_Config_PowerConfig *>(values));
            break;
        case meshtastic_Config_network_tag:
            view.updateNetworkConfig(*static_cast<const meshtastic_Config_NetworkConfig *>(values));
            break;
        case meshtastic_Config_lora_tag:
            view.updateLoRaConfig(*static_cast<const meshtastic_Config_LoRaConfig *>(values));
            break;
        case meshtastic_Config_bluetooth_tag:
            view.updateBluetoothConfig(*static_cast<const meshtastic_Config_BluetoothConfig *>(values));
            break;
        default: // security: nothing else on screen shows it
            break;
        }
    } else if (section.tag == meshtastic_ModuleConfig_mqtt_tag) {
        view.updateMQTTModule(*static_cast<const meshtastic_ModuleConfig_MQTTConfig *>(values));
    } else if (section.tag == meshtastic_ModuleConfig_external_notification_tag) {
        view.updateExtNotificationModule(*static_cast<const meshtastic_ModuleConfig_ExternalNotificationConfig *>(values));
    }
}

void AdvancedSettings::sendRemote(meshtastic_AdminMessage &admin)
{
    // an id from the generator every other device-ui request uses, to match the node's ACK/NAK
    requestId = view.requests.addRequest(target, ResponseHandler::RemoteConfigRequest);
    view.requests.removeRequest(requestId);
    requestTick = lv_tick_get() | 1;
    requestIsSet = admin.which_payload_variant == meshtastic_AdminMessage_set_config_tag ||
                   admin.which_payload_variant == meshtastic_AdminMessage_set_module_config_tag;
    if (!view.controller->sendRemoteAdmin(target, view.nodeHopLimit(target, 3), requestId, admin)) {
        requestTick = 0;
        setStatus(_("Could not send to the node."), true);
    }
}

void AdvancedSettings::requestRemote(const Section &section)
{
    meshtastic_AdminMessage admin = meshtastic_AdminMessage_init_zero;
    // ConfigType / ModuleConfigType run in the order of the Config / ModuleConfig payload tags
    if (section.module) {
        admin.which_payload_variant = meshtastic_AdminMessage_get_module_config_request_tag;
        admin.get_module_config_request = (meshtastic_AdminMessage_ModuleConfigType)(section.tag - 1);
    } else {
        admin.which_payload_variant = meshtastic_AdminMessage_get_config_request_tag;
        admin.get_config_request = (meshtastic_AdminMessage_ConfigType)(section.tag - 1);
    }
    sendRemote(admin);
}

void AdvancedSettings::remoteAdmin(uint32_t from, const meshtastic_AdminMessage &admin)
{
    if (!remote() || from != target)
        return;
    if (admin.session_passkey.size == 8) {
        passkey = admin.session_passkey;
        passkeyTick = lv_tick_get() | 1;
    }

    // keep the answered section, as the own node's config is kept on download
    const pb_size_t *which = nullptr;
    const void *payload = nullptr;
    bool module = false;
    if (admin.which_payload_variant == meshtastic_AdminMessage_get_config_response_tag) {
        which = &admin.get_config_response.which_payload_variant;
        payload = &admin.get_config_response.payload_variant;
    } else if (admin.which_payload_variant == meshtastic_AdminMessage_get_module_config_response_tag) {
        which = &admin.get_module_config_response.which_payload_variant;
        payload = &admin.get_module_config_response.payload_variant;
        module = true;
    } else {
        return;
    }
    requestTick = 0;
    for (const Section &section : sections) {
        if (section.module != module || section.tag != *which)
            continue;
        size_t size;
        bool *has = nullptr;
        void *stored = storage(section, size, has);
        if (!stored)
            return;
        if (applyAfterSession && current == &section) {
            // fresh passkey for a pending apply: keep the form as edited and send it now
            applyAfterSession = false;
            apply();
            return;
        }
        memcpy(stored, payload, size);
        *has = true;
        if (current == &section)
            showSection(section);
        return;
    }
}

bool AdvancedSettings::routing(uint32_t from, uint32_t id, const meshtastic_Routing &routing)
{
    if (!requestId || id != requestId)
        return false;
    if (routing.which_variant != meshtastic_Routing_error_reason_tag)
        return true;
    if (routing.error_reason == meshtastic_Routing_Error_NONE) {
        // the target's own ACK confirms an applied change; a get is confirmed by its answer
        if (from == target && requestIsSet && requestTick && status) {
            requestTick = 0;
            setStatus(_("The node took the change; it restarts if the change needs it."), false);
        }
        return true;
    }
    requestTick = 0;
    applyAfterSession = false;
    char text[96];
    switch (routing.error_reason) {
    case meshtastic_Routing_Error_ADMIN_PUBLIC_KEY_UNAUTHORIZED:
    case meshtastic_Routing_Error_NOT_AUTHORIZED:
        snprintf(text, sizeof(text), "%s", _("The node does not accept this node's key as an admin key."));
        break;
    case meshtastic_Routing_Error_ADMIN_BAD_SESSION_KEY:
        passkeyTick = 0;
        snprintf(text, sizeof(text), "%s", _("The admin session expired; apply again."));
        break;
    case meshtastic_Routing_Error_PKI_SEND_FAIL_PUBLIC_KEY:
    case meshtastic_Routing_Error_PKI_UNKNOWN_PUBKEY:
        snprintf(text, sizeof(text), "%s", _("The node's public key is not known yet."));
        break;
    default: {
        const char *name = routingErrorName(routing.error_reason);
        snprintf(text, sizeof(text), _("Failed: %s"), name ? name : "?");
        break;
    }
    }
    setStatus(text, true);
    return true;
}

void AdvancedSettings::onTarget(lv_event_t *e)
{
    AdvancedSettings *self = static_cast<AdvancedSettings *>(lv_event_get_user_data(e));
    uint32_t index = lv_dropdown_get_selected(self->targetDropdown);
    if (index >= self->targetChoices.size() || self->targetChoices[index] == self->target)
        return;
    // another node: start over, nothing of the previous one's config or session applies
    self->target = self->targetChoices[index];
    self->remoteConfig = meshtastic_LocalConfig_init_zero;
    self->remoteModules = meshtastic_LocalModuleConfig_init_zero;
    self->passkeyTick = 0;
    self->requestTick = 0;
    self->requestId = 0;
    self->applyAfterSession = false;
}

void AdvancedSettings::onTimer(lv_timer_t *timer)
{
    AdvancedSettings *self = static_cast<AdvancedSettings *>(lv_timer_get_user_data(timer));
    if (self->requestTick && lv_tick_elaps(self->requestTick) > 90 * 1000) {
        self->requestTick = 0;
        self->applyAfterSession = false;
        self->setStatus(_("No answer from the node."), true);
    }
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

bool TFTView_320x240::advancedSettingsRouting(uint32_t from, uint32_t id, const meshtastic_Routing &routing)
{
    return advancedSettings && advancedSettings->routing(from, id, routing);
}

void TFTView_320x240::handleRemoteAdmin(uint32_t from, const meshtastic_AdminMessage &admin)
{
    if (advancedSettings)
        advancedSettings->remoteAdmin(from, admin);
}

#endif
