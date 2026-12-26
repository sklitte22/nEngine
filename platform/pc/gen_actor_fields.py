#!/usr/bin/env python3
"""
Field lists for the PC dev tools (F1 > Actors > Fields), made from the game's
actor structs, so an actor shows its own fields without any extra code.

For each actor .c in GAME/actors with a profile (`ActorProfile X_Profile = {`
and `.instanceSize = sizeof(T)`), finds `struct T { ... }` in the headers,
and writes OUT/<actor>_fields.c: the .c's own header includes, offsetof() of
each field it understands, and a constructor that registers the list
(DevTools_RegisterGeneratedFields). Nested structs it can find
(ActorCollider collider) are shown by their fields, as collider.radius, two
levels deep; arrays of structs, unions and unknown types are left out.

Run by platform/pc/makefile on every build; a file is only rewritten when it
changes, so nothing is rebuilt for nothing.

    gen_actor_fields.py GAME_DIR ENGINE_DIR OUT_DIR
"""
import os
import re
import sys

SIMPLE = {
    "f32": "DF_F32", "float": "DF_F32",
    "s8": "DF_S8", "int8_t": "DF_S8",
    "u8": "DF_U8", "uint8_t": "DF_U8", "char": "DF_S8",
    "s16": "DF_S16", "int16_t": "DF_S16", "short": "DF_S16",
    "u16": "DF_U16", "uint16_t": "DF_U16",
    "s32": "DF_S32", "int32_t": "DF_S32", "int": "DF_S32",
    "u32": "DF_U32", "uint32_t": "DF_U32", "unsigned": "DF_U32",
    "bool": "DF_BOOL", "_Bool": "DF_BOOL",
    "Vec3f": "DF_VEC3F",
    "Vec3s": "DF_VEC3S",
}
ANGLE_NAME = re.compile(r"(yaw|rot|angle|dir|pitch|roll)", re.IGNORECASE)
MAX_ARRAY = 8  # small arrays of plain types are shown element by element


def strip_comments(src):
    src = re.sub(r"/\*.*?\*/", " ", src, flags=re.S)
    return re.sub(r"//[^\n]*", "", src)


def find_struct_body(src, name):
    """The text between the braces of `struct name {` (or `typedef struct name {`), or None."""
    m = re.search(r"\bstruct\s+" + re.escape(name) + r"\s*\{", src)
    if not m:
        # typedef struct { ... } name;
        for m2 in re.finditer(r"typedef\s+struct\s*\{", src):
            body, end = brace_block(src, m2.end() - 1)
            if body is not None and re.match(r"\s*" + re.escape(name) + r"\s*;", src[end:]):
                return body
        return None
    body, _ = brace_block(src, m.end() - 1)
    return body


def brace_block(src, open_idx):
    depth = 0
    for i in range(open_idx, len(src)):
        if src[i] == "{":
            depth += 1
        elif src[i] == "}":
            depth -= 1
            if depth == 0:
                return src[open_idx + 1:i], i + 1
    return None, len(src)


def top_level_decls(body):
    """Declarations at the struct's own level: no nested blocks, no #if'd lines."""
    out, depth, cond, cur = [], 0, 0, ""
    for line in body.split("\n"):
        s = line.strip()
        if s.startswith("#"):
            if re.match(r"#\s*if", s):
                cond += 1
            elif re.match(r"#\s*endif", s):
                cond -= 1
            continue
        for ch in line:
            if ch == "{":
                depth += 1
                cur = ""
            elif ch == "}":
                depth -= 1
                cur = ""
            elif ch == ";":
                if depth == 0 and cond == 0:
                    out.append(cur.strip())
                cur = ""
            else:
                cur += ch
        cur += " "
    return out


MAX_DEPTH = 2  # nested structs: collider.radius, but not deeper than a.b.c


