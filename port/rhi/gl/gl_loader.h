/* gl_loader.h: the OpenGL entry points of the OpenGL backend of port/rhi/rhi.h.
 *
 * The backend links no system GL library: every entry point is fetched with
 * SDL_GL_GetProcAddress once the context is current (gl_loader_load) into
 * the struct the other files call through, glf.BindBuffer(...), with the
 * types and enums of SDL's own headers (SDL_opengl.h, SDL_opengl_glext.h).
 * GL_FUNCS lists them: X(required, es, extensions, type, Name) for glName.
 *
 * Desktop OpenGL (`required`): a required entry (OpenGL 4.3 core; on a 4.2
 * context the extension gl_device.c requires gives it under the same name)
 * that the driver does not give fails the load with a line naming it; an
 * optional one (core in a later version, an extension the backend checks
 * before use) is left NULL.
 *
 * OpenGL ES (`es`, gl_loader_load_es), one of:
 *   GLES_R   core in OpenGL ES 3.1: required, by its plain name;
 *   GLES_32  core in OpenGL ES 3.2 (its plain name there), else from one of
 *            `extensions` on a 3.1 context, tried in their order, by the
 *            name with the extension's suffix (glCopyImageSubDataEXT,
 *            glDebugMessageCallbackKHR); NULL when none is offered;
 *   GLES_X   only from one of `extensions` (glClipControlEXT,
 *            glTextureViewOES), else NULL;
 *   GLES_N   not loaded on ES: absent there (glProvokingVertex,
 *            glDrawBuffer, glViewportIndexedf's plain name) or never
 *            called by the backend (glGetTexImage, glBufferSubData...),
 *            so a driver that hands out a pointer for any name (Mesa's
 *            EGL does) cannot have one called.
 * Whether an ES context may start without a GLES_32 or GLES_X entry is
 * gl_es_needs.c's (a hard requirement refuses the start by its name); the
 * backend checks the optional ones before use. */
#ifndef PORT_RHI_GL_GL_LOADER_H
#define PORT_RHI_GL_GL_LOADER_H

/* the OpenGL 1.x entry points' function types as well (SDL_opengl.h) */
#ifndef SDL_OPENGL_1_FUNCTION_TYPEDEFS
#define SDL_OPENGL_1_FUNCTION_TYPEDEFS 1
#endif
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_video.h>
#include <stdbool.h>

/* the extensions an ES entry may come from (gl_loader_load_es), in the order
 * tried; the suffix of the name is the extension's vendor prefix */
#define GLES_NONE ""
#define GLES_DBI "EXT_draw_buffers_indexed OES_draw_buffers_indexed"
#define GLES_BV "EXT_draw_elements_base_vertex OES_draw_elements_base_vertex"
#define GLES_VIEW "EXT_texture_view OES_texture_view"
#define GLES_COPY "EXT_copy_image OES_copy_image"
#define GLES_TQ "EXT_disjoint_timer_query"
#define GLES_DBG "KHR_debug"
#define GLES_VPA "OES_viewport_array"
#define GLES_CLIP "EXT_clip_control"
#define GLES_BUF "EXT_buffer_storage"
#define GLES_PSC "KHR_parallel_shader_compile"
#define GLES_ROB "KHR_robustness"
#define GLES_TBUF "EXT_texture_buffer OES_texture_buffer"
#define GLES_FFNC "QCOM_shader_framebuffer_fetch_noncoherent"

enum { GLES_N = 0, GLES_R, GLES_32, GLES_X };

/* GL_QCOM_shader_framebuffer_fetch_noncoherent (not in SDL's headers):
 * the Khronos registry's QCOM_shader_framebuffer_fetch_noncoherent.txt */
#ifndef GL_FRAMEBUFFER_FETCH_NONCOHERENT_QCOM
#define GL_FRAMEBUFFER_FETCH_NONCOHERENT_QCOM 0x96A2
#endif
typedef void(APIENTRYP PFNGLFRAMEBUFFERFETCHBARRIERQCOMPROC)(void);

