#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

// Module configs the view keeps a copy of (for the settings forms), and the firmware's own messages
// for the user (ClientNotification, LockdownStatus).

#include "graphics/view/TFT/NoticePopup.h"
#include "graphics/view/TFT/TFTView_320x240.h"
#include "lv_i18n.h"
#include "ui.h"
#include "util/ILog.h"
#include <cstdio>

#define STORE_MODULE(field)                                                                                                      \
    do {                                                                                                                         \
        db.module_config.field = cfg;                                                                                            \
        db.module_config.has_##field = true;                                                                                     \
    } while (0)

void TFTView_320x240::updateSerialModule(const meshtastic_ModuleConfig_SerialConfig &cfg)
{
    STORE_MODULE(serial);
}

void TFTView_320x240::updateStoreForwardModule(const meshtastic_ModuleConfig_StoreForwardConfig &cfg)
{
    STORE_MODULE(store_forward);
}

void TFTView_320x240::updateRangeTestModule(const meshtastic_ModuleConfig_RangeTestConfig &cfg)
{
    STORE_MODULE(range_test);
}

void TFTView_320x240::updateTelemetryModule(const meshtastic_ModuleConfig_TelemetryConfig &cfg)
{
    STORE_MODULE(telemetry);
}

void TFTView_320x240::updateCannedMessageModule(const meshtastic_ModuleConfig_CannedMessageConfig &cfg)
{
    STORE_MODULE(canned_message);
}

void TFTView_320x240::updateAudioModule(const meshtastic_ModuleConfig_AudioConfig &cfg)
{
    STORE_MODULE(audio);
}

void TFTView_320x240::updateRemoteHardwareModule(const meshtastic_ModuleConfig_RemoteHardwareConfig &cfg)
{
    STORE_MODULE(remote_hardware);
}

void TFTView_320x240::updateNeighborInfoModule(const meshtastic_ModuleConfig_NeighborInfoConfig &cfg)
{
    STORE_MODULE(neighbor_info);
}

void TFTView_320x240::updateAmbientLightingModule(const meshtastic_ModuleConfig_AmbientLightingConfig &cfg)
{
    STORE_MODULE(ambient_lighting);
}

void TFTView_320x240::updateDetectionSensorModule(const meshtastic_ModuleConfig_DetectionSensorConfig &cfg)
{
    STORE_MODULE(detection_sensor);
}

void TFTView_320x240::updatePaxCounterModule(const meshtastic_ModuleConfig_PaxcounterConfig &cfg)
{
    STORE_MODULE(paxcounter);
}

void TFTView_320x240::updateModuleConfig(const meshtastic_ModuleConfig &module)
{
    switch (module.which_payload_variant) {
    case meshtastic_ModuleConfig_statusmessage_tag: {
        const auto &cfg = module.payload_variant.statusmessage;
        STORE_MODULE(statusmessage);
        break;
    }
    case meshtastic_ModuleConfig_traffic_management_tag: {
        const auto &cfg = module.payload_variant.traffic_management;
        STORE_MODULE(traffic_management);
        break;
    }
    case meshtastic_ModuleConfig_tak_tag: {
        const auto &cfg = module.payload_variant.tak;
        STORE_MODULE(tak);
        break;
    }
    case meshtastic_ModuleConfig_mesh_beacon_tag: {
        const auto &cfg = module.payload_variant.mesh_beacon;
        STORE_MODULE(mesh_beacon);
        break;
    }
    default:
        ILOG_DEBUG("module config variant %u not kept", module.which_payload_variant);
        break;
    }
}

#undef STORE_MODULE

/**
 * @brief ACK/NAK of a request one of the fw+ tools sent (OnDemand, remote admin, remote GPIO)
 */
bool TFTView_320x240::handleRequestResult(uint32_t from, uint32_t requestId, const meshtastic_Routing &routing)
{
    return onDemandRouting(from, requestId, routing) || advancedSettingsRouting(from, requestId, routing) ||
           remoteHardwareRouting(from, requestId, routing);
}

/**
 * @brief on-screen keyboard for a text field of the fw+ panels; nullptr hides it again
 */