def fields_of(struct_name, decls, resolve=None, prefix="", depth=0):
    fields = []
    first = depth == 0
    for d in decls:
        d = re.sub(r"\s+", " ", d).strip()
        if not d or "(" in d or ":" in d:  # function pointers spelled out, bitfields
            first = False
            continue
        d = re.sub(r"\b(const|volatile|struct|enum|unsigned|signed)\b ?", lambda m: "unsigned " if m.group(1) == "unsigned" else "", d)
        parts = d.split(",")
        m = re.match(r"(.*?)(\**\s*[A-Za-z_]\w*\s*(?:\[[^\]]*\])?)\s*$", parts[0])
        if not m or not m.group(1).strip():
            first = False
            continue
        base = m.group(1).replace("*", " ").strip()
        stars = m.group(1).count("*")  # `char* name`: the star is on the type
        declarators = [("*" * stars) + m.group(2)] + [("*" * stars) + x for x in parts[1:]]
        if base == "unsigned":
            base = "u32"
        elif base.startswith("unsigned "):
            base = {"unsigned char": "u8", "unsigned short": "u16", "unsigned int": "u32"}.get(base, "")
        for decl in declarators:
            decl = decl.strip()
            if not decl:
                continue
            ptr = decl.count("*")
            name_m = re.match(r"\**\s*([A-Za-z_]\w*)\s*(?:\[([^\]]*)\])?", decl)
            if not name_m:
                continue
            name, count = name_m.group(1), name_m.group(2)
            if first and base == "Actor" and not ptr and not count:
                first = False
                continue  # the common Actor: shown above the fields already
            first = False
            if ptr:
                t = "DF_STR" if base == "char" and ptr == 1 else "DF_PTR"
            elif base.endswith("Func"):
                t = "DF_PTR"  # an action function typedef
            elif base in SIMPLE:
                t = SIMPLE[base]
                if t == "DF_S16" and ANGLE_NAME.search(name):
                    t = "DF_ANGLE"
            else:
                # a nested struct (ActorCollider collider): its own fields, as collider.radius
                if count is None and resolve is not None and depth < MAX_DEPTH and base != "Actor":
                    body = resolve(base)
                    if body is not None:
                        fields += fields_of(base, top_level_decls(body), resolve, prefix + name + ".", depth + 1)
                continue  # otherwise a type it does not know
            if count is None:
                fields.append((prefix + name, prefix + name, t))
            elif count.strip().isdigit() and 0 < int(count) <= MAX_ARRAY and t != "DF_STR":
                for i in range(int(count)):
                    fields.append(("%s%s[%d]" % (prefix, name, i), "%s%s[%d]" % (prefix, name, i), t))
    return fields


def main():
    game, engine, out = sys.argv[1], sys.argv[2], sys.argv[3]
    os.makedirs(out, exist_ok=True)

    headers = []
    for root in (os.path.join(game, "actors"), os.path.join(engine, "include")):
        for dirpath, _, files in os.walk(root):
            headers += [os.path.join(dirpath, f) for f in files if f.endswith(".h")]
    header_src = {h: strip_comments(open(h, encoding="utf-8", errors="replace").read()) for h in headers}

    cache = {}

    def resolve(name):
        if name not in cache:
            cache[name] = None
            for hsrc in header_src.values():
                body = find_struct_body(hsrc, name)
                if body is not None:
                    cache[name] = body
                    break
        return cache[name]

    wanted = set()
    for dirpath, _, files in os.walk(os.path.join(game, "actors")):
        for f in sorted(files):
            if not f.endswith(".c"):
                continue
            path = os.path.join(dirpath, f)
            src = open(path, encoding="utf-8", errors="replace").read()
            code = strip_comments(src)
            prof = re.search(r"^\s*ActorProfile\s+([A-Za-z_]\w*)\s*=", code, re.M)
            size = re.search(r"\.instanceSize\s*=\s*sizeof\s*\(\s*([A-Za-z_]\w*)\s*\)", code)
            if not prof or not size:
                continue
            profile, struct = prof.group(1), size.group(1)
            body = resolve(struct)
            if body is None:
                continue
            fields = fields_of(struct, top_level_decls(body), resolve)

            includes = []
            for inc in re.findall(r'^\s*#\s*include\s*"([^"]+)"', code, re.M):
                if not inc.endswith(".h"):
                    continue
                local = os.path.join(dirpath, inc)
                includes.append(os.path.abspath(local) if os.path.exists(local) else inc)

            stem = os.path.splitext(f)[0]
            lines = [
                "/* Made by platform/pc/gen_actor_fields.py from %s: do not edit. */" % os.path.relpath(path, game),
                '#include "global.h"',
            ]
            lines += ['#include "%s"' % i for i in includes]
            lines += [
                '#include "actor_debug.h"',
                "#include <stddef.h>",
                "",
                "extern ActorProfile %s;" % profile,
                "",
            ]
            if fields:
                lines.append("static const DevField sFields[] = {")
                for label, expr, t in fields:
                    lines.append('    { "%s", (u16)offsetof(%s, %s), %s },' % (label, struct, expr, t))
                lines.append("};")
                lines.append("static const DevActorFields sList = { -1, sFields, (u16)(sizeof(sFields) / sizeof(sFields[0])), &%s };" % profile)
            else:
                lines.append("static const DevActorFields sList = { -1, NULL, 0, &%s };" % profile)
            lines += [
                "",
                "__attribute__((constructor)) static void Register(void)",
                "{",
                "    DevTools_RegisterGeneratedFields(&sList);",
                "}",
                "",
            ]
            text = "\n".join(lines)
            name = "%s_fields.c" % stem
            wanted.add(name)
            dst = os.path.join(out, name)
            old = open(dst).read() if os.path.exists(dst) else None
            if old != text:
                with open(dst, "w") as fh:
                    fh.write(text)

    for f in os.listdir(out):  # actors that are gone
        if f.endswith("_fields.c") and f not in wanted:
            os.remove(os.path.join(out, f))


if __name__ == "__main__":
    main()
