#!/usr/bin/env python3
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

from google.protobuf import descriptor_pb2

F = descriptor_pb2.FieldDescriptorProto

CPP_KEYWORDS = {
    "alignas", "alignof", "and", "asm", "auto", "bitand", "bitor", "bool", "break", "case",
    "catch", "char", "class", "compl", "concept", "const", "consteval", "constexpr", "continue",
    "co_await", "co_return", "co_yield", "decltype", "default", "delete", "do", "double",
    "dynamic_cast", "else", "enum", "explicit", "export", "extern", "false", "float", "for",
    "friend", "goto", "if", "inline", "int", "long", "mutable", "namespace", "new", "noexcept",
    "not", "nullptr", "operator", "or", "private", "protected", "public", "register",
    "reinterpret_cast", "requires", "return", "short", "signed", "sizeof", "static",
    "static_assert", "static_cast", "struct", "switch", "template", "this", "throw", "true",
    "try", "typedef", "typeid", "typename", "union", "unsigned", "using", "virtual", "void",
    "volatile", "wchar_t", "while", "xor",
}

SCALARS = {
    F.TYPE_DOUBLE: ("double", "Double", "0.0"),
    F.TYPE_FLOAT: ("float", "Float", "0.0f"),
    F.TYPE_INT64: ("int64_t", "Int64", "0"),
    F.TYPE_UINT64: ("uint64_t", "UInt64", "0"),
    F.TYPE_INT32: ("int32_t", "Int32", "0"),
    F.TYPE_FIXED64: ("uint64_t", "Fixed64", "0"),
    F.TYPE_FIXED32: ("uint32_t", "Fixed32", "0"),
    F.TYPE_BOOL: ("bool", "Bool", "false"),
    F.TYPE_STRING: ("std::string", "String", ""),
    F.TYPE_BYTES: ("std::string", "Bytes", ""),
    F.TYPE_UINT32: ("uint32_t", "UInt32", "0"),
    F.TYPE_SFIXED32: ("int32_t", "SFixed32", "0"),
    F.TYPE_SFIXED64: ("int64_t", "SFixed64", "0"),
    F.TYPE_SINT32: ("int32_t", "SInt32", "0"),
    F.TYPE_SINT64: ("int64_t", "SInt64", "0"),
}

WT = {
    F.TYPE_DOUBLE: 1, F.TYPE_FLOAT: 5, F.TYPE_INT64: 0, F.TYPE_UINT64: 0, F.TYPE_INT32: 0,
    F.TYPE_FIXED64: 1, F.TYPE_FIXED32: 5, F.TYPE_BOOL: 0, F.TYPE_STRING: 2, F.TYPE_BYTES: 2,
    F.TYPE_UINT32: 0, F.TYPE_SFIXED32: 5, F.TYPE_SFIXED64: 1, F.TYPE_SINT32: 0,
    F.TYPE_SINT64: 0, F.TYPE_ENUM: 0, F.TYPE_MESSAGE: 2, F.TYPE_GROUP: 3,
}

KINDS = {
    F.TYPE_DOUBLE: "Double", F.TYPE_FLOAT: "Float", F.TYPE_INT64: "Int64",
    F.TYPE_UINT64: "UInt64", F.TYPE_INT32: "Int32", F.TYPE_FIXED64: "Fixed64",
    F.TYPE_FIXED32: "Fixed32", F.TYPE_BOOL: "Bool", F.TYPE_STRING: "String",
    F.TYPE_BYTES: "Bytes", F.TYPE_UINT32: "UInt32", F.TYPE_SFIXED32: "SFixed32",
    F.TYPE_SFIXED64: "SFixed64", F.TYPE_SINT32: "SInt32", F.TYPE_SINT64: "SInt64",
    F.TYPE_ENUM: "Enum", F.TYPE_MESSAGE: "Message", F.TYPE_GROUP: "Group",
}

PACKABLE = {
    F.TYPE_DOUBLE, F.TYPE_FLOAT, F.TYPE_INT64, F.TYPE_UINT64, F.TYPE_INT32, F.TYPE_FIXED64,
    F.TYPE_FIXED32, F.TYPE_BOOL, F.TYPE_UINT32, F.TYPE_SFIXED32, F.TYPE_SFIXED64,
    F.TYPE_SINT32, F.TYPE_SINT64, F.TYPE_ENUM,
}


def cpp_name(proto_full_name):
    return proto_full_name.lstrip(".").replace(".", "_")


