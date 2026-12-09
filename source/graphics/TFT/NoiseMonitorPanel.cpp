#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

#include "graphics/view/TFT/NoiseMonitorPanel.h"

#ifdef HAS_FWPLUS_ONDEMAND

// Tools > Noise floor: while the panel is open the own node reads its channel's RSSI every few milliseconds and
// sends the readings over in batches; they scroll through a chart here, newest on the right.

#include "graphics/common/ViewController.h"
#include "graphics/view/TFT/FwPlusWidgets.h"
#include "graphics/view/TFT/TFTView_320x240.h"
#include "lv_i18n.h"
#include "styles.h"
#include "ui.h"
#include <algorithm>
#include <cstdio>

using namespace fwplus;

namespace
{
constexpr uint32_t keepAliveMs = 3000; // the node stops 10 s after the last request
constexpr uint32_t silenceMs = 5000;   // no batch for this long while running: say so
constexpr uint32_t speedsMs[] = {10, 25, 50, 100};
constexpr uint32_t defaultSpeed = 1; // 25 ms
constexpr int32_t chartHeight = 120;
constexpr int32_t minSpanDb = 20;
const lv_color_t noiseColor = lv_color_hex(0x67ea94);
const lv_color_t busyColor = lv_color_hex(0xffa040);
const lv_color_t gridColor = lv_color_hex(0x404040);
const lv_color_t avgColor = lv_color_hex(0xa0a0a0);
} // namespace

