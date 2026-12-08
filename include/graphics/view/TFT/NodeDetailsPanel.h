#pragma once

#include "graphics/common/FwPlus.h"
#include "lvgl.h"
#include "meshtastic/mesh.pb.h"
#include "meshtastic/telemetry.pb.h"
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class TFTView_320x240;

/**
 * @brief Tools > Node details: everything known about one node (identity, radio, position, all
 *        telemetry kinds, the neighbors it reports) with favorite / ignore / telemetry request /
 *        map / message actions.
 */
class NodeDetailsPanel
{
  public:
    explicit NodeDetailsPanel(TFTView_320x240 &view) : view(view) {}
    void init(void);
    void open(uint32_t node = 0);

    // full telemetry and neighbor reports, kept for the nodes that send them (capped)
    void deviceMetrics(uint32_t id, const meshtastic_DeviceMetrics &m) { put(device, id, m, 32); }
    void environmentMetrics(uint32_t id, const meshtastic_EnvironmentMetrics &m) { put(environment, id, m, 16); }
    void airQualityMetrics(uint32_t id, const meshtastic_AirQualityMetrics &m) { put(airQuality, id, m, 8); }
    void powerMetrics(uint32_t id, const meshtastic_PowerMetrics &m) { put(power, id, m, 8); }
    void neighborInfo(uint32_t id, const meshtastic_NeighborInfo &info) { put(neighbors, id, info, 16); }
#ifdef HAS_FWPLUS_ONDEMAND
    // fw+ OnDemand: whether the node's user is around, and its NodeStats (broadcast or answered)
    void presence(uint32_t id, const meshtastic_Presence &p) { put(presences, id, p, 64); }
    void nodeStats(uint32_t id, const meshtastic_NodeStats &s) { put(fwplusStats, id, s, 16); }
#endif
    // something about `id` changed: redraw if it is the one shown
    void changed(uint32_t id);
    // the owner compared this node's key with it in person (NodeInfo.is_key_manually_verified)
    void keyVerified(uint32_t id, bool verified);

  private:
    template <class T> struct Latest {
        T value;
        uint32_t tick; // lv_tick_get() when it came
    };
    template <class T> using Recent = std::unordered_map<uint32_t, Latest<T>>;

    template <class T> void put(Recent<T> &recent, uint32_t id, const T &value, size_t cap)
    {
        if (!recent.count(id) && recent.size() >= cap) {
            // make room: forget the stalest node other than the one shown
            auto stalest = recent.end();
            for (auto it = recent.begin(); it != recent.end(); ++it)
                if (it->first != shown &&
                    (stalest == recent.end() || lv_tick_elaps(it->second.tick) > lv_tick_elaps(stalest->second.tick)))
                    stalest = it;
            if (stalest != recent.end())
                recent.erase(stalest);
        }
        recent[id] = Latest<T>{value, lv_tick_get() | 1};
        changed(id);
    }

    void render(void);
    void renderActions(void);
    void setFavorite(bool favorite);
    void setIgnored(bool ignored);
    void requestTelemetry(void);
    void verifyKey(void);
    void report(const char *text, bool error);

    static void onOpen(lv_event_t *e);
    static void onNodeSelected(lv_event_t *e);
    static void onFavorite(lv_event_t *e);
    static void onIgnore(lv_event_t *e);
    static void onTelemetry(lv_event_t *e);
    static void onMap(lv_event_t *e);
    static void onMessage(lv_event_t *e);
    static void onVerify(lv_event_t *e);
    static void onTimer(lv_timer_t *timer);

    TFTView_320x240 &view;
    lv_obj_t *panel = nullptr;
    lv_obj_t *topPanel = nullptr;
    lv_obj_t *nodeDropdown = nullptr;
    lv_obj_t *actions = nullptr;
    lv_obj_t *favoriteButton = nullptr;
    lv_obj_t *ignoreButton = nullptr;
    lv_obj_t *mapButton = nullptr;
    lv_obj_t *messageButton = nullptr;
    lv_obj_t *verifyButton = nullptr;
    std::unordered_set<uint32_t> verifiedKeys;
    lv_obj_t *statusLabel = nullptr;
    lv_obj_t *table = nullptr;
    std::vector<uint32_t> nodeChoices;
    uint32_t shown = 0;
    bool dirty = false;

    Recent<meshtastic_DeviceMetrics> device;
    Recent<meshtastic_EnvironmentMetrics> environment;
    Recent<meshtastic_AirQualityMetrics> airQuality;
    Recent<meshtastic_PowerMetrics> power;
    Recent<meshtastic_NeighborInfo> neighbors;
#ifdef HAS_FWPLUS_ONDEMAND
    Recent<meshtastic_Presence> presences;
    Recent<meshtastic_NodeStats> fwplusStats;
#endif
};
