// Item-type tables shared by the item-registry harnesses (all public `_dearpygui.add_*` commands).
#pragma once
#include "dpg_embed.h"

static const char* const kContainers[] = {
    "add_window", "add_group", "add_child_window", "add_tab_bar", "add_tab", "add_collapsing_header",
    "add_tree_node", "add_menu_bar", "add_menu", "add_table", "add_table_row", "add_table_cell",
    "add_plot", "add_subplots", "add_plot_axis", "add_node_editor", "add_node", "add_node_attribute",
    "add_drawlist", "add_draw_layer", "add_draw_node", "add_viewport_drawlist", "add_value_registry",
    "add_texture_registry", "add_theme", "add_theme_component", "add_handler_registry",
    "add_item_handler_registry", "add_font_registry", "add_stage", "add_filter_set", "add_clipper",
    "add_tooltip", "add_popup", "add_template_registry", "add_colormap_registry", "add_drag_payload",
    "add_viewport_menu_bar", "add_file_dialog", "add_window",
};
static const char* const kWidgets[] = {
    "add_button", "add_text", "add_input_text", "add_input_int", "add_input_float", "add_input_floatx",
    "add_slider_float", "add_slider_int", "add_slider_floatx", "add_drag_float", "add_drag_intx",
    "add_checkbox", "add_combo", "add_listbox", "add_radio_button", "add_selectable", "add_color_edit",
    "add_color_picker", "add_color_button", "add_progress_bar", "add_separator", "add_spacer",
    "add_menu_item", "add_date_picker", "add_time_picker", "add_knob_float", "add_3d_slider",
    "add_loading_indicator", "add_simple_plot", "add_table_column", "add_line_series",
    "add_scatter_series", "add_bar_series", "add_shade_series", "add_pie_series", "add_heat_series",
    "add_histogram_series", "add_stem_series", "add_stair_series", "add_error_series", "add_text_point",
    "add_plot_legend", "add_drag_line", "add_drag_point", "add_plot_annotation", "add_draw_line",
    "add_draw_circle", "add_draw_rectangle", "add_draw_polyline", "add_draw_polygon", "add_draw_text",
    "add_draw_bezier_cubic", "add_draw_arrow", "add_theme_color", "add_theme_style",
    "add_item_clicked_handler", "add_item_hover_handler", "add_key_press_handler",
    "add_mouse_click_handler", "add_int_value", "add_float_value", "add_string_value",
    "add_float4_value", "add_float_vect_value", "add_series_value", "add_color_value", "add_bool_value",
    "add_colormap", "add_colormap_scale", "add_colormap_button", "add_colormap_slider",
    "add_static_texture", "add_dynamic_texture", "add_raw_texture", "add_image", "add_image_button",
    "add_font", "add_font_range", "add_font_chars", "add_node_link", "add_file_extension",
    "add_tab_button", "add_custom_series", "add_char_remap", "add_input_intx", "add_drag_floatx",
};
template <size_t N> static const char* pick(const char* const (&tab)[N], uint8_t b) { return tab[b % N]; }

// Pool of item ids/aliases created so far in this input (strong refs).
struct Pool {
    std::vector<PyObject*> ids;
    ~Pool() { for (auto* o : ids) Py_DECREF(o); }
    void add(PyObject* o) { if (o && ids.size() < 64) { Py_INCREF(o); ids.push_back(o); } }
    // Returns a new reference: one of the known ids, or a raw integer (possibly an unknown id).
    PyObject* get(Reader& r) {
        uint8_t b = r.u8();
        if (ids.empty() || b >= 0xF0) return PyLong_FromLong((long)(b & 0x0F));
        PyObject* o = ids[b % ids.size()];
        Py_INCREF(o);
        return o;
    }
};

static void kw_set(PyObject* kw, const char* key, PyObject* v)
{
    if (v) { PyDict_SetItemString(kw, key, v); Py_DECREF(v); }
}

// Fresh context per input. destroy_context frees GContext and the item registry but NOT the
// thread_local mvItemRegistry::threadContext (mvItemRegistry.h): its container stack holds
// shared_ptr<mvAppItem>s, and only setup_dearpygui (never called here) clears it. So the container
// stack is emptied through the public API both right after create_context (nothing an earlier input
// pushed can become a parent here) and right before destroy_context (the items it holds are released
// while their context still exists, not at thread exit). capturedItem/captureCallback stay empty:
// capture_next_item is not in any op set. lastItemAdded/lastContainerAdded/lastRootAdded are plain
// uuids with no public reset; they are only ever returned by last_item/last_container/last_root,
// whose results the harness drops, so they cannot steer a later input.
struct ContextScope {
    ContextScope() { dpg_call_drop("create_context"); dpg_call_drop("empty_container_stack"); }
    ~ContextScope()
    {
        dpg_call_drop("empty_container_stack");
        dpg_call_drop("destroy_context");
        if (PyErr_Occurred()) PyErr_Clear();
    }
};