def case_name(oneof):
    """The member that says which field of a oneof is set.

    The client calls its oneofs FooCase, so those are foo_case; any other name gets _case added.
    """
    named = re.fullmatch(r"([A-Z][A-Za-z0-9]*?)Case", oneof)
    if named and not re.fullmatch(r"[A-Z]+", oneof):
        return re.sub(r"(?<=[a-z0-9])(?=[A-Z])", "_", named.group(1)).lower() + "_case"
    return oneof + "_case"


def by_number(d):
    """A message's fields in field-number order, which is the order protoc writes them in.

    A dump lists them in whatever order the client stores them, and that changes between builds.
    """
    return sorted(d.field, key=lambda fld: fld.number)


def field_name(name):
    return name + "_" if name in CPP_KEYWORDS else name


class Index:
    def __init__(self, fds):
        self.messages = {}
        self.enums = {}
        for f in fds.file:
            pkg = ("." + f.package) if f.package else ""
            for m in f.message_type:
                self._add_message(pkg, m)
            for e in f.enum_type:
                self.enums[pkg + "." + e.name] = e

    def _add_message(self, prefix, m):
        full = prefix + "." + m.name
        self.messages[full] = m
        for n in m.nested_type:
            self._add_message(full, n)
        for e in m.enum_type:
            self.enums[full + "." + e.name] = e

    def is_map_entry(self, type_name):
        m = self.messages.get(type_name)
        return bool(m and m.options.map_entry)


def close_over(index, seeds):
    msgs, enums = set(), set()
    todo = list(seeds)
    while todo:
        name = todo.pop()
        if name in msgs:
            continue
        d = index.messages.get(name)
        if d is None:
            if name in index.enums:
                enums.add(name)
                continue
            print(f"  warning: unknown message {name}", file=sys.stderr)
            continue
        msgs.add(name)
        for fld in d.field:
            if fld.type == F.TYPE_MESSAGE or fld.type == F.TYPE_GROUP:
                todo.append(fld.type_name)
            elif fld.type == F.TYPE_ENUM:
                enums.add(fld.type_name)
    return msgs, enums


def order_messages(index, msgs):
    ordered, state = [], {}

    def visit(name):
        st = state.get(name)
        if st == 2:
            return
        if st == 1:
            return
        state[name] = 1
        d = index.messages[name]
        for fld in d.field:
            if fld.type in (F.TYPE_MESSAGE, F.TYPE_GROUP) and fld.type_name in msgs:
                visit(fld.type_name)
        state[name] = 2
        ordered.append(name)

    for n in sorted(msgs):
        visit(n)
    return ordered


class Field:

    def __init__(self, index, fld, msgs):
        self.proto = fld
        self.number = fld.number
        self.name = field_name(fld.name)
        self.raw_name = fld.name
        self.type = fld.type
        self.repeated = fld.label == F.LABEL_REPEATED
        self.oneof = fld.oneof_index if fld.HasField("oneof_index") else None
        self.map = False
        self.key = None
        self.value = None

        if self.type in (F.TYPE_MESSAGE, F.TYPE_GROUP) and index.is_map_entry(fld.type_name):
            entry = index.messages[fld.type_name]
            self.map = True
            self.repeated = False
            self.key = Field(index, entry.field[0], msgs)
            self.value = Field(index, entry.field[1], msgs)
        elif self.type in (F.TYPE_MESSAGE, F.TYPE_GROUP):
            self.msg_type = cpp_name(fld.type_name)
        elif self.type == F.TYPE_ENUM:
            self.enum_type = cpp_name(fld.type_name)

    def elem_type(self):
        if self.type in (F.TYPE_MESSAGE, F.TYPE_GROUP):
            return self.msg_type
        if self.type == F.TYPE_ENUM:
            return self.enum_type
        return SCALARS[self.type][0]

    def decl_type(self):
        if self.map:
            return f"std::map<{self.key.elem_type()}, {self.value.elem_type()}>"
        if self.repeated:
            return f"std::vector<{self.elem_type()}>"
        if self.type in (F.TYPE_MESSAGE, F.TYPE_GROUP):
            return f"pb::Opt<{self.msg_type}>"
        return self.elem_type()

    def initializer(self):
        if self.map or self.repeated or self.type in (F.TYPE_MESSAGE, F.TYPE_GROUP):
            return ""
        if self.type == F.TYPE_ENUM:
            return "{}"
        return "{" + ("" if self.type in (F.TYPE_STRING, F.TYPE_BYTES) else SCALARS[self.type][2]) + "}"

    def tag(self):
        wt = 2 if (self.map or (self.repeated and self.type in PACKABLE)) else WT[self.type]
        return (self.number << 3) | wt


