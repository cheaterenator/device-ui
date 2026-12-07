#if HAS_TFT && defined(VIEW_320x240) || defined(VIEW_240x320)

#include "graphics/view/TFT/SettingsForm.h"
#include "fonts.h"
#include "graphics/view/TFT/FwPlusWidgets.h"
#include "images.h"
#include "lv_i18n.h"
#include "pb.h"
#include "styles.h"
#include "util/macaron_Base64.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace fwplus
{
namespace
{
constexpr int32_t widgetWidth = 128;
constexpr uint32_t intervalPresets[] = {0,    15,   30,    60,    120,   300,   600,    900,   1800,
                                        3600, 7200, 10800, 21600, 43200, 86400, 172800, 604800};

int64_t getInt(const void *base, const Field &f)
{
    const uint8_t *p = static_cast<const uint8_t *>(base) + f.offset;
    switch (f.size) {
    case 1:
        return f.isSigned ? (int64_t)*(const int8_t *)p : (int64_t)*(const uint8_t *)p;
    case 2:
        return f.isSigned ? (int64_t)*(const int16_t *)p : (int64_t)*(const uint16_t *)p;
    case 4:
        return f.isSigned ? (int64_t)*(const int32_t *)p : (int64_t)*(const uint32_t *)p;
    default:
        return *(const int64_t *)p;
    }
}

void setInt(void *base, const Field &f, int64_t v)
{
    uint8_t *p = static_cast<uint8_t *>(base) + f.offset;
    switch (f.size) {
    case 1:
        *(uint8_t *)p = (uint8_t)v;
        break;
    case 2:
        *(uint16_t *)p = (uint16_t)v;
        break;
    case 4:
        *(uint32_t *)p = (uint32_t)v;
        break;
    default:
        *(int64_t *)p = v;
        break;
    }
}

// zeroMeaning: Field::max of an Interval, 1 = 0 is the firmware default, 2 = 0 switches it off
void formatInterval(char *buf, size_t len, uint32_t secs, int32_t zeroMeaning)
{
    if (secs == 0)
        snprintf(buf, len, "%s", zeroMeaning == 2 ? _("off") : _("default"));
    else if (secs % 86400 == 0)
        snprintf(buf, len, "%u d", (unsigned)(secs / 86400));
    else if (secs % 3600 == 0)
        snprintf(buf, len, "%u h", (unsigned)(secs / 3600));
    else if (secs % 60 == 0)
        snprintf(buf, len, "%u min", (unsigned)(secs / 60));
    else
        snprintf(buf, len, "%u s", (unsigned)secs);
}

lv_obj_t *addDropdown(lv_obj_t *row, const std::string &options, uint32_t selected)
{
    lv_obj_t *dropdown = lv_dropdown_create(row);
    lv_obj_set_size(dropdown, widgetWidth, LV_SIZE_CONTENT);
    add_style_drop_down_style(dropdown);
    lv_obj_set_style_pad_top(dropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(dropdown, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_dropdown_set_options(dropdown, options.c_str());
    lv_dropdown_set_selected(dropdown, selected);
    return dropdown;
}

// label taking the row's free width, left of the field's widget
lv_obj_t *addRowLabel(lv_obj_t *row, const char *text)
{
    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_flex_grow(label, 1);
    return label;
}

bool parseInt(const char *text, int64_t &out)
{
    char *end = nullptr;
    out = strtoll(text, &end, 10);
    return end != text && *end == '\0';
}

bool parseIPv4(const char *text, uint32_t &out)
{
    unsigned a, b, c, d;
    char tail;
    if (!*text) {
        out = 0;
        return true;
    }
    if (sscanf(text, "%u.%u.%u.%u%c", &a, &b, &c, &d, &tail) != 4 || a > 255 || b > 255 || c > 255 || d > 255)
        return false;
    out = a | b << 8 | c << 16 | d << 24;
    return true;
}
} // namespace

void SettingsForm::clear(void)
{
    rows.clear();
}

void SettingsForm::build(lv_obj_t *parent, const Field *fields, size_t count, const void *values, KeyboardFn keyboardFn)
{
    clear();
    keyboard = std::move(keyboardFn);
    char buf[80];
    for (size_t i = 0; i < count; i++) {
        const Field &f = fields[i];
        Row row{&f, nullptr, {}};
        switch (f.kind) {
        case FieldKind::Header: {
            lv_obj_t *label = createLabel(parent, _(f.label));
            lv_obj_set_style_text_font(label, &ui_font_montserrat_16, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_text_color(label, lv_palette_main(LV_PALETTE_GREEN), LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_pad_top(label, i ? 6 : 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            continue;
        }
        case FieldKind::Bool:
        case FieldKind::Flag: {
            lv_obj_t *line = createRow(parent);
            addRowLabel(line, _(f.label));
            lv_obj_t *sw = lv_switch_create(line);
            lv_obj_set_size(sw, 44, 22);
            const bool on = f.kind == FieldKind::Bool ? *((const bool *)values + f.offset) : (getInt(values, f) & f.mask) != 0;
            if (on)
                lv_obj_add_state(sw, LV_STATE_CHECKED);
            row.widget = sw;
            break;
        }
        case FieldKind::Choice: {
            lv_obj_t *line = createRow(parent);
            addRowLabel(line, _(f.label));
            const int32_t current = (int32_t)getInt(values, f);
            std::string options;
            uint32_t selected = 0;
            for (uint8_t c = 0; c < f.choiceCount; c++) {
                if (c)
                    options += '\n';
                options += _(f.choices[c].label);
                row.values.push_back(f.choices[c].value);
                if (f.choices[c].value == current)
                    selected = c;
            }
            if (std::find(row.values.begin(), row.values.end(), current) == row.values.end()) {
                // a value this UI has no name for: keep it selectable as is
                snprintf(buf, sizeof(buf), "\n? (%d)", (int)current);
                options += buf;
                selected = row.values.size();
                row.values.push_back(current);
            }
            row.widget = addDropdown(line, options, selected);
            break;
        }
        case FieldKind::Number: {
            const int64_t current = getInt(values, f);
            if (f.max - f.min <= 40) {
                lv_obj_t *line = createRow(parent);
                addRowLabel(line, _(f.label));
                std::string options;
                uint32_t selected = 0;
                for (int32_t v = f.min; v <= f.max; v++) {
                    snprintf(buf, sizeof(buf), "%s%d%s%s", v == f.min ? "" : "\n", (int)v, f.unit ? " " : "",
                             f.unit ? f.unit : "");
                    options += buf;
                    row.values.push_back(v);
                    if (v == current)
                        selected = row.values.size() - 1;
                }
                if (current < f.min || current > f.max) {
                    snprintf(buf, sizeof(buf), "\n%d", (int)current);
                    options += buf;
                    selected = row.values.size();
                    row.values.push_back((int32_t)current);
                }
                row.widget = addDropdown(line, options, selected);
            } else {
                snprintf(buf, sizeof(buf), "%lld", (long long)current);
                row.widget = addTextRow(parent, f, buf, true);
            }
            break;
        }
        case FieldKind::Interval: {
            lv_obj_t *line = createRow(parent);
            addRowLabel(line, _(f.label));
            const uint32_t current = (uint32_t)getInt(values, f);
            std::string options;
            uint32_t selected = 0;
            for (uint32_t secs : intervalPresets) {
                if (secs == 0 ? !f.max : secs < (uint32_t)f.min)
                    continue;
                formatInterval(buf, sizeof(buf), secs, f.max);
                if (!row.values.empty())
                    options += '\n';
                options += buf;
                if (secs == current)
                    selected = row.values.size();
                row.values.push_back((int32_t)secs);
            }
            if (std::find(row.values.begin(), row.values.end(), (int32_t)current) == row.values.end()) {
                formatInterval(buf, sizeof(buf), current, f.max);
                options += '\n';
                options += buf;
                selected = row.values.size();
                row.values.push_back((int32_t)current);
            }
            row.widget = addDropdown(line, options, selected);
            break;
        }
        case FieldKind::Text:
        case FieldKind::Secret:
            row.widget = addTextRow(parent, f, (const char *)values + f.offset, false);
            break;
        case FieldKind::Float: {
            snprintf(buf, sizeof(buf), "%g", (double)*(const float *)((const uint8_t *)values + f.offset));
            row.widget = addTextRow(parent, f, buf, true);
            break;
        }
        case FieldKind::IPv4: {
            const uint32_t ip = (uint32_t)getInt(values, f);
            if (ip)
                snprintf(buf, sizeof(buf), "%u.%u.%u.%u", (unsigned)(ip & 0xff), (unsigned)(ip >> 8 & 0xff),
                         (unsigned)(ip >> 16 & 0xff), (unsigned)(ip >> 24));
            else
                buf[0] = '\0';
            row.widget = addTextRow(parent, f, buf, true);
            break;
        }
        case FieldKind::Coord: {
            const int32_t e7 = (int32_t)getInt(values, f);
            snprintf(buf, sizeof(buf), "%.7f", e7 / 1e7);
            row.widget = addTextRow(parent, f, buf, true);
            break;
        }
        case FieldKind::Key: {
            const uint8_t *member = (const uint8_t *)values + f.offset;
            const pb_size_t size = *(const pb_size_t *)member;
            const uint8_t *bytes = member + sizeof(pb_size_t);
            std::string text = size ? macaron::Base64::Encode(bytes, size) : "";
            row.widget = addTextRow(parent, f, text.c_str(), false);
            break;
        }
        }
        rows.push_back(std::move(row));
    }
}

lv_obj_t *SettingsForm::addTextRow(lv_obj_t *parent, const Field &f, const char *text, bool numeric)
{
    char label[64];
    if (f.unit)
        snprintf(label, sizeof(label), "%s (%s)", _(f.label), f.unit);
    else
        snprintf(label, sizeof(label), "%s", _(f.label));
    createLabel(parent, label);

    lv_obj_t *line = createRow(parent);
    lv_obj_t *textarea = lv_textarea_create(line);
    lv_obj_set_height(textarea, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(textarea, 1);
    lv_textarea_set_one_line(textarea, true);
    lv_obj_set_style_pad_top(textarea, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(textarea, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    switch (f.kind) {
    case FieldKind::Text:
    case FieldKind::Secret:
        lv_textarea_set_max_length(textarea, f.size - 1);
        lv_textarea_set_password_mode(textarea, f.kind == FieldKind::Secret);
        break;
    case FieldKind::Key:
        lv_textarea_set_max_length(textarea, 44); // base64 of 32 bytes
        break;
    case FieldKind::IPv4:
        lv_textarea_set_accepted_chars(textarea, "0123456789.");
        lv_textarea_set_max_length(textarea, 15);
        break;
    case FieldKind::Float:
    case FieldKind::Coord:
        lv_textarea_set_accepted_chars(textarea, "0123456789.-");
        lv_textarea_set_max_length(textarea, 16);
        break;
    default:
        lv_textarea_set_accepted_chars(textarea, "0123456789-");
        lv_textarea_set_max_length(textarea, 11);
        break;
    }
    lv_textarea_set_text(textarea, text);
    // the on-screen keyboard's check mark / close key
    lv_obj_add_event_cb(textarea, onKeyboardDone, LV_EVENT_READY, this);
    lv_obj_add_event_cb(textarea, onKeyboardDone, LV_EVENT_CANCEL, this);

    // the keyboard icon button the generated settings panels put next to their text fields
    lv_obj_t *button = lv_button_create(line);
    lv_obj_set_size(button, 25, 24);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xffffff), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_image_src(button, &img_keyboard_image, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_image_recolor(button, lv_color_hex(0x373737), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_image_recolor_opa(button, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_add_event_cb(button, onKeyboard, LV_EVENT_CLICKED, this);
    lv_obj_set_user_data(button, textarea);
    lv_obj_set_user_data(textarea, (void *)(uintptr_t)numeric);
    return textarea;
}

void SettingsForm::onKeyboard(lv_event_t *e)
{
    SettingsForm *self = static_cast<SettingsForm *>(lv_event_get_user_data(e));
    lv_obj_t *textarea = static_cast<lv_obj_t *>(lv_obj_get_user_data(lv_event_get_target_obj(e)));
    if (self->keyboard && textarea)
        self->keyboard(textarea, lv_obj_get_user_data(textarea) != nullptr);
}

void SettingsForm::onKeyboardDone(lv_event_t *e)
{
    SettingsForm *self = static_cast<SettingsForm *>(lv_event_get_user_data(e));
    if (self->keyboard)
        self->keyboard(nullptr, false);
}

bool SettingsForm::read(void *values, std::string &error) const
{
    for (const Row &row : rows) {
        const Field &f = *row.field;
        auto fail = [&](const char *why) {
            error = std::string(_(f.label)) + ": " + why;
            if (row.widget)
                lv_group_focus_obj(row.widget);
            return false;
        };
        switch (f.kind) {
        case FieldKind::Header:
            break;
        case FieldKind::Bool:
            *((bool *)values + f.offset) = lv_obj_has_state(row.widget, LV_STATE_CHECKED);
            break;
        case FieldKind::Flag: {
            int64_t v = getInt(values, f);
            v = lv_obj_has_state(row.widget, LV_STATE_CHECKED) ? (v | f.mask) : (v & ~(int64_t)f.mask);
            setInt(values, f, v);
            break;
        }
        case FieldKind::Choice:
        case FieldKind::Interval:
            setInt(values, f, row.values[lv_dropdown_get_selected(row.widget)]);
            break;
        case FieldKind::Number:
            if (!row.values.empty()) {
                setInt(values, f, row.values[lv_dropdown_get_selected(row.widget)]);
            } else {
                int64_t v;
                if (!parseInt(lv_textarea_get_text(row.widget), v))
                    return fail(_("not a number"));
                if (v < f.min || v > f.max) {
                    char range[48];
                    snprintf(range, sizeof(range), _("allowed %d to %d"), (int)f.min, (int)f.max);
                    return fail(range);
                }
                setInt(values, f, v);
            }
            break;
        case FieldKind::Text:
        case FieldKind::Secret: {
            char *member = (char *)values + f.offset;
            strncpy(member, lv_textarea_get_text(row.widget), f.size - 1);
            member[f.size - 1] = '\0';
            break;
        }
        case FieldKind::Float: {
            const char *text = lv_textarea_get_text(row.widget);
            char *end = nullptr;
            float v = strtof(text, &end);
            if (!*text || *end)
                return fail(_("not a number"));
            *(float *)((uint8_t *)values + f.offset) = v;
            break;
        }
        case FieldKind::Coord: {
            const char *text = lv_textarea_get_text(row.widget);
            char *end = nullptr;
            const double degrees = strtod(text, &end);
            if (!*text || *end)
                return fail(_("not a number"));
            if (degrees < f.min || degrees > f.max) {
                char range[48];
                snprintf(range, sizeof(range), _("allowed %d to %d"), (int)f.min, (int)f.max);
                return fail(range);
            }
            setInt(values, f, (int64_t)(degrees * 1e7 + (degrees < 0 ? -0.5 : 0.5)));
            break;
        }
        case FieldKind::IPv4: {
            uint32_t ip;
            if (!parseIPv4(lv_textarea_get_text(row.widget), ip))
                return fail(_("not an IPv4 address"));
            setInt(values, f, ip);
            break;
        }
        case FieldKind::Key: {
            uint8_t *member = (uint8_t *)values + f.offset;
            pb_size_t &size = *(pb_size_t *)member;
            uint8_t *bytes = member + sizeof(pb_size_t);
            const std::string text = lv_textarea_get_text(row.widget);
            if (text.empty()) {
                size = 0;
                memset(bytes, 0, 32);
                break;
            }
            std::string decoded;
            if (!macaron::Base64::Decode(text, decoded).empty() || decoded.size() != 32)
                return fail(_("not a 32-byte base64 key"));
            memcpy(bytes, decoded.data(), 32);
            size = 32;
            break;
        }
        }
    }
    return true;
}

} // namespace fwplus

#endif
