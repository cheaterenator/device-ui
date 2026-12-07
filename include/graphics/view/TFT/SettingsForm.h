#pragma once

// Settings forms built from tables of field descriptions over a protobuf config struct: each field
// names a member (offset, size) and how to edit it, SettingsForm makes the widgets from the current
// values and writes the edited ones back into a copy of the struct.

#include "lvgl.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <type_traits>
#include <vector>

namespace fwplus
{

struct Choice {
    int32_t value;
    const char *label; // translated when shown
};

enum class FieldKind : uint8_t {
    Header,   // heading between groups of fields, no member
    Bool,     // bool member, a switch
    Flag,     // one bit (mask) of an unsigned member, a switch
    Choice,   // enum or number picked from `choices`
    Number,   // integer in [min, max]
    Interval, // seconds from presets of at least `min`; 0 offered when max != 0: 1 = firmware default, 2 = off
    Text,     // char[] member
    Secret,   // char[] member, typed masked
    Float,    // float member
    IPv4,     // fixed32 address, first octet in the lowest byte
    Key,      // 32-byte pb bytes member (size + bytes), edited as base64; empty clears it
    Coord,    // int32 member in 1e-7 degrees, edited as decimal degrees in [min, max]
};

struct Field {
    const char *label; // translated when shown
    FieldKind kind;
    uint16_t offset = 0;
    uint8_t size = 0; // member size in bytes (char[] capacity for text)
    bool isSigned = false;
    int32_t min = 0, max = 0;
    uint32_t mask = 0;
    const Choice *choices = nullptr;
    uint8_t choiceCount = 0;
    const char *unit = nullptr;
};

#define FWPLUS_MEMBER(T, m)                                                                                                      \
    static_cast<uint16_t>(offsetof(T, m)), static_cast<uint8_t>(sizeof(((T *)nullptr)->m)),                                      \
        std::is_signed<std::remove_reference<decltype(((T *)nullptr)->m)>::type>::value
#define FWPLUS_COUNT(list) static_cast<uint8_t>(sizeof(list) / sizeof((list)[0]))

#define F_HEADER(label) {label, fwplus::FieldKind::Header}
#define F_BOOL(T, m, label) {label, fwplus::FieldKind::Bool, FWPLUS_MEMBER(T, m)}
#define F_FLAG(T, m, label, bit) {label, fwplus::FieldKind::Flag, FWPLUS_MEMBER(T, m), 0, 0, bit}
#define F_CHOICE(T, m, label, list) {label, fwplus::FieldKind::Choice, FWPLUS_MEMBER(T, m), 0, 0, 0, list, FWPLUS_COUNT(list)}
#define F_NUMBER(T, m, label, lo, hi, unit) {label, fwplus::FieldKind::Number, FWPLUS_MEMBER(T, m), lo, hi, 0, nullptr, 0, unit}
#define F_INTERVAL(T, m, label, minSecs, zeroMeaning)                                                                            \
    {label, fwplus::FieldKind::Interval, FWPLUS_MEMBER(T, m), minSecs, zeroMeaning}
#define F_TEXT(T, m, label) {label, fwplus::FieldKind::Text, FWPLUS_MEMBER(T, m)}
#define F_SECRET(T, m, label) {label, fwplus::FieldKind::Secret, FWPLUS_MEMBER(T, m)}
#define F_FLOAT(T, m, label, unit) {label, fwplus::FieldKind::Float, FWPLUS_MEMBER(T, m), 0, 0, 0, nullptr, 0, unit}
#define F_IPV4(T, m, label) {label, fwplus::FieldKind::IPv4, FWPLUS_MEMBER(T, m)}
#define F_COORD(T, m, label, lo, hi) {label, fwplus::FieldKind::Coord, FWPLUS_MEMBER(T, m), lo, hi}
#define F_KEY(T, m, label) {label, fwplus::FieldKind::Key, FWPLUS_MEMBER(T, m)}

class SettingsForm
{
  public:
    // shows the on-screen keyboard for a text field (numeric: digits only); nullptr when the keyboard is done
    using KeyboardFn = std::function<void(lv_obj_t *textarea, bool numeric)>;

    // replaces the form in `parent` with widgets for `fields`, filled from `values`
    void build(lv_obj_t *parent, const Field *fields, size_t count, const void *values, KeyboardFn keyboard);
    // writes the edited values into `values` (a copy of the struct the form was built from); on a bad
    // entry returns false, leaves `error` saying which, and focuses that field
    bool read(void *values, std::string &error) const;
    void clear(void);

  private:
    struct Row {
        const Field *field;
        lv_obj_t *widget;
        std::vector<int32_t> values; // value of each dropdown option
    };

    lv_obj_t *addTextRow(lv_obj_t *parent, const Field &f, const char *text, bool numeric);
    static void onKeyboard(lv_event_t *e);
    static void onKeyboardDone(lv_event_t *e);

    std::vector<Row> rows;
    KeyboardFn keyboard;
};

} // namespace fwplus
