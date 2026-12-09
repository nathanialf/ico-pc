#!/usr/bin/env python3
"""tools/spirv_to_glsl.py: translate one SPIR-V module to GLSL 4.30 for the OpenGL backend.

usage: spirv_to_glsl.py --spirv-cross EXE --in NAME.spv --out NAME.glsl [--list]
       spirv_to_glsl.py --list --in A.spv [B.spv ...]      (no --out: table only)
       spirv_to_glsl.py --es [--es-none REASON] [--es-bind HEADER] ... (the OpenGL ES column)

Runs `spirv-cross --version 430 --no-es --combined-samplers-inherit-bindings`
(SPIRV-Cross from tools/fetch_deps.sh section 9; a build tool, never linked
or shipped). The SPIR-V binding map the HLSL sources are compiled to
(cmake/IcoShaders.cmake: b at 0, t at 16, s at 32, u at 48) carries over:

  uniform block        layout(binding = b, std140)         unit b
  storage buffer       layout(binding = 16 + t, std430)    SSBO binding 16 + t
  sampled texture      layout(binding = 16 + t) uniform sampler2D ...
                       (a combined sampler inherits its texture's binding; a
                       texture only read with Load gets a combined sampler with
                       a dummy sampler at the texture's unit; samplers s# have
                       no GLSL object)
  storage image        layout(binding = u)                 image unit u
                       (SPIRV-Cross writes the SPIR-V's 48 + u; the script
                       takes 48 off: OpenGL 4.3 guarantees only 8 image
                       units, so unit 48 would exist on no driver)
  written storage      layout(binding = 16 + u, std430)    SSBO binding 16 + u
  buffer               (an HLSL RWStructuredBuffer at u: the VU record's store
                       builds, ICO_VU_REC_STORES; SPIRV-Cross writes 48 + u,
                       the script moves it beside the read storage buffers,
                       where port/rhi/gl/gl_internal.h gl_bind_point binds
                       RHI_BIND_STORAGE_BUFFER_RW: OpenGL 4.3 guarantees 8
                       SSBO bindings, 48 + u would bind on few drivers)
  dual-source output   layout(location = 0, index = 1)

A module that queries a multisampled texture's sample count (OpImageQuerySamples:
textureSamples(), GLSL 4.50 or ARB_texture_query_samples) is written as #version
450; a driver below 4.5 refuses it and the renderer treats it as missing.
A module GLSL cannot express (an input attachment: an OpTypeImage whose Dim is
SubpassData) gets an EMPTY output file, which embed_shaders.py reads as "no
GLSL" (the file must exist: it is a custom command's OUTPUT); so does a
compute module (an OpEntryPoint of the GLCompute model: the VU record's
compute builds, vu_*_pre_cs), which the OpenGL backend never asks for (it
has no compute dispatches in this release: RhiLimits.computeStores false),
whatever SPIRV-Cross could write. Checks on the
text: it starts with #version 430, and every NoContraction decoration of the
SPIR-V (OpDecorate ... 42) surfaces as `precise` (a module with the
decoration and no `precise` fails). The extensions a module needs are listed
on stderr (--list: a table); a name with a trailing ? is behind an
`#if defined(...)` guard (the control-flow attributes are optional; the
fragment-shader-interlock modules, the *_dstrov builds, #error without it).

--es writes the OpenGL ES column instead (the same SPIR-V, a second file):
`spirv-cross --version 320 --es --combined-samplers-inherit-bindings` (ESSL
3.20 only: at 310 SPIRV-Cross drops `precise` without a word; the OpenGL ES
backend turns the version line into 310 plus extensions on an ES 3.1 context,
port/rhi/gl/gl_glsl.c rhi_gl_glsl_es_for_version), then:
  precision        every default precision highp (SPIRV-Cross writes
                   `precision mediump float;` in a fragment module, and
                   mediump on its row-major workaround); any mediump or lowp
                   left, or a sampler or image declared without highp,
                   fails the module
  storage buffers  the four blocks at the ES points of
                   port/rhi/gl/gl_es_bind.h (GL_ES_STORAGE_POINTS: t0 0,
                   t4 1, t5 2, u6 3; OpenGL ES 3.1 guarantees 4 binding
                   points); a block at a register the table lacks fails
  dual source      a module with an `index = 1` output gets
                   `#extension GL_EXT_blend_func_extended : require` as its
                   second line (SPIRV-Cross does not write it)
  noperspective    kept, with SPIRV-Cross's
                   `#extension GL_NV_shader_noperspective_interpolation :
                   require` (the device decides; embed_shaders.py records the
                   locations per module)
  local read       an input attachment the renderer reads by local read
                   (port/render/rd_pipeline.c rd__fs_local_read) becomes the
                   driver's framebuffer fetch, coherent: the depth
                   (g_fogDepthIn) gl_LastFragDepthARM through SPIRV-Cross's
                   `--remap NAME gl_LastFragDepthARM 1 --extension
                   GL_ARM_shader_framebuffer_fetch_depth_stencil`; a colour
                   (g_dateIn, g_destIn) colour output 0 read as an `inout`
                   through `--glsl-remap-ext-framebuffer-fetch INDEX 0`
                   (GL_EXT_shader_framebuffer_fetch), and in a module with no
                   colour output (date_stencil_ps) an `inout` output 0 of
                   the script's own, never written, in place of SPIRV-Cross's
                   texelFetch at gl_FragCoord (the variable holds the
                   attachment's value, so the colour stays); made only where
                   the device has the reads (IcoShaderBlob.glsl_es_local_read,
                   port/rhi/gl/gl_es_local.c)
An EMPTY ES file (no ES text) for: a compute module, an input attachment
of another name (the *_dstatt builds' destination read in rasterization
order: Vulkan only), a module whose ico_add_shader says NO_GLSL_ES
(--es-none: the Vulkan-only builds), the fragment-shader-interlock builds
(the *_dstrov: their rgba8 image is read and written, which ESSL allows only
for the r32 formats, and they need an interlock extension),
a module that reads an instance base (ESSL has no
gl_BaseInstance: SPIRV-Cross writes a loose uniform nothing sets) and one that
asks a texture for its sample count (no ESSL form).  --list prints the reason
for each empty one.
"""
import argparse
import os
import re
import struct
import subprocess
import sys

