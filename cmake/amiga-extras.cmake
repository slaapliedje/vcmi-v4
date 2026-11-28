# Injected with -DCMAKE_PROJECT_INCLUDE=...: adds the port's own targets to VCMI's build
# without editing VCMI. Deferred so VCMI's targets exist when it runs.
set(AMIGA_PORT_TARGETS "${CMAKE_CURRENT_LIST_DIR}/amiga-targets.cmake")
cmake_language(DEFER DIRECTORY ${CMAKE_SOURCE_DIR} CALL include "${AMIGA_PORT_TARGETS}")
