#!/usr/bin/env python3
"""Writes tools/tests/render_device/{stub_backend.h, contract.c} from
render_device.h: the stub defines every declared call; the contract pins
the layouts as measured on this machine (64-bit) for the pointer-free
structures, every value, and uses every call (the call list below is kept
by hand so that each call is used with sensible arguments)."""
import re
import subprocess
import tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[3]
H = R / "source/rasterizer/render_device.h"
T = R / "tools/tests/render_device"
hdr = H.read_text()

# ---------- stub
minor = int(re.search(r'#define RD_INTERFACE_MINOR (\d+)', hdr).group(1))
# (each call with the minor version that added it: a later minor version's
# calls are declared inside "#if RD_BACKEND_MINOR >= n")
decls = []
gate = 0
for line in hdr.split('\n'):
    m = re.match(r'#if RD_BACKEND_MINOR >= (\d+)$', line)
    if m:
        gate = int(m.group(1))
    elif line.startswith('#endif'):
        gate = 0
    elif line.startswith('RD_API '):
        decls.append([line[len('RD_API '):], gate])
    elif decls and not decls[-1][0].rstrip().endswith(';'):
        decls[-1][0] += ' ' + line.strip()
decls = [(d.rstrip().rstrip(';'), g) for d, g in decls]
gates = {}
out = []
for d, g in decls:
    d = ' '.join(d.split())
    m = re.match(r'(.+?)\b(rd_[a-z_]+)\((.*)\)$', d)
    ret, name, args = m.group(1).strip(), m.group(2), m.group(3)
    params = [] if args == 'void' else [a.strip() for a in args.split(',')]
    names = [re.findall(r'([a-z_0-9]+)(\[[^\]]*\])?$', p)[0][0] for p in params]
    body = ' '.join(f'(void){n};' for n in names)
    if ret.startswith('rd_'):
        line = f'RD_API {ret} {name}({args})\n{{\n\t{ret} none = {{ 0 }};\n\n\t{body}\n\treturn none;\n}}'
    elif ret == 'void *':
        line = f'RD_API void *{name}({args})\n{{\n\t{body}\n\treturn NULL;\n}}'
    elif ret == 'int':
        line = f'RD_API int {name}({args})\n{{\n\t{body}\n\treturn 0;\n}}'
    else:
        line = f'RD_API void {name}({args})\n{{\n' + (f'\t{body}\n' if body else '') + '}'
    if g:
        line = f'#if RD_BACKEND_MINOR >= {g}\n{line}\n#endif'
        gates[name] = g
    out.append(line)
(T / "stub_backend.h").write_text('''/*
STUB_BACKEND.H

A backend of stubs for render_device.h (tools/test_render_device.py), made
from its declarations: every call, doing nothing. Included at the end of
render_device.h as a console's backend header is (RD_BACKEND_HEADER, with
RD_BACKEND_MINOR), its calls static inline (RD_API); or built as ordinary
functions (RD_STUB_FUNCTIONS, RD_API empty). Either way each definition is
checked against the header's declaration.
*/

#ifndef RD_STUB_BACKEND_H
#define RD_STUB_BACKEND_H

_Static_assert(RD_INTERFACE_MAJOR == 1 && RD_INTERFACE_MINOR >= 0, "render_device.h changed: see its history");

''' + '\n\n'.join(out) + '\n\n#endif\n')

# ---------- layouts, measured
structs = re.findall(r'^struct (rd_[a-z_]+)\n\{(.*?)\n\};', hdr, re.S | re.M)
pointer_free = []
fields = {}
for name, body in structs:
    body_nc = re.sub(r'/\*.*?\*/', '', body, flags=re.S)
    if '*' in body_nc:
        pointer_free.append((name, False))
    else:
        pointer_free.append((name, True))
    fs = []
    for line in body_nc.split(';'):
        line = line.strip()
        if not line:
            continue
        for part in line.split(',')[1:] if False else [line]:
            pass
        # declarations like "uint8_t a, b, c" or "struct rd_stream streams[4]"
        m = re.match(r'(?:const )?(?:struct )?[a-z_0-9]+ \*?(.*)$', line)
        if not m:
            continue
        for v in m.group(1).split(','):
            v = v.strip().lstrip('*')
            v = re.sub(r'\[.*$', '', v)
            if v and not v.startswith('pad') and v != 'reserved':
                fs.append(v)
    fields[name] = fs
src = '#include <stdio.h>\n#include "rasterizer/render_device.h"\nint main(void){\n'
for name, free in pointer_free:
    src += f'printf("S {name} %zu\\n", sizeof(struct {name}));\n'
    for f in fields[name]:
        src += f'printf("O {name} {f} %zu\\n", offsetof(struct {name}, {f}));\n'
