// dpg.load_image(file): DearPyGui's image loader (stb_image: PNG/JPEG/BMP/GIF/PSD/TGA/HDR/PIC/PNM)
// and the mvBuffer it returns. The input is the image file; it is written to a scratch file under
// $TMPDIR and handed to the public Python API exactly as a user script would.
#include "dpg_embed.h"
#include "mvCustomTypes.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static std::string g_path;

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
    dpg_embed_init();
    const char* tmp = getenv("TMPDIR");
    std::string tmpl = std::string(tmp && *tmp ? tmp : "/tmp") + "/dpg_load_image_XXXXXX";
    std::vector<char> buf(tmpl.begin(), tmpl.end());
    buf.push_back('\0');
    int fd = mkstemp(buf.data());
    if (fd < 0) { perror("mkstemp"); abort(); }
    close(fd);
    g_path = buf.data();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    FILE* f = fopen(g_path.c_str(), "wb");
    if (!f) abort();
    if (size) fwrite(data, 1, size, f);
    fclose(f);

    // gamma / gamma_scale_factor are left at their documented defaults (1.0) on every call: they set
    // stb_image's process-global conversion state, so a fixed value keeps inputs independent.
    PyObject* args = Py_BuildValue("(s)", g_path.c_str());
    PyObject* r = dpg_call("load_image", args);
    Py_DECREF(args);
    if (r && PyTuple_Check(r) && PyTuple_GET_SIZE(r) == 4) {
        // Read the returned mvBuffer through the sequence protocol, as a script would.
        PyObject* buffer = PyTuple_GET_ITEM(r, 3);
        Py_ssize_t len = PySequence_Size(buffer);
        if (len < 0) PyErr_Clear();
        double sum = 0;
        for (Py_ssize_t i : { (Py_ssize_t)0, len / 2, len - 1 }) {
            if (i < 0 || i >= len) continue;
            PyObject* v = PySequence_GetItem(buffer, i);
            if (!v) { PyErr_Clear(); continue; }
            sum += PyFloat_AsDouble(v);
            if (PyErr_Occurred()) PyErr_Clear();
            Py_DECREF(v);
        }
        (void)sum;
        // Known upstream defect, handled here so the decoder stays fuzzable: load_image hands
        // stbi_loadf's malloc()ed pixels to the mvBuffer, whose dealloc (deallocate_mvBuffer,
        // mvCustomTypes.cpp) frees them with delete[] -> ASan alloc-dealloc-mismatch on EVERY
        // successfully decoded image. Release them with the matching free() first.
        if (!strcmp(Py_TYPE(buffer)->tp_name, "_dearpygui.mvBuffer")) {
            PymvBuffer* b = (PymvBuffer*)buffer;
            free(b->arr.data);
            b->arr.data = nullptr;
            b->arr.length = 0;
        }
    }
    Py_XDECREF(r);
    return 0;
}
