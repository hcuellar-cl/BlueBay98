execute_process(COMMAND /usr/bin/lipo -archs "${APP_EXECUTABLE}"
    OUTPUT_VARIABLE executable_archs OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
if(NOT executable_archs MATCHES "(^| )arm64( |$)")
    message(FATAL_ERROR "The application has no arm64 slice: ${executable_archs}")
endif()

execute_process(COMMAND /usr/bin/otool -L "${APP_EXECUTABLE}"
    OUTPUT_VARIABLE dependencies COMMAND_ERROR_IS_FATAL ANY)
if(dependencies MATCHES "(^|\n)[ \t]+/(opt/homebrew|usr/local)/")
    message(FATAL_ERROR "External build-machine dependency in the application: ${dependencies}")
endif()

if(BUNDLED_SDL)
    set(library "${APP_BUNDLE}/Contents/Frameworks/${BUNDLED_SDL}")
    execute_process(COMMAND /usr/bin/lipo -archs "${library}"
        OUTPUT_VARIABLE library_archs OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    string(FIND "${dependencies}" "@executable_path/../Frameworks/${BUNDLED_SDL} " bundled_id)
    if(NOT library_archs MATCHES "(^| )arm64( |$)" OR bundled_id EQUAL -1)
        message(FATAL_ERROR "SDL3 must resolve to an arm64 library inside the bundle")
    endif()

    execute_process(COMMAND /usr/bin/codesign --verify --strict --deep "${APP_BUNDLE}"
        COMMAND_ERROR_IS_FATAL ANY)
endif()
