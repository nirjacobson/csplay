cmake_minimum_required(VERSION 3.5)

# Link the static MSVC runtime (/MT, or /MTd for Debug) to match the static
# libraries. The policy must be set before project() for this to take effect.
if (POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(csplay VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -DNODEBUG")

if (LINUX)
    include_directories("/usr/include/glib-2.0")
    include_directories("/usr/include/glibmm-2.68")
    include_directories("/usr/include/sigc++-3.0")
    include_directories("/usr/lib64/glib-2.0/include")
    include_directories("/usr/lib64/glibmm-2.68/include")
    include_directories("/usr/lib64/sigc++-3.0/include")
endif()
include_directories(${CMAKE_SOURCE_DIR})

set(PROJECT_SOURCES
    formats/gd3.cpp
    formats/vgm.cpp
    main.cpp
    chromasound/emu/Vgm_Emu.cc
    chromasound/emu/Blip_Buffer.cc
    chromasound/emu/Gme_File.cc
    chromasound/emu/Classic_Emu.cc
    chromasound/emu/Sms_Apu.cc
    chromasound/emu/Data_Reader.cc
    chromasound/emu/Ym2413_Emu.cc
    chromasound/emu/Multi_Buffer.cc
    chromasound/emu/Effects_Buffer.cc
    chromasound/emu/Dual_Resampler.cc
    chromasound/emu/gme.cc
    chromasound/emu/Vgm_Emu_Impl.cc
    chromasound/emu/Ay_Apu.cc
    chromasound/emu/Ym2612_Emu.cc
    chromasound/emu/Fir_Resampler.cc
    chromasound/emu/M3u_Playlist.cc
    chromasound/emu/Music_Emu.cc
    chromasound/chromasound_dual.cpp
    chromasound/chromasound_standin.cpp
    chromasound/chromasound_emu.cpp
)

# The Chromasound Direct HAT uses the Linux GPIO and SPI interfaces
if (LINUX)
    list(APPEND PROJECT_SOURCES
        static_compat.cpp
        chromasound/chromasound_direct.cpp
        chromasound/direct/gpio.cpp
        chromasound/direct/vgmplayer.cpp
        chromasound/direct/spi.cpp
    )
endif()

add_library(asound-static STATIC IMPORTED)
add_library(sigc-3.0-static STATIC IMPORTED)
add_library(ffi-static STATIC IMPORTED)
add_library(glib-2.0-static STATIC IMPORTED)
add_library(glibmm-2.68-static STATIC IMPORTED)
add_library(gobject-2.0-static STATIC IMPORTED)
add_library(pcre2-static STATIC IMPORTED)
add_library(portaudio-static STATIC IMPORTED)
add_library(z-static STATIC IMPORTED)
if (LINUX)
    set_target_properties(sigc-3.0-static PROPERTIES
            IMPORTED_LOCATION "/usr/lib64/libsigc-3.0.a" # or .lib on Windows
            INTERFACE_INCLUDE_DIRECTORIES "/usr/include/sigc++-3.0"
    )

    set_target_properties(glib-2.0-static PROPERTIES
        IMPORTED_LOCATION "/usr/lib64/libglib-2.0.a" # or .lib on Windows
        INTERFACE_INCLUDE_DIRECTORIES "/usr/include/glib-2.0"
    )

    set_target_properties(glibmm-2.68-static PROPERTIES
            IMPORTED_LOCATION "/usr/lib64/libglibmm-2.68.a" # or .lib on Windows
            INTERFACE_INCLUDE_DIRECTORIES "/usr/include/glibmm-2.68"
    )

    set_target_properties(gobject-2.0-static PROPERTIES
        IMPORTED_LOCATION "/usr/lib64/libgobject-2.0.a" # or .lib on Windows
        INTERFACE_INCLUDE_DIRECTORIES "/usr/include/glibmm-2.68"
    )

    set_target_properties(pcre2-static PROPERTIES
            IMPORTED_LOCATION "/usr/lib64/libpcre2-8.a" # or .lib on Windows
            INTERFACE_INCLUDE_DIRECTORIES "/usr/include"
    )

    set_target_properties(portaudio-static PROPERTIES
            IMPORTED_LOCATION "/usr/lib64/libportaudio.a" # or .lib on Windows
            INTERFACE_INCLUDE_DIRECTORIES "/usr/include"
    )

    set_target_properties(z-static PROPERTIES
            IMPORTED_LOCATION "/usr/lib64/libz.a" # or .lib on Windows
            INTERFACE_INCLUDE_DIRECTORIES "/usr/include"
    )

    set_target_properties(ffi-static PROPERTIES
            IMPORTED_LOCATION "/usr/lib64/libffi.a" # or .lib on Windows
            INTERFACE_INCLUDE_DIRECTORIES "/usr/include"
    )

    set_target_properties(asound-static PROPERTIES
            IMPORTED_LOCATION "/usr/lib64/libasound.a" # or .lib on Windows
            INTERFACE_INCLUDE_DIRECTORIES "/usr/include/alsa"
    )
endif()

add_executable(csplay
    ${PROJECT_SOURCES}
)

if (LINUX)
    target_link_libraries(csplay PRIVATE
        # GLib must come first and whole: static constructors run in link order,
        # and GObject and glibmm need GLib to be initialized already
        -Wl,--whole-archive glib-2.0-static -Wl,--no-whole-archive
        glibmm-2.68-static
        gobject-2.0-static
        ffi-static
        sigc-3.0-static
        pcre2-static
        portaudio-static
        asound-static
        z-static
        pthread m ${CMAKE_DL_LIBS})

    target_link_options(csplay PRIVATE -static-libstdc++ -static-libgcc -static
        # see static_compat.cpp
        -Wl,--wrap=dlopen,--wrap=dlinfo
        -Wl,--wrap=getgrnam_r,--wrap=getpwnam_r,--wrap=getpwuid_r,--wrap=getpwuid)
elseif (MSVC)
    # glibmm needs /vd2 for its virtual inheritance
    target_compile_options(csplay PRIVATE /vd2 /utf-8)
    target_compile_definitions(csplay PRIVATE GLIB_STATIC_COMPILATION GOBJECT_STATIC_COMPILATION)

    target_link_libraries(csplay PRIVATE
        glibmm-2.68-static
        gobject-2.0-static
        glib-2.0-static
        ffi-static
        sigc-3.0-static
        pcre2-static
        portaudio-static
        z-static
        # Windows libraries used by GLib and PortAudio
        advapi32 dnsapi iphlpapi ole32 setupapi shell32 shlwapi user32 uuid winmm ws2_32)
endif()

include(GNUInstallDirs)
install(TARGETS csplay
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
