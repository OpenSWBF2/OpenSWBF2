import argparse
import os
import re
import struct
import subprocess
import sys

DEFAULT_EFFECTS = [
    "PLANET", "MESHALPHA", "MESHADDITIVE", "MESHGLOSS", "MESHBUMPCOLORIZE",
    "MESHADDITIVEVCOLOR", "ENGINE\\PRIMADDITIVE", "ENGINE\\PRIMALPHA",
]

SDK = r"C:\Program Files (x86)\Windows Kits\10"
SDK_VERSION = "10.0.26100.0"

STATE_RANGES = [
    (0x00, "render", [7, 8, 9, 14, 15, 16, 19, 20, 22, 23, 24, 25, 26, 27, 28, 29, 34, 35, 36, 37, 38, 48, 52, 53,
                      54, 55, 56, 57, 58, 59, 60, 128, 129, 130, 131, 132, 133, 134, 135, 198, 199, 200, 201, 202,
                      203, 204, 205, 136, 137, 139, 140, 141, 142, 143, 145, 146, 147, 148, 151, 152, 154, 155, 166,
                      156, 157, 158, 159, 160, 161, 162, 163, 165, 167, 168, 170, 171, 172, 173, 174, 175, 176, 178,
                      179, 180, 181, 182, 183, 184, 185, 186, 187, 188, 189, 190, 191, 192, 193, 194, 195, 206, 207,
                      208, 209]),
    (0x67, "textureStage", [1, 26, 2, 3, 4, 27, 5, 6, 28, 7, 8, 9, 10, 11, 22, 23, 24, 32]),
    (0x79, "nPatchMode", [0]),
    (0x7A, "fvf", [0]),
    (0x7B, "transform", [3, 2, 256, 16]),
    (0x7F, "material", [0, 1, 2, 3, 4]),
    (0x84, "light", [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12]),
    (0x91, "lightEnable", [0]),
    (0x92, "vertexShader", [0]),
    (0x93, "pixelShader", [0]),
    (0x94, "shaderConstant", list(range(16))),
    (0xA4, "texture", [0]),
    (0xA5, "samplerState", list(range(1, 14))),
    (0xB2, "setSampler", [0]),
]

TYPE_NAMES = ["void", "bool", "int", "float", "string", "texture", "texture1D", "texture2D", "texture3D",
              "textureCube", "sampler", "sampler1D", "sampler2D", "sampler3D", "samplerCube", "pixelshader",
              "vertexshader"]
CLASS_NAMES = ["scalar", "vector", "matrix_rows", "matrix_columns", "object", "struct"]
LIMIT = 1 << 16
MAX_DEPTH = 32


PROGRAM_OPS = {
    0x000: ("nop", 0), 0x100: ("mov", 1), 0x101: ("neg", 1), 0x103: ("rcp", 1), 0x104: ("frc", 1),
    0x105: ("exp", 1), 0x106: ("log", 1), 0x107: ("rsq", 1), 0x108: ("sin", 1), 0x109: ("cos", 1),
    0x10A: ("asin", 1), 0x10B: ("acos", 1), 0x10C: ("atan", 1), 0x200: ("min", 2), 0x201: ("max", 2),
    0x202: ("lt", 2), 0x203: ("ge", 2), 0x204: ("add", 2), 0x205: ("mul", 2), 0x206: ("atan2", 2),
    0x208: ("div", 2), 0x300: ("cmp", 3), 0x301: ("movc", 3), 0x500: ("dot", 2),
}
PROGRAM_TABLES = {1: "lit", 2: "in", 4: "out", 5: "outBool", 6: "outInt", 7: "tmp"}


class FxoError(Exception):
    pass


def fourcc(text):
    return struct.unpack("<I", text.encode("ascii"))[0]


def constant_table(blob):
    if len(blob) < 28:
        raise FxoError("constant table header")
    count, info = struct.unpack_from("<II", blob, 12)
    if count > 4096 or info + count * 20 > len(blob):
        raise FxoError("constant table count")
    constants = []
    for i in range(count):
        name_offset, register_set, index, size = struct.unpack_from("<IHHH", blob, info + i * 20)
        name = blob[name_offset:].split(b"\0", 1)[0].decode("latin-1") if name_offset < len(blob) else "?"
        constants.append((name, register_set, index, size))
    return constants