def gen_header(index, ordered, enums, ns):
    out = []
    w = out.append
    w("#pragma once")
    w("#include <cstdint>")
    w("#include <map>")
    w("#include <string>")
    w("#include <vector>")
    w('#include "proto/wire.h"')
    w("")
    w(f"namespace {ns} {{")
    w("")

    for name in sorted(enums):
        e = index.enums[name]
        w(f"enum class {cpp_name(name)} : int32_t {{")
        seen = set()
        for v in e.value:
            vn = v.name
            if vn in seen:
                continue
            seen.add(vn)
            w(f"    {vn} = {v.number},")
        w("};")
        w("")

    for name in ordered:
        w(f"struct {cpp_name(name)};")
    w("")

    for name in ordered:
        d = index.messages[name]
        cn = cpp_name(name)
        fields = [Field(index, f, ordered) for f in by_number(d)]
        w(f"struct {cn} {{")
        w(f'    static constexpr const char* kName = "{cn}";')
        for f in fields:
            w(f"    {f.decl_type()} {f.name}{f.initializer()};")
        for i, o in enumerate(d.oneof_decl):
            members = [f for f in fields if f.oneof == i]
            w(f"    enum {case_name(o.name)}_t : int32_t {{ {o.name}_NOT_SET = 0, " +
              ", ".join(f"k_{m.name} = {m.number}" for m in members) + " };")
            w(f"    int32_t {case_name(o.name)}{{}};")
        w("    void encode(pb::Writer& w) const;")
        w("    bool decode(pb::Reader& r);")
        w("    void fill(int depth = 1);")
        w("    std::string serialize() const { pb::Writer w; encode(w); return w.take(); }")
        w("    bool parse(const uint8_t* p, size_t n) { pb::Reader r(p, n); return decode(r); }")
        w("};")
        w("")

    w("}")
    w("")
    return "\n".join(out)


def emit_write_value(w, f, expr, indent, sink="pbw"):
    pad = " " * indent
    if f.type in (F.TYPE_MESSAGE, F.TYPE_GROUP):
        w(f"{pad}{sink}.writeMessage({expr});")
    elif f.type == F.TYPE_ENUM:
        w(f"{pad}{sink}.writeInt32(static_cast<int32_t>({expr}));")
    else:
        w(f"{pad}{sink}.write{SCALARS[f.type][1]}({expr});")


def emit_read_value(w, f, target, indent, src="pbr"):
    pad = " " * indent
    if f.type in (F.TYPE_MESSAGE, F.TYPE_GROUP):
        w(f"{pad}if (!{src}.readMessage({target})) return false;")
    elif f.type == F.TYPE_ENUM:
        w(f"{pad}{{ int32_t pbE; if (!{src}.readInt32(pbE)) return false; {target} = static_cast<{f.enum_type}>(pbE); }}")
    else:
        w(f"{pad}if (!{src}.read{SCALARS[f.type][1]}({target})) return false;")


def default_check(f, expr):
    if f.type in (F.TYPE_STRING, F.TYPE_BYTES):
        return f"!{expr}.empty()"
    if f.type == F.TYPE_BOOL:
        return expr
    if f.type == F.TYPE_ENUM:
        return f"static_cast<int32_t>({expr}) != 0"
    if f.type in (F.TYPE_DOUBLE, F.TYPE_FLOAT):
        return f"{expr} != 0"
    return f"{expr} != 0"