void TFTView_320x240::fwplusKeyboard(lv_obj_t *textarea, bool numeric)
{
    static lv_obj_t *lastTextarea = nullptr;
    if (!textarea) {
        if (!objects.keyboard || lv_obj_has_flag(objects.keyboard, LV_OBJ_FLAG_HIDDEN))
            return;
        lv_keyboard_set_mode(objects.keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
        lv_obj_add_flag(objects.keyboard, LV_OBJ_FLAG_HIDDEN);
        // the keyboard's own handler moves the focus to the message input; bring it back afterwards
        if (lastTextarea)
            lv_async_call(
                [](void *ta) {
                    if (lv_obj_is_valid((lv_obj_t *)ta) && !lv_obj_has_flag_any((lv_obj_t *)ta, LV_OBJ_FLAG_HIDDEN))
                        lv_group_focus_obj((lv_obj_t *)ta);
                },
                lastTextarea);
        return;
    }
    lastTextarea = textarea;
    lv_obj_scroll_to_view(textarea, LV_ANIM_OFF);
    lv_keyboard_set_mode(objects.keyboard, numeric ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_obj_remove_flag(objects.keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(objects.keyboard); // the fw+ panels were created after it and would cover it
    showKeyboard(textarea);
}

void TFTView_320x240::notifyClient(const meshtastic_ClientNotification &n)
{
    const char *title;
    lv_color_t accent;
    switch (n.level) {
    case meshtastic_LogRecord_Level_CRITICAL:
    case meshtastic_LogRecord_Level_ERROR:
        title = _("Error");
        accent = lv_palette_main(LV_PALETTE_RED);
        break;
    case meshtastic_LogRecord_Level_WARNING:
        title = _("Warning");
        accent = lv_palette_main(LV_PALETTE_ORANGE);
        break;
    case meshtastic_LogRecord_Level_DEBUG:
    case meshtastic_LogRecord_Level_TRACE:
        ILOG_DEBUG("client notification: %s", n.message);
        return;
    default:
        title = _("Information");
        accent = lv_palette_main(LV_PALETTE_BLUE);
        break;
    }

    const char *text = n.message;
    char buf[96];
    if (!text[0]) {
        // structured notifications may come without text
        switch (n.which_payload_variant) {
        case meshtastic_ClientNotification_duplicated_public_key_tag:
            text = _("Another node uses this node's public key.");
            break;
        case meshtastic_ClientNotification_low_entropy_key_tag:
            text = _("This node's key is weak; generate a new one.");
            break;
        case meshtastic_ClientNotification_key_verification_number_request_tag:
        case meshtastic_ClientNotification_key_verification_number_inform_tag:
        case meshtastic_ClientNotification_key_verification_final_tag:
            text = _("Key verification is not supported here yet; finish it in the phone app.");
            break;
        default:
            snprintf(buf, sizeof(buf), _("Notification type %d"), (int)n.type);
            text = buf;
            break;
        }
    }
    ILOG_INFO("client notification (level %d): %s", (int)n.level, text);
    fwplus::showNotice(title, text, accent);
}

void TFTView_320x240::updateLockdownStatus(const meshtastic_LockdownStatus &status)
{
    const char *what;
    switch (status.state) {
    case meshtastic_LockdownStatus_State_LOCKED:
        what = _("The node's storage is locked.");
        break;
    case meshtastic_LockdownStatus_State_NEEDS_PROVISION:
        what = _("The node's storage lock needs to be set up.");
        break;
    case meshtastic_LockdownStatus_State_UNLOCK_FAILED:
        what = _("Unlocking the node's storage failed.");
        break;
    default:
        return; // unlocked, disabled or unknown: nothing to tell
    }
    char text[160];
    if (status.lock_reason[0])
        snprintf(text, sizeof(text), "%s (%s)\n%s", what, status.lock_reason, _("Unlock it with the phone app or the CLI."));
    else
        snprintf(text, sizeof(text), "%s\n%s", what, _("Unlock it with the phone app or the CLI."));
    fwplus::showNotice(_("Locked"), text, lv_palette_main(LV_PALETTE_ORANGE));
}

#endif
