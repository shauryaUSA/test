// Placeholder for glad.h - Real GLAD header should be here
#ifndef GLAD_H
#define GLAD_H
// Minimal content to allow compilation of main.cpp if glad.c is missing
// In a real scenario, this would be the full GLAD header.
#if defined(_WIN32) && !defined(APIENTRY) && !defined(__CYGWIN__) && !defined(__SCITECH_SNAP__)
#define APIENTRY __stdcall
#endif
#ifndef APIENTRY
#define APIENTRY
#endif
#ifndef APIENTRYP
#define APIENTRYP APIENTRY *
#endif
typedef void (*GLADloadproc)(const char *name);
int gladLoadGLLoader(GLADloadproc loader);
// Add a few common OpenGL constants/types to avoid compilation errors in main.cpp
#define GL_FALSE 0
#define GL_TRUE 1
#define GL_TRIANGLES 0x0004
#define GL_RGB 0x1907
#define GL_UNSIGNED_BYTE 0x1401
#define GL_LINEAR 0x2601
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_FLOAT 0x1406
#define GL_STATIC_DRAW 0x88E4
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_INFO_LOG_LENGTH 0x8B84
typedef char GLchar;
typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned char GLboolean;
void APIENTRY glViewport(GLint x, GLint y, GLsizei width, GLsizei height);
GLuint APIENTRY glCreateShader(GLenum type);
void APIENTRY glShaderSource(GLuint shader, GLsizei count, const GLchar *const*string, const GLint *length);
void APIENTRY glCompileShader(GLuint shader);
void APIENTRY glGetShaderiv(GLuint shader, GLenum pname, GLint *params);
void APIENTRY glGetShaderInfoLog(GLuint shader, GLsizei bufSize, GLsizei *length, GLchar *infoLog);
GLuint APIENTRY glCreateProgram(void);
void APIENTRY glAttachShader(GLuint program, GLuint shader);
void APIENTRY glLinkProgram(GLuint program);
void APIENTRY glGetProgramiv(GLuint program, GLenum pname, GLint *params);
void APIENTRY glGetProgramInfoLog(GLuint program, GLsizei bufSize, GLsizei *length, GLchar *infoLog);
void APIENTRY glDeleteShader(GLuint shader);
void APIENTRY glGenTextures(GLsizei n, GLuint *textures);
void APIENTRY glBindTexture(GLenum target, GLuint texture);
void APIENTRY glTexParameteri(GLenum target, GLenum pname, GLint param);
void APIENTRY glTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void *pixels);
void APIENTRY glGenVertexArrays(GLsizei n, GLuint *arrays);
void APIENTRY glGenBuffers(GLsizei n, GLuint *buffers);
void APIENTRY glBindVertexArray(GLuint array);
void APIENTRY glBindBuffer(GLenum target, GLuint buffer);
void APIENTRY glBufferData(GLenum target, GLsizei size, const void *data, GLenum usage);
void APIENTRY glEnableVertexAttribArray(GLuint index);
void APIENTRY glVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void *pointer);
void APIENTRY glClearColor(float red, float green, float blue, float alpha);
void APIENTRY glClear(GLenum mask);
void APIENTRY glUseProgram(GLuint program);
void APIENTRY glActiveTexture(GLenum texture);
void APIENTRY glDrawArrays(GLenum mode, GLint first, GLsizei count);
void APIENTRY glDeleteVertexArrays(GLsizei n, const GLuint *arrays);
void APIENTRY glDeleteBuffers(GLsizei n, const GLuint *buffers);
void APIENTRY glDeleteProgram(GLuint program);
#endif // GLAD_H