void NoiseMonitorPanel::init(void)
{
    GroupGuard guard(view.defaultPanelGroup);
    createToolButton(_("Noise floor"), onOpen, this);
    topPanel = createTopPanel(_("Noise floor"));
    panel = createContentPanel();

    lv_obj_t *row = createRow(panel);
    nowLabel = createLabel(row, "-");
    lv_obj_set_flex_grow(nowLabel, 1);
    lv_obj_set_style_text_font(nowLabel, &ui_font_montserrat_20, LV_PART_MAIN | LV_STATE_DEFAULT);
    speedDropdown = lv_dropdown_create(row);
    lv_obj_set_size(speedDropdown, 86, LV_SIZE_CONTENT);
    add_style_drop_down_style(speedDropdown);
    lv_obj_set_style_pad_top(speedDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(speedDropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_dropdown_set_options(speedDropdown, "10 ms\n25 ms\n50 ms\n100 ms");
    lv_dropdown_set_selected(speedDropdown, defaultSpeed);
    lv_obj_add_event_cb(speedDropdown, onSpeed, LV_EVENT_VALUE_CHANGED, this);
    startButton = createButton(row, _("Stop"), 70, onStartStop, this);

    chart = lv_obj_create(panel);
    lv_obj_remove_style_all(chart);
    lv_obj_set_size(chart, LV_PCT(100), chartHeight);
    lv_obj_set_style_bg_color(chart, lv_color_hex(0x101010), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(chart, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_remove_flag(chart, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    lv_obj_add_event_cb(chart, onDraw, LV_EVENT_DRAW_MAIN_END, this);

    statsLabel = createLabel(panel, "");
    statusLabel = createLabel(panel, "");
    lv_obj_set_style_text_color(statusLabel, lv_color_hex(0xa0a0a0), LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_timer_create(onTimer, 1000, this);
}

void NoiseMonitorPanel::onOpen(lv_event_t *e)
{
    static_cast<NoiseMonitorPanel *>(lv_event_get_user_data(e))->open();
}

void NoiseMonitorPanel::open(void)
{
    view.ui_set_active(objects.settings_button, panel, topPanel);
    // fresh trace each time the tool is opened
    head = count = 0;
    lost = skipped = 0;
    seqKnown = false;
    setRunning(true);
}

void NoiseMonitorPanel::setRunning(bool on)
{
    running = on;
    lv_label_set_text(lv_obj_get_child(startButton, 0), on ? _("Stop") : _("Start"));
    if (on) {
        intervalMs = speedsMs[std::min<uint32_t>(lv_dropdown_get_selected(speedDropdown), 3)];
        waitingFirst = true;
        batchTick = lv_tick_get();
    }
    sendRequest(on);
    updateLabels();
}

void NoiseMonitorPanel::sendRequest(bool enable)
{
    meshtastic_OnDemandRequest request = meshtastic_OnDemandRequest_init_zero;
    request.request_type = meshtastic_OnDemandType_REQUEST_NOISE_MONITOR;
    request.has_noise_monitor_config = true;
    request.noise_monitor_config.enabled = enable;
    request.noise_monitor_config.interval_ms = intervalMs;
    const uint32_t requestId = view.requests.addRequest(view.ownNode, ResponseHandler::RemoteConfigRequest);
    view.requests.removeRequest(requestId);
    view.controller->sendOnDemand(view.ownNode, 0, 0, requestId, request, false);
    requestTick = lv_tick_get();
}

void NoiseMonitorPanel::onStartStop(lv_event_t *e)
{
    NoiseMonitorPanel *self = static_cast<NoiseMonitorPanel *>(lv_event_get_user_data(e));
    self->setRunning(!self->running);
}

void NoiseMonitorPanel::onSpeed(lv_event_t *e)
{
    NoiseMonitorPanel *self = static_cast<NoiseMonitorPanel *>(lv_event_get_user_data(e));
    if (self->running)
        self->setRunning(true); // the node takes the new pace with the next request
}

void NoiseMonitorPanel::onTimer(lv_timer_t *timer)
{
    NoiseMonitorPanel *self = static_cast<NoiseMonitorPanel *>(lv_timer_get_user_data(timer));
    if (!self->running)
        return;
    // left the tool: let the node go back to plain listening
    if (lv_obj_has_flag(self->panel, LV_OBJ_FLAG_HIDDEN)) {
        self->setRunning(false);
        return;
    }
    if (lv_tick_elaps(self->requestTick) >= keepAliveMs)
        self->sendRequest(true);
    self->updateLabels();
}

bool NoiseMonitorPanel::handleOnDemand(const meshtastic_MeshPacket &p, const meshtastic_OnDemand &onDemand)
{
    if (p.from != view.ownNode || onDemand.which_variant != meshtastic_OnDemand_response_tag)
        return false;
    const meshtastic_OnDemandResponse &r = onDemand.variant.response;
    if (r.which_response_data == meshtastic_OnDemandResponse_noise_samples_tag) {
        if (running)
            samples(r.response_data.noise_samples);
        return true;
    }
    // firmware without the noise monitor answers the request with UNKNOWN_TYPE
    if (running && waitingFirst && r.response_type == meshtastic_OnDemandType_UNKNOWN_TYPE) {
        running = false;
        lv_label_set_text(lv_obj_get_child(startButton, 0), _("Start"));
        lv_label_set_text(statusLabel, _("The node's firmware has no noise monitor"));
        return true;
    }
    return false;
}

void NoiseMonitorPanel::samples(const meshtastic_NoiseSamples &batch)
{
    batchTick = lv_tick_get();
    waitingFirst = false;
    if (batch.interval_ms == 0) {
        running = false;
        lv_label_set_text(lv_obj_get_child(startButton, 0), _("Start"));
        lv_label_set_text(statusLabel, _("The node has no radio to sample"));
        return;
    }
    if (seqKnown && batch.first_seq > expectedSeq)
        lost += batch.first_seq - expectedSeq;
    expectedSeq = batch.first_seq + batch.rssi_count;
    seqKnown = true;
    skipped += batch.skipped;
    for (pb_size_t i = 0; i < batch.rssi_count; i++)
        push(batch.rssi[i], (batch.busy_mask >> i) & 1);
    updateLabels();
    lv_obj_invalidate(chart);
}

void NoiseMonitorPanel::push(int8_t rssi, bool isBusy)
{
    values[head] = rssi;
    busy[head] = isBusy;
    head = (head + 1) % capacity;
    if (count < capacity)
        count++;
}

void NoiseMonitorPanel::updateLabels(void)
{
    char buf[96];
    if (count == 0) {
        lv_label_set_text(nowLabel, "-");
        lv_label_set_text(statsLabel, "");
    } else {
        const uint16_t last = (head + capacity - 1) % capacity;
        snprintf(buf, sizeof(buf), "%d dBm", values[last]);
        lv_label_set_text(nowLabel, buf);
        // noise only: readings taken during a reception show that packet
        int32_t lo = 0, hi = 0, sum = 0, n = 0, busyCount = 0;
        for (uint16_t i = 0; i < count; i++) {
            const uint16_t idx = (head + capacity - count + i) % capacity;
            if (busy[idx]) {
                busyCount++;
                continue;
            }
            lo = n ? std::min<int32_t>(lo, values[idx]) : values[idx];
            hi = n ? std::max<int32_t>(hi, values[idx]) : values[idx];
            sum += values[idx];
            n++;
        }
        if (n)
            snprintf(buf, sizeof(buf), _("min %d  avg %d  max %d dBm, rx %u%%"), (int)lo, (int)(sum / n), (int)hi,
                     (unsigned)(busyCount * 100 / count));
        else
            snprintf(buf, sizeof(buf), _("receiving all the time, rx 100%%"));
        lv_label_set_text(statsLabel, buf);
    }

    if (!running) {
        if (count)
            lv_label_set_text(statusLabel, _("Stopped"));
        return;
    }
    if (lv_tick_elaps(batchTick) >= silenceMs) {
        lv_label_set_text(statusLabel, waitingFirst ? _("No answer from the node") : _("No samples for a while"));
        return;
    }
    snprintf(buf, sizeof(buf), _("every %u ms, lost %u, skipped %u (transmitting)"), (unsigned)intervalMs, (unsigned)lost,
             (unsigned)skipped);
    lv_label_set_text(statusLabel, buf);
}

void NoiseMonitorPanel::onDraw(lv_event_t *e)
{
    static_cast<NoiseMonitorPanel *>(lv_event_get_user_data(e))->drawChart(lv_event_get_layer(e));
}

void NoiseMonitorPanel::drawChart(lv_layer_t *layer)
{
    lv_area_t area;
    lv_obj_get_coords(chart, &area);
    const int32_t w = lv_area_get_width(&area), h = lv_area_get_height(&area);
    const uint16_t shown = std::min<uint16_t>(count, (uint16_t)w);

    // y range: the shown samples, rounded out to 10 dB, at least minSpanDb
    int32_t lo = -120, hi = -100;
    int32_t avgSum = 0, avgN = 0;
    for (uint16_t i = 0; i < shown; i++) {
        const uint16_t idx = (head + capacity - shown + i) % capacity;
        lo = i ? std::min<int32_t>(lo, values[idx]) : values[idx];
        hi = i ? std::max<int32_t>(hi, values[idx]) : values[idx];
        if (!busy[idx]) {
            avgSum += values[idx];
            avgN++;
        }
    }
    auto floor10 = [](int32_t v) { return v >= 0 ? v / 10 * 10 : -((-v + 9) / 10 * 10); };
    lo = floor10(lo - 2);
    hi = -floor10(-(hi + 2));
    if (hi - lo < minSpanDb)
        lo = hi - minSpanDb;
    auto yOf = [&](int32_t dbm) { return area.y1 + (int32_t)((int64_t)(hi - dbm) * (h - 1) / (hi - lo)); };

    // grid every 10 dB, labelled
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = 1;
    lv_draw_label_dsc_t text;
    lv_draw_label_dsc_init(&text);
    text.font = &ui_font_montserrat_12;
    text.color = avgColor;
    text.text_local = 1;
    char buf[8];
    for (int32_t dbm = hi; dbm >= lo; dbm -= 10) {
        const int32_t y = yOf(dbm);
        line.color = gridColor;
        line.p1 = {(lv_value_precise_t)area.x1, (lv_value_precise_t)y};
        line.p2 = {(lv_value_precise_t)area.x2, (lv_value_precise_t)y};
        lv_draw_line(layer, &line);
        if (dbm == lo)
            continue;
        snprintf(buf, sizeof(buf), "%d", (int)dbm);
        text.text = buf;
        lv_area_t at = {area.x1 + 2, y + 1, area.x1 + 40, y + 15};
        lv_draw_label(layer, &text, &at);
    }

    if (avgN) {
        const int32_t y = yOf(avgSum / avgN);
        line.color = avgColor;
        line.dash_width = 4;
        line.dash_gap = 4;
        line.p1 = {(lv_value_precise_t)area.x1, (lv_value_precise_t)y};
        line.p2 = {(lv_value_precise_t)area.x2, (lv_value_precise_t)y};
        lv_draw_line(layer, &line);
        line.dash_width = line.dash_gap = 0;
    }

    // the trace, newest at the right edge; a segment ending in a reception is drawn in its color
    line.width = 1;
    int32_t prevX = 0, prevY = 0;
    for (uint16_t i = 0; i < shown; i++) {
        const uint16_t idx = (head + capacity - shown + i) % capacity;
        const int32_t x = area.x2 - (shown - 1 - i);
        const int32_t y = yOf(values[idx]);
        if (i) {
            line.color = busy[idx] ? busyColor : noiseColor;
            line.p1 = {(lv_value_precise_t)prevX, (lv_value_precise_t)prevY};
            line.p2 = {(lv_value_precise_t)x, (lv_value_precise_t)y};
            lv_draw_line(layer, &line);
        }
        prevX = x;
        prevY = y;
    }
}

void TFTView_320x240::noiseMonitorInit(void)
{
    noiseMonitor = new NoiseMonitorPanel(*this);
    noiseMonitor->init();
}

#else // firmware protobufs without OnDemand

#include "graphics/view/TFT/TFTView_320x240.h"

void TFTView_320x240::noiseMonitorInit(void) {}

#endif
#endif
