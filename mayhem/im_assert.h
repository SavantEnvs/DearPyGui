/* Force-included (-include) into every fuzz-build object (DearPyGui src/, imgui, implot, imnodes,
 * ImGuiFileDialog, harnesses). The fuzz build passes -DNDEBUG so that plain assert(false && ...)
 * lines just before DearPyGui's error returns don't abort on rejected API calls; this keeps every
 * IM_ASSERT live anyway. imgui.h only defines IM_ASSERT when it is not already defined, so this wins.
 * The handler (mayhem/im_assert.cc) aborts unless a Python exception is already pending: DearPyGui's
 * user-error IM_ASSERTs all follow mvThrowPythonError (PyErr_Format), invariants and third-party
 * asserts do not. stb_image/stb_image_write (instantiated in src/mvUtilities_linux.cpp) fall back to
 * plain assert() unless STBI_ASSERT/STBIW_ASSERT are predefined, which -DNDEBUG would compile out, so
 * they are routed to the same handler here (stb only uses its fallback under #ifndef).
 * Plain C header: gl3w.c is compiled with it too. */
#ifndef MAYHEM_IM_ASSERT_H
#define MAYHEM_IM_ASSERT_H
#ifdef __cplusplus
extern "C"
#endif
void mayhem_im_assert_failed(const char* expr, const char* file, int line);
#define IM_ASSERT(_EXPR) ((_EXPR) ? (void)0 : mayhem_im_assert_failed(#_EXPR, __FILE__, __LINE__))
#define STBI_ASSERT(x) IM_ASSERT(x)
#define STBIW_ASSERT(x) IM_ASSERT(x)
#endif
