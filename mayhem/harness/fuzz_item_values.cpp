// Python-to-C value conversion: create items of every widget/value/drawing/plot type with arbitrary
// keyword values, then set_value / configure_item / get_value / get_item_configuration with arbitrary
// plain-data Python objects (ints, floats, strings, bytes, lists, tuples, dicts, None). This drives
// the mvPyUtils To*/ToPy* converters and each item's handleSpecificKeywordArgs/setPyValue/getPyValue.
// Fresh context per input; Python exceptions (rejected values) are cleared.
#include "dpg_items.h"

static const char* const kKeys[] = {
    "label", "default_value", "width", "height", "items", "min_value", "max_value", "format", "user_data",
    "pos", "indent", "show", "enabled", "source", "payload_type", "tracked", "track_offset", "filter_key",
    "color", "fill", "thickness", "p1", "p2", "p3", "p4", "pmin", "pmax", "center", "radius", "points",
    "text", "size", "x", "y", "values", "value", "uv_min", "uv_max", "tint_color", "border_color",
    "multiline", "hint", "decimal", "readonly", "password", "no_spaces", "step", "step_fast", "size_x",
    "num_items", "horizontal", "default_open", "no_close", "closable", "header_row", "resizable",
    "policy", "scrollY", "freeze_rows", "init_width_or_weight", "colormap", "scale_min", "scale_max",
    "bins", "bar_scale", "weight", "label_format", "rows", "cols", "row_ratios", "column_ratios",
    "category", "target", "default_value", "texture_tag", "format", "display_mode", "level", "style",
    "speed", "circle_count", "radius", "offset", "segments", "angle", "ticks", "lock_min", "lock_max",
    "invert", "log_scale", "time", "auto_fit", "no_gridlines", "location", "order", "drop_callback",
    "chars", "first_char", "last_char", "source_char", "target_char", "extension", "custom_text",
    "channel_count", "data", "parent", "before", "max_x", "max_y", "min_x", "min_y", "overlay",
    "histogram", "infinite", "segments", "query", "equal_aspects", "pan_button",
};

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
    dpg_embed_init();
    return 0;
}

static PyObject* random_kwargs(Reader& r, Pool& pool, int max)
{
    PyObject* kw = PyDict_New();
    int n = r.u8() % (max + 1);
    for (int i = 0; i < n; i++) {
        const char* key = pick(kKeys, r.u8());
        if (!strcmp(key, "parent") || !strcmp(key, "before") || !strcmp(key, "source") || !strcmp(key, "texture_tag"))
            kw_set(kw, key, pool.get(r));
        else
            kw_set(kw, key, make_obj(r));
    }
    return kw;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    Reader r{data, size};
    ContextScope ctx;
    Pool pool;
    // A window and a plot with both axes, so widgets and series have a valid parent to land in.
    PyObject* win = dpg_call("add_window");
    pool.add(win);
    if (win) {
        PyObject* kw = PyDict_New();
        kw_set(kw, "parent", (Py_INCREF(win), win));
        PyObject* plot = dpg_call("add_plot", nullptr, kw);
        Py_DECREF(kw);
        pool.add(plot);
        for (int axis = 0; plot && axis < 2; axis++) {
            PyObject* a = Py_BuildValue("(i)", axis);
            kw = PyDict_New();
            kw_set(kw, "parent", (Py_INCREF(plot), plot));
            PyObject* ax = dpg_call("add_plot_axis", a, kw);
            pool.add(ax);
            Py_XDECREF(ax); Py_DECREF(a); Py_DECREF(kw);
        }
        Py_XDECREF(plot);
    }
    Py_XDECREF(win);

    for (int step = 0; step < 48 && !r.empty(); step++) {
        uint8_t op = r.u8() % 8;
        switch (op) {
            case 0: case 1: { // create an item of any type with arbitrary keyword values
                const char* fn = (r.u8() & 3) ? pick(kWidgets, r.u8()) : pick(kContainers, r.u8());
                PyObject* kw = random_kwargs(r, pool, 4);
                if (!PyDict_GetItemString(kw, "parent")) kw_set(kw, "parent", pool.get(r));
                PyObject* id = dpg_call(fn, nullptr, kw);
                pool.add(id);
                Py_XDECREF(id);
                Py_DECREF(kw);
                break;
            }
            case 2: case 3: {
                PyObject* args = Py_BuildValue("(NN)", pool.get(r), make_obj(r));
                dpg_call_drop("set_value", args);
                Py_DECREF(args);
                break;
            }
            case 4: {
                PyObject* args = Py_BuildValue("(N)", pool.get(r));
                PyObject* kw = random_kwargs(r, pool, 3);
                dpg_call_drop("configure_item", args, kw);
                Py_DECREF(args); Py_DECREF(kw);
                break;
            }
            case 5: {
                static const char* const kGet[] = {"get_value", "get_item_configuration", "get_item_state", "get_item_info"};
                PyObject* args = Py_BuildValue("(N)", pool.get(r));
                PyObject* v = dpg_call(kGet[r.u8() % 4], args);
                if (v) { PyObject* rep = PyObject_Repr(v); if (!rep) PyErr_Clear(); Py_XDECREF(rep); }
                Py_XDECREF(v);
                Py_DECREF(args);
                break;
            }
            case 6: {
                PyObject* ids = PyList_New(0);
                for (int i = r.u8() % 4; i >= 0; i--) { PyObject* o = pool.get(r); PyList_Append(ids, o); Py_DECREF(o); }
                PyObject* args = Py_BuildValue("(N)", ids);
                PyObject* v = dpg_call("get_values", args);
                Py_XDECREF(v);
                Py_DECREF(args);
                break;
            }
            case 7: {
                PyObject* args = Py_BuildValue("(N)", pool.get(r));
                PyObject* kw = PyDict_New();
                kw_set(kw, "children_only", PyBool_FromLong(r.u8() & 1));
                dpg_call_drop("delete_item", args, kw);
                Py_DECREF(args); Py_DECREF(kw);
                break;
            }
        }
    }
    return 0;
}
