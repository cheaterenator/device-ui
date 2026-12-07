#pragma once

// Text formatting and name/value table filling shared by the fw+ panels (Node Stats, OnDemand).

#include "lv_i18n.h"
#include "lvgl.h"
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
