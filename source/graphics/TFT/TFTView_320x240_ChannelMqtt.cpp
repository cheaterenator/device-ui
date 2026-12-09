#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

// Settings > Channel > modify: the channel's MQTT uplink and downlink switches, added below the
// pre-shared key of the generated panel, which grows to make room for them.

#include "graphics/view/TFT/TFTView_320x240.h"
#include "lv_i18n.h"
#include "ui.h"

namespace
{
constexpr int32_t rowY = 110;       // just below the pre-shared key field
constexpr int32_t extraHeight = 30; // what the panel grows by
} // namespace

static lv_obj_t *addSwitch(lv_obj_t *row, const char *text)
{
    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(0x7ff5f9), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_t *sw = lv_switch_create(row);
    lv_obj_set_size(sw, 40, 20);
    return sw;
}

void TFTView_320x240::channelMqttInit(void)
{
    lv_obj_t *panel = objects.settings_modify_channel_panel;
    lv_obj_set_height(panel, lv_obj_get_style_height(panel, LV_PART_MAIN) + extraHeight);
    // the trash button sits in the OK/Cancel row, which follows the panel's bottom edge
    lv_obj_t *trash = objects.settings_modify_trash_button;
    lv_obj_set_y(trash, lv_obj_get_style_y(trash, LV_PART_MAIN) + extraHeight);

    lv_obj_t *row = lv_obj_create(panel);
    lv_obj_remove_style_all(row);
    lv_obj_set_pos(row, 0, rowY);
    lv_obj_set_size(row, LV_PCT(90), 24);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    channelUplinkSwitch = addSwitch(row, _("Uplink"));
    channelDownlinkSwitch = addSwitch(row, _("Downlink"));
}

void TFTView_320x240::channelMqttLoad(const meshtastic_ChannelSettings &settings)
{
    lv_obj_set_state(channelUplinkSwitch, LV_STATE_CHECKED, settings.uplink_enabled);
    lv_obj_set_state(channelDownlinkSwitch, LV_STATE_CHECKED, settings.downlink_enabled);
}

void TFTView_320x240::channelMqttStore(meshtastic_ChannelSettings &settings) const
{
    settings.uplink_enabled = lv_obj_has_state(channelUplinkSwitch, LV_STATE_CHECKED);
    settings.downlink_enabled = lv_obj_has_state(channelDownlinkSwitch, LV_STATE_CHECKED);
}

#endif
