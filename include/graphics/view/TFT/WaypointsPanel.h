#pragma once

#include "graphics/view/TFT/SettingsForm.h"
#include "lvgl.h"
#include "meshtastic/mesh.pb.h"
#include <cstdint>
#include <map>
#include <unordered_map>
#include <vector>

class TFTView_320x240;

/**
 * @brief Waypoints the mesh shares (WAYPOINT_APP): kept as they come, drawn on the map, listed in
 *        Tools > Waypoints, where new ones are made and the own ones deleted.
 */
class WaypointsPanel
{
  public:
    explicit WaypointsPanel(TFTView_320x240 &view) : view(view) {}
    void init(void);
    void update(uint32_t from, const meshtastic_Waypoint &waypoint);
    // the map was just created: put the known waypoints on it
    void addAllToMap(void);

  private:
    struct Entry {
        meshtastic_Waypoint waypoint;
        uint32_t from;
    };
    // what the new waypoint form edits
    struct Draft {
        char name[30];
        char description[100];
        int32_t latitude_i;
        int32_t longitude_i;
        uint32_t hours; // expires after this many hours, 0 = never
        bool locked;
    };

    void open(void);
    void render(void);
    void resetDraft(void);
    void sendDraft(void);
    void remove(uint32_t id, bool broadcast);
    void details(uint32_t id);
    void showOnMap(uint32_t id);
    void addToMap(const Entry &entry);
    void removeFromMap(uint32_t id);
    bool expired(const meshtastic_Waypoint &waypoint) const;
    bool mayDelete(const Entry &entry) const;
    void report(const char *text, bool error);

    static void onOpen(lv_event_t *e);
    static void onRow(lv_event_t *e);
    static void onSend(lv_event_t *e);
    static void onMarker(lv_event_t *e);
    static void onTimer(lv_timer_t *timer);

    TFTView_320x240 &view;
    lv_obj_t *panel = nullptr;
    lv_obj_t *topPanel = nullptr;
    lv_obj_t *table = nullptr;
    lv_obj_t *formBox = nullptr;
    lv_obj_t *statusLabel = nullptr;
    fwplus::SettingsForm form;
    Draft draft{};

    std::map<uint32_t, Entry> entries;                // by waypoint id
    std::vector<uint32_t> rows;                       // waypoint of each table row (after the heading)
    std::unordered_map<uint32_t, lv_obj_t *> markers; // map marker of each waypoint
};
