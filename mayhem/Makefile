# Compiles DearPyGui's Linux sources (src/ + bundled thirdparty + the pinned imgui/implot from
# /opt/toolchains/deps) into $(OUT)/libdpg.a with $(FLAGS). Used twice by build.sh: once sanitized for
# the fuzz targets, once with normal flags for the self-test runner. Header deps tracked via -MMD.
SRC        ?= /mayhem
OUT        ?= $(SRC)/mayhem/out/fuzz
FLAGS      ?=
IMGUI      ?= $(DPG_IMGUI_DIR)
IMPLOT     ?= $(DPG_IMPLOT_DIR)
GLFW       ?= $(DPG_GLFW_DIR)
AR         ?= ar
PYINC      := $(shell python3-config --includes)

S := $(SRC)/src
T := $(SRC)/thirdparty
DPG_SRCS := mvContext mvMath mvProfiler dearpygui mvUtilities_linux mvViewport_linux mvGraphics_linux \
  mvPyUtils mvCustomTypes mvBasicWidgets mvTables mvThemes mvNodes mvDrawings mvGlobalHandlers \
  mvItemHandlers mvValues mvTextureItems mvFontItems mvColors mvPlotting mvContainers mvCallbackRegistry \
  mvLoadingIndicatorCustom mvFontManager mvToolManager mvToolWindow mvAboutWindow mvDocWindow \
  mvMetricsWindow mvStackWindow mvStyleWindow mvDebugWindow mvLayoutWindow mvAppItemState mvAppItem \
  mvItemRegistry mvDatePicker mvTimePicker mvSlider3D mvLoadingIndicator mvFileDialog mvFileExtension
CXX_SRCS := $(addprefix $(S)/,$(addsuffix .cpp,$(DPG_SRCS))) \
  $(T)/imnodes/imnodes.cpp $(T)/ImGuiFileDialog/ImGuiFileDialog.cpp \
  $(IMPLOT)/implot.cpp $(IMPLOT)/implot_items.cpp $(IMPLOT)/implot_demo.cpp \
  $(IMGUI)/misc/cpp/imgui_stdlib.cpp $(IMGUI)/imgui.cpp $(IMGUI)/imgui_demo.cpp $(IMGUI)/imgui_draw.cpp \
  $(IMGUI)/imgui_widgets.cpp $(IMGUI)/imgui_tables.cpp $(IMGUI)/backends/imgui_impl_glfw.cpp \
  $(IMGUI)/backends/imgui_impl_opengl3.cpp
C_SRCS := $(T)/gl3w/GL/gl3w.c

DEFS := -DIMGUI_USER_CONFIG='"mvImGuiConfig_linux.h"' -DMV_PLATFORM='"linux"' \
  -DCUSTOM_IMGUIFILEDIALOG_CONFIG='"ImGuiFileDialogConfigUnix.h"' -DLINUX -DUNIX \
  -DIMGUI_IMPL_OPENGL_LOADER_GL3W -DMV_DPG_MAJOR_VERSION=1 -DMV_DPG_MINOR_VERSION=0 \
  -DMV_SANDBOX_VERSION='"master"' -DMVDIST_ONLY
INCS := -I$(S) -I$(IMPLOT) -I$(T)/stb -I$(T)/imnodes -I$(T)/ImGuiFileDialog -I$(GLFW)/include \
  -I$(IMGUI) -I$(T)/gl3w -I$(IMGUI)/backends $(PYINC)

OBJS := $(patsubst %,$(OUT)/obj/%.o,$(notdir $(basename $(CXX_SRCS) $(C_SRCS))))

all: $(OUT)/libdpg.a

define CXXRULE
$(OUT)/obj/$(notdir $(basename $(1))).o: $(1)
	@mkdir -p $$(dir $$@)
	$$(CXX) -std=c++17 -fPIC -fwrapv $$(FLAGS) $$(DEFS) $$(INCS) -MMD -MP -c $$< -o $$@
endef
define CRULE
$(OUT)/obj/$(notdir $(basename $(1))).o: $(1)
	@mkdir -p $$(dir $$@)
	$$(CC) -fPIC $$(FLAGS) $$(DEFS) $$(INCS) -MMD -MP -c $$< -o $$@
endef
$(foreach s,$(CXX_SRCS),$(eval $(call CXXRULE,$(s))))
$(foreach s,$(C_SRCS),$(eval $(call CRULE,$(s))))

$(OUT)/libdpg.a: $(OBJS)
	$(AR) rcs $@.tmp $^ && mv -f $@.tmp $@

-include $(OBJS:.o=.d)
.PHONY: all