/* clang-format off */
#define GL_FUNCS(X)                                                                                \
    /* state and queries */                                                                        \
    X(1, GLES_R, GLES_NONE, PFNGLGETSTRINGPROC, GetString)                                         \
    X(1, GLES_R, GLES_NONE, PFNGLGETSTRINGIPROC, GetStringi)                                       \
    X(1, GLES_R, GLES_NONE, PFNGLGETINTEGERVPROC, GetIntegerv)                                     \
    X(1, GLES_R, GLES_NONE, PFNGLGETINTEGER64VPROC, GetInteger64v)                                 \
    X(1, GLES_R, GLES_NONE, PFNGLGETINTEGERI_VPROC, GetIntegeri_v)                                 \
    X(1, GLES_R, GLES_NONE, PFNGLGETFLOATVPROC, GetFloatv)                                         \
    X(1, GLES_R, GLES_NONE, PFNGLGETERRORPROC, GetError)                                           \
    X(1, GLES_R, GLES_NONE, PFNGLENABLEPROC, Enable)                                               \
    X(1, GLES_R, GLES_NONE, PFNGLDISABLEPROC, Disable)                                             \
    X(1, GLES_32, GLES_DBI, PFNGLENABLEIPROC, Enablei)                                             \
    X(1, GLES_32, GLES_DBI, PFNGLDISABLEIPROC, Disablei)                                           \
    X(1, GLES_R, GLES_NONE, PFNGLISENABLEDPROC, IsEnabled)                                         \
    X(1, GLES_R, GLES_NONE, PFNGLFINISHPROC, Finish)                                               \
    X(1, GLES_R, GLES_NONE, PFNGLFLUSHPROC, Flush)                                                 \
    X(1, GLES_R, GLES_NONE, PFNGLPIXELSTOREIPROC, PixelStorei)                                     \
    X(1, GLES_N, GLES_NONE, PFNGLHINTPROC, Hint)                                                   \
    /* rasterizer, viewport, output merger */                                                      \
    X(1, GLES_R, GLES_NONE, PFNGLVIEWPORTPROC, Viewport)                                           \
    X(1, GLES_X, GLES_VPA, PFNGLVIEWPORTINDEXEDFPROC, ViewportIndexedf)                            \
    X(1, GLES_R, GLES_NONE, PFNGLSCISSORPROC, Scissor)                                             \
    X(1, GLES_R, GLES_NONE, PFNGLDEPTHRANGEFPROC, DepthRangef)                                     \
    X(1, GLES_N, GLES_NONE, PFNGLCULLFACEPROC, CullFace)                                           \
    X(1, GLES_N, GLES_NONE, PFNGLFRONTFACEPROC, FrontFace)                                         \
    X(1, GLES_N, GLES_NONE, PFNGLPROVOKINGVERTEXPROC, ProvokingVertex)                             \
    X(1, GLES_N, GLES_NONE, PFNGLPOLYGONOFFSETPROC, PolygonOffset)                                 \
    X(1, GLES_N, GLES_NONE, PFNGLLINEWIDTHPROC, LineWidth)                                         \
    X(1, GLES_N, GLES_NONE, PFNGLMINSAMPLESHADINGPROC, MinSampleShading)                           \
    X(1, GLES_N, GLES_NONE, PFNGLSAMPLEMASKIPROC, SampleMaski)                                     \
    X(1, GLES_R, GLES_NONE, PFNGLCLEARBUFFERFVPROC, ClearBufferfv)                                 \
    X(1, GLES_R, GLES_NONE, PFNGLCLEARBUFFERUIVPROC, ClearBufferuiv)                               \
    X(1, GLES_R, GLES_NONE, PFNGLCLEARBUFFERIVPROC, ClearBufferiv)                                 \
    X(1, GLES_R, GLES_NONE, PFNGLCLEARBUFFERFIPROC, ClearBufferfi)                                 \
    X(1, GLES_N, GLES_NONE, PFNGLBLENDFUNCSEPARATEPROC, BlendFuncSeparate)                         \
    X(1, GLES_32, GLES_DBI, PFNGLBLENDFUNCSEPARATEIPROC, BlendFuncSeparatei)                       \
    X(1, GLES_N, GLES_NONE, PFNGLBLENDEQUATIONSEPARATEPROC, BlendEquationSeparate)                 \
    X(1, GLES_32, GLES_DBI, PFNGLBLENDEQUATIONSEPARATEIPROC, BlendEquationSeparatei)               \
    X(1, GLES_R, GLES_NONE, PFNGLBLENDCOLORPROC, BlendColor)                                       \
    X(1, GLES_N, GLES_NONE, PFNGLCOLORMASKPROC, ColorMask)                                         \
    X(1, GLES_32, GLES_DBI, PFNGLCOLORMASKIPROC, ColorMaski)                                       \
    X(1, GLES_R, GLES_NONE, PFNGLDEPTHFUNCPROC, DepthFunc)                                         \
    X(1, GLES_R, GLES_NONE, PFNGLDEPTHMASKPROC, DepthMask)                                         \
    X(1, GLES_R, GLES_NONE, PFNGLSTENCILFUNCSEPARATEPROC, StencilFuncSeparate)                     \
    X(1, GLES_R, GLES_NONE, PFNGLSTENCILOPSEPARATEPROC, StencilOpSeparate)                         \
    X(1, GLES_R, GLES_NONE, PFNGLSTENCILMASKSEPARATEPROC, StencilMaskSeparate)                     \
    /* buffers */                                                                                  \
    X(1, GLES_R, GLES_NONE, PFNGLGENBUFFERSPROC, GenBuffers)                                       \
    X(1, GLES_R, GLES_NONE, PFNGLDELETEBUFFERSPROC, DeleteBuffers)                                 \
    X(1, GLES_R, GLES_NONE, PFNGLBINDBUFFERPROC, BindBuffer)                                       \
    X(1, GLES_R, GLES_NONE, PFNGLBINDBUFFERRANGEPROC, BindBufferRange)                             \
    X(1, GLES_R, GLES_NONE, PFNGLBINDBUFFERBASEPROC, BindBufferBase)                               \
    X(1, GLES_R, GLES_NONE, PFNGLBUFFERDATAPROC, BufferData)                                       \
    X(1, GLES_R, GLES_NONE, PFNGLBUFFERSUBDATAPROC, BufferSubData)                                 \
    X(1, GLES_R, GLES_NONE, PFNGLMAPBUFFERRANGEPROC, MapBufferRange)                               \
    X(1, GLES_R, GLES_NONE, PFNGLUNMAPBUFFERPROC, UnmapBuffer)                                     \
    X(1, GLES_N, GLES_NONE, PFNGLFLUSHMAPPEDBUFFERRANGEPROC, FlushMappedBufferRange)               \
    X(1, GLES_R, GLES_NONE, PFNGLCOPYBUFFERSUBDATAPROC, CopyBufferSubData)                         \
    X(1, GLES_N, GLES_NONE, PFNGLGETBUFFERSUBDATAPROC, GetBufferSubData)                           \
    /* textures and samplers */                                                                    \
    X(1, GLES_R, GLES_NONE, PFNGLGENTEXTURESPROC, GenTextures)                                     \
    X(1, GLES_R, GLES_NONE, PFNGLDELETETEXTURESPROC, DeleteTextures)                               \
    X(1, GLES_R, GLES_NONE, PFNGLBINDTEXTUREPROC, BindTexture)                                     \
    X(1, GLES_R, GLES_NONE, PFNGLACTIVETEXTUREPROC, ActiveTexture)                                 \
    X(1, GLES_R, GLES_NONE, PFNGLTEXSTORAGE2DPROC, TexStorage2D)                                   \
    X(1, GLES_R, GLES_NONE, PFNGLTEXSTORAGE2DMULTISAMPLEPROC, TexStorage2DMultisample)             \
    X(1, GLES_R, GLES_NONE, PFNGLTEXSUBIMAGE2DPROC, TexSubImage2D)                                 \
    X(1, GLES_R, GLES_NONE, PFNGLCOMPRESSEDTEXSUBIMAGE2DPROC, CompressedTexSubImage2D)             \
    X(1, GLES_R, GLES_NONE, PFNGLTEXPARAMETERIPROC, TexParameteri)                                 \
    X(1, GLES_N, GLES_NONE, PFNGLTEXPARAMETERFPROC, TexParameterf)                                 \
    X(1, GLES_X, GLES_VIEW, PFNGLTEXTUREVIEWPROC, TextureView)                                     \
    X(1, GLES_32, GLES_COPY, PFNGLCOPYIMAGESUBDATAPROC, CopyImageSubData)                          \
    X(1, GLES_R, GLES_NONE, PFNGLGETINTERNALFORMATIVPROC, GetInternalformativ)                     \
    X(1, GLES_R, GLES_NONE, PFNGLBINDIMAGETEXTUREPROC, BindImageTexture)                           \
    X(1, GLES_N, GLES_NONE, PFNGLGETTEXIMAGEPROC, GetTexImage)                                     \
    X(1, GLES_R, GLES_NONE, PFNGLGENSAMPLERSPROC, GenSamplers)                                     \
    X(1, GLES_R, GLES_NONE, PFNGLDELETESAMPLERSPROC, DeleteSamplers)                               \
    X(1, GLES_R, GLES_NONE, PFNGLBINDSAMPLERPROC, BindSampler)                                     \
    X(1, GLES_R, GLES_NONE, PFNGLSAMPLERPARAMETERIPROC, SamplerParameteri)                         \
    X(1, GLES_R, GLES_NONE, PFNGLSAMPLERPARAMETERFPROC, SamplerParameterf)                         \
    /* framebuffers */                                                                             \
    X(1, GLES_R, GLES_NONE, PFNGLGENFRAMEBUFFERSPROC, GenFramebuffers)                             \
    X(1, GLES_R, GLES_NONE, PFNGLDELETEFRAMEBUFFERSPROC, DeleteFramebuffers)                       \
    X(1, GLES_R, GLES_NONE, PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer)                             \
    X(1, GLES_R, GLES_NONE, PFNGLFRAMEBUFFERTEXTURE2DPROC, FramebufferTexture2D)                   \
    X(1, GLES_N, GLES_NONE, PFNGLFRAMEBUFFERTEXTUREPROC, FramebufferTexture)                       \
    X(1, GLES_R, GLES_NONE, PFNGLFRAMEBUFFERPARAMETERIPROC, FramebufferParameteri)                 \
    X(1, GLES_R, GLES_NONE, PFNGLCHECKFRAMEBUFFERSTATUSPROC, CheckFramebufferStatus)               \
    X(1, GLES_R, GLES_NONE, PFNGLDRAWBUFFERSPROC, DrawBuffers)                                     \
    X(1, GLES_N, GLES_NONE, PFNGLDRAWBUFFERPROC, DrawBuffer)                                       \
    X(1, GLES_R, GLES_NONE, PFNGLREADBUFFERPROC, ReadBuffer)                                       \
    X(1, GLES_R, GLES_NONE, PFNGLBLITFRAMEBUFFERPROC, BlitFramebuffer)                             \
    X(1, GLES_R, GLES_NONE, PFNGLINVALIDATEFRAMEBUFFERPROC, InvalidateFramebuffer)                 \
    X(1, GLES_N, GLES_NONE, PFNGLINVALIDATESUBFRAMEBUFFERPROC, InvalidateSubFramebuffer)           \
    X(1, GLES_R, GLES_NONE, PFNGLREADPIXELSPROC, ReadPixels)                                       \
    /* programs (separable) and program pipelines */                                               \
    X(1, GLES_R, GLES_NONE, PFNGLCREATESHADERPROGRAMVPROC, CreateShaderProgramv)                   \
    X(1, GLES_R, GLES_NONE, PFNGLGETPROGRAMIVPROC, GetProgramiv)                                   \
    X(1, GLES_R, GLES_NONE, PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog)                         \
    X(1, GLES_R, GLES_NONE, PFNGLGETPROGRAMINTERFACEIVPROC, GetProgramInterfaceiv)                 \
    X(1, GLES_R, GLES_NONE, PFNGLGETPROGRAMRESOURCEIVPROC, GetProgramResourceiv)                   \
    X(1, GLES_R, GLES_NONE, PFNGLDELETEPROGRAMPROC, DeleteProgram)                                 \
    X(1, GLES_R, GLES_NONE, PFNGLUSEPROGRAMPROC, UseProgram)                                       \
    X(1, GLES_R, GLES_NONE, PFNGLGENPROGRAMPIPELINESPROC, GenProgramPipelines)                     \
    X(1, GLES_R, GLES_NONE, PFNGLDELETEPROGRAMPIPELINESPROC, DeleteProgramPipelines)               \
    X(1, GLES_R, GLES_NONE, PFNGLBINDPROGRAMPIPELINEPROC, BindProgramPipeline)                     \
    X(1, GLES_R, GLES_NONE, PFNGLUSEPROGRAMSTAGESPROC, UseProgramStages)                           \
    X(1, GLES_R, GLES_NONE, PFNGLVALIDATEPROGRAMPIPELINEPROC, ValidateProgramPipeline)             \
    X(1, GLES_R, GLES_NONE, PFNGLGETPROGRAMPIPELINEIVPROC, GetProgramPipelineiv)                   \
    X(1, GLES_R, GLES_NONE, PFNGLGETPROGRAMPIPELINEINFOLOGPROC, GetProgramPipelineInfoLog)         \
    /* a program made by hand and its binary (gl_binprog.c, the program                            \
     * cache: OpenGL 2.0 and 4.1 core, OpenGL ES 3.0 and 3.1 core) */                              \
    X(1, GLES_R, GLES_NONE, PFNGLCREATESHADERPROC, CreateShader)                                   \
    X(1, GLES_R, GLES_NONE, PFNGLSHADERSOURCEPROC, ShaderSource)                                   \
    X(1, GLES_R, GLES_NONE, PFNGLCOMPILESHADERPROC, CompileShader)                                 \
    X(1, GLES_R, GLES_NONE, PFNGLGETSHADERIVPROC, GetShaderiv)                                     \
    X(1, GLES_R, GLES_NONE, PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog)                           \
    X(1, GLES_R, GLES_NONE, PFNGLDELETESHADERPROC, DeleteShader)                                   \
    X(1, GLES_R, GLES_NONE, PFNGLCREATEPROGRAMPROC, CreateProgram)                                 \
    X(1, GLES_R, GLES_NONE, PFNGLATTACHSHADERPROC, AttachShader)                                   \
    X(1, GLES_R, GLES_NONE, PFNGLDETACHSHADERPROC, DetachShader)                                   \
    X(1, GLES_R, GLES_NONE, PFNGLLINKPROGRAMPROC, LinkProgram)                                     \
    X(1, GLES_R, GLES_NONE, PFNGLPROGRAMPARAMETERIPROC, ProgramParameteri)                         \
    X(1, GLES_R, GLES_NONE, PFNGLGETPROGRAMBINARYPROC, GetProgramBinary)                           \
    X(1, GLES_R, GLES_NONE, PFNGLPROGRAMBINARYPROC, ProgramBinary)                                 \
    /* vertex input (ARB_vertex_attrib_binding, 4.3) */                                            \
    X(1, GLES_R, GLES_NONE, PFNGLGENVERTEXARRAYSPROC, GenVertexArrays)                             \
    X(1, GLES_R, GLES_NONE, PFNGLDELETEVERTEXARRAYSPROC, DeleteVertexArrays)                       \
    X(1, GLES_R, GLES_NONE, PFNGLBINDVERTEXARRAYPROC, BindVertexArray)                             \
    X(1, GLES_R, GLES_NONE, PFNGLENABLEVERTEXATTRIBARRAYPROC, EnableVertexAttribArray)             \
    X(1, GLES_N, GLES_NONE, PFNGLDISABLEVERTEXATTRIBARRAYPROC, DisableVertexAttribArray)           \
    X(1, GLES_R, GLES_NONE, PFNGLVERTEXATTRIBFORMATPROC, VertexAttribFormat)                       \
    X(1, GLES_R, GLES_NONE, PFNGLVERTEXATTRIBIFORMATPROC, VertexAttribIFormat)                     \
    X(1, GLES_R, GLES_NONE, PFNGLVERTEXATTRIBBINDINGPROC, VertexAttribBinding)                     \
    X(1, GLES_R, GLES_NONE, PFNGLVERTEXBINDINGDIVISORPROC, VertexBindingDivisor)                   \
    X(1, GLES_R, GLES_NONE, PFNGLBINDVERTEXBUFFERPROC, BindVertexBuffer)                           \
    /* draws */                                                                                    \
    X(1, GLES_R, GLES_NONE, PFNGLDRAWARRAYSPROC, DrawArrays)                                       \
    X(1, GLES_R, GLES_NONE, PFNGLDRAWARRAYSINSTANCEDPROC, DrawArraysInstanced)                     \
    X(1, GLES_N, GLES_NONE, PFNGLDRAWARRAYSINSTANCEDBASEINSTANCEPROC,                              \
      DrawArraysInstancedBaseInstance)                                                             \
    X(1, GLES_32, GLES_BV, PFNGLDRAWELEMENTSBASEVERTEXPROC, DrawElementsBaseVertex)                \
    X(1, GLES_32, GLES_BV, PFNGLDRAWELEMENTSINSTANCEDBASEVERTEXPROC,                               \
      DrawElementsInstancedBaseVertex)                                                             \
    X(1, GLES_N, GLES_NONE, PFNGLDRAWELEMENTSINSTANCEDBASEVERTEXBASEINSTANCEPROC,                  \
      DrawElementsInstancedBaseVertexBaseInstance)                                                 \
    /* synchronisation */                                                                          \
    X(1, GLES_R, GLES_NONE, PFNGLFENCESYNCPROC, FenceSync)                                         \
    X(1, GLES_R, GLES_NONE, PFNGLCLIENTWAITSYNCPROC, ClientWaitSync)                               \
    X(1, GLES_N, GLES_NONE, PFNGLWAITSYNCPROC, WaitSync)                                           \
    X(1, GLES_R, GLES_NONE, PFNGLDELETESYNCPROC, DeleteSync)                                       \
    X(1, GLES_N, GLES_NONE, PFNGLGETSYNCIVPROC, GetSynciv)                                         \
    X(1, GLES_R, GLES_NONE, PFNGLMEMORYBARRIERPROC, MemoryBarrier)                                 \
    /* queries (ARB_timer_query, 3.3) */                                                           \
    X(1, GLES_R, GLES_NONE, PFNGLGENQUERIESPROC, GenQueries)                                       \
    X(1, GLES_R, GLES_NONE, PFNGLDELETEQUERIESPROC, DeleteQueries)                                 \
    X(1, GLES_X, GLES_TQ, PFNGLQUERYCOUNTERPROC, QueryCounter)                                     \
    X(1, GLES_R, GLES_NONE, PFNGLGETQUERYOBJECTUIVPROC, GetQueryObjectuiv)                         \
    X(1, GLES_X, GLES_TQ, PFNGLGETQUERYOBJECTUI64VPROC, GetQueryObjectui64v)                       \
    /* KHR_debug (4.3) */                                                                          \
    X(1, GLES_32, GLES_DBG, PFNGLDEBUGMESSAGECALLBACKPROC, DebugMessageCallback)                   \
    X(1, GLES_32, GLES_DBG, PFNGLDEBUGMESSAGECONTROLPROC, DebugMessageControl)                     \
    X(1, GLES_N, GLES_NONE, PFNGLDEBUGMESSAGEINSERTPROC, DebugMessageInsert)                       \
    X(1, GLES_32, GLES_DBG, PFNGLPUSHDEBUGGROUPPROC, PushDebugGroup)                               \
    X(1, GLES_32, GLES_DBG, PFNGLPOPDEBUGGROUPPROC, PopDebugGroup)                                 \
    X(1, GLES_32, GLES_DBG, PFNGLOBJECTLABELPROC, ObjectLabel)                                     \
    /* later than 4.3: ARB_clip_control and ARB_texture_barrier (4.5),                             \
     * ARB_buffer_storage (4.4), KHR_parallel_shader_compile; gl_device.c                          \
     * and gl_compile.c check them */                                                              \
    X(0, GLES_X, GLES_CLIP, PFNGLCLIPCONTROLPROC, ClipControl)                                     \
    X(0, GLES_X, GLES_BUF, PFNGLBUFFERSTORAGEPROC, BufferStorage)                                  \
    X(0, GLES_N, GLES_NONE, PFNGLTEXTUREBARRIERPROC, TextureBarrier)                               \
    X(0, GLES_32, GLES_TBUF, PFNGLTEXBUFFERPROC, TexBuffer)                                        \
    X(0, GLES_32, GLES_TBUF, PFNGLTEXBUFFERRANGEPROC, TexBufferRange)                              \
    X(0, GLES_N, GLES_NONE, PFNGLBINDBUFFERSRANGEPROC, BindBuffersRange)                           \
    X(0, GLES_X, GLES_PSC, PFNGLMAXSHADERCOMPILERTHREADSKHRPROC, MaxShaderCompilerThreadsKHR)    \
    /* the driver's word on a lost device (KHR_robustness, 4.5 core) */                            \
    X(0, GLES_X, GLES_ROB, PFNGLGETGRAPHICSRESETSTATUSPROC, GetGraphicsResetStatus)                \
    /* OpenGL ES's vertex textures' base (gl_es_fall.c; 4.1 core) */                               \
    X(1, GLES_R, GLES_NONE, PFNGLPROGRAMUNIFORM1UIPROC, ProgramUniform1ui)                         \
    /* the non-coherent framebuffer fetch's barrier (gl_es_local.c, the                            \
     * ICO_RHI_GL_LOCAL_READ=noncoherent form) */                                                  \
    X(0, GLES_X, GLES_FFNC, PFNGLFRAMEBUFFERFETCHBARRIERQCOMPROC, FramebufferFetchBarrierQCOM)   \
    /* OpenGL ES's colour copies into a read-back buffer by a compute                              \
     * dispatch (gl_es_readcopy.c; ES 3.1 core); desktop OpenGL never                              \
     * dispatches (4.3 core, left optional for a 4.2 context) */                                   \
    X(0, GLES_R, GLES_NONE, PFNGLDISPATCHCOMPUTEPROC, DispatchCompute)
