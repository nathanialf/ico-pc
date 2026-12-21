/*
 * port/platform/gfx_fill.c: see gfx_fill.h.
 */
#include "gfx_fill.h"

#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the few OpenGL names the test uses (the same values in OpenGL ES) */
#define FILL_GL_TEXTURE_2D 0x0DE1
#define FILL_GL_RGBA 0x1908
#define FILL_GL_RGBA8 0x8058
#define FILL_GL_UNSIGNED_BYTE 0x1401
#define FILL_GL_TEXTURE_MIN_FILTER 0x2801
#define FILL_GL_TEXTURE_MAG_FILTER 0x2800
#define FILL_GL_LINEAR 0x2601
#define FILL_GL_FRAMEBUFFER 0x8D40
#define FILL_GL_COLOR_ATTACHMENT0 0x8CE0
#define FILL_GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define FILL_GL_VERTEX_SHADER 0x8B31
#define FILL_GL_FRAGMENT_SHADER 0x8B30
#define FILL_GL_COMPILE_STATUS 0x8B81
#define FILL_GL_LINK_STATUS 0x8B82
#define FILL_GL_BLEND 0x0BE2
#define FILL_GL_SRC_ALPHA 0x0302
#define FILL_GL_ONE_MINUS_SRC_ALPHA 0x0303
#define FILL_GL_TRIANGLES 0x0004
#define FILL_GL_COLOR_BUFFER_BIT 0x4000
#define FILL_GL_RENDERER 0x1F01
#define FILL_GL_TEXTURE0 0x84C0

typedef struct FillGl {
    const unsigned char *(*GetString)(unsigned);
    void (*GenTextures)(int, unsigned *);
    void (*BindTexture)(unsigned, unsigned);
    void (*TexImage2D)(unsigned, int, int, int, int, int, unsigned, unsigned, const void *);
    void (*TexSubImage2D)(unsigned, int, int, int, int, int, unsigned, unsigned, const void *);
    void (*TexParameteri)(unsigned, unsigned, int);
    void (*ActiveTexture)(unsigned);
    void (*GenFramebuffers)(int, unsigned *);
    void (*BindFramebuffer)(unsigned, unsigned);
    void (*FramebufferTexture2D)(unsigned, unsigned, unsigned, unsigned, int);
    unsigned (*CheckFramebufferStatus)(unsigned);
    unsigned (*CreateShader)(unsigned);
    void (*ShaderSource)(unsigned, int, const char *const *, const int *);
    void (*CompileShader)(unsigned);
    void (*GetShaderiv)(unsigned, unsigned, int *);
    void (*GetShaderInfoLog)(unsigned, int, int *, char *);
    unsigned (*CreateProgram)(void);
    void (*AttachShader)(unsigned, unsigned);
    void (*LinkProgram)(unsigned);
    void (*GetProgramiv)(unsigned, unsigned, int *);
    void (*UseProgram)(unsigned);
    int (*GetUniformLocation)(unsigned, const char *);
    void (*Uniform1i)(int, int);
    void (*GenVertexArrays)(int, unsigned *);
    void (*BindVertexArray)(unsigned);
    void (*Viewport)(int, int, int, int);
    void (*Enable)(unsigned);
    void (*BlendFunc)(unsigned, unsigned);
    void (*ClearColor)(float, float, float, float);
    void (*Clear)(unsigned);
    void (*DrawArrays)(unsigned, int, int);
    void (*ReadPixels)(int, int, int, int, unsigned, unsigned, void *);
} FillGl;