def gen_source(index, names, ns):
    out = []
    w = out.append
    w('#include "proto/gen/protos.h"')
    w("")
    w(f"namespace {ns} {{")
    w("")

    for name in names:
        d = index.messages[name]
        cn = cpp_name(name)
        fields = [Field(index, f, names) for f in by_number(d)]

        subs = [f for f in fields
                if f.type in (F.TYPE_MESSAGE, F.TYPE_GROUP)
                and not f.repeated and not f.map and f.oneof is None]
        w(f"void {cn}::fill(int depth) {{")
        if subs:
            w("    if (depth <= 0) return;")
            for f in subs:
                w(f"    {f.name}.emplace().fill(depth - 1);")
        else:
            w("    (void)depth;")
        w("}")
        w("")

        w(f"void {cn}::encode(pb::Writer& pbw) const {{")
        if not fields:
            w("    (void)pbw;")
        for f in fields:
            if f.map:
                key_guard = default_check(f.key, "kv.first")
                w(f"    for (const auto& kv : {f.name}) {{")
                w(f"        pbw.writeTag({f.tag()}u);")
                w("        pb::Writer pbSub;")
                w(f"        if ({key_guard}) {{ pbSub.writeTag({f.key.tag()}u); ")
                emit_write_value(w, f.key, "kv.first", 12, "pbSub")
                w("        }")
                if f.value.type in (F.TYPE_MESSAGE, F.TYPE_GROUP):
                    w(f"        pbSub.writeTag({f.value.tag()}u);")
                    emit_write_value(w, f.value, "kv.second", 8, "pbSub")
                else:
                    w(f"        if ({default_check(f.value, 'kv.second')}) {{ pbSub.writeTag({f.value.tag()}u); ")
                    emit_write_value(w, f.value, "kv.second", 12, "pbSub")
                    w("        }")
                w("        pbw.writeBytes(pbSub.data());")
                w("    }")
            elif f.repeated:
                if f.type in PACKABLE:
                    w(f"    if (!{f.name}.empty()) {{")
                    w(f"        pbw.writeTag({f.tag()}u);")
                    w("        pb::Writer pbSub;")
                    w(f"        for (const auto& pbV : {f.name}) ")
                    emit_write_value(w, f, "pbV", 12, "pbSub")
                    w("        pbw.writeBytes(pbSub.data());")
                    w("    }")
                else:
                    w(f"    for (const auto& pbV : {f.name}) {{")
                    w(f"        pbw.writeTag({f.tag()}u);")
                    emit_write_value(w, f, "pbV", 8)
                    w("    }")
            elif f.type in (F.TYPE_MESSAGE, F.TYPE_GROUP):
                w(f"    if ({f.name}) {{ pbw.writeTag({f.tag()}u); pbw.writeMessage(*{f.name}); }}")
            elif f.oneof is not None:
                oname = case_name(d.oneof_decl[f.oneof].name)
                w(f"    if ({oname} == {f.number}) {{ pbw.writeTag({f.tag()}u); ")
                emit_write_value(w, f, f.name, 8)
                w("    }")
            else:
                w(f"    if ({default_check(f, f.name)}) {{ pbw.writeTag({f.tag()}u); ")
                emit_write_value(w, f, f.name, 8)
                w("    }")
        w("}")
        w("")

        w(f"bool {cn}::decode(pb::Reader& pbr) {{")
        w("    while (!pbr.eof()) {")
        w("        uint32_t pbTag;")
        w("        if (!pbr.readTag(pbTag)) return false;")
        w("        switch (pbTag) {")
        for f in fields:
            if f.map:
                w(f"        case {f.tag()}u: {{")
                w("            pb::Reader pbSub;")
                w("            if (!pbr.readSub(pbSub)) return false;")
                w(f"            {f.key.elem_type()} pbK{f.key.initializer() or '{}'};")
                w(f"            {f.value.elem_type()} pbVal{f.value.initializer() or '{}'};")
                w("            while (!pbSub.eof()) {")
                w("                uint32_t pbT2;")
                w("                if (!pbSub.readTag(pbT2)) return false;")
                w(f"                if (pbT2 == {f.key.tag()}u) {{")
                emit_read_value(w, f.key, "pbK", 20, "pbSub")
                w("                } else if (pbT2 == %du) {" % f.value.tag())
                emit_read_value(w, f.value, "pbVal", 20, "pbSub")
                w("                } else if (!pbSub.skip(pbT2)) return false;")
                w("            }")
                w(f"            {f.name}[pbK] = std::move(pbVal);")
                w("            break;")
                w("        }")
            elif f.repeated:
                if f.type in PACKABLE:
                    w(f"        case {f.tag()}u: {{")
                    w("            pb::Reader pbSub;")
                    w("            if (!pbr.readSub(pbSub)) return false;")
                    w("            while (!pbSub.eof()) {")
                    w(f"                {f.elem_type()} pbV{{}};")
                    emit_read_value(w, f, "pbV", 16, "pbSub")
                    w(f"                {f.name}.push_back(pbV);")
                    w("            }")
                    w("            break;")
                    w("        }")
                    unpacked = (f.number << 3) | WT[f.type]
                    w(f"        case {unpacked}u: {{")
                    w(f"            {f.elem_type()} pbV{{}};")
                    emit_read_value(w, f, "pbV", 12)
                    w(f"            {f.name}.push_back(pbV);")
                    w("            break;")
                    w("        }")
                else:
                    w(f"        case {f.tag()}u: {{")
                    w(f"            {f.elem_type()} pbV{{}};")
                    emit_read_value(w, f, "pbV", 12)
                    w(f"            {f.name}.push_back(std::move(pbV));")
                    w("            break;")
                    w("        }")
            elif f.type in (F.TYPE_MESSAGE, F.TYPE_GROUP):
                w(f"        case {f.tag()}u:")
                w(f"            if (!pbr.readMessage({f.name}.emplace())) return false;")
                if f.oneof is not None:
                    w(f"            {case_name(d.oneof_decl[f.oneof].name)} = {f.number};")
                w("            break;")
            else:
                w(f"        case {f.tag()}u:")
                emit_read_value(w, f, f.name, 12)
                if f.oneof is not None:
                    w(f"            {case_name(d.oneof_decl[f.oneof].name)} = {f.number};")
                w("            break;")
        w("        default:")
        w("            if (!pbr.skip(pbTag)) return false;")
        w("            break;")
        w("        }")
        w("    }")
        w("    return true;")
        w("}")
        w("")

    w("}")
    w("")
    return "\n".join(out)


