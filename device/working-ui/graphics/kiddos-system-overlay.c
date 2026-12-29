// SPDX-License-Identifier: GPL-3.0-or-later
// Experimental, opt-in RetroArch card compositor. No EGL/GLES link dependency.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>

typedef void *EGLDisplay;
typedef void *EGLSurface;
typedef void *EGLContext;
typedef unsigned int U;
typedef int I;
typedef unsigned char B;
typedef float F;
typedef long Size;

enum { WIDTH=208, HEIGHT=54, BYTES=WIDTH*HEIGHT*4,
    FRAMEBUFFER=0x8CA6, VIEWPORT=0x0BA2, PROGRAM=0x8B8D,
    ARRAY_BUFFER=0x8892, ARRAY_BINDING=0x8894, STATIC_DRAW=0x88E4,
    ACTIVE_TEXTURE=0x84E0, TEXTURE0=0x84C0, TEXTURE_2D=0x0DE1,
    TEXTURE_BINDING=0x8069, VAO_BINDING=0x85B5, UNPACK_ALIGNMENT=0x0CF5,
    VERSION=0x1F02, EXTENSIONS=0x1F03, PBO_BINDING=0x88EF,
    UNPACK_ROW_LENGTH=0x0CF2, UNPACK_SKIP_ROWS=0x0CF3, UNPACK_SKIP_PIXELS=0x0CF4,
    COLOR_MASK=0x0C23, BLEND=0x0BE2, SCISSOR=0x0C11, DEPTH=0x0B71,
    CULL=0x0B44, STENCIL=0x0B90, BLEND_SRC_RGB=0x80C9, BLEND_DST_RGB=0x80C8,
    BLEND_SRC_ALPHA=0x80CB, BLEND_DST_ALPHA=0x80CA, BLEND_EQ_RGB=0x8009, BLEND_EQ_ALPHA=0x883D,
    FUNC_ADD=0x8006, ONE=1, ONE_MINUS_SRC_ALPHA=0x0303,
    VERTEX_SHADER=0x8B31, FRAGMENT_SHADER=0x8B30, COMPILE_STATUS=0x8B81, LINK_STATUS=0x8B82,
    FLOAT_TYPE=0x1406, RGBA=0x1908, UBYTE=0x1401, TRIANGLE_STRIP=5,
    MIN_FILTER=0x2801,MAG_FILTER=0x2800,WRAP_S=0x2802,WRAP_T=0x2803,
    NEAREST=0x2600,CLAMP_EDGE=0x812F };

static U (*swap)(EGLDisplay,EGLSurface);
static U (*query)(EGLDisplay,EGLSurface,I,I*);
static EGLContext (*context)(void);
static void *(*proc)(const char*);
static const char *path;
static pthread_once_t once=PTHREAD_ONCE_INIT;
#define FN(ret,name,args) static ret (*name) args
FN(void,glGetIntegerv,(U,I*)); FN(void,glGetBooleanv,(U,B*));
FN(const unsigned char*,glGetString,(U)); FN(B,glIsEnabled,(U));
FN(void,glEnable,(U)); FN(void,glDisable,(U)); FN(void,glColorMask,(B,B,B,B));
FN(void,glViewport,(I,I,I,I)); FN(void,glBlendFuncSeparate,(U,U,U,U));
FN(void,glBlendEquationSeparate,(U,U)); FN(void,glActiveTexture,(U));
FN(void,glBindTexture,(U,U)); FN(void,glGenTextures,(I,U*));
FN(void,glTexParameteri,(U,U,I)); FN(void,glPixelStorei,(U,I));
FN(void,glTexImage2D,(U,I,I,I,I,I,U,U,const void*));
FN(U,glCreateShader,(U)); FN(void,glShaderSource,(U,I,const char*const*,const I*));
FN(void,glCompileShader,(U)); FN(void,glGetShaderiv,(U,U,I*));
FN(void,glDeleteShader,(U)); FN(U,glCreateProgram,(void)); FN(void,glAttachShader,(U,U));
FN(void,glBindAttribLocation,(U,U,const char*)); FN(void,glLinkProgram,(U));
FN(void,glGetProgramiv,(U,U,I*)); FN(void,glDeleteProgram,(U));
FN(void,glUseProgram,(U)); FN(I,glGetUniformLocation,(U,const char*));
FN(void,glUniform1i,(I,I)); FN(void,glGenBuffers,(I,U*));
FN(void,glBindBuffer,(U,U)); FN(void,glBufferData,(U,Size,const void*,U));
FN(void,glEnableVertexAttribArray,(U)); FN(void,glVertexAttribPointer,(U,I,U,B,I,const void*));
FN(void,glDrawArrays,(U,I,I)); FN(void,gen_vao,(I,U*)); FN(void,bind_vao,(U));
#undef FN
static int ready;
static EGLContext owner;
static U program,texture,vbo,vao;
static int failed,es3,reported;
static unsigned char pixels[BYTES];
static struct timespec last_mtime;
static ino_t last_inode;
static int content_valid,upload_pending;
static unsigned long long last_poll;