def expression_text(blob):
    words = list(struct.unpack_from("<%dI" % (len(blob) // 4), blob, 0))
    if not words or words[0] >> 16 != 0x4658:
        raise FxoError("not a constant program")
    literals = []
    constants = []
    code = None
    i = 1
    while i < len(words):
        token = words[i]
        if token == 0x0000FFFF:
            break
        if token & 0xFFFF != 0xFFFE:
            raise FxoError("constant program token")
        length = (token >> 16) & 0x7FFF
        if not length or i + 1 + length > len(words):
            raise FxoError("constant program comment truncated")
        tag = words[i + 1]
        data = words[i + 2:i + 1 + length]
        if tag == fourcc("CTAB"):
            constants = constant_table(struct.pack("<%dI" % len(data), *data))
        elif tag == fourcc("CLIT"):
            if not data or len(data) < 1 + data[0] * 2:
                raise FxoError("literal table truncated")
            count = data[0]
            literals = list(struct.unpack("<%dd" % count, struct.pack("<%dI" % (2 * count), *data[1:1 + 2 * count])))
        elif tag == fourcc("FXLC"):
            code = data
        i += 1 + length
    lines = []
    for name, register_set, index, size in constants:
        lines.append("in c%d..c%d = %s" % (index, index + size - 1, name))
    if literals:
        lines.append("lit " + " ".join("%g" % v for v in literals))
    if code is None:
        return lines
    at = 0

    def next_word():
        nonlocal at
        if at >= len(code):
            raise FxoError("constant program truncated")
        at += 1
        return code[at - 1]

    def operand():
        text = ""
        if next_word():
            table = PROGRAM_TABLES.get(next_word(), "?")
            text = "[%s%d]" % (table, next_word())
        table = PROGRAM_TABLES.get(next_word(), "?")
        offset = next_word()
        if table == "in":
            return "c%d.%s%s" % (offset // 4, "xyzw"[offset % 4], text)
        if table == "lit":
            return "%g%s" % (literals[offset] if offset < len(literals) else float("nan"), text)
        return "%s%d%s" % (table, offset, text)

    count = next_word()
    if count > 65536:
        raise FxoError("constant program instruction count")
    for _ in range(count):
        word = next_word()
        info = PROGRAM_OPS.get((word >> 20) & 0x7FF)
        inputs = next_word()
        if info is None or inputs != info[1]:
            raise FxoError("constant program operation %x" % ((word >> 20) & 0x7FF))
        operands = [operand() for _ in range(inputs)]
        output = operand()
        lines.append("%s%s.%d %s, %s" % (info[0], "_sc" if word >> 31 else "", word & 0xFFFF, output,
                                          ", ".join(operands)))
    return lines


def d3d_enum_names(header):
    names = {"render": {}, "textureStage": {}, "samplerState": {}}
    prefixes = {"D3DRS_": "render", "D3DTSS_": "textureStage", "D3DSAMP_": "samplerState"}
    try:
        text = open(header, "r", encoding="latin-1").read()
    except OSError:
        return names
    for match in re.finditer(r"\b(D3DRS_|D3DTSS_|D3DSAMP_)(\w+)\s*=\s*(\d+)", text):
        table = names[prefixes[match.group(1)]]
        table.setdefault(int(match.group(3)), match.group(2))
    return names


def state_info(operation):
    for first, kind, numbers in STATE_RANGES:
        if first <= operation < first + len(numbers):
            return kind, numbers[operation - first]
    return "unknown", operation


def read_meg(path):
    with open(path, "rb") as handle:
        data = handle.read()
    if len(data) < 8:
        raise FxoError("meg header")
    name_count, file_count = struct.unpack_from("<II", data, 0)
    if 8 + 2 * name_count + 20 * file_count > len(data):
        raise FxoError("meg counts")
    cursor = 8
    names = []
    for _ in range(name_count):
        if cursor + 2 > len(data):
            raise FxoError("meg name length")
        length = struct.unpack_from("<H", data, cursor)[0]
        if cursor + 2 + length > len(data):
            raise FxoError("meg name bytes")
        names.append(data[cursor + 2:cursor + 2 + length].decode("latin-1").upper())
        cursor += 2 + length
    if cursor + 20 * file_count > len(data):
        raise FxoError("meg records")
    entries = {}
    for _ in range(file_count):
        _crc, _index, size, offset, name_index = struct.unpack_from("<IIIII", data, cursor)
        cursor += 20
        if name_index >= name_count or offset + size > len(data):
            raise FxoError("meg record")
        entries[names[name_index]] = data[offset:offset + size]
    return entries


def find_effect(megs, name):
    key = "DATA\\ART\\SHADERS\\" + name.upper().replace("/", "\\") + ".FXO"
    for label, entries in megs:
        if key in entries:
            return label, key, entries[key]
    return None, key, None


class Effect:
    def __init__(self, blob):
        if len(blob) < 8 or struct.unpack_from("<I", blob, 0)[0] != 0xFEFF0901:
            raise FxoError("not fx_2_0")
        self.data = blob[8:]
        self.cursor = struct.unpack_from("<I", blob, 4)[0]
        self.parameters = []
        self.techniques = []
        self.objects = []
        self.parse()

    def word(self, at):
        if at < 0 or at + 4 > len(self.data):
            raise FxoError("offset out of range")
        return struct.unpack_from("<I", self.data, at)[0]

    def slice(self, at, size):
        if at < 0 or size < 0 or at + size > len(self.data):
            raise FxoError("slice out of range")
        return self.data[at:at + size]

    def name_at(self, at):
        raw = self.slice(at + 4, self.word(at))
        return raw.split(b"\0", 1)[0].decode("latin-1")

    def next(self):
        value = self.word(self.cursor)
        self.cursor += 4
        return value

    @staticmethod
    def limit(count, what):
        if count > LIMIT:
            raise FxoError("too many " + what)
        return count

    @staticmethod
    def new_parameter():
        return {"name": "", "semantic": "", "type": 0, "class": 0, "rows": 0, "columns": 0, "elements": 0,
                "members": [], "value": None, "object": -1, "sampler_states": [], "annotations": []}

    def read_type(self, parameter, at, parent, depth):
        if depth > MAX_DEPTH:
            raise FxoError("parameter types nested too deep")

        def take():
            nonlocal at
            value = self.word(at)
            at += 4
            return value
        if parent is None:
            parameter["type"] = take()
            parameter["class"] = take()
            parameter["name"] = self.name_at(take())
            parameter["semantic"] = self.name_at(take())
            parameter["elements"] = self.limit(take(), "elements")
            if parameter["class"] <= 3:
                parameter["columns"] = take()
                parameter["rows"] = take()
                if parameter["rows"] > 4 or parameter["columns"] > 4:
                    raise FxoError("parameter larger than 4x4")
            elif parameter["class"] == 5:
                parameter["members"] = [self.new_parameter() for _ in range(self.limit(take(), "members"))]
            elif parameter["class"] != 4:
                raise FxoError("parameter class %d" % parameter["class"])
        else:
            for field in ("type", "class", "name", "semantic", "rows", "columns"):
                parameter[field] = parent[field]
            parameter["members"] = ([self.new_parameter() for _ in parent["members"]]
                                    if parent["class"] == 5 else [])
        if parameter["elements"]:
            after = at
            elements = [self.new_parameter() for _ in range(parameter["elements"])]
            for element in elements:
                at = self.read_type(element, after, parameter, depth + 1)
            parameter["members"] = elements
        else:
            for member in parameter["members"]:
                at = self.read_type(member, at, None, depth + 1)
        return at

    def read_value(self, parameter, at, depth):
        if depth > MAX_DEPTH:
            raise FxoError("parameter values nested too deep")
        if parameter["elements"] or parameter["class"] == 5:
            for member in parameter["members"]:
                at = self.read_value(member, at, depth + 1)
            return at
        if parameter["class"] != 4:
            count = parameter["rows"] * parameter["columns"]
            parameter["value"] = [self.word(at + i * 4) for i in range(count)]
            return at + count * 4
        if 10 <= parameter["type"] <= 14:
            count = self.limit(self.word(at), "sampler states")
            at += 4
            for _ in range(count):
                state = {"operation": self.word(at), "index": self.word(at + 4), "value": self.new_parameter(),
                         "source": "constant", "reference": "", "expression": None}
                self.parse_parameter(state["value"], self.word(at + 8), self.word(at + 12), depth + 1)
                parameter["sampler_states"].append(state)
                at += 16
            return at
        parameter["object"] = self.word(at)
        return at + 4

    def parse_parameter(self, parameter, type_offset, value_offset, depth=0):
        self.read_type(parameter, type_offset, None, depth)
        self.read_value(parameter, value_offset, depth)

    def read_annotations(self, out, count):
        for _ in range(count):
            annotation = self.new_parameter()
            type_offset = self.next()
            value_offset = self.next()
            self.parse_parameter(annotation, type_offset, value_offset)
            out.append(annotation)

    def read_state(self):
        state = {"operation": self.next(), "index": self.next(), "value": self.new_parameter(),
                 "source": "constant", "reference": "", "expression": None}
        type_offset = self.next()
        value_offset = self.next()
        self.parse_parameter(state["value"], type_offset, value_offset)
        return state

    def parse(self):
        parameter_count = self.limit(self.next(), "parameters")
        technique_count = self.limit(self.next(), "techniques")
        self.next()
        self.objects = [None] * self.limit(self.next(), "objects")
        for _ in range(parameter_count):
            parameter = self.new_parameter()
            type_offset = self.next()
            value_offset = self.next()
            self.next()
            annotation_count = self.limit(self.next(), "annotations")
            self.parse_parameter(parameter, type_offset, value_offset)
            self.read_annotations(parameter["annotations"], annotation_count)
            self.parameters.append(parameter)
        for _ in range(technique_count):
            technique = {"name": self.name_at(self.next()), "annotations": [], "passes": []}
            annotation_count = self.limit(self.next(), "annotations")
            pass_count = self.limit(self.next(), "passes")
            self.read_annotations(technique["annotations"], annotation_count)
            for _ in range(pass_count):
                render_pass = {"name": self.name_at(self.next()), "annotations": [], "states": []}
                pass_annotations = self.limit(self.next(), "annotations")
                state_count = self.limit(self.next(), "states")
                self.read_annotations(render_pass["annotations"], pass_annotations)
                for _ in range(state_count):
                    render_pass["states"].append(self.read_state())
                technique["passes"].append(render_pass)
            self.techniques.append(technique)
        string_count = self.limit(self.next(), "strings")
        resource_count = self.limit(self.next(), "resources")
        for _ in range(string_count):
            object_id = self.next()
            size = self.next()
            if object_id >= len(self.objects):
                raise FxoError("object out of range")
            self.objects[object_id] = self.slice(self.cursor, size)
            self.cursor += (size + 3) & ~3
        for _ in range(resource_count):
            technique_index = self.next()
            index = self.next()
            element = self.next()
            state_index = self.next()
            usage = self.next()
            size = self.next()
            payload = self.slice(self.cursor, size)
            self.cursor += (size + 3) & ~3
            if technique_index == 0xFFFFFFFF:
                if index >= len(self.parameters):
                    raise FxoError("resource parameter out of range")
                parameter = self.parameters[index]
                if parameter["elements"] and element != 0xFFFFFFFF:
                    if element >= len(parameter["members"]):
                        raise FxoError("resource element out of range")
                    parameter = parameter["members"][element]
                states = parameter["sampler_states"]
            else:
                if technique_index >= len(self.techniques) or index >= len(self.techniques[technique_index]["passes"]):
                    raise FxoError("resource pass out of range")
                states = self.techniques[technique_index]["passes"][index]["states"]
            if state_index >= len(states):
                raise FxoError("resource state out of range")
            state = states[state_index]
            if usage == 0:
                if state["value"]["type"] in (15, 16):
                    if 0 <= state["value"]["object"] < len(self.objects):
                        self.objects[state["value"]["object"]] = payload
                else:
                    state["source"] = "expression"
                    state["expression"] = payload
            elif usage == 1:
                state["source"] = "parameter"
                state["reference"] = payload.split(b"\0", 1)[0].decode("latin-1")
            elif usage == 2:
                length = struct.unpack_from("<I", payload, 0)[0] if len(payload) >= 4 else 0
                state["source"] = "array"
                state["reference"] = payload[4:4 + length].split(b"\0", 1)[0].decode("latin-1")
                state["expression"] = payload[4 + ((length + 3) & ~3):]
            else:
                raise FxoError("resource usage %d" % usage)

    def object_string(self, index):
        blob = self.objects[index] if 0 <= index < len(self.objects) else None
        return blob.split(b"\0", 1)[0].decode("latin-1") if blob else ""


def format_value(effect, parameter):
    if parameter["class"] == 4:
        if parameter["type"] == 4:
            return '"%s"' % effect.object_string(parameter["object"])
        if 10 <= parameter["type"] <= 14:
            return "sampler(%d states)" % len(parameter["sampler_states"])
        return "object %d" % parameter["object"]
    if parameter["elements"] or parameter["class"] == 5:
        return "{" + ", ".join(format_value(effect, m) for m in parameter["members"]) + "}"
    words = parameter["value"] or []
    if parameter["type"] == 3:
        return " ".join("%g" % struct.unpack("<f", struct.pack("<I", w))[0] for w in words)
    return " ".join(str(w) for w in words)


def type_text(parameter):
    name = TYPE_NAMES[parameter["type"]] if parameter["type"] < len(TYPE_NAMES) else str(parameter["type"])
    shape = CLASS_NAMES[parameter["class"]] if parameter["class"] < len(CLASS_NAMES) else str(parameter["class"])
    text = "%s %s" % (name, shape)
    if parameter["class"] <= 3:
        text += " %dx%d" % (parameter["rows"], parameter["columns"])
    if parameter["elements"]:
        text += " [%d]" % parameter["elements"]
    return text


def annotations_text(effect, annotations):
    return ", ".join("%s=%s" % (a["name"], format_value(effect, a)) for a in annotations)


def state_text(effect, state, names):
    kind, number = state_info(state["operation"])
    label = names.get(kind, {}).get(number, str(number)) if kind in names else str(number)
    head = "%s[%d].%s" % (kind, state["index"], label)
    if state["source"] == "parameter":
        return head + " = <param " + state["reference"] + ">"
    if state["source"] == "array":
        return head + " = <array " + state["reference"] + ">"
    if state["source"] == "expression":
        try:
            body = expression_text(state["expression"])
        except FxoError as error:
            body = ["undecoded: %s" % error]
        return head + " = <expression>\n" + "\n".join("        " + line for line in body)
    if state["value"]["type"] in (15, 16):
        return head + " = <object %d>" % state["value"]["object"]
    return head + " = " + format_value(effect, state["value"])


def safe(text):
    return re.sub(r"[^A-Za-z0-9_.-]", "_", text)


def disassemble(fxc, blob, path):
    with open(path + ".bin", "wb") as handle:
        handle.write(blob)
    result = subprocess.run([fxc, "/nologo", "/dumpbin", "/Fc", path + ".asm", path + ".bin"],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    os.remove(path + ".bin")
    return result.returncode == 0 and os.path.isfile(path + ".asm")


def dump_effect(effect, label, key, out_dir, fxc, names):
    base = safe(key.split("\\")[-1].rsplit(".", 1)[0])
    lines = ["effect %s from %s" % (key, label), ""]
    for i, parameter in enumerate(effect.parameters):
        lines.append("param %d %s : %s%s = %s" % (
            i, parameter["name"], type_text(parameter),
            (" : " + parameter["semantic"]) if parameter["semantic"] else "", format_value(effect, parameter)))
        if parameter["annotations"]:
            lines.append("    annotations " + annotations_text(effect, parameter["annotations"]))
        for state in parameter["sampler_states"]:
            lines.append("    " + state_text(effect, state, names))
    dumped = {}
    failures = []

    def dump_object(index, kind, stem):
        if index in dumped:
            return dumped[index]
        blob = effect.objects[index] if 0 <= index < len(effect.objects) else None
        if not blob:
            dumped[index] = "(null %s)" % kind
            return dumped[index]
        path = os.path.join(out_dir, "%s.%s" % (base, stem))
        if disassemble(fxc, blob, path):
            dumped[index] = os.path.basename(path) + ".asm"
        else:
            dumped[index] = "(dumpbin failed)"
            failures.append(stem)
        return dumped[index]

    for parameter in effect.parameters:
        if parameter["class"] == 4 and parameter["type"] in (15, 16):
            kind = "vs" if parameter["type"] == 16 else "ps"
            dump_object(parameter["object"], kind, "%s.%s" % (safe(parameter["name"]), kind))
    for technique in effect.techniques:
        lines.append("")
        lines.append("technique %s%s" % (technique["name"], (
            " (" + annotations_text(effect, technique["annotations"]) + ")") if technique["annotations"] else ""))
        for render_pass in technique["passes"]:
            lines.append("  pass %s" % render_pass["name"])
            for state in render_pass["states"]:
                text = state_text(effect, state, names)
                if state["source"] == "constant" and state["value"]["type"] in (15, 16):
                    kind = "vs" if state["value"]["type"] == 16 else "ps"
                    stem = "%s.%s.%s" % (safe(technique["name"]), safe(render_pass["name"]), kind)
                    text += " " + dump_object(state["value"]["object"], kind, stem)
                elif state["source"] == "parameter":
                    for parameter in effect.parameters:
                        if parameter["name"] == state["reference"] and parameter["class"] == 4:
                            text += " " + dumped.get(parameter["object"], "")
                lines.append("    " + text)
    with open(os.path.join(out_dir, base + ".txt"), "w", newline="\r\n") as handle:
        handle.write("\n".join(lines) + "\n")
    return base, len(dumped), failures


def main():
    parser = argparse.ArgumentParser(description="Disassemble FoC .fxo effects offline with fxc /dumpbin.")
    parser.add_argument("install", help="Star Wars Empire at War folder holding GameData and corruption")
    parser.add_argument("out", help="output folder for the .txt state listings and .asm files")
    parser.add_argument("effects", nargs="*", help="effect names under Data\\Art\\Shaders, e.g. ENGINE\\PRIMALPHA")
    parser.add_argument("--fxc", default=os.path.join(SDK, "bin", SDK_VERSION, "x86", "fxc.exe"))
    args = parser.parse_args()
    if not os.path.isfile(args.fxc):
        print("fxc not found: " + args.fxc)
        return 2
    names = d3d_enum_names(os.path.join(SDK, "Include", SDK_VERSION, "shared", "d3d9types.h"))
    megs = []
    for root in ("corruption", "GameData"):
        path = os.path.join(args.install, root, "Data", "shaders.meg")
        if os.path.isfile(path):
            try:
                megs.append((path, read_meg(path)))
            except FxoError as error:
                print("%s: %s" % (path, error))
                return 2
    if not megs:
        print("no shaders.meg under " + args.install)
        return 2
    os.makedirs(args.out, exist_ok=True)
    status = 0
    for name in args.effects or DEFAULT_EFFECTS:
        label, key, blob = find_effect(megs, name)
        if blob is None:
            print("%s: not found" % key)
            status = 1
            continue
        try:
            effect = Effect(blob)
        except FxoError as error:
            print("%s: %s" % (key, error))
            status = 1
            continue
        base, count, failures = dump_effect(effect, label, key, args.out, args.fxc, names)
        print("%s: %d techniques, %d shader objects%s" % (
            base, len(effect.techniques), count, (", dumpbin failed " + " ".join(failures)) if failures else ""))
        if failures:
            status = 1
    return status


if __name__ == "__main__":
    sys.exit(main())
