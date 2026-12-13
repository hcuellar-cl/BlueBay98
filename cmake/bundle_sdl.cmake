get_filename_component(sdl_name "${SDL_DYLIB}" NAME)
get_filename_component(sdl_lib_dir "${SDL_DYLIB}" DIRECTORY)
set(frameworks "${APP_BUNDLE}/Contents/Frameworks")
file(MAKE_DIRECTORY "${frameworks}")
set(embedded "${frameworks}/${sdl_name}")
set(install_name "@executable_path/../Frameworks/${sdl_name}")

execute_process(COMMAND /usr/bin/otool -D "${SDL_DYLIB}"
    OUTPUT_VARIABLE sdl_id OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
string(REGEX REPLACE "^[^\n]*\n" "" sdl_id "${sdl_id}")
configure_file("${SDL_DYLIB}" "${embedded}" COPYONLY
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
if(EXISTS "${sdl_lib_dir}/../LICENSE.txt")
    configure_file("${sdl_lib_dir}/../LICENSE.txt"
        "${APP_BUNDLE}/Contents/Resources/SDL3-LICENSE.txt" COPYONLY)
endif()

execute_process(COMMAND /usr/bin/install_name_tool -id "${install_name}" "${embedded}"
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND /usr/bin/install_name_tool -change "${sdl_id}" "${install_name}" "${APP_EXECUTABLE}"
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND /usr/bin/codesign --force --sign - "${embedded}"
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND /usr/bin/codesign --force --sign - "${APP_BUNDLE}"
    COMMAND_ERROR_IS_FATAL ANY)
