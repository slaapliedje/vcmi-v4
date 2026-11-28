# Header-only TBB stand-in for the VCMI AmigaOS port (see include/tbb/detail/shim.h).
get_filename_component(_tbb_prefix "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
if(NOT TARGET TBB::tbb)
  add_library(TBB::tbb INTERFACE IMPORTED)
  set_target_properties(TBB::tbb PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${_tbb_prefix}/include")
endif()
set(TBB_FOUND TRUE)
set(TBB_VERSION 2022.0.0)
