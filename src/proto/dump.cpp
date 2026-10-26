#include "proto/dump.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <vector>

#include "proto/gen/fields.h"
#include "proto/wire.h"

namespace proto {
namespace {

struct Occurrence {
    uint32_t wire = 0;
    uint64_t bits = 0;
    std::string_view bytes;
};

struct Group {
    uint32_t number = 0;
    std::vector<Occurrence> items;
};

bool collect(pb::Reader& r, std::vector<Group>& out) {
    while (!r.eof()) {
        uint32_t tag = 0;
        if (!r.readTag(tag)) return false;
        uint32_t number = tag >> 3;
        if (number == 0) return false;
        Occurrence oc;
        oc.wire = tag & 7;
        switch (oc.wire) {
            case 0:
                if (!r.readUInt64(oc.bits)) return false;
                break;
            case 1:
                if (!r.readFixed64(oc.bits)) return false;
                break;
            case 5: {
                uint32_t v = 0;
                if (!r.readFixed32(v)) return false;
                oc.bits = v;
                break;
            }
            case 2:
                if (!r.readView(oc.bytes)) return false;
                break;
            default:
                return false;
        }
        auto it = std::find_if(out.begin(), out.end(),
                               [number](const Group& g) { return g.number == number; });
        if (it == out.end()) {
            out.push_back(Group{number, {oc}});
        } else {
            it->items.push_back(oc);
        }
    }
    return true;
}

bool numeric(FieldKind kind) {
    switch (kind) {
        case FieldKind::String:
        case FieldKind::Bytes:
        case FieldKind::Message:
        case FieldKind::Group:
            return false;
        default:
            return true;
    }
}

uint32_t packedWire(FieldKind kind) {
    switch (kind) {
        case FieldKind::Double:
        case FieldKind::Fixed64:
        case FieldKind::SFixed64:
            return 1;
        case FieldKind::Float:
        case FieldKind::Fixed32:
        case FieldKind::SFixed32:
            return 5;
        default:
            return 0;
    }
}

size_t utf8Length(std::string_view s, size_t at) {
    uint8_t c = static_cast<uint8_t>(s[at]);
    size_t n = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
    if (n == 0 || at + n > s.size()) return 0;
    for (size_t i = 1; i < n; ++i) {
        if ((static_cast<uint8_t>(s[at + i]) & 0xC0) != 0x80) return 0;
    }
    return n;
}

bool textLike(std::string_view s) {
    for (size_t i = 0; i < s.size();) {
        uint8_t c = static_cast<uint8_t>(s[i]);
        if (c == '\t' || c == '\n' || c == '\r') {
            ++i;
            continue;
        }
        if (c < 0x20 || c == 0x7F) return false;
        if (c < 0x80) {
            ++i;
            continue;
        }
        size_t n = utf8Length(s, i);
        if (n == 0) return false;
        i += n;
    }
    return true;
}

void putText(std::string& out, std::string_view s, const DumpOptions& o) {
    std::string_view head = s.substr(0, std::min(s.size(), o.maxText));
    bool text = textLike(s);
    if (text) {
        while (!head.empty() && (static_cast<uint8_t>(head.back()) & 0xC0) == 0x80) {
            head.remove_suffix(1);
        }
    }
    out += '"';
    if (text) {
        for (char c : head) {
            switch (c) {
                case '"':
                    out += "\\\"";
                    break;
                case '\\':
                    out += "\\\\";
                    break;
                case '\n':
                    out += "\\n";
                    break;
                case '\r':
                    out += "\\r";
                    break;
                case '\t':
                    out += "\\t";
                    break;
                default:
                    out += c;
                    break;
            }
        }
    } else {
        static const char* kHex = "0123456789abcdef";
        out += "0x";
        for (char c : head) {
            uint8_t u = static_cast<uint8_t>(c);
            out += kHex[u >> 4];
            out += kHex[u & 15];
        }
    }
    if (head.size() < s.size()) out += std::format("...+{}", s.size() - head.size());
    out += '"';
}

void putReal(std::string& out, double v) {
    if (!std::isfinite(v)) {
        out += '"';
        out += std::isnan(v) ? "nan" : (v > 0 ? "inf" : "-inf");
        out += '"';
        return;
    }
    out += std::format("{}", v);
}

void putEnumValue(std::string& out, int32_t v, const char* type) {
    if (type) {
        if (const EnumTable* t = findEnum(type)) {
            for (uint32_t i = 0; i < t->count; ++i) {
                if (t->values[i].number == v) {
                    out += '"';
                    out += t->values[i].name;
                    out += '"';
                    return;
                }
            }
        }
    }
    out += std::to_string(v);
}

void putScalar(std::string& out, FieldKind kind, const Occurrence& oc, const char* type) {
    switch (kind) {
        case FieldKind::Bool:
            out += oc.bits ? "true" : "false";
            break;
        case FieldKind::Int32:
        case FieldKind::SFixed32:
            out += std::to_string(static_cast<int32_t>(static_cast<uint32_t>(oc.bits)));
            break;
        case FieldKind::Int64:
        case FieldKind::SFixed64:
            out += std::to_string(static_cast<int64_t>(oc.bits));
            break;
        case FieldKind::UInt32:
        case FieldKind::Fixed32:
            out += std::to_string(static_cast<uint32_t>(oc.bits));
            break;
        case FieldKind::SInt32:
        case FieldKind::SInt64:
            out += std::to_string(static_cast<int64_t>((oc.bits >> 1) ^ (~(oc.bits & 1) + 1)));
            break;
        case FieldKind::Float: {
            uint32_t bits = static_cast<uint32_t>(oc.bits);
            float f = 0;
            std::memcpy(&f, &bits, 4);
            putReal(out, f);
            break;
        }
        case FieldKind::Double: {
            double d = 0;
            uint64_t bits = oc.bits;
            std::memcpy(&d, &bits, 8);
            putReal(out, d);
            break;
        }
        case FieldKind::Enum:
            putEnumValue(out, static_cast<int32_t>(static_cast<uint32_t>(oc.bits)), type);
            break;
        default:
            out += std::to_string(oc.bits);
            break;
    }
}

void putGroups(std::string& out, const MessageTable* table, const std::vector<Group>& groups,
               int depth, const DumpOptions& o);

void putUnknown(std::string& out, const Occurrence& oc, int depth, const DumpOptions& o) {
    if (oc.wire != 2) {
        out += std::to_string(oc.bits);
        return;
    }
    if (!oc.bytes.empty() && !textLike(oc.bytes) && depth > 0) {
        std::vector<Group> groups;
        pb::Reader r(oc.bytes);
        if (collect(r, groups) && !groups.empty()) {
            putGroups(out, nullptr, groups, depth - 1, o);
            return;
        }
    }
    putText(out, oc.bytes, o);
}

void putValue(std::string& out, const FieldInfo* f, const Occurrence& oc, int depth,
              const DumpOptions& o) {
    if (!f) {
        putUnknown(out, oc, depth, o);
        return;
    }
    if (oc.wire != 2) {
        if (numeric(f->kind)) {
            putScalar(out, f->kind, oc, f->type);
        } else {
            out += std::to_string(oc.bits);
        }
        return;
    }
    if (f->kind == FieldKind::String || f->kind == FieldKind::Bytes) {
        putText(out, oc.bytes, o);
        return;
    }
    if (depth <= 0) {
        putText(out, oc.bytes, o);
        return;
    }
    std::vector<Group> groups;
    pb::Reader r(oc.bytes);
    if (!collect(r, groups)) {
        putText(out, oc.bytes, o);
        return;
    }
    putGroups(out, f->type ? findMessage(f->type) : nullptr, groups, depth - 1, o);
}

void putField(std::string& out, const FieldInfo* f, const Group& g, int depth,
              const DumpOptions& o) {
    std::vector<std::string> elems;
    for (const Occurrence& oc : g.items) {
        if (f && numeric(f->kind) && oc.wire == 2) {
            pb::Reader r(oc.bytes);
            uint32_t wire = packedWire(f->kind);
            while (!r.eof()) {
                Occurrence one;
                one.wire = wire;
                if (wire == 0) {
                    if (!r.readUInt64(one.bits)) break;
                } else if (wire == 1) {
                    if (!r.readFixed64(one.bits)) break;
                } else {
                    uint32_t v = 0;
                    if (!r.readFixed32(v)) break;
                    one.bits = v;
                }
                std::string text;
                putScalar(text, f->kind, one, f->type);
                elems.push_back(std::move(text));
            }
            continue;
        }
        std::string text;
        putValue(text, f, oc, depth, o);
        elems.push_back(std::move(text));
    }

    if (!((f && f->repeated) || elems.size() > 1)) {
        out += elems.empty() ? "null" : elems.front();
        return;
    }
    out += '[';
    size_t shown = std::min(elems.size(), o.maxRepeated);
    for (size_t i = 0; i < shown; ++i) {
        if (i) out += ',';
        out += elems[i];
    }
    if (shown < elems.size()) out += std::format(",\"...+{} more\"", elems.size() - shown);
    out += ']';
}

void putGroups(std::string& out, const MessageTable* table, const std::vector<Group>& groups,
               int depth, const DumpOptions& o) {
    out += '{';
    bool first = true;
    for (const Group& g : groups) {
        if (out.size() >= o.maxBytes) {
            if (!first) out += ',';
            out += "\"...\":true";
            break;
        }
        if (!first) out += ',';
        first = false;
        const FieldInfo* f = nullptr;
        if (table) {
            for (uint32_t i = 0; i < table->count; ++i) {
                if (table->fields[i].number == g.number) {
                    f = &table->fields[i];
                    break;
                }
            }
        }
        out += '"';
        if (f) {
            out += f->name;
        } else {
            out += std::to_string(g.number);
        }
        out += "\":";
        putField(out, f, g, depth, o);
    }
    out += '}';
}

}

bool known(std::string_view message) { return findMessage(message) != nullptr; }

std::string dump(std::string_view message, std::string_view body, const DumpOptions& options) {
    std::vector<Group> groups;
    pb::Reader r(body);
    if (!collect(r, groups)) return {};

    std::string out;
    out.reserve(std::min<size_t>(options.maxBytes, body.size() * 4 + 16));
    putGroups(out, findMessage(message), groups, options.maxDepth, options);
    return out;
}

}
