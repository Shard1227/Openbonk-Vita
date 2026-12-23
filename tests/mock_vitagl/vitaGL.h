#pragma once
#include <cstddef>
#include <cstdint>

using GLenum = unsigned int;
using GLboolean = unsigned char;
using GLbitfield = unsigned int;
using GLbyte = signed char;
using GLshort = short;
using GLint = int;
using GLsizei = int;
using GLubyte = unsigned char;
using GLushort = unsigned short;
using GLuint = unsigned int;
using GLfloat = float;
using GLclampf = float;
using GLdouble = double;
using GLsizeiptr = std::ptrdiff_t;

#define GL_FALSE 0
#define GL_TRUE  1
#define GL_CULL_FACE 0x0B44
#define GL_DEPTH_TEST 0x0B71
#define GL_LEQUAL 0x0203
#define GL_BLEND 0x0BE2
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_LIGHTING 0x0B50
#define GL_LIGHT0 0x4000
#define GL_AMBIENT 0x1200
#define GL_DIFFUSE 0x1201
#define GL_POSITION 0x1203
#define GL_COLOR_MATERIAL 0x0B57
#define GL_FRONT_AND_BACK 0x0408
#define GL_AMBIENT_AND_DIFFUSE 0x1602
#define GL_FOG 0x0B60
#define GL_FOG_MODE 0x0B65
#define GL_FOG_COLOR 0x0B66
#define GL_FOG_START 0x0B63
#define GL_FOG_END 0x0B64
#define GL_LINEAR 0x2601
#define GL_NORMALIZE 0x0BA1
#define GL_ARRAY_BUFFER 0x8892
#define GL_STATIC_DRAW 0x88E4
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_NEAREST 0x2600
#define GL_REPEAT 0x2901
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_RGBA 0x1908
#define GL_UNSIGNED_BYTE 0x1401
#define GL_FLOAT 0x1406
#define GL_TRIANGLES 0x0004
#define GL_VERTEX_ARRAY 0x8074
#define GL_NORMAL_ARRAY 0x8075
#define GL_COLOR_ARRAY 0x8076
#define GL_TEXTURE_COORD_ARRAY 0x8078
#define GL_PROJECTION 0x1701
#define GL_MODELVIEW 0x1700
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_DEPTH_BUFFER_BIT 0x00000100

inline void vglInit(int) {}
inline void vglWaitVblankStart(GLboolean) {}
inline void vglEnd() {}
inline void vglSwapBuffers(GLboolean) {}

inline void glEnable(GLenum) {}
inline void glDisable(GLenum) {}
inline void glDepthFunc(GLenum) {}
inline void glDepthMask(GLboolean) {}
inline void glBlendFunc(GLenum, GLenum) {}
inline void glLightfv(GLenum, GLenum, const GLfloat*) {}
inline void glColorMaterial(GLenum, GLenum) {}
inline void glFogi(GLenum, GLint) {}
inline void glFogf(GLenum, GLfloat) {}
inline void glFogfv(GLenum, const GLfloat*) {}
inline void glGenBuffers(GLsizei, GLuint*) {}
inline void glDeleteBuffers(GLsizei, const GLuint*) {}
inline void glBindBuffer(GLenum, GLuint) {}
inline void glBufferData(GLenum, GLsizeiptr, const void*, GLenum) {}
inline void glGenTextures(GLsizei, GLuint*) {}
inline void glDeleteTextures(GLsizei, const GLuint*) {}
inline void glBindTexture(GLenum, GLuint) {}
inline void glTexParameteri(GLenum, GLenum, GLint) {}
inline void glTexImage2D(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*) {}
inline void glEnableClientState(GLenum) {}
inline void glDisableClientState(GLenum) {}
inline void glVertexPointer(GLint, GLenum, GLsizei, const void*) {}
inline void glNormalPointer(GLenum, GLsizei, const void*) {}
inline void glColorPointer(GLint, GLenum, GLsizei, const void*) {}
inline void glTexCoordPointer(GLint, GLenum, GLsizei, const void*) {}
inline void glDrawArrays(GLenum, GLint, GLsizei) {}
inline void glMatrixMode(GLenum) {}
inline void glLoadIdentity() {}
inline void glLoadMatrixf(const GLfloat*) {}
inline void glOrtho(GLdouble, GLdouble, GLdouble, GLdouble, GLdouble, GLdouble) {}
inline void glPushMatrix() {}
inline void glPopMatrix() {}
inline void glTranslatef(GLfloat, GLfloat, GLfloat) {}
inline void glRotatef(GLfloat, GLfloat, GLfloat, GLfloat) {}
inline void glScalef(GLfloat, GLfloat, GLfloat) {}
inline void glColor4ub(GLubyte, GLubyte, GLubyte, GLubyte) {}
inline void glClearColor(GLclampf, GLclampf, GLclampf, GLclampf) {}
inline void glClear(GLbitfield) {}
