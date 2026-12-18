# N8schicht-Vocoder: software AMBE+2 half-rate (DMR), from N8 Crosslink third_party/n8schicht-vocoder
# (fork of the DroidStar mbe codec, GPL-3.0-or-later). The firmware uses the decoder only (SDR app: DMR voice);
# unused encoder parts are dropped by the linker. C API: src/ambe2.h.
file(GLOB N8VOC_SRCS "${CMAKE_CURRENT_LIST_DIR}/src/*.cc")
file(READ "${CMAKE_CURRENT_LIST_DIR}/VERSION" N8VOC_VERSION)
string(STRIP "${N8VOC_VERSION}" N8VOC_VERSION)
idf_component_register(
    SRCS ${N8VOC_SRCS}
    INCLUDE_DIRS "src"
)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu++17 -O2 -w -fno-exceptions -fno-rtti
    "-DN8X_AMBE2_VERSION=\"N8schicht-Vocoder ${N8VOC_VERSION}\"")
