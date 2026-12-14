// Self-test runner for mayhem/test.sh: embeds CPython with the statically linked `_dearpygui` (built
// with normal flags), exposes it as `dearpygui._dearpygui`, and runs upstream's unittest suite
// (testing/simple_tests.py) through the real `dearpygui.dearpygui` wrapper.
// Usage: dpg_selftest <repo root>. Prints unittest's verbose report and a final
// "SELFTEST ran=<n> failures=<f> errors=<e> skipped=<s>" line; exits 0 iff the suite passed.
#include "dpg_embed.h"

int main(int argc, char** argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <repo root>\n", argv[0]); return 2; }
    dpg_embed_init();
    PyObject* globals = PyDict_New();
    PyDict_SetItemString(globals, "__builtins__", PyEval_GetBuiltins());
    PyDict_SetItemString(globals, "ROOT", PyUnicode_FromString(argv[1]));
    const char* code =
        "import sys, os, unittest, importlib\n"
        "sys.path.insert(0, ROOT)\n"
        "sys.path.insert(0, os.path.join(ROOT, 'testing'))\n"
        "import _dearpygui, dearpygui\n"
        "sys.modules['dearpygui._dearpygui'] = _dearpygui\n"
        "dearpygui._dearpygui = _dearpygui\n"
        "import simple_tests\n"
        "suite = unittest.defaultTestLoader.loadTestsFromModule(simple_tests)\n"
        "res = unittest.TextTestRunner(stream=sys.stdout, verbosity=2).run(suite)\n"
        "print('SELFTEST ran=%d failures=%d errors=%d skipped=%d' % (res.testsRun, len(res.failures), len(res.errors), len(res.skipped)))\n"
        "ok = res.wasSuccessful()\n"
        "sys.stdout.flush()\n";
    PyObject* r = PyRun_String(code, Py_file_input, globals, globals);
    if (!r) { PyErr_Print(); return 1; }
    Py_DECREF(r);
    int ok = PyObject_IsTrue(PyDict_GetItemString(globals, "ok"));
    fflush(stdout);
    return ok ? 0 : 1;
}
