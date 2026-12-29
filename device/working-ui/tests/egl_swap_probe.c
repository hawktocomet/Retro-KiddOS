// SPDX-License-Identifier: GPL-3.0-or-later
// Opt-in, isolated display probe for stock RetroArch. Not a production hook.
// No EGL/GLES development headers or graphics libraries needed at build time.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

typedef void *EGLDisplay;
typedef void *EGLSurface;
typedef unsigned int EGLBoolean;
typedef unsigned int GLenum;
typedef unsigned char GLboolean;
typedef int GLint;
typedef float GLfloat;

enum {
    EGL_WIDTH = 0x3057, EGL_HEIGHT = 0x3056,
    GL_FRAMEBUFFER_BINDING = 0x8CA6,
    GL_SCISSOR_BOX = 0x0C10, GL_SCISSOR_TEST = 0x0C11,
    GL_COLOR_CLEAR_VALUE = 0x0C22, GL_COLOR_WRITEMASK = 0x0C23,
    GL_COLOR_BUFFER_BIT = 0x4000
};

static EGLBoolean (*real_swap)(EGLDisplay, EGLSurface);
static EGLBoolean (*query_surface)(EGLDisplay, EGLSurface, GLint, GLint *);
static void (*get_int)(GLenum, GLint *);
static void (*get_float)(GLenum, GLfloat *);
static void (*get_bool)(GLenum, GLboolean *);
static GLboolean (*is_enabled)(GLenum);
static void (*enable)(GLenum);
static void (*disable)(GLenum);
static void (*scissor)(GLint, GLint, GLint, GLint);
static void (*clear_color)(GLfloat, GLfloat, GLfloat, GLfloat);
static void (*color_mask)(GLboolean, GLboolean, GLboolean, GLboolean);
static void (*clear)(GLenum);
static pthread_once_t once = PTHREAD_ONCE_INIT;
static int active, ready, reported;

static void resolve(void) {
    real_swap = dlsym(RTLD_NEXT, "eglSwapBuffers");
    const char *setting = getenv("KIDDOS_EGL_PROBE");
    active = setting && setting[0] == '1' && setting[1] == '\0';
    if (!active) return;
    query_surface = dlsym(RTLD_NEXT, "eglQuerySurface");
    get_int = dlsym(RTLD_NEXT, "glGetIntegerv");
    get_float = dlsym(RTLD_NEXT, "glGetFloatv");
    get_bool = dlsym(RTLD_NEXT, "glGetBooleanv");
    is_enabled = dlsym(RTLD_NEXT, "glIsEnabled");
    enable = dlsym(RTLD_NEXT, "glEnable");
    disable = dlsym(RTLD_NEXT, "glDisable");
    scissor = dlsym(RTLD_NEXT, "glScissor");
    clear_color = dlsym(RTLD_NEXT, "glClearColor");
    color_mask = dlsym(RTLD_NEXT, "glColorMask");
    clear = dlsym(RTLD_NEXT, "glClear");
    ready = real_swap && query_surface && get_int && get_float &&
        get_bool && is_enabled && enable && disable && scissor &&
        clear_color && color_mask && clear;
    fprintf(stderr, "KiddOS EGL probe: swap intercepted, GLES symbols=%s\n",
        ready ? "ready" : "missing; pass-through only");
}

static void rectangle(int x, int y, int w, int h, float r, float g, float b) {
    scissor(x, 720 - y - h, w, h);
    clear_color(r, g, b, 1.0f);
    clear(GL_COLOR_BUFFER_BIT);
}

EGLBoolean eglSwapBuffers(EGLDisplay display, EGLSurface surface) {
    pthread_once(&once, resolve);
    if (!real_swap) return 0;
    if (!active || !ready) return real_swap(display, surface);

    GLint width = 0, height = 0, framebuffer = -1;
    if (!query_surface(display, surface, EGL_WIDTH, &width) ||
        !query_surface(display, surface, EGL_HEIGHT, &height))
        return real_swap(display, surface);
    get_int(GL_FRAMEBUFFER_BINDING, &framebuffer);
    // Fail closed: never bind a new framebuffer, resize a surface, or steal DRM.
    if (width != 720 || height != 720 || framebuffer != 0) {
        if (!reported) {
            fprintf(stderr, "KiddOS EGL probe: skipped surface=%dx%d framebuffer=%d\n",
                width, height, framebuffer);
            reported = 1;
        }
        return real_swap(display, surface);
    }
    GLint old_scissor[4];
    GLfloat old_color[4];
    GLboolean old_mask[4];
    const GLboolean old_enabled = is_enabled(GL_SCISSOR_TEST);
    get_int(GL_SCISSOR_BOX, old_scissor);
    get_float(GL_COLOR_CLEAR_VALUE, old_color);
    get_bool(GL_COLOR_WRITEMASK, old_mask);
    enable(GL_SCISSOR_TEST);
    color_mask(1, 1, 1, 1);
    // Opaque proof card at the existing Select-hold location (no text).
    rectangle(256, 408, 208, 54, 0.12f, 0.17f, 0.28f);
    rectangle(284, 444, 152, 7, 0.22f, 0.29f, 0.40f);
    rectangle(284, 444, 91, 7, 0.31f, 0.75f, 1.0f);
    // Restore every GLES state changed by this simple color-only proof.
    clear_color(old_color[0], old_color[1], old_color[2], old_color[3]);
    color_mask(old_mask[0], old_mask[1], old_mask[2], old_mask[3]);
    scissor(old_scissor[0], old_scissor[1], old_scissor[2], old_scissor[3]);
    if (!old_enabled) disable(GL_SCISSOR_TEST);
    if (reported != 2) {
        fprintf(stderr, "KiddOS EGL probe: drew card on %dx%d default framebuffer\n",
            width, height);
        reported = 2;
    }
    return real_swap(display, surface);
}
