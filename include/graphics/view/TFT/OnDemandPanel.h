#pragma once

#include "graphics/common/FwPlus.h"

#ifdef HAS_FWPLUS_ONDEMAND
#include "lvgl.h"
#include <cstdint>
#include <vector>

class TFTView_320x240;

namespace fwplus
{
class TableWriter;
// rows for the fields a NodeStats carries (OnDemand answer, Node details)
void writeNodeStats(TableWriter &t, const meshtastic_NodeStats &s);
} // namespace fwplus

/**
 * @brief Tools > OnDemand: sends fw+ OnDemand requests (port 354) to a node and shows the answers,
 *        including the multi-packet node lists, the 10-minute history windows as bar charts, and
 *        editors for the node's broadcast / presence / sniffer switches.
 */
class OnDemandPanel
{
  public:
    explicit OnDemandPanel(TFTView_320x240 &view) : view(view) {}
    void init(void);
    void handleOnDemand(const meshtastic_MeshPacket &p, const meshtastic_OnDemand &onDemand);
    // routing answer (ACK/NAK) to one of our requests; false if the request id is not ours
    bool handleRouting(uint32_t from, uint32_t requestId, const meshtastic_Routing &routing);

  private:
    enum class Phase { Idle, Waiting, Acked, Answered, Failed, TimedOut };

    void open(void);
    void refreshNodeChoices(void);
    void sendSelected(void);
    void send(uint32_t to, const meshtastic_OnDemandRequest &request);
    void apply(void);
    void updateStatus(void);
    void clearResult(void);
    void render(const meshtastic_MeshPacket &p, const meshtastic_OnDemandResponse &r);
    void renderPing(const meshtastic_MeshPacket &p, const meshtastic_Ping &ping);
    void renderNodeStats(const meshtastic_NodeStats &s);
    void renderNodes(void);
    void renderFavorites(void);
    void renderLan(const meshtastic_LanStats &lan);
    void renderPresence(const meshtastic_Presence &presence);
    void renderPortCounters(const meshtastic_PortCountersHistory &h);
    void renderExchanges(const meshtastic_ExchangeList &list);
    void renderRoutingErrors(const meshtastic_RoutingErrorsHistory &h);
    void renderWindows(const uint32_t *const *series, uint32_t seriesCount, uint32_t windows, const char *unit);
    void renderConfigEditor(meshtastic_OnDemandType type, const meshtastic_OnDemandResponse &r);
    lv_obj_t *addSwitchRow(const char *text, bool on);
    lv_obj_t *addIntervalRow(const char *text, uint32_t secs, std::vector<uint32_t> &values);
    lv_obj_t *table(uint32_t columns, const int32_t *widths);
    void nodeName(char *buf, size_t len, uint32_t id) const;

    static void onOpen(lv_event_t *e);
    static void onNodeSelected(lv_event_t *e);
    static void onSend(lv_event_t *e);
    static void onApply(lv_event_t *e);
    static void onTimer(lv_timer_t *timer);

    TFTView_320x240 &view;
    lv_obj_t *panel = nullptr;
    lv_obj_t *topPanel = nullptr;
    lv_obj_t *nodeDropdown = nullptr;
    lv_obj_t *typeDropdown = nullptr;
    lv_obj_t *statusLabel = nullptr;
    lv_obj_t *result = nullptr; // answer area, rebuilt for every answer

    std::vector<uint32_t> nodeChoices; // node of each nodeDropdown entry
    uint32_t target = 0;               // node chosen in nodeDropdown

    // the request in flight (or last answered)
    uint32_t requestId = 0;
    uint32_t requestTarget = 0;
    meshtastic_OnDemandType requestType = meshtastic_OnDemandType_UNKNOWN_TYPE;
    uint32_t sentTick = 0, answerTick = 0;
    Phase phase = Phase::Idle;
    char failure[64] = "";

    // multi-packet answers (nodes online, favorite / ignored), collected per packet_index
    std::vector<bool> segmentsSeen;
    uint32_t segmentsReceived = 0;
    std::vector<meshtastic_NodeEntry> nodes;
    std::vector<meshtastic_FavoriteIgnoredEntry> favorites;

    // config editor shown under a *_CONFIG / sniffer answer
    meshtastic_OnDemandType editorType = meshtastic_OnDemandType_UNKNOWN_TYPE;
    lv_obj_t *editSwitch[2] = {nullptr, nullptr};
    lv_obj_t *editInterval[2] = {nullptr, nullptr};
    std::vector<uint32_t> editIntervalValues[2];
};
#endif
