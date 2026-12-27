# Dedicated diagnostic build only. Never patch the repository's engine files.
function(th04_flow_driver)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    execute_process(COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/flow_build.py" "${STAGED_DIR}"
                    COMMAND_ERROR_IS_FATAL ANY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                 "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/flow_build.py" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/flow_driver.inc")
endfunction()
cmake_language(DEFER CALL th04_flow_driver)
