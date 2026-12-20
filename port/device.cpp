// Adapted from nolfsrc f5bdcc1 src/modern/render/gl/gl_device.cpp.
#include "mr.h"
#include <vitaGL.h>
const char g_RDDll[] = "vitaGL";
const char g_RDLog[] = "ux0:data/NOLF10001/renderer.log";
const char g_RDCard[] = "PS Vita";
RDCaps g_RDCaps;
static int s_nHeight;
void plat_EnumModes(PlatModeFn fn, void* user) { fn(960,544,32,user); }
void plat_OpenWindow(void*,uint32_t,uint32_t,bool* windowed) { *windowed = false; }
void plat_CloseWindow() {}
bool rd_CreateDevice(void*,uint32_t w,uint32_t h,bool,int interval,int) {
    if (w != 960 || h != 544) return false;
    s_nHeight = h;
    vglWaitVblankStart(interval != 0);
    g_RDCaps = {2048, 2, true, false, false, 1, false, false, 1, true};
    glViewport(0,0,w,h);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    return true;
}
void rd_DestroyDevice() {} // vglInit and shutdown belong to the application
void rd_Present() { vglSwapBuffers(GL_FALSE); }
const char* rd_Describe() { return g_RDCard; }
void rd_PrintInfo(void (*print)(const char*, ...)) { print("%s", g_RDCard); }
void rd_NearDepth(float,float,float,float) {} // capability disabled
static const GLenum s_Caps[RD_CAP_COUNT] = {
    GL_BLEND, GL_ALPHA_TEST, GL_DEPTH_TEST, GL_FOG, GL_SCISSOR_TEST, GL_TEXTURE_2D, 0,
    GL_STENCIL_TEST
};
void rd_Enable(RDCap eCap)  { if (s_Caps[eCap]) glEnable(s_Caps[eCap]); }
void rd_Disable(RDCap eCap) { if (s_Caps[eCap]) glDisable(s_Caps[eCap]); }
static bool s_bFrontFlip;
void rd_CullBack(bool bOn)
{
    if (bOn)
    {
        glCullFace(GL_BACK);
        glFrontFace(s_bFrontFlip ? GL_CCW : GL_CW);
        glEnable(GL_CULL_FACE);
    }
    else
        glDisable(GL_CULL_FACE);
}
void rd_FrontFaceFlip(bool bFlip)
{
    s_bFrontFlip = bFlip;
    glFrontFace(bFlip ? GL_CCW : GL_CW);
}

void rd_BlendFunc(RDBlend eSrc, RDBlend eDst)
{
    static const GLenum blend[] = {
        GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR,
        GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_SRC_ALPHA_SATURATE
    };
    glBlendFunc(blend[eSrc], blend[eDst]);
}

void rd_AlphaGreater(float fRef) { glAlphaFunc(GL_GREATER, fRef); }

void rd_DepthFunc(RDDepthFunc eFunc)
{
    static const GLenum func[] = { GL_LESS, GL_LEQUAL, GL_ALWAYS };
    glDepthFunc(func[eFunc]);
}

void rd_DepthMask(bool bWrite) { glDepthMask(bWrite ? GL_TRUE : GL_FALSE); }

void rd_ColorMask(bool bWrite)
{
    GLboolean b = bWrite ? GL_TRUE : GL_FALSE;
    glColorMask(b, b, b, b);
}

void rd_FogColor(float r, float g, float b)
{
    const float c[4] = { r, g, b, 1.0f };
    glFogfv(GL_FOG_COLOR, c);
}

void rd_FogRange(float fStart, float fEnd)
{
    glFogf(GL_FOG_START, fStart);
    glFogf(GL_FOG_END, fEnd);
}

void rd_Viewport(int x, int y, int w, int h) { glViewport(x, s_nHeight - y - h, w, h); }
void rd_DepthRange(float fNear, float fFar)  { glDepthRange(fNear, fFar); }

void rd_Scissor(int x, int y, int w, int h)  { glScissor(x, s_nHeight - y - h, w, h); }

void rd_StencilFunc(RDStencilFunc eFunc, int nRef)
{
    glStencilFunc(eFunc == RD_STENCIL_EQUAL ? GL_EQUAL : GL_ALWAYS, nRef, 0xff);
}

void rd_StencilOp(RDStencilOp ePass)
{
    glStencilOp(GL_KEEP, GL_KEEP, ePass == RD_STENCIL_REPLACE ? GL_REPLACE : ePass == RD_STENCIL_ZERO ? GL_ZERO : GL_KEEP);
}

