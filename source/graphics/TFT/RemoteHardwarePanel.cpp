#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

#include "graphics/view/TFT/RemoteHardwarePanel.h"
#include "graphics/common/ViewController.h"
#include "graphics/view/TFT/FwPlusFormat.h"
#include "graphics/view/TFT/FwPlusWidgets.h"
#include "graphics/view/TFT/NodeChooser.h"
#include "graphics/view/TFT/TFTView_320x240.h"
#include "lv_i18n.h"
#include "styles.h"
#include "ui.h"
#include "util/ILog.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <strings.h>

using namespace fwplus;

namespace
{
constexpr uint32_t timeoutMs = 60 * 1000;
constexpr uint8_t maxGpio = 63;

const Field pinsFields[] = {
    {"GPIO pins (e.g. 4, 5, 12)", FieldKind::Text, 0, 48},
};
} // namespace

void RemoteHardwarePanel::init(void)
{
    GroupGuard guard(view.defaultPanelGroup);
    createToolButton(_("Remote GPIO"), onOpen, this);
    topPanel = createTopPanel(_("Remote GPIO"));
    panel = createContentPanel();

    nodeDropdown = lv_dropdown_create(panel);
    lv_obj_set_size(nodeDropdown, LV_PCT(100), LV_SIZE_CONTENT);
    add_style_drop_down_style(nodeDropdown);
    lv_obj_set_style_pad_top(nodeDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(nodeDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_dropdown_set_options(nodeDropdown, "");
    lv_obj_add_event_cb(nodeDropdown, onNodeSelected, LV_EVENT_VALUE_CHANGED, this);
    authLabel = createLabel(panel, "");

    formBox = createBox(panel);
    lv_obj_set_flex_flow(formBox, LV_FLEX_FLOW_COLUMN);
    form.build(formBox, pinsFields, sizeof(pinsFields) / sizeof(pinsFields[0]), &pinsText,
               [this](lv_obj_t *textarea, bool numeric) { view.fwplusKeyboard(textarea, numeric); });

    lv_obj_t *row = createRow(panel);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(row, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    createButton(row, _("Read"), 86, onRead, this);
    createButton(row, _("Watch"), 86, onWatch, this);
    createButton(row, _("Set 1"), 86, onHigh, this);
    createButton(row, _("Set 0"), 86, onLow, this);
    createButton(row, _("Pins"), 86, onPins, this);

    statusLabel = createLabel(panel, "");
    const int32_t widths[] = {90, 50};
    table = createTable(panel, 3, widths, TFTView_320x240::ui_event_statistics_table);
    const int32_t definedWidths[] = {50, 130};
    definedTable = createTable(panel, 3, definedWidths, TFTView_320x240::ui_event_statistics_table);
    lv_obj_add_flag(definedTable, LV_OBJ_FLAG_HIDDEN);
    lv_timer_create(onTimer, 1000, this);
    render();
}

void RemoteHardwarePanel::open(void)
{
    uint32_t preferred = TFTView_320x240::currentNode ? TFTView_320x240::currentNode : (target ? target : view.ownNode);
    uint32_t chosen = fillNodeDropdown(nodeDropdown, view.nodeStore, view.ownNode, preferred, nodeChoices);
    if (chosen != target) {
        target = chosen;
        pins.clear();
        watchMask = 0;
        requestTick = 0;
        definedPins.clear();
        definedKnown = false;
        renderDefined();
    }
    showAuth();
    render();
    view.ui_set_active(objects.settings_button, panel, topPanel);
    lv_group_focus_obj(nodeDropdown);
}

/**
 * @brief index of an enabled channel named "gpio" (the stock way to authorize remote hardware), or -1
 */
int RemoteHardwarePanel::gpioChannel(void) const
{
    for (int i = 0; i < c_max_channels; i++) {
        const meshtastic_Channel &ch = view.db.channel[i];
        if (ch.role != meshtastic_Channel_Role_DISABLED && strcasecmp(ch.settings.name, "gpio") == 0)
            return i;
    }
    return -1;
}

void RemoteHardwarePanel::showAuth(void)
{
    const char *how;
    if (target == view.ownNode)
        how = _("this node: no authorization needed");
    else if (gpioChannel() >= 0)
        how = _("over the \"gpio\" channel");
    else
        how = _("PKI: this node's key must be an admin key there");
    char text[96];
    snprintf(text, sizeof(text), "%s %s", _("Access:"), how);
    lv_label_set_text(authLabel, text);
}

bool RemoteHardwarePanel::readPins(uint64_t &mask)
{
    std::string error;
    if (!form.read(&pinsText, error)) {
        report(error.c_str(), true);
        return false;
    }
    mask = 0;
    const char *p = pinsText.pins;
    while (*p) {
        if (isdigit((unsigned char)*p)) {
            char *end;
            long pin = strtol(p, &end, 10);
            if (pin > maxGpio) {
                report(_("GPIO numbers go up to 63."), true);
                return false;
            }
            mask |= 1ULL << pin;
            p = end;
        } else if (*p == ',' || *p == ' ' || *p == ';') {
            p++;
        } else {
            report(_("List the GPIO numbers, separated by commas."), true);
            return false;
        }
    }
    if (!mask) {
        report(_("List at least one GPIO."), true);
        return false;
    }
    return true;
}

void RemoteHardwarePanel::send(meshtastic_HardwareMessage_Type type, bool high)
{
    view.fwplusKeyboard(nullptr, false);
    uint64_t mask;
    if (!target || !readPins(mask))
        return;

    meshtastic_HardwareMessage hw = meshtastic_HardwareMessage_init_zero;
    hw.type = type;
    hw.gpio_mask = mask;
    hw.gpio_value = high ? mask : 0;

    const bool own = target == view.ownNode;
    const int gpio = own ? -1 : gpioChannel();
    const bool usePkc = !own && gpio < 0;
    const uint8_t ch = gpio >= 0 ? (uint8_t)gpio : 0;
    const uint8_t hopLimit = own ? 0 : view.nodeHopLimit(target, 3);

    // an id from the generator every other device-ui request uses, to match the answer and ACK/NAK
    requestId = view.requests.addRequest(target, ResponseHandler::RemoteConfigRequest);
    view.requests.removeRequest(requestId);
    requestType = type;
    if (type == meshtastic_HardwareMessage_Type_WATCH_GPIOS)
        watchMask = mask;
    if (!view.controller->sendRemoteHardware(target, ch, hopLimit, requestId, hw, usePkc)) {
        report(_("Could not send to the node."), true);
        return;
    }
    requestTick = lv_tick_get() | 1;
    report(_("Sent; waiting for the node..."), false);
}

void RemoteHardwarePanel::received(const meshtastic_MeshPacket &p, const meshtastic_HardwareMessage &hw)
{
    if (!target || p.from != target)
        return;
    uint64_t mask;
    if (hw.type == meshtastic_HardwareMessage_Type_READ_GPIOS_REPLY) {
        mask = hw.gpio_mask;
        if (p.decoded.request_id == requestId) {
            requestTick = 0;
            report(_("Read."), false);
        }
    } else if (hw.type == meshtastic_HardwareMessage_Type_GPIOS_CHANGED) {
        mask = hw.gpio_mask ? hw.gpio_mask : watchMask;
        report(_("A watched GPIO changed."), false);
    } else {
        return;
    }
    const uint32_t now = lv_tick_get() | 1;
    for (uint8_t pin = 0; pin <= maxGpio; pin++)
        if (mask & (1ULL << pin))
            pins[pin] = PinState{(hw.gpio_value & (1ULL << pin)) != 0, now};
    render();
}

bool RemoteHardwarePanel::routing(uint32_t from, uint32_t id, const meshtastic_Routing &routing)
{
    if (pinsRequestId && id == pinsRequestId) {
        if (routing.which_variant != meshtastic_Routing_error_reason_tag || routing.error_reason == meshtastic_Routing_Error_NONE)
            return true; // the answer itself follows
        pinsRequestId = 0;
        requestTick = 0;
        if (routing.error_reason == meshtastic_Routing_Error_ADMIN_PUBLIC_KEY_UNAUTHORIZED ||
            routing.error_reason == meshtastic_Routing_Error_NOT_AUTHORIZED)
            report(_("The defined pins need remote admin: this node's key is not an admin key there."), true);
        else {
            char text[64];
            const char *name = routingErrorName(routing.error_reason);
            snprintf(text, sizeof(text), _("Failed: %s"), name ? name : "?");
            report(text, true);
        }
        return true;
    }
    if (!requestId || id != requestId)
        return false;
    if (routing.which_variant != meshtastic_Routing_error_reason_tag)
        return true;
    if (routing.error_reason == meshtastic_Routing_Error_NONE) {
        if (from != target || requestType == meshtastic_HardwareMessage_Type_READ_GPIOS)
            return true; // a relay's implicit ACK, or a read: its answer tells more
        requestTick = 0;
        report(requestType == meshtastic_HardwareMessage_Type_WATCH_GPIOS ? _("Watching; changes show up here.")
                                                                          : _("The node set the GPIOs."),
               false);
        return true;
    }
    requestTick = 0;
    char text[96];
    switch (routing.error_reason) {
    case meshtastic_Routing_Error_NOT_AUTHORIZED:
    case meshtastic_Routing_Error_ADMIN_PUBLIC_KEY_UNAUTHORIZED:
        snprintf(text, sizeof(text), "%s", _("The node refused: no \"gpio\" channel or admin key."));
        break;
    case meshtastic_Routing_Error_NO_RESPONSE:
        snprintf(text, sizeof(text), "%s", _("No answer: remote hardware is off on that node."));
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
    report(text, true);
    return true;
}

void RemoteHardwarePanel::render(void)
{
    TableWriter t(table);
    t.row(_("GPIO"), _("State"), _("When"));
    for (const auto &it : pins) {
        char pin[24], when[32];
        const char *name = pinName(it.first);
        if (name)
            snprintf(pin, sizeof(pin), "%u %s", (unsigned)it.first, name);
        else
            snprintf(pin, sizeof(pin), "%u", (unsigned)it.first);
        formatTickAge(when, sizeof(when), it.second.tick);
        t.row(pin, it.second.high ? "1" : "0", when);
    }
    if (pins.empty())
        t.row("-", "-", "");
    t.finish();
}

/**
 * @brief ask for the pins the target exposes: its remote hardware config, by remote admin; the own
 *        node's is at hand
 */
void RemoteHardwarePanel::requestDefinedPins(void)
{
    view.fwplusKeyboard(nullptr, false);
    if (!target)
        return;
    if (target == view.ownNode) {
        if (view.db.module_config.has_remote_hardware)
            showDefinedPins(view.db.module_config.remote_hardware);
        else
            report(_("The node has not sent this configuration to this screen."), true);
        return;
    }
    meshtastic_AdminMessage admin = meshtastic_AdminMessage_init_zero;
    admin.which_payload_variant = meshtastic_AdminMessage_get_module_config_request_tag;
    admin.get_module_config_request = meshtastic_AdminMessage_ModuleConfigType_REMOTEHARDWARE_CONFIG;
    pinsRequestId = view.requests.addRequest(target, ResponseHandler::RemoteConfigRequest);
    view.requests.removeRequest(pinsRequestId);
    if (!view.controller->sendRemoteAdmin(target, view.nodeHopLimit(target, 3), pinsRequestId, admin)) {
        pinsRequestId = 0;
        report(_("Could not send to the node."), true);
        return;
    }
    requestTick = lv_tick_get() | 1;
    report(_("Asking the node for its defined pins..."), false);
}

void RemoteHardwarePanel::remoteAdmin(uint32_t from, const meshtastic_AdminMessage &admin)
{
    if (!pinsRequestId || from != target ||
        admin.which_payload_variant != meshtastic_AdminMessage_get_module_config_response_tag ||
        admin.get_module_config_response.which_payload_variant != meshtastic_ModuleConfig_remote_hardware_tag)
        return;
    pinsRequestId = 0;
    requestTick = 0;
    showDefinedPins(admin.get_module_config_response.payload_variant.remote_hardware);
}

void RemoteHardwarePanel::showDefinedPins(const meshtastic_ModuleConfig_RemoteHardwareConfig &cfg)
{
    definedPins.assign(cfg.available_pins, cfg.available_pins + cfg.available_pins_count);
    definedKnown = true;
    renderDefined();
    render(); // names next to the pin numbers

    if (!cfg.enabled)
        report(_("Remote hardware is off on that node."), true);
    else if (definedPins.empty())
        report(cfg.allow_undefined_pin_access ? _("No pins defined; any pin is allowed.") : _("No pins defined."), false);
    else {
        // put them in the pin field, ready for Read / Watch
        std::string list;
        for (const auto &pin : definedPins) {
            if (!list.empty())
                list += ", ";
            list += std::to_string(pin.gpio_pin);
        }
        snprintf(pinsText.pins, sizeof(pinsText.pins), "%s", list.c_str());
        GroupGuard guard(view.defaultPanelGroup);
        lv_obj_clean(formBox);
        form.build(formBox, pinsFields, sizeof(pinsFields) / sizeof(pinsFields[0]), &pinsText,
                   [this](lv_obj_t *textarea, bool numeric) { view.fwplusKeyboard(textarea, numeric); });
        char text[64];
        snprintf(text, sizeof(text), _("%u pins defined."), (unsigned)definedPins.size());
        report(text, false);
    }
}

void RemoteHardwarePanel::renderDefined(void)
{
    lv_obj_set_flag(definedTable, LV_OBJ_FLAG_HIDDEN, !definedKnown || definedPins.empty());
    if (!definedKnown || definedPins.empty())
        return;
    TableWriter t(definedTable);
    t.row(_("GPIO"), _("Name"), _("Use"));
    for (const auto &pin : definedPins) {
        char number[8];
        snprintf(number, sizeof(number), "%u", (unsigned)pin.gpio_pin);
        const char *use = pin.type == meshtastic_RemoteHardwarePinType_DIGITAL_READ    ? _("read")
                          : pin.type == meshtastic_RemoteHardwarePinType_DIGITAL_WRITE ? _("write")
                                                                                       : "?";
        t.row(number, pin.name, use);
    }
    t.finish();
}

const char *RemoteHardwarePanel::pinName(uint8_t pin) const
{
    for (const auto &defined : definedPins)
        if (defined.gpio_pin == pin && defined.name[0])
            return defined.name;
    return nullptr;
}

void RemoteHardwarePanel::report(const char *text, bool error)
{
    lv_label_set_text(statusLabel, text);
    lv_obj_set_style_text_color(statusLabel, lv_palette_main(error ? LV_PALETTE_RED : LV_PALETTE_GREEN),
                                LV_PART_MAIN | LV_STATE_DEFAULT);
}

void RemoteHardwarePanel::onOpen(lv_event_t *e)
{
    static_cast<RemoteHardwarePanel *>(lv_event_get_user_data(e))->open();
}

void RemoteHardwarePanel::onNodeSelected(lv_event_t *e)
{
    RemoteHardwarePanel *self = static_cast<RemoteHardwarePanel *>(lv_event_get_user_data(e));
    uint32_t index = lv_dropdown_get_selected(self->nodeDropdown);
    if (index >= self->nodeChoices.size() || self->nodeChoices[index] == self->target)
        return;
    self->target = self->nodeChoices[index];
    self->pins.clear();
    self->watchMask = 0;
    self->requestTick = 0;
    self->definedPins.clear();
    self->definedKnown = false;
    self->renderDefined();
    self->report("", false);
    self->showAuth();
    self->render();
}

void RemoteHardwarePanel::onPins(lv_event_t *e)
{
    static_cast<RemoteHardwarePanel *>(lv_event_get_user_data(e))->requestDefinedPins();
}

void RemoteHardwarePanel::onRead(lv_event_t *e)
{
    static_cast<RemoteHardwarePanel *>(lv_event_get_user_data(e))->send(meshtastic_HardwareMessage_Type_READ_GPIOS, false);
}

void RemoteHardwarePanel::onWatch(lv_event_t *e)
{
    static_cast<RemoteHardwarePanel *>(lv_event_get_user_data(e))->send(meshtastic_HardwareMessage_Type_WATCH_GPIOS, false);
}

void RemoteHardwarePanel::onHigh(lv_event_t *e)
{
    static_cast<RemoteHardwarePanel *>(lv_event_get_user_data(e))->send(meshtastic_HardwareMessage_Type_WRITE_GPIOS, true);
}

void RemoteHardwarePanel::onLow(lv_event_t *e)
{
    static_cast<RemoteHardwarePanel *>(lv_event_get_user_data(e))->send(meshtastic_HardwareMessage_Type_WRITE_GPIOS, false);
}

void RemoteHardwarePanel::onTimer(lv_timer_t *timer)
{
    RemoteHardwarePanel *self = static_cast<RemoteHardwarePanel *>(lv_timer_get_user_data(timer));
    if (self->requestTick && lv_tick_elaps(self->requestTick) > timeoutMs) {
        self->requestTick = 0;
        self->report(_("No answer from the node."), true);
    }
    if (!self->pins.empty() && !lv_obj_has_flag(self->panel, LV_OBJ_FLAG_HIDDEN))
        self->render(); // ages
}

// TFTView_320x240 side

void TFTView_320x240::remoteHardwareInit(void)
{
    remoteHardware = new RemoteHardwarePanel(*this);
    remoteHardware->init();
}

bool TFTView_320x240::remoteHardwareRouting(uint32_t from, uint32_t id, const meshtastic_Routing &routing)
{
    return remoteHardware && remoteHardware->routing(from, id, routing);
}

void TFTView_320x240::handleRemoteHardware(const meshtastic_MeshPacket &p, const meshtastic_HardwareMessage &hw)
{
    if (remoteHardware)
        remoteHardware->received(p, hw);
}

#endif
