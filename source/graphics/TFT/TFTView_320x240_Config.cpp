#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

// Module configs the view keeps a copy of (for the settings forms), and the firmware's own messages
// for the user (ClientNotification, LockdownStatus).

#include "graphics/common/ViewController.h"
#include "graphics/view/TFT/NodeDetailsPanel.h"
#include "graphics/view/TFT/NoticePopup.h"
#include "graphics/view/TFT/TFTView_320x240.h"
#include "lv_i18n.h"
#include "ui.h"
#include "util/ILog.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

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

    switch (n.which_payload_variant) {
    case meshtastic_ClientNotification_key_verification_number_request_tag:
    case meshtastic_ClientNotification_key_verification_number_inform_tag:
    case meshtastic_ClientNotification_key_verification_final_tag:
        keyVerificationDialog(n);
        return;
    default:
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
        default:
            snprintf(buf, sizeof(buf), _("Notification type %d"), (int)n.type);
            text = buf;
            break;
        }
    }
    ILOG_INFO("client notification (level %d): %s", (int)n.level, text);
    fwplus::showNotice(title, text, accent);
}

bool TFTView_320x240::sendKeyVerification(meshtastic_KeyVerificationAdmin_MessageType type, uint32_t remote, uint64_t nonce,
                                          uint32_t securityNumber)
{
    meshtastic_AdminMessage admin = meshtastic_AdminMessage_init_zero;
    admin.which_payload_variant = meshtastic_AdminMessage_key_verification_tag;
    admin.key_verification.message_type = type;
    admin.key_verification.remote_nodenum = remote;
    admin.key_verification.nonce = nonce;
    if (type == meshtastic_KeyVerificationAdmin_MessageType_PROVIDE_SECURITY_NUMBER) {
        admin.key_verification.has_security_number = true;
        admin.key_verification.security_number = securityNumber;
    }
    // the KeyVerificationModule only acts on requests from the attached client (from == 0)
    return controller->sendAdminMessage(admin, ownNode);
}

/**
 * @brief the steps of a key verification as dialogs: enter the other node's number (initiator), see the
 *        own number (other side), then compare the characters both show and confirm or reject
 */
void TFTView_320x240::keyVerificationDialog(const meshtastic_ClientNotification &n)
{
    const char *title = _("Key verification");
    const lv_color_t accent = lv_palette_main(LV_PALETTE_BLUE);
    char text[200];
    switch (n.which_payload_variant) {
    case meshtastic_ClientNotification_key_verification_number_request_tag: {
        const auto &r = n.payload_variant.key_verification_number_request;
        const uint64_t nonce = r.nonce;
        snprintf(text, sizeof(text), _("Enter the security number %s shows."), r.remote_longname);
        fwplus::showDialog(title, text, accent, true,
                           {{_("Cancel"),
                             [this, nonce](const std::string &) {
                                 sendKeyVerification(meshtastic_KeyVerificationAdmin_MessageType_DO_NOT_VERIFY, 0, nonce);
                             }},
                            {_("OK"), [this, nonce](const std::string &typed) {
                                 sendKeyVerification(meshtastic_KeyVerificationAdmin_MessageType_PROVIDE_SECURITY_NUMBER, 0,
                                                     nonce, (uint32_t)strtoul(typed.c_str(), nullptr, 10));
                             }}});
        break;
    }
    case meshtastic_ClientNotification_key_verification_number_inform_tag: {
        const auto &r = n.payload_variant.key_verification_number_inform;
        snprintf(text, sizeof(text), _("%s wants to verify keys. Tell them this number:\n%03u %03u"), r.remote_longname,
                 (unsigned)(r.security_number / 1000), (unsigned)(r.security_number % 1000));
        fwplus::showNotice(title, text, accent);
        break;
    }
    case meshtastic_ClientNotification_key_verification_final_tag: {
        const auto &r = n.payload_variant.key_verification_final;
        const uint64_t nonce = r.nonce;
        // the node this is about: the one we started with, else the one with that long name
        uint32_t remote = r.isSender ? keyVerificationTarget : 0;
        if (!remote) {
            for (const auto &it : nodeStore.records())
                if (it.second.hasUser && strcmp(it.second.user.long_name, r.remote_longname) == 0)
                    remote = it.first;
        }
        snprintf(text, sizeof(text), _("Does %s show the same characters?\n%s"), r.remote_longname, r.verification_characters);
        fwplus::showDialog(title, text, accent, false,
                           {{_("No"),
                             [this, nonce](const std::string &) {
                                 sendKeyVerification(meshtastic_KeyVerificationAdmin_MessageType_DO_NOT_VERIFY, 0, nonce);
                             }},
                            {_("Yes"), [this, nonce, remote](const std::string &) {
                                 if (sendKeyVerification(meshtastic_KeyVerificationAdmin_MessageType_DO_VERIFY, 0, nonce) &&
                                     remote && nodeDetails)
                                     nodeDetails->keyVerified(remote, true);
                             }}});
        keyVerificationTarget = 0;
        break;
    }
    default:
        break;
    }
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