static unsigned long long monotonic_ms(void) {
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)) return 0;
    return (unsigned long long)t.tv_sec*1000ULL+(unsigned long long)t.tv_nsec/1000000ULL;
}
static void *symbol(const char *name) {
    void *p=dlsym(RTLD_NEXT,name);
    return p ? p : (proc ? proc(name) : NULL);
}
static void resolve(void) {
    swap=dlsym(RTLD_NEXT,"eglSwapBuffers");
    path=getenv("KIDDOS_CONTROL_CARD");
    if(!swap || !path || !*path) return;
    proc=dlsym(RTLD_NEXT,"eglGetProcAddress");
    query=symbol("eglQuerySurface");
    context=symbol("eglGetCurrentContext");
    if(!query || !context) return;
#define LOAD(n) do { n=symbol(#n); if(!n) return; } while(0)
    LOAD(glGetIntegerv); LOAD(glGetBooleanv); LOAD(glGetString); LOAD(glIsEnabled);
    LOAD(glEnable); LOAD(glDisable); LOAD(glColorMask); LOAD(glViewport);
    LOAD(glBlendFuncSeparate); LOAD(glBlendEquationSeparate); LOAD(glActiveTexture);
    LOAD(glBindTexture); LOAD(glGenTextures); LOAD(glTexParameteri); LOAD(glPixelStorei);
    LOAD(glTexImage2D); LOAD(glCreateShader); LOAD(glShaderSource); LOAD(glCompileShader);
    LOAD(glGetShaderiv); LOAD(glDeleteShader); LOAD(glCreateProgram); LOAD(glAttachShader);
    LOAD(glBindAttribLocation); LOAD(glLinkProgram); LOAD(glGetProgramiv); LOAD(glDeleteProgram);
    LOAD(glUseProgram); LOAD(glGetUniformLocation); LOAD(glUniform1i); LOAD(glGenBuffers);
    LOAD(glBindBuffer); LOAD(glBufferData); LOAD(glEnableVertexAttribArray);
    LOAD(glVertexAttribPointer); LOAD(glDrawArrays);
#undef LOAD
    ready=1;
}
static int read_card(void) {
    const unsigned long long now=monotonic_ms();
    if(now && last_poll && now-last_poll<40) return content_valid;
    last_poll=now;
    struct stat st;
    struct timespec wall;
    // The parent publishes complete cards atomically and unlinks on expiry.
    // Enforce an independent stale-file deadline if the parent dies.
    if(stat(path,&st) || st.st_size!=BYTES || clock_gettime(CLOCK_REALTIME,&wall) ||
       wall.tv_sec-st.st_mtim.tv_sec>2) {content_valid=0; return 0;}
    if(content_valid && st.st_ino==last_inode &&
       st.st_mtim.tv_sec==last_mtime.tv_sec && st.st_mtim.tv_nsec==last_mtime.tv_nsec) return 1;
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0){content_valid=0;return 0;}
    if(fstat(fd,&st) || st.st_size!=BYTES){close(fd);content_valid=0;return 0;}
    size_t offset=0;
    while(offset<BYTES){ssize_t n=read(fd,pixels+offset,BYTES-offset);if(n<=0)break;offset+=(size_t)n;}
    close(fd);
    content_valid=offset==BYTES;
    if(content_valid){last_inode=st.st_ino;last_mtime=st.st_mtim;upload_pending=1;}
    return content_valid;
}
static U shader(U type,const char *code) {
    U id=glCreateShader(type); I ok=0;
    if(!id)return 0;
    glShaderSource(id,1,&code,NULL);glCompileShader(id);glGetShaderiv(id,COMPILE_STATUS,&ok);
    if(!ok){glDeleteShader(id);return 0;}return id;
}
static int create_resources(void) {
    const char *vs="attribute vec2 aPos; attribute vec2 aUV; varying vec2 uv; void main(){gl_Position=vec4(aPos,0.,1.); uv=aUV;}";
    const char *fs="precision mediump float; varying vec2 uv; uniform sampler2D tex; void main(){gl_FragColor=texture2D(tex,uv);}";
    U v=shader(VERTEX_SHADER,vs),f=shader(FRAGMENT_SHADER,fs);
    if(!v||!f){if(v)glDeleteShader(v);if(f)glDeleteShader(f);return 0;}
    program=glCreateProgram();
    if(!program){glDeleteShader(v);glDeleteShader(f);return 0;}
    glAttachShader(program,v);glAttachShader(program,f);
    glBindAttribLocation(program,0,"aPos");glBindAttribLocation(program,1,"aUV");
    glLinkProgram(program);glDeleteShader(v);glDeleteShader(f);
    I ok=0;glGetProgramiv(program,LINK_STATUS,&ok);
    if(!ok){glDeleteProgram(program);program=0;return 0;}
    // Exact 208x54 rectangle at (256,408) in the 720-square display.
    const F verts[]={-208.f/720.f,-96.f/720.f,0,0,
        -208.f/720.f,-204.f/720.f,0,1,
         208.f/720.f,-96.f/720.f,1,0,
         208.f/720.f,-204.f/720.f,1,1};
    gen_vao(1,&vao);glGenBuffers(1,&vbo);glGenTextures(1,&texture);
    if(!vao||!vbo||!texture)return 0;
    bind_vao(vao);glBindBuffer(ARRAY_BUFFER,vbo);
    glBufferData(ARRAY_BUFFER,sizeof(verts),verts,STATIC_DRAW);
    glEnableVertexAttribArray(0);glVertexAttribPointer(0,2,FLOAT_TYPE,0,4*sizeof(F),NULL);
    glEnableVertexAttribArray(1);glVertexAttribPointer(1,2,FLOAT_TYPE,0,4*sizeof(F),(const void*)(2*sizeof(F)));
    glBindTexture(TEXTURE_2D,texture);
    glTexParameteri(TEXTURE_2D,MIN_FILTER,NEAREST);glTexParameteri(TEXTURE_2D,MAG_FILTER,NEAREST);
    glTexParameteri(TEXTURE_2D,WRAP_S,CLAMP_EDGE);glTexParameteri(TEXTURE_2D,WRAP_T,CLAMP_EDGE);
    glUseProgram(program);glUniform1i(glGetUniformLocation(program,"tex"),0);
    upload_pending=1;return 1;
}
static void draw(void) {
    EGLContext current=context();
    if(!current)return;
    if(current!=owner){
        owner=current;program=texture=vbo=vao=0;failed=0;reported=0;
        const char *version=(const char*)glGetString(VERSION);
        es3=version && strstr(version,"OpenGL ES 3");
        if(es3){gen_vao=symbol("glGenVertexArrays");bind_vao=symbol("glBindVertexArray");}
        else{
            const char *ext=(const char*)glGetString(EXTENSIONS);
            if(!ext || !strstr(ext,"GL_OES_vertex_array_object")) {fprintf(stderr,"KiddOS: game overlay requires vertex array support\n");failed=1;return;}
            gen_vao=symbol("glGenVertexArraysOES");bind_vao=symbol("glBindVertexArrayOES");
        }
        if(!gen_vao||!bind_vao){fprintf(stderr,"KiddOS: game overlay VAO functions unavailable\n");failed=1;}
    }
    if(failed)return;
    I fb=-1;glGetIntegerv(FRAMEBUFFER,&fb);if(fb!=0)return;
    if(es3){ // Only upload from ordinary client memory; avoid changing pixel-buffer state.
        const U keys[]={PBO_BINDING,UNPACK_ROW_LENGTH,UNPACK_SKIP_ROWS,UNPACK_SKIP_PIXELS};
        for(unsigned i=0;i<4;i++){I n=0;glGetIntegerv(keys[i],&n);if(n)return;}
    }
    I old_program,old_vao,old_buffer,old_active,old_texture,old_unpack,vp[4],blend[6];
    B mask[4],enabled[5];
    const U flags[]={BLEND,SCISSOR,DEPTH,CULL,STENCIL};
    const U blendkeys[]={BLEND_SRC_RGB,BLEND_DST_RGB,BLEND_SRC_ALPHA,BLEND_DST_ALPHA,BLEND_EQ_RGB,BLEND_EQ_ALPHA};
    glGetIntegerv(PROGRAM,&old_program);glGetIntegerv(VAO_BINDING,&old_vao);
    glGetIntegerv(ARRAY_BINDING,&old_buffer);glGetIntegerv(ACTIVE_TEXTURE,&old_active);
    glGetIntegerv(UNPACK_ALIGNMENT,&old_unpack);glGetIntegerv(VIEWPORT,vp);
    glGetBooleanv(COLOR_MASK,mask);
    for(unsigned i=0;i<5;i++)enabled[i]=glIsEnabled(flags[i]);
    for(unsigned i=0;i<6;i++)glGetIntegerv(blendkeys[i],&blend[i]);
    glActiveTexture(TEXTURE0);glGetIntegerv(TEXTURE_BINDING,&old_texture);
    if(!program && !create_resources()){fprintf(stderr,"KiddOS: game overlay shader/resources unavailable\n");failed=1;}
    if(!failed){
        glUseProgram(program);bind_vao(vao);glBindTexture(TEXTURE_2D,texture);
        if(upload_pending){glPixelStorei(UNPACK_ALIGNMENT,1);glTexImage2D(TEXTURE_2D,0,RGBA,WIDTH,HEIGHT,0,RGBA,UBYTE,pixels);upload_pending=0;}
        glViewport(0,0,720,720);glEnable(BLEND);
        for(unsigned i=1;i<5;i++)glDisable(flags[i]);
        glBlendEquationSeparate(FUNC_ADD,FUNC_ADD);
        // SDL's software blend into a transparent surface produces premultiplied RGBA.
        glBlendFuncSeparate(ONE,ONE_MINUS_SRC_ALPHA,ONE,ONE_MINUS_SRC_ALPHA);
        glColorMask(1,1,1,1);glDrawArrays(TRIANGLE_STRIP,0,4);
        if(!reported){fprintf(stderr,"KiddOS: themed game overlay rendered\n");reported=1;}
    }
    glBindTexture(TEXTURE_2D,(U)old_texture);glActiveTexture((U)old_active);
    bind_vao((U)old_vao);glBindBuffer(ARRAY_BUFFER,(U)old_buffer);
    glUseProgram((U)old_program);glPixelStorei(UNPACK_ALIGNMENT,old_unpack);
    glViewport(vp[0],vp[1],vp[2],vp[3]);glColorMask(mask[0],mask[1],mask[2],mask[3]);
    glBlendFuncSeparate((U)blend[0],(U)blend[1],(U)blend[2],(U)blend[3]);
    glBlendEquationSeparate((U)blend[4],(U)blend[5]);
    for(unsigned i=0;i<5;i++){if(enabled[i])glEnable(flags[i]);else glDisable(flags[i]);}
}
U eglSwapBuffers(EGLDisplay display,EGLSurface surface) {
    pthread_once(&once,resolve);if(!swap)return 0;
    if(ready && read_card()){
        I w=0,h=0;
        if(query(display,surface,0x3057,&w)&&query(display,surface,0x3056,&h)&&w==720&&h==720)draw();
    }
    return swap(display,surface);
}
