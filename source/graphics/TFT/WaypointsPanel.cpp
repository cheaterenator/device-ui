#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

#include "graphics/view/TFT/WaypointsPanel.h"
#include "graphics/common/ViewController.h"
#include "graphics/map/MapPanel.h"
#include "graphics/view/TFT/FwPlusFormat.h"
#include "graphics/view/TFT/FwPlusWidgets.h"
#include "graphics/view/TFT/NodeChooser.h"
#include "graphics/view/TFT/NoticePopup.h"
#include "graphics/view/TFT/TFTView_320x240.h"
#include "images.h"
#include "lv_i18n.h"
#include "styles.h"
#include "ui.h"
#include "util/ILog.h"
#include <cstdio>
#include <cstring>

using namespace fwplus;

namespace
{
constexpr size_t maxWaypoints = 64;
const lv_color_t markerColor = LV_COLOR_MAKE(0xff, 0x8c, 0x00);

bool validTime(time_t t)
{
    return t > 1000000 && t < (time_t)UINT32_MAX;
}

} // namespace

// the form's table needs the Draft layout; it is private to the class, so build the fields here
#define DRAFT_FIELD(kind, member, label, lo, hi, unit)                                                                           \
    Field                                                                                                                        \
    {                                                                                                                            \
        label, FieldKind::kind, (uint16_t)offsetof(Draft, member), (uint8_t)sizeof(((Draft *)nullptr)->member), false, lo, hi,   \
            0, nullptr, 0, unit                                                                                                  \
    }

