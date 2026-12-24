#!/usr/bin/python3
# Patch gst-libs/gst/gl/gstglmemory.c: on GLES 2 with GL_EXT_unpack_subimage upload padded rows with
# GL_UNPACK_ROW_LENGTH (as on GLES 3) instead of making the texture as wide as the stride.  Consumers that
# ignore GstGLMemory.tex_scaling (WebKit) otherwise draw the decoder's row padding as a green band.
import sys
p = sys.argv[1]; s = open(p).read()
def rep(a, b, n=1):
    global s
    assert s.count(a) == n, (s.count(a), a)
    s = s.replace(a, b)

rep('''static inline void
_calculate_unpack_length (GstGLMemory * gl_mem, GstGLContext * context)
''', '''/* TRUE if rows may be given with GL_UNPACK_ROW_LENGTH: desktop GL, GLES 3, or GLES 2 with
 * GL_EXT_unpack_subimage */
static inline gboolean
_have_unpack_row_length (GstGLContext * context)
{
  return USING_OPENGL (context) || USING_GLES3 (context)
      || USING_OPENGL3 (context)
      || (USING_GLES2 (context)
      && gst_gl_context_check_feature (context, "GL_EXT_unpack_subimage"));
}

static inline void
_calculate_unpack_length (GstGLMemory * gl_mem, GstGLContext * context)
''')
rep('''  if (USING_OPENGL (context) || USING_GLES3 (context)
      || USING_OPENGL3 (context)) {
    gl_mem->unpack_length = GL_MEM_STRIDE (gl_mem) / n_gl_bytes;
''', '''  if (_have_unpack_row_length (context)) {
    gl_mem->unpack_length = GL_MEM_STRIDE (gl_mem) / n_gl_bytes;
''')
rep('''  if (USING_OPENGL (context) || USING_GLES3 (context)
      || USING_OPENGL3 (context)) {
    gl->PixelStorei (GL_UNPACK_ROW_LENGTH, gl_mem->unpack_length);
''', '''  if (_have_unpack_row_length (context)) {
    gl->PixelStorei (GL_UNPACK_ROW_LENGTH, gl_mem->unpack_length);
''')
rep('''  if (USING_OPENGL (context) || USING_GLES3 (context)
      || USING_OPENGL3 (context)) {
    gl->PixelStorei (GL_UNPACK_ROW_LENGTH, 0);
''', '''  if (_have_unpack_row_length (context)) {
    gl->PixelStorei (GL_UNPACK_ROW_LENGTH, 0);
''')
# reading back: GLES 2 has no GL_PACK_ROW_LENGTH, and unpack_length is now a row length there
rep('''  } else if (USING_GLES2 (context)) {
    gl->PixelStorei (GL_PACK_ALIGNMENT, gl_mem->unpack_length);
  }

  _gst_gl_memory_start_log (gl_mem, "glReadPixels");
  gl->ReadPixels (0, 0, gl_mem->tex_width, GL_MEM_HEIGHT (gl_mem), format,
      type, write_pointer);
  _gst_gl_memory_end_log (gl_mem);
''', '''  } else if (USING_GLES2 (context) && _have_unpack_row_length (context)) {
    guint n_bytes = gst_gl_format_type_n_bytes (format, type);
    gsize row = (gsize) gl_mem->tex_width * n_bytes;
    gsize stride = GL_MEM_STRIDE (gl_mem);
    guint j;

    for (j = 8; j >= 1; j >>= 1)
      if (GST_ROUND_UP_N (row, j) == stride)
        break;
    if (j >= 1) {
      gl->PixelStorei (GL_PACK_ALIGNMENT, j);
    } else {
      /* no alignment gives this stride: read tightly packed rows and spread them out */
      guint8 *tmp = g_malloc (row * GL_MEM_HEIGHT (gl_mem));
      guint y;

      gl->PixelStorei (GL_PACK_ALIGNMENT, 1);
      _gst_gl_memory_start_log (gl_mem, "glReadPixels");
      gl->ReadPixels (0, 0, gl_mem->tex_width, GL_MEM_HEIGHT (gl_mem), format,
          type, tmp);
      _gst_gl_memory_end_log (gl_mem);
      for (y = 0; y < GL_MEM_HEIGHT (gl_mem); y++)
        memcpy ((guint8 *) write_pointer + y * stride, tmp + y * row, row);
      g_free (tmp);
      gl->PixelStorei (GL_PACK_ALIGNMENT, 4);
      gl->BindFramebuffer (GL_FRAMEBUFFER, 0);
      gl->DeleteFramebuffers (1, &fbo);
      return TRUE;
    }
  } else if (USING_GLES2 (context)) {
    gl->PixelStorei (GL_PACK_ALIGNMENT, gl_mem->unpack_length);
  }

  _gst_gl_memory_start_log (gl_mem, "glReadPixels");
  gl->ReadPixels (0, 0, gl_mem->tex_width, GL_MEM_HEIGHT (gl_mem), format,
      type, write_pointer);
  _gst_gl_memory_end_log (gl_mem);
''')
open(p, 'w').write(s)
print('patched')
