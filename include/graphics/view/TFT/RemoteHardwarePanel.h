#pragma once

#include "graphics/view/TFT/SettingsForm.h"
#include "lvgl.h"
#include "meshtastic/admin.pb.h"
#include "meshtastic/mesh.pb.h"
#include "meshtastic/module_config.pb.h"
#include "meshtastic/remote_hardware.pb.h"
#include <cstdint>
#include <map>
#include <vector>

class TFTView_320x240;

/**
 * @brief Tools > Remote GPIO: read, set and watch GPIOs of a node's remote hardware module, over its
 *        "gpio" channel when there is one, else PKI-encrypted (fw+ USERPREFS_REMOTE_HARDWARE_PKI with this
 *        node's key among the target's admin keys).
 */
class RemoteHardwarePanel
{
  public:
    explicit RemoteHardwarePanel(TFTView_320x240 &view) : view(view) {}
    void init(void);
    void received(const meshtastic_MeshPacket &p, const meshtastic_HardwareMessage &hw);
    // remote admin answer: the target's remote hardware config with its defined pins
    void remoteAdmin(uint32_t from, const meshtastic_AdminMessage &admin);
    // ACK/NAK of our requests; false if the request id is not ours
    bool routing(uint32_t from, uint32_t id, const meshtastic_Routing &routing);

  private:
    struct PinsText {
        char pins[48];
    };
    struct PinState {
        bool high;
        uint32_t tick; // lv_tick_get() when reported
    };

    void open(void);
    void requestDefinedPins(void);
    void showDefinedPins(const meshtastic_ModuleConfig_RemoteHardwareConfig &cfg);
    void renderDefined(void);
    const char *pinName(uint8_t pin) const;
    void send(meshtastic_HardwareMessage_Type type, bool high);
    bool readPins(uint64_t &mask);
    int gpioChannel(void) const;
    void showAuth(void);
    void render(void);
    void report(const char *text, bool error);

    static void onOpen(lv_event_t *e);
    static void onNodeSelected(lv_event_t *e);
    static void onRead(lv_event_t *e);
    static void onWatch(lv_event_t *e);
    static void onHigh(lv_event_t *e);
    static void onLow(lv_event_t *e);
    static void onPins(lv_event_t *e);
    static void onTimer(lv_timer_t *timer);

    TFTView_320x240 &view;
    lv_obj_t *panel = nullptr;
    lv_obj_t *topPanel = nullptr;
    lv_obj_t *nodeDropdown = nullptr;
    lv_obj_t *authLabel = nullptr;
    lv_obj_t *formBox = nullptr;
    lv_obj_t *statusLabel = nullptr;
    lv_obj_t *table = nullptr;
    fwplus::SettingsForm form;
    PinsText pinsText = {"4"};
    std::vector<uint32_t> nodeChoices;
    uint32_t target = 0;

    uint32_t requestId = 0;
    uint32_t requestTick = 0; // 0: not waiting
    meshtastic_HardwareMessage_Type requestType = meshtastic_HardwareMessage_Type_UNSET;
    uint64_t watchMask = 0;           // pins the target was asked to watch
    std::map<uint8_t, PinState> pins; // last reported state per pin of the target

    // the target's defined pins (remote hardware config available_pins)
    lv_obj_t *definedTable = nullptr;
    std::vector<meshtastic_RemoteHardwarePin> definedPins;
    bool definedKnown = false;
    uint32_t pinsRequestId = 0;
};