FLAGS = ["--version", "430", "--no-es", "--combined-samplers-inherit-bindings"]
OP_TYPE_IMAGE = 25
OP_DECORATE = 71
DIM_SUBPASS_DATA = 6
DEC_NO_CONTRACTION = 42
OP_IMAGE_QUERY_SAMPLES = 107
OP_ENTRY_POINT = 15
MODEL_GLCOMPUTE = 5


def scan(spv):
    """(has_subpass_input or is_compute, no_contraction_count, queries_samples)
    of a SPIR-V module: the first is the reason for no GLSL ("input
    attachment" or "compute"), else None."""
    if len(spv) < 20 or len(spv) % 4 or struct.unpack("<I", spv[:4])[0] != 0x07230203:
        raise ValueError("not a SPIR-V module")
    w = struct.unpack(f"<{len(spv) // 4}I", spv)
    i, subpass, nocontr, samples = 5, None, 0, False
    while i < len(w):
        n, op = w[i] >> 16, w[i] & 0xFFFF
        if n == 0 or i + n > len(w):
            raise ValueError("truncated SPIR-V instruction")
        if op == OP_TYPE_IMAGE and n >= 4 and w[i + 3] == DIM_SUBPASS_DATA:
            subpass = subpass or "input attachment"
        elif op == OP_ENTRY_POINT and n >= 2 and w[i + 1] == MODEL_GLCOMPUTE:
            subpass = "compute"
        elif op == OP_DECORATE and n >= 3 and w[i + 2] == DEC_NO_CONTRACTION:
            nocontr += 1
        elif op == OP_IMAGE_QUERY_SAMPLES:
            samples = True
        i += n
    return subpass, nocontr, samples