def gen_fields_header(ns):
    return "\n".join([
        "#pragma once",
        "#include <cstddef>",
        "#include <cstdint>",
        "#include <string_view>",
        "",
        f"namespace {ns} {{",
        "",
        "enum class FieldKind : uint8_t {",
        "    Double, Float, Int64, UInt64, Int32, Fixed64, Fixed32, Bool, String, Bytes,",
        "    UInt32, SFixed32, SFixed64, SInt32, SInt64, Enum, Message, Group,",
        "};",
        "",
        "struct FieldInfo {",
        "    uint32_t number;",
        "    FieldKind kind;",
        "    bool repeated;",
        "    const char* name;",
        "    const char* type;",
        "};",
        "",
        "struct EnumValue {",
        "    int32_t number;",
        "    const char* name;",
        "};",
        "",
        "struct MessageTable {",
        "    const char* name;",
        "    const FieldInfo* fields;",
        "    uint32_t count;",
        "};",
        "",
        "struct EnumTable {",
        "    const char* name;",
        "    const EnumValue* values;",
        "    uint32_t count;",
        "};",
        "",
        "const MessageTable* findMessage(std::string_view name);",
        "const EnumTable* findEnum(std::string_view name);",
        "size_t messageTableCount();",
        "",
        "}",
        "",
    ])


def gen_fields_source(index, msgs, enums, ns):
    out = []
    w = out.append
    w('#include "proto/gen/fields.h"')
    w("")
    w("#include <algorithm>")
    w("#include <iterator>")
    w("")
    w(f"namespace {ns} {{")
    w("namespace {")
    w("")

    messages = []
    for name in msgs:
        d = index.messages[name]
        cn = cpp_name(name)
        if not d.field:
            messages.append((cn, "nullptr", 0))
            continue
        w(f"const FieldInfo kF_{cn}[] = {{")
        for fld in by_number(d):
            kind = KINDS[fld.type]
            repeated = "true" if fld.label == F.LABEL_REPEATED else "false"
            if fld.type in (F.TYPE_MESSAGE, F.TYPE_GROUP, F.TYPE_ENUM):
                type_name = f'"{cpp_name(fld.type_name)}"'
            else:
                type_name = "nullptr"
            w(f'    {{{fld.number}, FieldKind::{kind}, {repeated}, "{fld.name}", {type_name}}},')
        w("};")
        messages.append((cn, f"kF_{cn}", len(d.field)))
    w("")

    values = []
    for name in enums:
        e = index.enums[name]
        cn = cpp_name(name)
        seen = set()
        items = []
        for v in e.value:
            if v.number in seen:
                continue
            seen.add(v.number)
            items.append(v)
        if not items:
            values.append((cn, "nullptr", 0))
            continue
        w(f"const EnumValue kE_{cn}[] = {{")
        for v in items:
            w(f'    {{{v.number}, "{v.name}"}},')
        w("};")
        values.append((cn, f"kE_{cn}", len(items)))
    w("")

    w("const MessageTable kMessages[] = {")
    for cn, ptr, count in sorted(messages):
        w(f'    {{"{cn}", {ptr}, {count}}},')
    w("};")
    w("")
    w("const EnumTable kEnums[] = {")
    for cn, ptr, count in sorted(values):
        w(f'    {{"{cn}", {ptr}, {count}}},')
    w("};")
    w("")
    w("template <class T>")
    w("const T* lookup(const T* first, const T* last, std::string_view name) {")
    w("    const T* it = std::lower_bound(first, last, name, [](const T& e, std::string_view n) {")
    w("        return std::string_view(e.name) < n;")
    w("    });")
    w("    return it != last && std::string_view(it->name) == name ? it : nullptr;")
    w("}")
    w("")
    w("}")
    w("")
    w("const MessageTable* findMessage(std::string_view name) {")
    w("    return lookup(std::begin(kMessages), std::end(kMessages), name);")
    w("}")
    w("")
    w("const EnumTable* findEnum(std::string_view name) {")
    w("    return lookup(std::begin(kEnums), std::end(kEnums), name);")
    w("}")
    w("")
    w("size_t messageTableCount() { return std::size(kMessages); }")
    w("")
    w("}")
    w("")
    return "\n".join(out)


