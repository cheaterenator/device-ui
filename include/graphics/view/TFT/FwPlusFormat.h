#pragma once

// Text formatting and name/value table filling shared by the fw+ panels (Node Stats, OnDemand).

#include "lv_i18n.h"
#include "lvgl.h"
#include "meshtastic/mesh.pb.h"
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>

namespace fwplus
{

// "12s ago", "5m ago", "3h 20m ago", "2d 4h ago"
inline void formatSecsAgo(char *buf, size_t len, uint32_t secs)
{
    if (secs < 60)
        snprintf(buf, len, _("%us ago"), (unsigned)secs);
    else if (secs < 3600)
        snprintf(buf, len, _("%um ago"), (unsigned)(secs / 60));
    else if (secs < 86400)
        snprintf(buf, len, _("%uh %um ago"), (unsigned)(secs / 3600), (unsigned)(secs % 3600 / 60));
    else
        snprintf(buf, len, _("%ud %uh ago"), (unsigned)(secs / 86400), (unsigned)(secs % 86400 / 3600));
}

// age of an lv_tick_get() stamp
inline void formatTickAge(char *buf, size_t len, uint32_t tick)
{
    formatSecsAgo(buf, len, lv_tick_elaps(tick) / 1000);
}

// "2d 3h 4m" or "3h 4m 5s"
inline void formatDuration(char *buf, size_t len, uint32_t secs)
{
    if (secs >= 86400)
        snprintf(buf, len, "%ud %uh %um", (unsigned)(secs / 86400), (unsigned)(secs % 86400 / 3600),
                 (unsigned)(secs % 3600 / 60));
    else
        snprintf(buf, len, "%uh %um %us", (unsigned)(secs / 3600), (unsigned)(secs % 3600 / 60), (unsigned)(secs % 60));
}

inline void formatBytes(char *buf, size_t len, uint32_t bytes)
{
    if (bytes >= 10 * 1024 * 1024)
        snprintf(buf, len, "%u MB", (unsigned)(bytes / (1024 * 1024)));
    else if (bytes >= 10 * 1024)
        snprintf(buf, len, "%u kB", (unsigned)(bytes / 1024));
    else
        snprintf(buf, len, "%u B", (unsigned)bytes);
}

// "free / total" for a memory pair, "-" when the node does not report it
inline void formatFreeOfTotal(char *buf, size_t len, uint32_t free, uint32_t total)
{
    if (total == 0) {
        snprintf(buf, len, "-");
        return;
    }
    char f[16], t[16];
    formatBytes(f, sizeof(f), free);
    formatBytes(t, sizeof(t), total);
    snprintf(buf, len, "%s / %s", f, t);
}

// great-circle distance in meters between two positions in 1e-7 degrees
inline double distanceMeters(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2)
{
    const double toRad = M_PI / 180.0 * 1e-7;
    const double dLat = ((double)lat2 - lat1) * toRad, dLon = ((double)lon2 - lon1) * toRad;
    const double a = sin(dLat / 2) * sin(dLat / 2) + cos(lat1 * toRad) * cos(lat2 * toRad) * sin(dLon / 2) * sin(dLon / 2);
    return 6371000.0 * 2 * atan2(sqrt(a), sqrt(1 - a));
}

inline void formatDistance(char *buf, size_t len, double meters)
{
    if (meters < 1000)
        snprintf(buf, len, "%.0f m", meters);
    else
        snprintf(buf, len, "%.1f km", meters / 1000);
}

// name of a Routing.Error, nullptr for one this list does not know
inline const char *routingErrorName(uint32_t error)
{
    switch (error) {
    case meshtastic_Routing_Error_NONE:
        return "NONE";
    case meshtastic_Routing_Error_NO_ROUTE:
        return "NO_ROUTE";
    case meshtastic_Routing_Error_GOT_NAK:
        return "GOT_NAK";
    case meshtastic_Routing_Error_TIMEOUT:
        return "TIMEOUT";
    case meshtastic_Routing_Error_NO_INTERFACE:
        return "NO_INTERFACE";
    case meshtastic_Routing_Error_MAX_RETRANSMIT:
        return "MAX_RETRANSMIT";
    case meshtastic_Routing_Error_NO_CHANNEL:
        return "NO_CHANNEL";
    case meshtastic_Routing_Error_TOO_LARGE:
        return "TOO_LARGE";
    case meshtastic_Routing_Error_NO_RESPONSE:
        return "NO_RESPONSE";
    case meshtastic_Routing_Error_DUTY_CYCLE_LIMIT:
        return "DUTY_CYCLE_LIMIT";
    case meshtastic_Routing_Error_BAD_REQUEST:
        return "BAD_REQUEST";
    case meshtastic_Routing_Error_NOT_AUTHORIZED:
        return "NOT_AUTHORIZED";
    case meshtastic_Routing_Error_PKI_FAILED:
        return "PKI_FAILED";
    case meshtastic_Routing_Error_PKI_UNKNOWN_PUBKEY:
        return "PKI_UNKNOWN_PUBKEY";
    case meshtastic_Routing_Error_ADMIN_BAD_SESSION_KEY:
        return "ADMIN_BAD_SESSION_KEY";
    case meshtastic_Routing_Error_ADMIN_PUBLIC_KEY_UNAUTHORIZED:
        return "ADMIN_KEY_UNAUTHORIZED";
    case meshtastic_Routing_Error_RATE_LIMIT_EXCEEDED:
        return "RATE_LIMIT_EXCEEDED";
    case meshtastic_Routing_Error_PKI_SEND_FAIL_PUBLIC_KEY:
        return "PKI_SEND_FAIL_PUBLIC_KEY";
    default:
        return nullptr;
    }
}

/**
 * @brief fills an lv_table row by row and trims the rows left over from the previous fill
 */
class TableWriter
{
  public:
    explicit TableWriter(lv_obj_t *table) : table(table) {}

    void row(const char *c0, const char *c1, const char *c2 = nullptr, const char *c3 = nullptr)
    {
        const char *cells[] = {c0, c1, c2, c3};
        for (uint32_t c = 0; c < 4 && cells[c]; c++)
            lv_table_set_cell_value(table, rows, c, cells[c]);
        rows++;
    }

    __attribute__((format(printf, 3, 4))) void rowf(const char *name, const char *fmt, ...)
    {
        char buf[48];
        va_list args;
        va_start(args, fmt);
        vsnprintf(buf, sizeof(buf), fmt, args);
        va_end(args);
        row(name, buf);
    }

    uint32_t count() const { return rows; }

    void finish() { lv_table_set_row_count(table, rows ? rows : 1); }

  private:
    lv_obj_t *table;
    uint32_t rows = 0;
};

} // namespace fwplus