def extensions(text):
    """The #extension names: bare when unconditional, with a trailing ? when
    inside an #if/#ifdef guard (SPIRV-Cross guards the optional ones; the
    interlock guard ends in an #error, so there it is required in effect),
    plus GL_ARB_enhanced_layouts(offset) when a layout uses offset."""
    exts, depth = set(), 0
    for line in text.splitlines():
        s = line.strip()
        if s.startswith(("#if", "#ifdef", "#ifndef")):
            depth += 1
        elif s.startswith("#endif"):
            depth -= 1
        elif s.startswith("#extension"):
            exts.add(s.split()[1] + ("" if depth == 0 else "?"))
    if re.search(r"layout\s*\([^)]*\boffset\b", text):
        exts.add("GL_ARB_enhanced_layouts(offset)")
    return sorted(exts)


IMAGE_BASE = 48  # the -fvk-u-shift of cmake/IcoShaders.cmake
IMAGE_DECL = re.compile(r"^layout\(binding = (\d+)(, [^)]*)?\) uniform ((?:coherent |volatile |restrict |readonly |writeonly )*u?image2D\b.*)$",
                        re.M)

# any image uniform with a binding, whatever its qualifiers and layout order
IMAGE_ANY = re.compile(r"^.*\blayout\s*\([^)]*\bbinding\s*=\s*(\d+)[^)]*\).*\buniform\b[^;]*\bu?image\w*\b.*$",
                       re.M)


def remap_images(text):
    """A storage image's binding becomes its u register (48 + u -> u): OpenGL
    4.3 guarantees 8 image units (GL_MAX_IMAGE_UNITS), so the SPIR-V's 48 + u
    would bind on no driver; the backend binds the image at unit u
    (port/rhi/gl/gl_internal.h GL_UNIT_IMAGE_BASE 0)."""
    def sub(m):
        b = int(m.group(1))
        if b < IMAGE_BASE:
            sys.exit(f"spirv_to_glsl: a storage image at binding {b}, below the u shift {IMAGE_BASE}")
        return f"layout(binding = {b - IMAGE_BASE}{m.group(2) or ''}) uniform {m.group(3)}"
    text = IMAGE_DECL.sub(sub, text)
    # a declaration form IMAGE_DECL does not match would keep its 48 + u
    # binding and bind on no driver: refuse the module rather than ship it
    for m in IMAGE_ANY.finditer(text):
        if int(m.group(1)) >= IMAGE_BASE:
            sys.exit(f"spirv_to_glsl: a storage image still at binding {m.group(1)} after the "
                     f"remap (a declaration form IMAGE_DECL does not match): {m.group(0).strip()}")
    return text


SSBO_BASE = 16  # the -fvk-t-shift: a read storage buffer's binding, 16 + t
SSBO_DECL = re.compile(r"^layout\(binding = (\d+), std430\) ((?:readonly |writeonly |restrict |coherent |volatile )*buffer\b.*)$",
                       re.M)
SSBO_ANY = re.compile(r"^.*\blayout\s*\([^)]*\bbinding\s*=\s*(\d+)[^)]*\)[^;{]*\bbuffer\b.*$", re.M)


def remap_written_buffers(text):
    """A storage buffer at a u register (48 + u, an HLSL RWStructuredBuffer)
    becomes SSBO binding 16 + u (port/rhi/gl/gl_internal.h gl_bind_point);
    the t registers' buffers keep 16 + t (the shaders use no t and u of one
    number in a group, port/shaders/reg.hlsli)."""
    def sub(m):
        b = int(m.group(1))
        if b >= IMAGE_BASE:
            b = b - IMAGE_BASE + SSBO_BASE
        return f"layout(binding = {b}, std430) {m.group(2)}"
    text = SSBO_DECL.sub(sub, text)
    for m in SSBO_ANY.finditer(text):
        if int(m.group(1)) >= IMAGE_BASE:
            sys.exit(f"spirv_to_glsl: a storage buffer still at binding {m.group(1)} after the "
                     f"remap (a declaration form SSBO_DECL does not match): {m.group(0).strip()}")
    return text