/* clang-format on */

#define GL__FIELD(req, es, ext, type, name) type name;

typedef struct GlFuncs {
    GL_FUNCS(GL__FIELD)
} GlFuncs;

#undef GL__FIELD

/* The entry points (gl_loader.c); every other file of the backend calls
 * them as glf.Name(...).  The macro comes after SDL's headers, so it renames
 * nothing of theirs; not "gl", which is the backend's RHI_BACKEND_PREFIX
 * (rhi_backend_names.h pastes it into every entry point's name). */
extern GlFuncs rhi_gl_funcs;
#define glf rhi_gl_funcs

/* Fetches every entry point of GL_FUNCS with SDL_GL_GetProcAddress (the
 * context current).  False when a required one is missing: the line
 * "rhi_gl: the driver has no glName (OpenGL 4.3 core; on a 4.2 context its
 * extension)" names each (the first 8), and the others are still fetched,
 * so the version check can run before the caller clears them
 * (gl_loader_clear).  *optionalMissing counts the optional ones left NULL. */
bool gl_loader_load(unsigned *optionalMissing);
/* The OpenGL ES column (an ES context current): the GLES_R entries by their
 * plain names, then GL_MAJOR_VERSION / GL_MINOR_VERSION read through them
 * into *major, *minor, then the GLES_32 entries (plain names on 3.2, else
 * the first extension hasExt says the driver offers, its suffix appended)
 * and the GLES_X entries (by extension only); GLES_N entries stay NULL.
 * False when a GLES_R entry, or a GLES_32 one on a 3.2 context, is missing:
 * "rhi_gl: the driver has no glName (OpenGL ES 3.1 core)" names each (the
 * first 8).  *optionalMissing counts the GLES_32 / GLES_X entries left NULL,
 * *absent the GLES_N ones (both may be NULL).  hasExt takes the full name
 * ("GL_EXT_copy_image"). */
bool gl_loader_load_es(bool (*hasExt)(const char *name), int *major, int *minor,
                       unsigned *optionalMissing, unsigned *absent);
/* The tests' resolver for gl_loader_load_es (rhi_gl_loader_es_test: a
 * driver that, like Mesa's EGL, answers any name); NULL: SDL's
 * SDL_GL_GetProcAddress again. */
void gl_loader_set_resolver(SDL_FunctionPointer (*resolve)(const char *name));
/* Clears every entry point (rhi_shutdown). */
void gl_loader_clear(void);
/* How many entry points GL_FUNCS lists (the test and the log line). */
unsigned gl_loader_count(void);

#endif /* PORT_RHI_GL_GL_LOADER_H */
