#pragma once

#include "graphics/common/FwPlus.h"
#include "lvgl.h"
#include <cstdint>

#ifdef HAS_FWPLUS_ONDEMAND

#include "meshtastic/mesh.pb.h"
#include "meshtastic/ondemand.pb.h"

class TFTView_320x240;

/**
 * @brief Tools > Noise floor: a live chart of the own node's channel RSSI, sampled by the firmware's noise
 *        monitor (OnDemand REQUEST_NOISE_MONITOR) as fast as it can while this panel is open.
 */
class NoiseMonitorPanel
{
  public:
    explicit NoiseMonitorPanel(TFTView_320x240 &view) : view(view) {}
    void init(void);
    // an OnDemand answer from the own node; true if it was for this panel
    bool handleOnDemand(const meshtastic_MeshPacket &p, const meshtastic_OnDemand &onDemand);

  private:
    static constexpr uint16_t capacity = 300; // samples kept, one chart pixel column each

    void open(void);
    void setRunning(bool on);
    void sendRequest(bool enable);
    void samples(const meshtastic_NoiseSamples &batch);
    void push(int8_t rssi, bool busy);
    void updateLabels(void);
    void drawChart(lv_layer_t *layer);

    static void onOpen(lv_event_t *e);
    static void onStartStop(lv_event_t *e);
    static void onSpeed(lv_event_t *e);
    static void onDraw(lv_event_t *e);
    static void onTimer(lv_timer_t *timer);

    TFTView_320x240 &view;
    lv_obj_t *panel = nullptr;
    lv_obj_t *topPanel = nullptr;
    lv_obj_t *nowLabel = nullptr;
    lv_obj_t *startButton = nullptr;
    lv_obj_t *speedDropdown = nullptr;
    lv_obj_t *chart = nullptr;
    lv_obj_t *statsLabel = nullptr;
    lv_obj_t *statusLabel = nullptr;

    bool running = false;
    uint32_t requestTick = 0;  // last request sent (keep-alive)
    uint32_t batchTick = 0;    // last batch received
    bool waitingFirst = false; // started, nothing heard back yet
    uint32_t expectedSeq = 0;
    bool seqKnown = false;
    uint32_t lost = 0;    // samples lost in batches that never arrived
    uint32_t skipped = 0; // readings the node could not take (transmitting)
    uint32_t intervalMs = 25;

    int8_t values[capacity] = {};
    bool busy[capacity] = {};
    uint16_t head = 0; // next slot to write
    uint16_t count = 0;
};

#endif