def translate(exe, src, out):
    """Returns (text, nocontraction, precise, extensions), or the reason as a
    string for a module GLSL cannot express or no OpenGL run asks for (the
    output is then an empty file)."""
    with open(src, "rb") as f:
        spv = f.read()
    subpass, nocontr, samples = scan(spv)
    if subpass:
        if out:
            open(out, "wb").close()
        return subpass
    # textureSamples() (a Texture2DMS GetDimensions sample count) is GLSL 4.50
    # or ARB_texture_query_samples; a 4.3 driver without the extension cannot
    # take the module, so it is written as #version 450 (core there) and a
    # driver below 4.5 leaves it out as a missing module
    version = "450" if samples else "430"
    cmd = [exe] + [f if f != "430" else version for f in FLAGS] + [src]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"spirv_to_glsl: {src}: spirv-cross failed: {r.stderr.strip()}")
    text = r.stdout
    if not text.startswith(f"#version {version}"):
        sys.exit(f"spirv_to_glsl: {src}: output does not start with #version {version}")
    text = remap_images(text)
    text = remap_written_buffers(text)
    precise = len(re.findall(r"\bprecise\b", text))
    if nocontr and not precise:
        sys.exit(f"spirv_to_glsl: {src}: {nocontr} NoContraction decorations, no `precise` in the GLSL")
    if out:
        with open(out, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    return text, nocontr, precise, extensions(text)


# ------------------------------------------------------------ the ES column
ES_FLAGS = ["--version", "320", "--es", "--combined-samplers-inherit-bindings"]
OP_NAME = 5
OP_TYPE_POINTER = 32
OP_VARIABLE = 59
DEC_INPUT_ATTACHMENT_INDEX = 43
# the local read's input attachments by name (port/shaders: fog_lut.hlsl,
# sprite.hlsl date_stencil_ps, fx_sprite.hlsl ICO_FX_DST_LOCAL)
LOCAL_DEPTH = ("g_fogDepthIn",)
LOCAL_COLOUR = ("g_dateIn", "g_destIn")
FETCH_EXT = "GL_EXT_shader_framebuffer_fetch"
FETCH_DEPTH_EXT = "GL_ARM_shader_framebuffer_fetch_depth_stencil"
ES_VERSION_LINE = "#version 320 es\n"
ES_BLEND_EXT = "#extension GL_EXT_blend_func_extended : require\n"
MODEL_VERTEX = 0
MODEL_FRAGMENT = 4
ES_BIND_DEFAULT = os.path.join(os.path.dirname(os.path.abspath(__file__)), os.pardir, "port", "rhi",
                               "gl", "gl_es_bind.h")
DUAL_OUT = re.compile(r"^layout\(location = \d+, index = 1\) out\b", re.M)
OPAQUE_UNIFORM = re.compile(r"^.*\buniform\b[^;{]*\b[iu]?(?:sampler|image)\w*\b[^;]*;", re.M)


def entry_model(spv):
    """The execution model of the module's first OpEntryPoint (0 vertex, 4
    fragment, 5 compute), None without one."""
    w = struct.unpack(f"<{len(spv) // 4}I", spv)
    i = 5
    while i < len(w):
        n, op = w[i] >> 16, w[i] & 0xFFFF
        if n == 0:
            break
        if op == OP_ENTRY_POINT and n >= 2:
            return w[i + 1]
        i += n
    return None


def subpass_inputs(spv):
    """[(name, input attachment index or None)] of the module's subpass
    inputs (variables of a pointer to an image of Dim SubpassData)."""
    w = struct.unpack(f"<{len(spv) // 4}I", spv)
    names, images, ptrs, index, out = {}, set(), set(), {}, []
    i = 5
    while i < len(w):
        n, op = w[i] >> 16, w[i] & 0xFFFF
        if n == 0:
            break
        if op == OP_NAME and n >= 3:
            raw = struct.pack(f"<{n - 2}I", *w[i + 2:i + n])
            names[w[i + 1]] = raw.split(b"\0")[0].decode()
        elif op == OP_TYPE_IMAGE and n >= 4 and w[i + 3] == DIM_SUBPASS_DATA:
            images.add(w[i + 1])
        elif op == OP_TYPE_POINTER and n >= 4 and w[i + 3] in images:
            ptrs.add(w[i + 1])
        elif op == OP_VARIABLE and n >= 4 and w[i + 1] in ptrs:
            out.append(w[i + 2])
        elif op == OP_DECORATE and n >= 4 and w[i + 2] == DEC_INPUT_ATTACHMENT_INDEX:
            index[w[i + 1]] = w[i + 3]
        i += n
    return [(names.get(v, ""), index.get(v)) for v in out]


def es_local_read(exe, src, spv):
    """(text, None) of a module whose input attachments are all the local
    read's, through SPIRV-Cross's remaps; (None, reason) otherwise."""
    ins = subpass_inputs(spv)
    other = [n for n, _ in ins if n not in LOCAL_DEPTH + LOCAL_COLOUR]
    if not ins or other:
        return None, ("input attachment (%s: the destination read in rasterization order, "
                      "Vulkan only)" % ", ".join(other or ["unnamed"]))
    flags, own = [], None
    for name, index in ins:
        if name in LOCAL_DEPTH:
            flags += ["--remap", name, "gl_LastFragDepthARM", "1", "--extension", FETCH_DEPTH_EXT]
        else:
            flags += ["--glsl-remap-ext-framebuffer-fetch", str(index or 0), "0"]
            own = name
    r = subprocess.run([exe] + ES_FLAGS + flags + [src], capture_output=True, text=True)
    if r.returncode == 0:
        return r.stdout, None
    if own is None or "corresponding fragment output" not in (r.stdout + r.stderr):
        sys.exit(f"spirv_to_glsl: {src}: spirv-cross --es (local read) failed: "
                 f"{(r.stdout + r.stderr).strip()}")
    # no colour output to read through: the plain text, its texelFetch of
    # the attachment at the fragment read from an inout output 0 of its own
    r = subprocess.run([exe] + ES_FLAGS + [src], capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"spirv_to_glsl: {src}: spirv-cross --es failed: {r.stderr.strip()}")
    text = r.stdout
    decl = re.compile(r"^layout\(binding = \d+\) uniform highp sampler2D %s;\n" % own, re.M)
    use = "texelFetch(%s, ivec2(gl_FragCoord.xy), 0)" % own
    if len(decl.findall(text)) != 1 or not text.count(use) or \
            re.search(r"^layout\(location = 0[,)].*\bout\b", text, re.M) or \
            text.count(own) != 1 + text.count(use):
        sys.exit(f"spirv_to_glsl: {src}: the local read of {own} is not in the form the "
                 f"script rewrites (one sampler2D, read only at gl_FragCoord, no output 0)")
    text = decl.sub("layout(location = 0) inout highp vec4 ico_lastFrag;\n", text)
    text = text.replace(use, "ico_lastFrag")
    return ES_VERSION_LINE + "#extension %s : require\n" % FETCH_EXT + \
        text[len(ES_VERSION_LINE):], None


def es_bind_table(path):
    """{(kind, register): point} from port/rhi/gl/gl_es_bind.h's
    GL_ES_STORAGE_POINTS lines, held to GL_ES_STORAGE_POINT_COUNT."""
    try:
        with open(path, encoding="utf-8") as f:
            text = f.read()
    except OSError as e:
        sys.exit(f"spirv_to_glsl: the ES binding table {path}: {e}")
    m = re.search(r"#define GL_ES_STORAGE_POINTS\(X\)(.*?)\n\s*\n", text, re.S)
    c = re.search(r"#define GL_ES_STORAGE_POINT_COUNT (\d+)u", text)
    if not m or not c:
        sys.exit(f"spirv_to_glsl: {path}: no GL_ES_STORAGE_POINTS / GL_ES_STORAGE_POINT_COUNT")
    rows = re.findall(r"X\('([tu])', (\d+), (\d+)\)", m.group(1))
    table = {(k, int(r)): int(p) for k, r, p in rows}
    points = sorted(table.values())
    if not rows or len(table) != len(rows) or len(set(points)) != len(points) or \
            points[-1] >= int(c.group(1)):
        sys.exit(f"spirv_to_glsl: {path}: GL_ES_STORAGE_POINTS is not one point per register "
                 f"below GL_ES_STORAGE_POINT_COUNT")
    return table


def es_unusable(text, model):
    """The reason a translated module has no ES text, else None."""
    if re.search(r"\bGL_(?:ARB|NV|INTEL)_fragment_shader_(?:interlock|ordering)\b|"
                 r"\bbeginInvocationInterlock", text):
        return "fragment shader interlock"
    if re.search(r"\bSPIRV_Cross_BaseInstance\b", text):
        return "an instance base (ESSL has no gl_BaseInstance)"
    return None


def es_precision(src, text, model):
    """Every default precision highp; fails on a mediump or lowp left, or a
    sampler or image declared without highp."""
    text = re.sub(r"^precision (?:mediump|lowp) (float|int);$", r"precision highp \1;", text,
                  flags=re.M)
    # SPIRV-Cross's row-major matrix workaround in a mediump float module
    text = re.sub(r"^mediump (\w+) spvWorkaroundRowMajorMP\(mediump (\w+) wrap\)",
                  r"highp \1 spvWorkaroundRowMajorMP(highp \2 wrap)", text, flags=re.M)
    left = re.search(r"^.*\b(?:mediump|lowp)\b.*$", text, re.M)
    if left:
        sys.exit(f"spirv_to_glsl: {src}: ES text keeps a precision below highp: {left.group(0).strip()}")
    if model == MODEL_FRAGMENT and not re.search(r"^precision highp float;$", text, re.M):
        sys.exit(f"spirv_to_glsl: {src}: ES fragment text without `precision highp float;`")
    for m in OPAQUE_UNIFORM.finditer(text):
        if not re.search(r"\bhighp\b", m.group(0)):
            sys.exit(f"spirv_to_glsl: {src}: ES sampler or image without highp: {m.group(0).strip()}")
    return text


def es_remap_storage(src, text, table):
    """Each storage block from its SPIR-V binding (16 + t read, 48 + u
    written) to its ES point (gl_es_bind.h)."""
    def sub(m):
        b = int(m.group(1))
        key = ("u", b - IMAGE_BASE) if b >= IMAGE_BASE else ("t", b - SSBO_BASE)
        if key[1] < 0 or key not in table:
            sys.exit(f"spirv_to_glsl: {src}: a storage buffer at {key[0]}{key[1]} (SPIR-V binding {b}) "
                     f"has no OpenGL ES point (port/rhi/gl/gl_es_bind.h GL_ES_STORAGE_POINTS)")
        return f"layout(binding = {table[key]}, std430) {m.group(2)}"
    text = SSBO_DECL.sub(sub, text)
    points = set(table.values())
    for m in SSBO_ANY.finditer(text):
        if int(m.group(1)) not in points:
            sys.exit(f"spirv_to_glsl: {src}: a storage buffer at binding {m.group(1)} after the ES "
                     f"remap (a declaration form SSBO_DECL does not match): {m.group(0).strip()}")
    return text


def translate_es(exe, src, out, none_reason, table):
    """The ES column: (text, nocontraction, precise, extensions), or the
    reason as a string for a module with no ES text (an empty file)."""
    with open(src, "rb") as f:
        spv = f.read()
    subpass, nocontr, samples = scan(spv)
    local = subpass == "input attachment"
    reason = (None if local else subpass) or none_reason or (
        "a sample-count query (ESSL has no textureSamples)" if samples else None)
    text = None
    model = entry_model(spv)
    if not reason and local:
        text, reason = es_local_read(exe, src, spv)
    elif not reason:
        r = subprocess.run([exe] + ES_FLAGS + [src], capture_output=True, text=True)
        if r.returncode != 0:
            sys.exit(f"spirv_to_glsl: {src}: spirv-cross --es failed: {r.stderr.strip()}")
        text = r.stdout
    if text is not None and not reason:
        if not text.startswith(ES_VERSION_LINE):
            sys.exit(f"spirv_to_glsl: {src}: ES output does not start with {ES_VERSION_LINE.strip()}")
        reason = es_unusable(text, model)
    if reason:
        if out:
            open(out, "wb").close()
        return reason
    text = es_precision(src, text, model)
    text = remap_images(text)
    text = es_remap_storage(src, text, table)
    if DUAL_OUT.search(text):
        text = ES_VERSION_LINE + ES_BLEND_EXT + text[len(ES_VERSION_LINE):]
    precise = len(re.findall(r"\bprecise\b", text))
    if nocontr and not precise:
        sys.exit(f"spirv_to_glsl: {src}: {nocontr} NoContraction decorations, no `precise` in the ES text")
    if out:
        with open(out, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    return text, nocontr, precise, extensions(text)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--spirv-cross", default=None, help="the spirv-cross executable")
    ap.add_argument("--in", dest="inp", nargs="+", required=True, help="SPIR-V module(s)")
    ap.add_argument("--out", help="the GLSL file (empty for a module GLSL cannot express)")
    ap.add_argument("--list", action="store_true", help="print name, bytes, extensions per module")
    ap.add_argument("--es", action="store_true", help="write the OpenGL ES column (ESSL 3.20)")
    ap.add_argument("--es-none", metavar="REASON",
                    help="--es: no ES text for this module, for REASON (ico_add_shader NO_GLSL_ES)")
    ap.add_argument("--es-bind", metavar="HEADER", default=ES_BIND_DEFAULT,
                    help="--es: the storage binding table (default port/rhi/gl/gl_es_bind.h)")
    a = ap.parse_args()
    if a.out and len(a.inp) != 1:
        sys.exit("spirv_to_glsl: --out takes exactly one --in")
    if not a.out and not a.list:
        sys.exit("spirv_to_glsl: nothing to do: give --out or --list")
    if a.es_none is not None and not a.es:
        sys.exit("spirv_to_glsl: --es-none needs --es")
    exe = a.spirv_cross
    if not exe or not os.access(exe, os.X_OK):
        sys.exit("spirv_to_glsl: --spirv-cross must name the spirv-cross executable")
    table = es_bind_table(a.es_bind) if a.es else None
    for src in a.inp:
        name = os.path.splitext(os.path.basename(src))[0]
        if a.es:
            res = translate_es(exe, src, a.out, a.es_none, table)
        else:
            res = translate(exe, src, a.out)
        if isinstance(res, str):
            msg = f"{name}\tno {'ES text' if a.es else 'GLSL'} ({res})"
            print(msg, file=sys.stdout if a.list else sys.stderr)
            continue
        text, nocontr, precise, exts = res
        ex = ",".join(exts) if exts else "-"
        if a.list:
            print(f"{name}\t{len(text.encode())}\t{ex}\tnocontraction={nocontr}\tprecise={precise}")
        elif exts:
            print(f"spirv_to_glsl: {name}: needs {ex}", file=sys.stderr)


if __name__ == "__main__":
    main()