// glClipPlane takes the plane through the inverse of the modelview it is
// given under: under the identity it is in eye space as it is.
void rd_ClipPlane(const float* pPlane)
{
    if (!pPlane)
    {
        glDisable(GL_CLIP_PLANE0);
        return;
    }
    GLdouble eq[4] = { pPlane[0], pPlane[1], pPlane[2], pPlane[3] };
    GLint nMode;
    glGetIntegerv(GL_MATRIX_MODE, &nMode);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glClipPlane(GL_CLIP_PLANE0, eq);
    glPopMatrix();
    glMatrixMode(nMode);
    glEnable(GL_CLIP_PLANE0);
}

void rd_PushAttrib(uint32_t nMask)
{
    if (nMask & RD_ATTR_TEXTURE)
    {
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        return;
    }
    GLbitfield bits = 0;
    if (nMask & RD_ATTR_COLOR)    bits |= GL_COLOR_BUFFER_BIT;
    if (nMask & RD_ATTR_DEPTH)    bits |= GL_DEPTH_BUFFER_BIT;
    if (nMask & RD_ATTR_FOG)      bits |= GL_FOG_BIT;
    if (nMask & RD_ATTR_ENABLE)   bits |= GL_ENABLE_BIT;
    if (nMask & RD_ATTR_SCISSOR)  bits |= GL_SCISSOR_BIT;
    if (nMask & RD_ATTR_VIEWPORT) bits |= GL_VIEWPORT_BIT;
    if (nMask & RD_ATTR_STENCIL)  bits |= GL_STENCIL_BUFFER_BIT;
    glPushAttrib(bits);
}

void rd_PopAttrib(void) { glPopAttrib(); }

// ---- texture units ------------------------------------------------------------------

void rd_ActiveTexture(int nUnit)
{
    glActiveTexture(GL_TEXTURE0 + nUnit);
}

void rd_TexEnv(RDTexEnv eEnv)
{
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, eEnv == RD_ENV_REPLACE ? GL_REPLACE : GL_MODULATE);
}

void rd_TexCombine(const RDCombine& c)
{
    static const GLenum op[] = { GL_REPLACE, GL_MODULATE, GL_ADD, GL_ADD_SIGNED };
    static const GLenum arg[] = { GL_TEXTURE, GL_PRIMARY_COLOR, GL_PREVIOUS };
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, op[c.eColorOp]);
    glTexEnvi(GL_TEXTURE_ENV, GL_SRC0_RGB, arg[c.eColor0]);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_SRC1_RGB, arg[c.eColor1]);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, c.fScale);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, op[c.eAlphaOp]);
    glTexEnvi(GL_TEXTURE_ENV, GL_SRC0_ALPHA, arg[c.eAlpha0]);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_SRC1_ALPHA, arg[c.eAlpha1]);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_ALPHA, GL_SRC_ALPHA);
}

// ---- textures -----------------------------------------------------------------------

uint32_t rd_GenTexture(void)
{
    GLuint n = 0;
    glGenTextures(1, &n);
    return n;
}

void rd_DeleteTexture(uint32_t nTex)
{
    GLuint n = nTex;
    glDeleteTextures(1, &n);
}

void rd_BindTexture(uint32_t nTex) { glBindTexture(GL_TEXTURE_2D, nTex); }

static void gl_Pixels(RDPixels ePixels, GLenum* pFormat, GLenum* pType)
{
    switch (ePixels)
    {
    case RD_PIX_BGRA: *pFormat = GL_BGRA; *pType = GL_UNSIGNED_BYTE; break;
    case RD_PIX_RGBA: *pFormat = GL_RGBA; *pType = GL_UNSIGNED_BYTE; break;
    case RD_PIX_RGB:  *pFormat = GL_RGB;  *pType = GL_UNSIGNED_BYTE; break;
    case RD_PIX_565:  *pFormat = GL_RGB;  *pType = GL_UNSIGNED_SHORT_5_6_5; break;
    }
}

void rd_TexImage(int nLevel, RDFormat eFormat, int w, int h, RDPixels ePixels, const void* pData,
                 int nRowPixels)
{
    GLint nInternal = eFormat == RD_FMT_RGB ? GL_RGB : eFormat == RD_FMT_RGB8 ? GL_RGB8 : GL_RGBA8;
    GLenum nFormat, nType;
    gl_Pixels(ePixels, &nFormat, &nType);
    if (nRowPixels)
        glPixelStorei(GL_UNPACK_ROW_LENGTH, nRowPixels);
    glTexImage2D(GL_TEXTURE_2D, nLevel, nInternal, w, h, 0, nFormat, nType, pData);
    if (nRowPixels)
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}

void rd_TexSubImage(int nLevel, int x, int y, int w, int h, RDPixels ePixels, const void* pData)
{
    GLenum nFormat, nType;
    gl_Pixels(ePixels, &nFormat, &nType);
    glTexSubImage2D(GL_TEXTURE_2D, nLevel, x, y, w, h, nFormat, nType, pData);
}