void WaypointsPanel::init(void)
{
    GroupGuard guard(view.defaultPanelGroup);
    createToolButton(_("Waypoints"), onOpen, this);
    topPanel = createTopPanel(_("Waypoints"));
    panel = createContentPanel();

    const int32_t widths[] = {120, 60};
    table = createTable(panel, 3, widths, TFTView_320x240::ui_event_statistics_table);
    // rows open the waypoint: the table takes clicks, unlike the read-only tables elsewhere
    lv_obj_add_flag(table, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(table, onRow, LV_EVENT_VALUE_CHANGED, this);

    lv_obj_t *heading = createLabel(panel, _("New waypoint"));
    lv_obj_set_style_text_color(heading, lv_palette_main(LV_PALETTE_GREEN), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(heading, 6, LV_PART_MAIN | LV_STATE_DEFAULT);
    formBox = createBox(panel);
    lv_obj_set_flex_flow(formBox, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(formBox, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_t *row = createRow(panel);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    createButton(row, _("Send"), 90, onSend, this);
    statusLabel = createLabel(panel, "");

    lv_timer_create(onTimer, 30 * 1000, this);
    render();
}

void WaypointsPanel::resetDraft(void)
{
    draft = Draft{};
    draft.hours = 24;
    const NodeRecord *own = view.nodeRecord(view.ownNode);
    if (own && own->position.known) {
        draft.latitude_i = own->position.latitude;
        draft.longitude_i = own->position.longitude;
    }
    static const Field fields[] = {
        DRAFT_FIELD(Text, name, "Name", 0, 0, nullptr),
        DRAFT_FIELD(Text, description, "Description", 0, 0, nullptr),
        DRAFT_FIELD(Coord, latitude_i, "Latitude", -90, 90, nullptr),
        DRAFT_FIELD(Coord, longitude_i, "Longitude", -180, 180, nullptr),
        DRAFT_FIELD(Number, hours, "Expires after (0 = never)", 0, 8760, "h"),
        DRAFT_FIELD(Bool, locked, "Only I may change it", 0, 0, nullptr),
    };
    GroupGuard guard(view.defaultPanelGroup);
    lv_obj_clean(formBox);
    form.build(formBox, fields, sizeof(fields) / sizeof(fields[0]), &draft,
               [this](lv_obj_t *textarea, bool numeric) { view.fwplusKeyboard(textarea, numeric); });
}

void WaypointsPanel::open(void)
{
    resetDraft();
    report("", false);
    render();
    view.ui_set_active(objects.settings_button, panel, topPanel);
    if (lv_obj_t *first = lv_obj_get_child(formBox, 1))
        lv_group_focus_obj(first);
}

bool WaypointsPanel::expired(const meshtastic_Waypoint &waypoint) const
{
    const time_t now = view.actTime;
    return waypoint.expire && validTime(now) && (time_t)waypoint.expire <= now;
}

bool WaypointsPanel::mayDelete(const Entry &entry) const
{
    return entry.from == view.ownNode || entry.waypoint.locked_to == 0 || entry.waypoint.locked_to == view.ownNode;
}

void WaypointsPanel::update(uint32_t from, const meshtastic_Waypoint &waypoint)
{
    // an expire time in the past is how a waypoint gets deleted
    if (expired(waypoint)) {
        remove(waypoint.id, false);
        return;
    }
    if (!waypoint.has_latitude_i || !waypoint.has_longitude_i)
        return;
    auto it = entries.find(waypoint.id);
    if (it == entries.end() && entries.size() >= maxWaypoints) {
        // full: drop the one expiring first (never-expiring ones last)
        auto drop = entries.begin();
        for (auto e = entries.begin(); e != entries.end(); ++e)
            if (e->second.waypoint.expire &&
                (!drop->second.waypoint.expire || e->second.waypoint.expire < drop->second.waypoint.expire))
                drop = e;
        remove(drop->first, false);
    }
    Entry &entry = entries[waypoint.id];
    entry.waypoint = waypoint;
    entry.from = from;
    addToMap(entry);
    if (!lv_obj_has_flag(panel, LV_OBJ_FLAG_HIDDEN))
        render();
}

void WaypointsPanel::remove(uint32_t id, bool broadcast)
{
    auto it = entries.find(id);
    if (it == entries.end())
        return;
    if (broadcast) {
        meshtastic_Waypoint deletion = it->second.waypoint;
        deletion.expire = 1; // in the past: receivers delete it
        view.controller->sendWaypoint(0, view.db.config.lora.hop_limit, deletion);
    }
    removeFromMap(id);
    entries.erase(it);
    if (!lv_obj_has_flag(panel, LV_OBJ_FLAG_HIDDEN))
        render();
}

void WaypointsPanel::render(void)
{
    TableWriter t(table);
    t.row(_("Name"), _("From"), _("Distance"));
    rows.clear();
    const NodeRecord *own = view.nodeRecord(view.ownNode);
    for (const auto &it : entries) {
        const meshtastic_Waypoint &w = it.second.waypoint;
        char from[8], distance[24] = "-";
        nodeShortName(from, sizeof(from), view.nodeStore, it.second.from);
        if (own && own->position.hasCoordinates())
            formatDistance(distance, sizeof(distance),
                           distanceMeters(own->position.latitude, own->position.longitude, w.latitude_i, w.longitude_i));
        t.row(w.name[0] ? w.name : _("(no name)"), from, distance);
        rows.push_back(it.first);
    }
    if (entries.empty())
        t.row(_("No waypoints yet."), "", "");
    t.finish();
}

void WaypointsPanel::sendDraft(void)
{
    view.fwplusKeyboard(nullptr, false);
    Draft edited = draft;
    std::string error;
    if (!form.read(&edited, error)) {
        report(error.c_str(), true);
        return;
    }
    if (!edited.name[0]) {
        report(_("Give the waypoint a name."), true);
        return;
    }
    if (!edited.latitude_i && !edited.longitude_i) {
        report(_("Enter the coordinates first."), true);
        return;
    }
    const time_t now = view.actTime;
    if (edited.hours && !validTime(now)) {
        report(_("The node has no time yet: send it without expiry."), true);
        return;
    }

    meshtastic_Waypoint w = meshtastic_Waypoint_init_zero;
    // random enough: the time and the uptime counter mixed with the own node number
    w.id = (uint32_t)(lv_tick_get() * 2654435761u) ^ view.ownNode ^ (uint32_t)now;
    if (!w.id)
        w.id = 1;
    w.has_latitude_i = true;
    w.latitude_i = edited.latitude_i;
    w.has_longitude_i = true;
    w.longitude_i = edited.longitude_i;
    w.expire = edited.hours ? (uint32_t)now + edited.hours * 3600 : 0;
    w.locked_to = edited.locked ? view.ownNode : 0;
    snprintf(w.name, sizeof(w.name), "%s", edited.name);
    snprintf(w.description, sizeof(w.description), "%s", edited.description);

    if (!view.controller->sendWaypoint(0, view.db.config.lora.hop_limit, w)) {
        report(_("Could not send to the node."), true);
        return;
    }
    // the own broadcast does not come back: keep it right away
    update(view.ownNode, w);
    resetDraft();
    report(_("Waypoint sent on the primary channel."), false);
}

void WaypointsPanel::details(uint32_t id)
{
    auto it = entries.find(id);
    if (it == entries.end())
        return;
    const Entry &entry = it->second;
    const meshtastic_Waypoint &w = entry.waypoint;
    char from[8], expires[40], text[256];
    nodeShortName(from, sizeof(from), view.nodeStore, entry.from);
    const time_t now = view.actTime;
    if (!w.expire)
        snprintf(expires, sizeof(expires), "%s", _("never"));
    else if (validTime(now) && (time_t)w.expire > now)
        formatDuration(expires, sizeof(expires), (uint32_t)(w.expire - now));
    else
        snprintf(expires, sizeof(expires), "?");
    snprintf(text, sizeof(text), "%s%s%s: %s\n%s: %s\n%.5f, %.5f", w.description, w.description[0] ? "\n" : "", _("From"), from,
             _("Expires in"), expires, w.latitude_i * 1e-7, w.longitude_i * 1e-7);

    std::vector<DialogButton> buttons;
    if (mayDelete(entry))
        buttons.push_back({_("Delete"), [this, id](const std::string &) { remove(id, true); }});
    buttons.push_back({_("Map"), [this, id](const std::string &) { showOnMap(id); }});
    buttons.push_back({_("Close"), nullptr});
    showDialog(w.name[0] ? w.name : _("Waypoint"), text, markerColor, false, std::move(buttons));
}

void WaypointsPanel::showOnMap(uint32_t id)
{
    auto it = entries.find(id);
    if (it == entries.end())
        return;
    view.ui_set_active(objects.map_button, objects.map_panel, objects.top_map_panel);
    if (!view.map)
        view.loadMap();
    if (view.map)
        view.map->setScrolledPosition(it->second.waypoint.latitude_i * 1e-7, it->second.waypoint.longitude_i * 1e-7);
}

void WaypointsPanel::addToMap(const Entry &entry)
{
    if (!view.map)
        return; // the map adds them all once it is opened
    const meshtastic_Waypoint &w = entry.waypoint;
    auto it = markers.find(w.id);
    if (it != markers.end()) {
        lv_label_set_text(lv_obj_get_child(it->second, 0), w.name);
        view.map->update(w.id, w.latitude_i * 1e-7, w.longitude_i * 1e-7);
        return;
    }
    GroupGuard guard(view.defaultPanelGroup);
    lv_obj_t *img = lv_image_create(objects.raw_map_panel);
#if LV_USE_GESTURE_RECOGNITION
    lv_obj_add_flag(img, LV_OBJ_FLAG_EVENT_BUBBLE);
#endif
    lv_obj_set_size(img, 40, 35);
    lv_image_set_src(img, &img_node_location_pin24_image);
    lv_image_set_inner_align(img, LV_IMAGE_ALIGN_TOP_MID);
    lv_obj_set_style_image_recolor(img, markerColor, LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(img, 255, LV_PART_MAIN);
    lv_obj_set_style_pad_all(img, 0, LV_PART_MAIN);
    lv_obj_t *label = lv_label_create(img);
    lv_obj_set_size(label, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_text_color(label, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_align(label, LV_ALIGN_BOTTOM_MID, LV_PART_MAIN);
    lv_label_set_text(label, w.name);
    lv_obj_add_flag(img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(img, onMarker, LV_EVENT_CLICKED, this);
    lv_obj_set_user_data(img, (void *)(uintptr_t)w.id);
    markers[w.id] = img;

    view.map->add(w.id, w.latitude_i * 1e-7, w.longitude_i * 1e-7, [this](uint32_t id, uint16_t x, uint16_t y, uint8_t zoom) {
        auto found = markers.find(id);
        if (found == markers.end())
            return;
        lv_obj_t *marker = found->second;
        if (!x && !y && !zoom) {
            lv_obj_add_flag(marker, LV_OBJ_FLAG_HIDDEN);
            return;
        }
        lv_obj_move_foreground(marker);
        lv_obj_remove_flag(marker, LV_OBJ_FLAG_HIDDEN);
        // names from zoom 7 on, as for nodes
        lv_obj_set_flag(lv_obj_get_child(marker, 0), LV_OBJ_FLAG_HIDDEN, zoom < 7);
        lv_obj_set_pos(marker, x - 20, y - 24); // pin needle at 24 in the 40x35 image
    });
    view.updateLocationMap(view.map->getObjectsOnMap());
}

void WaypointsPanel::removeFromMap(uint32_t id)
{
    auto it = markers.find(id);
    if (it == markers.end())
        return;
    if (view.map) {
        view.map->remove(id);
        view.updateLocationMap(view.map->getObjectsOnMap());
    }
    lv_obj_delete(it->second);
    markers.erase(it);
}

void WaypointsPanel::addAllToMap(void)
{
    for (const auto &it : entries)
        addToMap(it.second);
}

void WaypointsPanel::report(const char *text, bool error)
{
    lv_label_set_text(statusLabel, text);
    lv_obj_set_style_text_color(statusLabel, lv_palette_main(error ? LV_PALETTE_RED : LV_PALETTE_GREEN),
                                LV_PART_MAIN | LV_STATE_DEFAULT);
}

void WaypointsPanel::onOpen(lv_event_t *e)
{
    static_cast<WaypointsPanel *>(lv_event_get_user_data(e))->open();
}

void WaypointsPanel::onRow(lv_event_t *e)
{
    WaypointsPanel *self = static_cast<WaypointsPanel *>(lv_event_get_user_data(e));
    uint32_t row = 0, col = 0;
    lv_table_get_selected_cell(self->table, &row, &col);
    if (row >= 1 && row - 1 < self->rows.size())
        self->details(self->rows[row - 1]);
}

void WaypointsPanel::onSend(lv_event_t *e)
{
    static_cast<WaypointsPanel *>(lv_event_get_user_data(e))->sendDraft();
}

void WaypointsPanel::onMarker(lv_event_t *e)
{
    WaypointsPanel *self = static_cast<WaypointsPanel *>(lv_event_get_user_data(e));
    self->details((uint32_t)(uintptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e)));
}

void WaypointsPanel::onTimer(lv_timer_t *timer)
{
    // waypoints run out on their own
    WaypointsPanel *self = static_cast<WaypointsPanel *>(lv_timer_get_user_data(timer));
    std::vector<uint32_t> gone;
    for (const auto &it : self->entries)
        if (self->expired(it.second.waypoint))
            gone.push_back(it.first);
    for (uint32_t id : gone)
        self->remove(id, false);
}

// TFTView_320x240 side

void TFTView_320x240::waypointsInit(void)
{
    waypoints = new WaypointsPanel(*this);
    waypoints->init();
}

void TFTView_320x240::waypointsToMap(void)
{
    if (waypoints)
        waypoints->addAllToMap();
}

void TFTView_320x240::updateWaypoint(uint32_t from, const meshtastic_Waypoint &waypoint)
{
    if (waypoints)
        waypoints->update(from, waypoint);
}

#endif
