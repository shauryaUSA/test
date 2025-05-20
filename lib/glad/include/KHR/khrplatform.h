#ifndef __khrplatform_h_
#define __khrplatform_h_

/* Define KHRONOS_APIENTRY and KHRONOS_APIATTRIBUTES */

#if defined(_WIN32) && !defined(__SCITECH_SNAP__)
#   define KHRONOS_APIENTRY __stdcall
#else
#   define KHRONOS_APIENTRY
#endif

#if defined(__EMSCRIPTEN__) && defined(KHRONOS_STATIC)
#   define KHRONOS_APIATTRIBUTES 
#elif defined (__GNUC__) && __GNUC__ >= 4
#   define KHRONOS_APIATTRIBUTES __attribute__((visibility("default")))
#else
#   define KHRONOS_APIATTRIBUTES
#endif


/* Define KHRONOS_MAX_ENUM. Useful for defining functions legal only for GLenum values */
#define KHRONOS_MAX_ENUM 0x7FFFFFFF

/* Define khronos_int8_t, khronos_uint8_t, etc. */
/* See https://www.khronos.org/registry/EGL/api/KHR/khrplatform.h for the full file. */
#if defined(_MSC_VER) && _MSC_VER < 1600 /* Visual Studio < 2010 */
typedef signed   __int8  khronos_int8_t;
typedef unsigned __int8  khronos_uint8_t;
typedef signed   __int16 khronos_int16_t;
typedef unsigned __int16 khronos_uint16_t;
typedef signed   __int32 khronos_int32_t;
typedef unsigned __int32 khronos_uint32_t;
typedef signed   __int64 khronos_int64_t;
typedef unsigned __int64 khronos_uint64_t;
#else
#include <stdint.h>
typedef int8_t          khronos_int8_t;
typedef uint8_t         khronos_uint8_t;
typedef int16_t         khronos_int16_t;
typedef uint16_t        khronos_uint16_t;
typedef int32_t         khronos_int32_t;
typedef uint32_t        khronos_uint32_t;
typedef int64_t         khronos_int64_t;
typedef uint64_t        khronos_uint64_t;
#endif /* _MSC_VER */

typedef float           khronos_float_t;

#endif /* __khrplatform_h_ */
