// Shared helpers for the DearPyGui harnesses: embed CPython, register the statically linked
// `_dearpygui` extension module (as upstream's sandbox/main_linux.cpp does) and call its public
// Python API. Nothing here touches a display: the targets run DearPyGui headless (no viewport).
#pragma once
#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <string>
#include <vector>

PyMODINIT_FUNC PyInit__dearpygui(void);

static PyObject* g_dpg = nullptr;

static void dpg_embed_init()
{
    if (g_dpg) return;
    PyImport_AppendInittab("_dearpygui", &PyInit__dearpygui);
    PyConfig config;
    PyConfig_InitIsolatedConfig(&config);
    config.site_import = 0;
    config.write_bytecode = 0;
    config.install_signal_handlers = 0; // libFuzzer/sanitizers own the signals
    Py_InitializeFromConfig(&config);
    PyConfig_Clear(&config);
    g_dpg = PyImport_ImportModule("_dearpygui");
    if (!g_dpg) { PyErr_Print(); abort(); }
}

// Calls _dearpygui.<name>(*args, **kwargs); steals nothing. Returns a new reference or nullptr
// (a Python exception, i.e. DearPyGui rejected the call, is cleared: that's the API's normal answer).
static PyObject* dpg_call(const char* name, PyObject* args = nullptr, PyObject* kwargs = nullptr)
{
    PyObject* fn = PyObject_GetAttrString(g_dpg, name);
    if (!fn) { PyErr_Clear(); return nullptr; }
    PyObject* empty = nullptr;
    if (!args) args = empty = PyTuple_New(0);
    PyObject* r = PyObject_Call(fn, args, kwargs);
    Py_XDECREF(empty);
    Py_DECREF(fn);
    if (!r) PyErr_Clear();
    return r;
}

static void dpg_call_drop(const char* name, PyObject* args = nullptr, PyObject* kwargs = nullptr)
{
    PyObject* r = dpg_call(name, args, kwargs);
    Py_XDECREF(r);
}

// A tiny byte reader over the fuzz input.
struct Reader {
    const uint8_t* p; size_t n;
    bool empty() const { return n == 0; }
    uint8_t u8() { if (!n) return 0; uint8_t v = *p; p++; n--; return v; }
    uint16_t u16() { return (uint16_t)(u8() | (u8() << 8)); }
    int32_t i32() { uint32_t v = u16(); v |= (uint32_t)u16() << 16; return (int32_t)v; }
    // Mostly in-range values, so the fuzzer spends its time past the converters (mvPyUtils ToInt
    // etc.); out-of-int-range extremes (+-1e30) stay reachable, at 2 in 32.
    double f64() {
        switch (u8() % 32) {
            case 0: case 1: case 2: return 0.0;
            case 3: case 4: return -1.0;
            case 5: return 1e30;
            case 6: return -1e30;
            case 7: case 8: case 9: case 10: return (double)i32() / 7.0;
            default: return (double)(int16_t)u16() / 3.0;
        }
    }
    std::string str(size_t maxlen = 24) {
        size_t len = u8() % (maxlen + 1);
        std::string s;
        for (size_t i = 0; i < len && n; i++) s.push_back((char)u8());
        return s;
    }
};

// Builds an arbitrary (bounded) Python object out of plain data types: what a user can pass to any
// DearPyGui argument. No callables, so no Python code is ever run from the input.
static PyObject* make_obj(Reader& r, int depth = 0)
{
    uint8_t k = r.u8() % (depth >= 3 ? 7 : 11);
    switch (k) {
        case 0: Py_RETURN_NONE;
        case 1: return PyBool_FromLong(r.u8() & 1);
        case 2: return PyLong_FromLong((long)r.i32());
        case 3: return PyLong_FromLong((long)(int8_t)r.u8());
        case 4: return PyFloat_FromDouble(r.f64());
        case 5: { std::string s = r.str(); PyObject* o = PyUnicode_DecodeUTF8(s.data(), s.size(), "replace"); if (!o) { PyErr_Clear(); Py_RETURN_NONE; } return o; }
        case 6: { std::string s = r.str(); return PyBytes_FromStringAndSize(s.data(), s.size()); }
        case 7: case 8: {
            size_t len = r.u8() % 9;
            PyObject* l = k == 7 ? PyList_New(len) : PyTuple_New(len);
            for (size_t i = 0; i < len; i++) {
                PyObject* e = make_obj(r, depth + 1);
                if (k == 7) PyList_SET_ITEM(l, i, e); else PyTuple_SET_ITEM(l, i, e);
            }
            return l;
        }
        case 9: {
            size_t len = r.u8() % 9; // a flat numeric list, the common shape for colors/points/series
            PyObject* l = PyList_New(len);
            for (size_t i = 0; i < len; i++) PyList_SET_ITEM(l, i, PyFloat_FromDouble(r.f64()));
            return l;
        }
        default: {
            PyObject* d = PyDict_New();
            size_t len = r.u8() % 4;
            for (size_t i = 0; i < len; i++) {
                PyObject* key = make_obj(r, 3);
                PyObject* v = make_obj(r, depth + 1);
                if (PyDict_SetItem(d, key, v) < 0) PyErr_Clear();
                Py_DECREF(key); Py_DECREF(v);
            }
            return d;
        }
    }
}
