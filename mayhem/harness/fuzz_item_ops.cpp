// Item-registry operation sequences through DearPyGui's public Python API: creating containers and
// widgets, the container stack (push/pop/top/empty), delete_item, move_item(_up/_down),
// reorder_items, aliases, configure/get and theme/handler binding (mvItemRegistry.cpp,
// mvAppItem.cpp, mvContainers.cpp, ...). Each input byte stream decodes to a list of allow-listed
// API calls over a pool of the item ids it created; a fresh context is created and destroyed per
// input. Python exceptions (DearPyGui rejecting a call) are cleared and the sequence continues.
// setup_dearpygui is deliberately not in the op set: it starts the callback thread, and
// destroy_context then blocks forever joining it in this headless embedding (a hang on every input).
#include "dpg_items.h"

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
    dpg_embed_init();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    Reader r{data, size};
    ContextScope ctx;
    Pool pool;
    for (int step = 0; step < 96 && !r.empty(); step++) {
        uint8_t op = r.u8() % 20;
        PyObject* kw = PyDict_New();
        PyObject* args = nullptr;
        const char* fn = nullptr;
        switch (op) {
            case 0: case 1: case 2: { // add a container / widget, optionally with an explicit parent
                fn = op == 0 ? pick(kContainers, r.u8()) : pick(kWidgets, r.u8());
                uint8_t flags = r.u8();
                if (flags & 1) kw_set(kw, "parent", pool.get(r));
                if (flags & 2) kw_set(kw, "before", pool.get(r));
                if (flags & 4) { std::string s = r.str(8); kw_set(kw, "tag", PyUnicode_DecodeUTF8(s.data(), s.size(), "replace")); }
                if (flags & 8) kw_set(kw, "show", PyBool_FromLong(0));
                PyObject* id = dpg_call(fn, nullptr, kw);
                pool.add(id);
                Py_XDECREF(id);
                fn = nullptr;
                break;
            }
            case 3: fn = "push_container_stack"; args = Py_BuildValue("(N)", pool.get(r)); break;
            case 4: fn = "pop_container_stack"; break;
            case 5: fn = "top_container_stack"; break;
            case 6: fn = "empty_container_stack"; break;
            case 7: fn = "delete_item"; args = Py_BuildValue("(N)", pool.get(r));
                    kw_set(kw, "children_only", PyBool_FromLong(r.u8() & 1));
                    kw_set(kw, "slot", PyLong_FromLong((long)(r.u8() % 6) - 1)); break;
            case 8: fn = "move_item"; args = Py_BuildValue("(N)", pool.get(r));
                    kw_set(kw, "parent", pool.get(r));
                    if (r.u8() & 1) kw_set(kw, "before", pool.get(r)); break;
            case 9: fn = (r.u8() & 1) ? "move_item_up" : "move_item_down"; args = Py_BuildValue("(N)", pool.get(r)); break;
            case 10: {
                fn = "reorder_items";
                PyObject* container = pool.get(r);
                long slot = r.u8() % 4;
                size_t len = r.u8() % 8;
                PyObject* order = PyList_New(len);
                for (size_t i = 0; i < len; i++) PyList_SET_ITEM(order, i, pool.get(r));
                args = Py_BuildValue("(NlN)", container, slot, order);
                break;
            }
            case 11: { // aliases
                std::string s = r.str(8);
                PyObject* alias = PyUnicode_DecodeUTF8(s.data(), s.size(), "replace");
                static const char* const kAlias[] = {"set_item_alias", "add_alias", "remove_alias", "does_alias_exist", "get_alias_id", "get_item_alias"};
                fn = kAlias[r.u8() % 6];
                if (!strcmp(fn, "set_item_alias") || !strcmp(fn, "add_alias")) {
                    PyObject* id = pool.get(r);
                    args = !strcmp(fn, "add_alias") ? Py_BuildValue("(NN)", alias, id) : Py_BuildValue("(NN)", id, alias);
                } else if (!strcmp(fn, "get_item_alias")) {
                    Py_XDECREF(alias);
                    args = Py_BuildValue("(N)", pool.get(r));
                } else {
                    args = Py_BuildValue("(N)", alias);
                    pool.add(PyTuple_GET_ITEM(args, 0));
                }
                break;
            }
            case 12: {
                fn = "configure_item"; args = Py_BuildValue("(N)", pool.get(r));
                uint8_t f = r.u8();
                if (f & 1) kw_set(kw, "show", PyBool_FromLong(r.u8() & 1));
                if (f & 2) kw_set(kw, "enabled", PyBool_FromLong(r.u8() & 1));
                if (f & 4) { std::string s = r.str(); kw_set(kw, "label", PyUnicode_DecodeUTF8(s.data(), s.size(), "replace")); }
                if (f & 8) kw_set(kw, "width", PyLong_FromLong((long)(int16_t)r.u16()));
                if (f & 16) kw_set(kw, "height", PyLong_FromLong((long)(int16_t)r.u16()));
                if (f & 32) kw_set(kw, "indent", PyLong_FromLong((long)(int8_t)r.u8()));
                if (f & 64) kw_set(kw, "source", pool.get(r));
                break;
            }
            case 13: {
                static const char* const kGet[] = {"get_item_info", "get_item_configuration", "get_item_state",
                    "get_item_children", "get_value", "does_item_exist", "get_item_types", "get_all_items",
                    "get_item_slot", "get_item_parent", "get_aliases", "last_item", "last_container", "last_root"};
                fn = kGet[r.u8() % 14];
                if (!strncmp(fn, "get_item", 8) || !strcmp(fn, "get_value") || !strcmp(fn, "does_item_exist"))
                    args = Py_BuildValue("(N)", pool.get(r));
                break;
            }
            case 14: fn = "set_value"; args = Py_BuildValue("(NN)", pool.get(r), PyLong_FromLong((long)r.i32())); break;
            case 15: {
                static const char* const kBind[] = {"bind_item_theme", "bind_item_handler_registry", "bind_item_font",
                    "bind_colormap", "set_item_children", "bind_template_registry"};
                uint8_t b = r.u8() % 6;
                fn = kBind[b];
                if (b == 4) args = Py_BuildValue("(NNN)", pool.get(r), pool.get(r), PyLong_FromLong(r.u8() % 4));
                else if (b == 5) args = Py_BuildValue("(N)", pool.get(r));
                else args = Py_BuildValue("(NN)", pool.get(r), pool.get(r));
                break;
            }
            case 16: {
                static const char* const kOne[] = {"bind_theme", "set_primary_window", "unstage", "focus_item",
                    "show_item_debug", "reset_pos", "get_item_rect_size", "is_item_hovered"};
                fn = kOne[r.u8() % 8];
                if (!strcmp(fn, "set_primary_window")) args = Py_BuildValue("(NO)", pool.get(r), (r.u8() & 1) ? Py_True : Py_False);
                else args = Py_BuildValue("(N)", pool.get(r));
                break;
            }
            case 17: fn = "set_item_user_data"; args = Py_BuildValue("(NN)", pool.get(r), make_obj(r)); break;
            case 18: fn = "get_item_user_data"; args = Py_BuildValue("(N)", pool.get(r)); break;
            case 19: fn = "is_dearpygui_running"; break;
        }
        if (fn) dpg_call_drop(fn, args, kw);
        Py_XDECREF(args);
        Py_DECREF(kw);
    }
    return 0;
}