src += 'return 0;}\n'
with tempfile.TemporaryDirectory() as d:
    c = Path(d) / 'm.c'; c.write_text(src)
    exe = Path(d) / 'm'
    subprocess.run(['clang', f'-I{R/"source"}', str(c), '-o', str(exe)], check=True)
    measured = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split('\n')
free = dict(pointer_free)
layout = []
for line in measured:
    if not line:
        continue
    kind, name, *rest = line.split()
    if kind == 'S' and free[name]:
        layout.append(f'RD_LAYOUT_SIZE(struct {name}, {rest[0]});')
    elif kind == 'O':
        field, at = rest
        # (a pointer-holding structure: only the fields before its first pointer)
        if not free[name]:
            body = dict(structs)[name]
            first_pointer = re.search(r'\*', re.sub(r'/\*.*?\*/', '', body, flags=re.S))
            before = re.sub(r'/\*.*?\*/', '', body, flags=re.S)[:first_pointer.start()]
            if not re.search(rf'\b{field}\b', before):
                continue
        layout.append(f'RD_AT(struct {name}, {field}, {at});')

# ---------- values
vals = re.findall(r'^\t(_rd_[a-z0-9_]+|NUMBER_OF_RD_[A-Z_]+) = ([0-9a-fx<() ]+),?', hdr, re.M)
pins = '\n'.join(f'RD_VALUE({n}, {v.strip()});' for n, v in vals)
defs = re.findall(r'^#define (RD_[A-Z_]+) (\S+)', hdr, re.M)
defpins = '\n'.join(f'RD_VALUE({n}, {v});' for n, v in defs if n not in ('RD_API', 'RD_SIZE', 'RD_BACKEND_MINOR') and not v.startswith('('))

calls = (T / 'calls.inc').read_text()
# (a later minor version's calls only where the backend has them)
calls = '\n'.join(f'#if RD_BACKEND_MINOR >= {gates[m.group(1)]}\n{line}\n#endif'
                  if (m := re.match(r'\s*(rd_[a-z_]+)\(', line)) and m.group(1) in gates else line
                  for line in calls.split('\n'))
(T / 'contract.c').write_text(f'''/*
CONTRACT.C

render_device.h's contract, the same on every target a backend is built for
(tools/test_render_device.py builds this for several; made by
tools/tests/render_device/make_contract.py from the header, then kept):

- the layouts of every structure without pointers: a record, key or
  description a backend writes on one target is read alike on another;
  those that hold pointers (rd_texture_source, rd_vertex_program_source,
  rd_ring_space: never recorded) differ between 32- and 64-bit targets, and
  only their fields before the first pointer are pinned;
- the value of every list and constant: a backend's tables stay right, and
  a value moved is a major version (RD_INTERFACE_MAJOR);
- every call (calls.inc), so that a backend missing one, or defining one in
  another form, fails here (the test also checks every declared call is
  used).
*/

#include <stddef.h>
#include "rasterizer/render_device.h"

#ifdef RD_STUB_FUNCTIONS
#include "stub_backend.h"
#endif

#define RD_CHECK(condition, what) _Static_assert(condition, what)
#define RD_LAYOUT_SIZE(type, bytes) RD_CHECK(sizeof(type) == (bytes), #type "'s size")
#define RD_AT(type, field, at) RD_CHECK(offsetof(type, field) == (at), #type "." #field "'s place")
#define RD_VALUE(name, value) RD_CHECK((name) == (value), #name "'s value")

/* ---------- versions */

RD_CHECK(RD_INTERFACE_MAJOR == 1, "the major version this contract is for");
RD_CHECK(RD_INTERFACE_MINOR == {minor}, "the minor version this contract is for");

/* ---------- layouts */

RD_LAYOUT_SIZE(rd_buffer, 4);
RD_LAYOUT_SIZE(rd_texture, 4);
RD_LAYOUT_SIZE(rd_target, 4);
RD_LAYOUT_SIZE(rd_vertex_program, 4);
RD_LAYOUT_SIZE(rd_pixel_program, 4);
RD_LAYOUT_SIZE(rd_pipeline, 4);
RD_LAYOUT_SIZE(rd_layout, 4);

{chr(10).join(layout)}

/* ---------- values (every list's, and the constants') */

{pins}

{defpins}

/* ---------- a later minor version's call, as the header adds one: declared
only for a backend that implements it, so an older backend builds without
a warning (tools/test_render_device.py builds this with GCC's
-Wunused-function as an error) */

#if RD_BACKEND_MINOR >= RD_INTERFACE_MINOR + 1
RD_API void rd_contract_later_call(void);
#endif

/* ---------- every call */

void rd_contract_calls(void);
void rd_contract_calls(void)
{{
{calls}}}
''')
print(len(out), 'calls;', len(layout), 'layout checks;', len(vals) + len(defs), 'values')
