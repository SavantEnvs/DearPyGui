// IM_ASSERT handler for the fuzz build (see mayhem/im_assert.h). A failed IM_ASSERT aborts, so
// Mayhem reports it as an assertion failure at the faulting line. The one exception: the calling
// thread holds the GIL and a Python exception is already set, i.e. DearPyGui has just reported a
// user error through mvThrowPythonError and the IM_ASSERT only marks that error path.
#include <Python.h>
#include <cstdio>
#include <cstdlib>

extern "C" void mayhem_im_assert_failed(const char* expr, const char* file, int line)
{
    if (Py_IsInitialized() && PyGILState_Check() && PyErr_Occurred())
        return;
    std::fprintf(stderr, "%s:%d: IM_ASSERT(%s) failed\n", file, line, expr);
    std::fflush(stderr);
    std::abort();
}