void rd_CompressedTexImage(int nLevel, RDFormat eFormat, int w, int h, uint32_t nBytes, const void* pData)
{
    GLenum nFormat = eFormat == RD_FMT_DXT1  ? GL_COMPRESSED_RGB_S3TC_DXT1_EXT :
                     eFormat == RD_FMT_DXT1A ? GL_COMPRESSED_RGBA_S3TC_DXT1_EXT :
                     eFormat == RD_FMT_DXT3  ? GL_COMPRESSED_RGBA_S3TC_DXT3_EXT :
                                               GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
    glCompressedTexImage2D(GL_TEXTURE_2D, nLevel, nFormat, w, h, 0, nBytes, pData);
}

void rd_TexFilter(RDFilter eMin, RDFilter eMag)
{
    static const GLint filter[] = {
        GL_NEAREST, GL_LINEAR, GL_NEAREST_MIPMAP_NEAREST, GL_LINEAR_MIPMAP_NEAREST,
        GL_NEAREST_MIPMAP_LINEAR, GL_LINEAR_MIPMAP_LINEAR
    };
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter[eMin]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter[eMag]);
}

void rd_TexWrap(bool bRepeatS, bool bRepeatT)
{
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, bRepeatS ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, bRepeatT ? GL_REPEAT : GL_CLAMP_TO_EDGE);
}

void rd_TexMaxLevel(int) { // vitaGL derives this from uploaded levels
}
void rd_TexAniso(float fAniso)  { glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, fAniso); }

// ---- matrices ---------------------------------------------------------------------------

void rd_MatrixMode(RDMatrixMode eMode)
{
    static const GLenum mode[] = { GL_MODELVIEW, GL_PROJECTION, GL_TEXTURE };
    glMatrixMode(mode[eMode]);
}

void rd_LoadIdentity(void)          { glLoadIdentity(); }
void rd_LoadMatrix(const float* m)  { glLoadMatrixf(m); }
void rd_MultMatrix(const float* m)  { glMultMatrixf(m); }
void rd_PushMatrix(void)            { glPushMatrix(); }
void rd_PopMatrix(void)             { glPopMatrix(); }
void rd_Ortho(double l, double r, double b, double t, double n, double f) { glOrtho(l, r, b, t, n, f); }

// ---- drawing ------------------------------------------------------------------------------

void rd_Begin(RDPrim ePrim)
{
    static const GLenum prim[] = { GL_TRIANGLES, GL_TRIANGLE_FAN, GL_QUADS, GL_LINES };
    glBegin(prim[ePrim]);
}
void rd_End() { glEnd(); }
void rd_Color4ub(uint8_t r, uint8_t g, uint8_t b, uint8_t a) { glColor4ub(r, g, b, a); }
void rd_Color4f(float r, float g, float b, float a)         { glColor4f(r, g, b, a); }
void rd_TexCoord2f(float s, float t)                        { glTexCoord2f(s, t); }
void rd_TexCoord4f(float s, float t, float r, float q)      { glTexCoord2f(s/q, t/q); }
void rd_MultiTexCoord2f(int nUnit, float s, float t)        { glMultiTexCoord2f(GL_TEXTURE0 + nUnit, s, t); }
void rd_Vertex2f(float x, float y)                          { glVertex2f(x, y); }
void rd_Vertex3f(float x, float y, float z)                 { glVertex3f(x, y, z); }

// ---- the frame buffer ---------------------------------------------------------------------

void rd_ClearColor(float r, float g, float b, float a) { glClearColor(r, g, b, a); }

void rd_Clear(uint32_t nWhat)
{
    GLbitfield bits = 0;
    if (nWhat & RD_CLEAR_COLOR)
        bits |= GL_COLOR_BUFFER_BIT;
    if (nWhat & RD_CLEAR_DEPTH)
        bits |= GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT;
    glClear(bits);
}

// GL reads bottom-up: read, then turn the rows over in place.
void rd_ReadPixels(int x, int y, int w, int h, RDPixels ePixels, void* pDest, bool bFront)
{
    GLenum nFormat, nType;
    gl_Pixels(ePixels, &nFormat, &nType);
    glReadPixels(x, s_nHeight-y-h,w,h,nFormat,nType,pDest);
    uint32_t nPitch = w * (ePixels == RD_PIX_565 ? 2 : ePixels == RD_PIX_RGB ? 3 : 4);
    uint8_t* pRow = (uint8_t*)malloc(nPitch);
    if (!pRow)
        return;
    uint8_t* p = (uint8_t*)pDest;
    for (int i = 0; i < h / 2; i++)
    {
        memcpy(pRow, p + i * nPitch, nPitch);
        memcpy(p + i * nPitch, p + (h - 1 - i) * nPitch, nPitch);
        memcpy(p + (h - 1 - i) * nPitch, pRow, nPitch);
    }
    free(pRow);
}
