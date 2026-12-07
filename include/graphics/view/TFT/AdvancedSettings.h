#pragma once

#include "graphics/view/TFT/SettingsForm.h"
#include "lvgl.h"
#include "meshtastic/admin.pb.h"
#include "meshtastic/localonly.pb.h"
#include "meshtastic/mesh.pb.h"
#include <cstddef>
#include <string>
#include <vector>

class TFTView_320x240;

/**
 * @brief Settings > Advanced: the node's config sections (LoRa, device, position, power, network,
 *        Bluetooth, security, telemetry, ...) as SettingsForms, each written back with one
 *        set_config / set_module_config admin message.
 */
class AdvancedSettings
{
  public:
    struct Section;

    explicit AdvancedSettings(TFTView_320x240 &view) : view(view) {}
    void init(void);
    // admin answer from another node, and the ACK/NAK of our admin requests; false if not ours
    void remoteAdmin(uint32_t from, const meshtastic_AdminMessage &admin);
    bool routing(uint32_t from, uint32_t id, const meshtastic_Routing &routing);

  private:
    void open(void);
    void showMenu(void);
    void showSection(const Section &section);
    void apply(void);
    void keyboard(lv_obj_t *textarea, bool numeric);
    void *values(const Section &section, size_t &size, bool &received);
    void *storage(const Section &section, size_t &size, bool *&has);
    bool remote(void) const;
    void refreshTargets(void);
    void requestRemote(const Section &section);
    void sendRemote(meshtastic_AdminMessage &admin);
    void setStatus(const char *text, bool error);
    void refreshView(const Section &section, const void *values);
    void addFixedPosition(void);
    void fixedPosition(bool set);

    static void onOpen(lv_event_t *e);
    static void onSection(lv_event_t *e);
    static void onApply(lv_event_t *e);
    static void onBack(lv_event_t *e);
    static void onTarget(lv_event_t *e);
    static void onTimer(lv_timer_t *timer);
    static void onFixedSet(lv_event_t *e);
    static void onFixedRemove(lv_event_t *e);

    TFTView_320x240 &view;
    lv_obj_t *panel = nullptr;
    lv_obj_t *topPanel = nullptr;
    lv_obj_t *menu = nullptr; // list of sections
    lv_obj_t *page = nullptr; // the open section: form, buttons, status
    lv_obj_t *status = nullptr;
    const Section *current = nullptr;
    fwplus::SettingsForm form;
    // Position section: the fixed position, set and removed with its own admin messages
    fwplus::SettingsForm fixedForm;
    meshtastic_Position fixedValues = meshtastic_Position_init_zero;
    lv_obj_t *fixedStatus = nullptr;

    // remote administration: the node the forms edit, and its config as it answered
    lv_obj_t *targetDropdown = nullptr;
    std::vector<uint32_t> targetChoices;
    uint32_t target = 0; // 0 or the own node: local
    meshtastic_LocalConfig remoteConfig = meshtastic_LocalConfig_init_zero;
    meshtastic_LocalModuleConfig remoteModules = meshtastic_LocalModuleConfig_init_zero;
    meshtastic_AdminMessage_session_passkey_t passkey = {0, {0}};
    uint32_t passkeyTick = 0;       // lv_tick_get() of the last passkey; 0: none
    uint32_t requestId = 0;         // our last admin request to the target
    uint32_t requestTick = 0;       // when it went out; 0: not waiting
    bool applyAfterSession = false; // apply() waits for a fresh session passkey
    bool requestIsSet = false;      // the last request changes the config (vs. asks for it)
};