def parse_seeds(path):
    seeds = []
    with open(path, encoding="utf-8") as fh:
        for line in fh:
            line = line.split("#", 1)[0].strip()
            if line:
                seeds.append(line)
    return seeds


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--proto-dir", required=True)
    ap.add_argument("--seeds", required=True)
    ap.add_argument("--out-dir", required=True)
    ap.add_argument("--protoc", default="protoc")
    ap.add_argument("--shards", type=int, default=8)
    ap.add_argument("--namespace", default="proto")
    ap.add_argument("--tables", choices=["seeded", "all"], default="seeded")
    args = ap.parse_args()

    protos = sorted(f for f in os.listdir(args.proto_dir) if f.endswith(".proto"))
    tmp = tempfile.mkdtemp(prefix="capysr-proto-")
    desc = os.path.join(tmp, "all.desc")
    try:
        subprocess.run(
            [args.protoc, f"--descriptor_set_out={desc}", "-I", args.proto_dir] + protos,
            check=True,
        )
        fds = descriptor_pb2.FileDescriptorSet()
        with open(desc, "rb") as fh:
            fds.ParseFromString(fh.read())
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    index = Index(fds)
    seeds = ["." + s for s in parse_seeds(args.seeds)]
    msgs, enums = close_over(index, seeds)
    ordered = order_messages(index, msgs)
    print(f"  {len(ordered)} messages, {len(enums)} enums from {len(seeds)} seeds")

    os.makedirs(args.out_dir, exist_ok=True)
    header = gen_header(index, ordered, enums, args.namespace)
    write_if_changed(os.path.join(args.out_dir, "protos.h"), header)

    shards = [[] for _ in range(args.shards)]
    for i, name in enumerate(ordered):
        shards[i % args.shards].append(name)
    for i, names in enumerate(shards):
        src = gen_source(index, names, args.namespace)
        write_if_changed(os.path.join(args.out_dir, f"protos_{i}.cpp"), src)

    if args.tables == "all":
        table_msgs = list(index.messages)
        table_enums = list(index.enums)
    else:
        table_msgs = list(ordered)
        table_enums = list(enums)
    table_msgs = dedupe_by_cpp_name(table_msgs)
    table_enums = dedupe_by_cpp_name(table_enums)
    print(f"  field tables for {len(table_msgs)} messages, {len(table_enums)} enums")

    write_if_changed(os.path.join(args.out_dir, "fields.h"), gen_fields_header(args.namespace))
    fields = gen_fields_source(index, table_msgs, table_enums, args.namespace)
    write_if_changed(os.path.join(args.out_dir, "fields.cpp"), fields)


def dedupe_by_cpp_name(names):
    out, seen = [], set()
    for name in sorted(names, key=cpp_name):
        cn = cpp_name(name)
        if cn in seen:
            continue
        seen.add(cn)
        out.append(name)
    return out


def write_if_changed(path, text):
    if os.path.exists(path):
        with open(path, encoding="utf-8") as fh:
            if fh.read() == text:
                return
    with open(path, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(text)


if __name__ == "__main__":
    main()
