if(NOT EXISTS "${archive}")
    message(FATAL_ERROR "Zero Hour requires the first-person equipment archive. "
                        "From the repository root, run git submodule update --init -- assets/first-person and rebuild.")
endif()

file(MAKE_DIRECTORY "${destination}")
get_filename_component(name "${archive}" NAME)
file(COPY_FILE "${archive}" "${destination}/${name}" ONLY_IF_DIFFERENT)
