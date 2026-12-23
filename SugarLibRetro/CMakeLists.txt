cmake_minimum_required(VERSION 3.16)

# Machine files (CONF), ROMs and Plus system cartridges, built into the core : at the first start, they are
# written into <RetroArch system directory>/Sugarbox, where CPCCore reads them (see Resources.cpp).
set(RESOURCES_ROOT ${PROJECT_SOURCE_DIR}/resources)
file(GLOB_RECURSE RESOURCE_FILES CONFIGURE_DEPENDS ${RESOURCES_ROOT}/*)
set(RESOURCES_CPP ${CMAKE_CURRENT_BINARY_DIR}/EmbeddedResources.cpp)
add_custom_command(
   OUTPUT ${RESOURCES_CPP}
   COMMAND ${CMAKE_COMMAND} -DROOT=${RESOURCES_ROOT} -DOUTPUT=${RESOURCES_CPP} -P ${PROJECT_SOURCE_DIR}/cmake/EmbedResources.cmake
   DEPENDS ${RESOURCE_FILES} ${PROJECT_SOURCE_DIR}/cmake/EmbedResources.cmake
   COMMENT "Embedding the CPC resources"
)

add_library(sugarbox_libretro SHARED
   libretro.cpp
   RetroHost.cpp
   RetroHost.h
   Resources.cpp
   Resources.h
   ConfigurationManager.cpp
   ConfigurationManager.h
   ${RESOURCES_CPP}
)
target_include_directories(sugarbox_libretro PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sugarbox_libretro PRIVATE CPCCoreEmu zlibstatic)

# RetroArch looks for <name>_libretro.<ext>, without the "lib" prefix
set_target_properties(sugarbox_libretro PROPERTIES PREFIX "")

if (MSVC)
   target_compile_definitions(sugarbox_libretro PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
   target_compile_options(sugarbox_libretro PRIVATE -Wall)
   if (NOT APPLE)
      # Only the retro_* functions are exported
      target_link_options(sugarbox_libretro PRIVATE -Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/link.T -Wl,--no-undefined)
   endif()
endif()
