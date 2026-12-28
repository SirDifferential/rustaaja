# Always read the original build products. A repeated install may leave the
# already-stripped copies in the staging directory.
file(MAKE_DIRECTORY "${prefix}/debug")
foreach(name rustaaja rustaaja-cli)
    set(binary "${prefix}/bin/${name}")
    set(symbols "${prefix}/debug/${name}.debug")
    set(input "${gui}")
    if(name STREQUAL "rustaaja-cli")
        set(input "${cli}")
    endif()
    execute_process(COMMAND "${objcopy}" --only-keep-debug "${input}" "${symbols}"
        COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${objcopy}" --strip-debug "--add-gnu-debuglink=${symbols}" "${input}" "${binary}"
        COMMAND_ERROR_IS_FATAL ANY)
    file(CHMOD "${symbols}" PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ)
    file(CHMOD "${binary}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
endforeach()
