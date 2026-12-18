add_executable(scars main.cpp)
target_link_libraries(scars PRIVATE scars_core)
scars_set_warnings(scars)

if(MINGW)
    # Lets scars.exe run without the MSYS2 runtime DLLs on PATH.
    target_link_options(scars PRIVATE -static)
endif()
if(WIN32)
    target_link_libraries(scars PRIVATE shell32)  # CommandLineToArgvW
endif()

install(TARGETS scars)
