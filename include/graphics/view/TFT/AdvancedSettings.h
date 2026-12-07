#pragma once

#include "graphics/view/TFT/SettingsForm.h"
#include "lvgl.h"
#include "meshtastic/mesh.pb.h"
#include <cstddef>
#include <string>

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

  private:
    void open(void);
    void showMenu(void);
    void showSection(const Section &section);
    void apply(void);
    void keyboard(lv_obj_t *textarea, bool numeric);
    void *values(const Section &section, size_t &size, bool &received) const;
    void setStatus(const char *text, bool error);
    void refreshView(const Section &section, const void *values);
    void addFixedPosition(void);
    void fixedPosition(bool set);

    static void onOpen(lv_event_t *e);
    static void onSection(lv_event_t *e);
    static void onApply(lv_event_t *e);
    static void onBack(lv_event_t *e);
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
};
