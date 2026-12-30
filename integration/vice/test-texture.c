#include "render_queue.h"
#include <GL/osmesa.h>
#include <assert.h>
#include <string.h>

typedef struct {
#include "fields.inc"
} context_t;

static void init(context_t *context) {
#include "init.inc"
}

static unsigned definitions, updates;
#define glTexImage2D(...) (definitions++, glTexImage2D(__VA_ARGS__))
#define glTexSubImage2D(...) (updates++, glTexSubImage2D(__VA_ARGS__))
#include "upload.inc"

static void frame(context_t *ctx, int field, unsigned w, unsigned h,
                  bool reuse) {
  unsigned char pixels[4 * 4 * 4], result[sizeof pixels];
  backbuffer_t bb = {.interlaced = field >= 0,
                     .interlace_field = field > 0,
                     .width = w,
                     .height = h,
                     .pixel_data = pixels};
  static unsigned sequence;
  ++sequence;
  for (unsigned i = 0; i < sizeof pixels; i++) {
    pixels[i] = i + sequence;
  }
  definitions = updates = 0;
  update_frame_textures(ctx, &bb);
  assert(definitions == !reuse && updates == reuse);
  glBindTexture(GL_TEXTURE_2D, ctx->current_frame_texture);
  GLint width, height;
  glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
  glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
  assert(width == (int)w && height == (int)h);
  glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, result);
  assert(glGetError() == GL_NO_ERROR);
  assert(memcmp(result, pixels, w * h * 4) == 0);
}

int main(void) {
  unsigned char surface[4];
  context_t ctx = {0};
  for (int i = 0; i < 2; i++) {
    OSMesaContext gl = OSMesaCreateContext(OSMESA_RGBA, NULL);
    assert(gl && OSMesaMakeCurrent(gl, surface, GL_UNSIGNED_BYTE, 1, 1));
    init(&ctx);
    frame(&ctx, -1, 4, 3, false);
    frame(&ctx, -1, 4, 3, true);
    GLuint first = ctx.current_frame_texture;
    frame(&ctx, 1, 4, 3, false);
    assert(ctx.previous_frame_texture == first &&
           ctx.current_frame_texture != first);
    frame(&ctx, 1, 2, 3, false);
    frame(&ctx, 0, 4, 3, true);
    assert(ctx.current_frame_texture == first);
    frame(&ctx, 1, 2, 4, false);
    frame(&ctx, 0, 4, 3, true);
    OSMesaDestroyContext(gl);
  }
  return 0;
}