static int load(FillGl *g, char *why, size_t size)
{
    const char *missing = NULL;
#define FILL_LOAD(n)                                                                               \
    do {                                                                                           \
        g->n = (__typeof__(g->n))SDL_GL_GetProcAddress("gl" #n);                                   \
        if (g->n == NULL && missing == NULL) {                                                     \
            missing = "gl" #n;                                                                     \
        }                                                                                          \
    } while (0)
    FILL_LOAD(GetString);
    FILL_LOAD(GenTextures);
    FILL_LOAD(BindTexture);
    FILL_LOAD(TexImage2D);
    FILL_LOAD(TexSubImage2D);
    FILL_LOAD(TexParameteri);
    FILL_LOAD(ActiveTexture);
    FILL_LOAD(GenFramebuffers);
    FILL_LOAD(BindFramebuffer);
    FILL_LOAD(FramebufferTexture2D);
    FILL_LOAD(CheckFramebufferStatus);
    FILL_LOAD(CreateShader);
    FILL_LOAD(ShaderSource);
    FILL_LOAD(CompileShader);
    FILL_LOAD(GetShaderiv);
    FILL_LOAD(GetShaderInfoLog);
    FILL_LOAD(CreateProgram);
    FILL_LOAD(AttachShader);
    FILL_LOAD(LinkProgram);
    FILL_LOAD(GetProgramiv);
    FILL_LOAD(UseProgram);
    FILL_LOAD(GetUniformLocation);
    FILL_LOAD(Uniform1i);
    FILL_LOAD(GenVertexArrays);
    FILL_LOAD(BindVertexArray);
    FILL_LOAD(Viewport);
    FILL_LOAD(Enable);
    FILL_LOAD(BlendFunc);
    FILL_LOAD(ClearColor);
    FILL_LOAD(Clear);
    FILL_LOAD(DrawArrays);
    FILL_LOAD(ReadPixels);
#undef FILL_LOAD
    if (missing != NULL) {
        snprintf(why, size, "the fill test: %s is not there", missing);
        return -1;
    }
    return 0;
}

static unsigned shader(const FillGl *g, unsigned kind, const char *head, const char *body,
                       char *why, size_t size)
{
    const char *const src[2] = {head, body};
    const unsigned s = g->CreateShader(kind);
    int ok = 0;
    g->ShaderSource(s, 2, src, NULL);
    g->CompileShader(s);
    g->GetShaderiv(s, FILL_GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[200] = "";
        g->GetShaderInfoLog(s, (int)sizeof log, NULL, log);
        log[strcspn(log, "\r\n")] = '\0';
        snprintf(why, size, "the fill test: its %s shader did not compile: %s",
                 kind == FILL_GL_VERTEX_SHADER ? "vertex" : "fragment", log);
        return 0;
    }
    return s;
}

/* one timed round: uploads texture uploads, each into the texture the draw
   before sampled and with a draw after it (as the game's pictures upload
   between their draws), then layers full-target triangles, then one pixel
   read back (the read waits for the drawing, on every driver) */
static double round_ms(const FillGl *g, int layers, int uploads, const uint32_t *texels)
{
    unsigned char px[4];
    const Uint64 t0 = SDL_GetTicksNS();
    g->Clear(FILL_GL_COLOR_BUFFER_BIT);
    for (int i = 0; i < uploads; i++) {
        g->TexSubImage2D(FILL_GL_TEXTURE_2D, 0, (i % 4) * ICO_GFX_FILL_UPLOAD_SIDE,
                         (i / 4 % 4) * ICO_GFX_FILL_UPLOAD_SIDE, ICO_GFX_FILL_UPLOAD_SIDE,
                         ICO_GFX_FILL_UPLOAD_SIDE, FILL_GL_RGBA, FILL_GL_UNSIGNED_BYTE,
                         texels + (size_t)i * 97);
        g->DrawArrays(FILL_GL_TRIANGLES, 0, 3);
    }
    for (int i = 0; i < layers; i++) {
        g->DrawArrays(FILL_GL_TRIANGLES, 0, 3);
    }
    g->ReadPixels(0, 0, 1, 1, FILL_GL_RGBA, FILL_GL_UNSIGNED_BYTE, px);
    return (double)(SDL_GetTicksNS() - t0) / 1e6;
}

static int run(const FillGl *g, int es, IcoGfxFill *out, char *why, size_t size)
{
    static const char vs[] = "out vec2 uv;\n"
                             "void main() {\n"
                             "    vec2 p = vec2(float((gl_VertexID << 1) & 2), "
                             "float(gl_VertexID & 2));\n"
                             "    uv = p;\n"
                             "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
                             "}\n";
    static const char fs[] = "in vec2 uv;\n"
                             "out vec4 color;\n"
                             "uniform sampler2D tex;\n"
                             "void main() {\n"
                             "    color = texture(tex, uv * 1.7);\n"
                             "}\n";
    const char *head = es ? "#version 300 es\nprecision mediump float;\n" : "#version 330 core\n";
    static uint32_t texels[256 * 256];
    unsigned tex[2] = {0, 0}, fbo = 0, vao = 0, v, f, prog;
    const unsigned char *name = g->GetString(FILL_GL_RENDERER);
    uint32_t seed = 0x1c0u;
    int ok = 0;

    snprintf(out->renderer, sizeof out->renderer, "%s", name != NULL ? (const char *)name : "");
    for (size_t i = 0; i < sizeof texels / sizeof texels[0]; i++) {
        seed = seed * 1664525u + 1013904223u;
        texels[i] = (seed & 0x00ffffffu) | 0x60000000u; /* alpha 96 of 255: every layer blends */
    }
    g->GenTextures(2, tex);
    g->ActiveTexture(FILL_GL_TEXTURE0);
    g->BindTexture(FILL_GL_TEXTURE_2D, tex[0]);
    g->TexImage2D(FILL_GL_TEXTURE_2D, 0, FILL_GL_RGBA8, ICO_GFX_FILL_W, ICO_GFX_FILL_H, 0,
                  FILL_GL_RGBA, FILL_GL_UNSIGNED_BYTE, NULL);
    g->TexParameteri(FILL_GL_TEXTURE_2D, FILL_GL_TEXTURE_MIN_FILTER, FILL_GL_LINEAR);
    g->TexParameteri(FILL_GL_TEXTURE_2D, FILL_GL_TEXTURE_MAG_FILTER, FILL_GL_LINEAR);
    g->GenFramebuffers(1, &fbo);
    g->BindFramebuffer(FILL_GL_FRAMEBUFFER, fbo);
    g->FramebufferTexture2D(FILL_GL_FRAMEBUFFER, FILL_GL_COLOR_ATTACHMENT0, FILL_GL_TEXTURE_2D,
                            tex[0], 0);
    if (g->CheckFramebufferStatus(FILL_GL_FRAMEBUFFER) != FILL_GL_FRAMEBUFFER_COMPLETE) {
        snprintf(why, size, "the fill test: its target is not complete");
        return -1;
    }
    g->BindTexture(FILL_GL_TEXTURE_2D, tex[1]);
    g->TexImage2D(FILL_GL_TEXTURE_2D, 0, FILL_GL_RGBA8, 256, 256, 0, FILL_GL_RGBA,
                  FILL_GL_UNSIGNED_BYTE, texels);
    g->TexParameteri(FILL_GL_TEXTURE_2D, FILL_GL_TEXTURE_MIN_FILTER, FILL_GL_LINEAR);
    g->TexParameteri(FILL_GL_TEXTURE_2D, FILL_GL_TEXTURE_MAG_FILTER, FILL_GL_LINEAR);
    v = shader(g, FILL_GL_VERTEX_SHADER, head, vs, why, size);
    f = v != 0 ? shader(g, FILL_GL_FRAGMENT_SHADER, head, fs, why, size) : 0;
    if (v == 0 || f == 0) {
        return -1;
    }
    prog = g->CreateProgram();
    g->AttachShader(prog, v);
    g->AttachShader(prog, f);
    g->LinkProgram(prog);
    g->GetProgramiv(prog, FILL_GL_LINK_STATUS, &ok);
    if (!ok) {
        snprintf(why, size, "the fill test: its program did not link");
        return -1;
    }
    g->UseProgram(prog);
    g->Uniform1i(g->GetUniformLocation(prog, "tex"), 0);
    g->GenVertexArrays(1, &vao);
    g->BindVertexArray(vao);
    g->Viewport(0, 0, ICO_GFX_FILL_W, ICO_GFX_FILL_H);
    g->Enable(FILL_GL_BLEND);
    g->BlendFunc(FILL_GL_SRC_ALPHA, FILL_GL_ONE_MINUS_SRC_ALPHA);
    g->ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    /* once untimed: the program's first draw is where a driver compiles */
    (void)round_ms(g, 1, 1, texels);
    {
        double least[4] = {0.0, 0.0, 0.0, 0.0};
        for (int i = 0; i < 3; i++) {
            const double t[4] = {
                round_ms(g, 0, 0, texels),
                round_ms(g, ICO_GFX_FILL_LAYERS, 0, texels),
                round_ms(g, 0, ICO_GFX_FILL_UPLOADS, texels),
                round_ms(g, ICO_GFX_FILL_LAYERS, ICO_GFX_FILL_UPLOADS, texels),
            };
            for (int k = 0; k < 4; k++) {
                if (i == 0 || t[k] < least[k]) {
                    least[k] = t[k];
                }
            }
        }
        out->withoutMs = least[0];
        out->layersMs = least[1] > least[0] ? least[1] - least[0] : 0.0;
        out->uploadsMs = least[2] > least[0] ? least[2] - least[0] : 0.0;
        out->fillMs = least[3];
    }
    return 0;
}

int ico_gfx_fill(SDL_Window *window, int es, IcoGfxFill *out, char *why, size_t size)
{
    int major = 0, minor = 0, profile = 0, rc;
    SDL_GLContext ctx;
    FillGl g;

    memset(out, 0, sizeof *out);
    if (size > 0) {
        why[0] = '\0';
    }
    (void)SDL_GL_GetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, &major);
    (void)SDL_GL_GetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, &minor);
    (void)SDL_GL_GetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, &profile);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, es ? 0 : 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    ctx = SDL_GL_CreateContext(window);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, major);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, minor);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, profile);
    if (ctx == NULL) {
        snprintf(why, size, "the fill test: no %s context: %s",
                 es ? "OpenGL ES 3.0" : "OpenGL 3.3 core", SDL_GetError());
        return -1;
    }
    rc = load(&g, why, size);
    if (rc == 0) {
        rc = run(&g, es, out, why, size);
    }
    /* the context goes with everything made in it */
    (void)SDL_GL_MakeCurrent(window, NULL);
    SDL_GL_DestroyContext(ctx);
    return rc;
}
