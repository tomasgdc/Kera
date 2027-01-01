# Copyright 2026 Tomas Mikalauskas
# SPDX-License-Identifier: Apache-2.0

# Exercise the real smoke runner without requiring a GPU or a broken renderer.
set(ENV{KERA_RUN_GPU_SMOKE} 1)
set(enabled "Current Enables: VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT.")

function(check_validation message_text expected_error)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" "-DKERA_SAMPLE_EXE=${CMAKE_COMMAND}"
            "-DKERA_SAMPLE_ARGS=-E;echo;${message_text};${ARGN}"
            -P "${CMAKE_CURRENT_LIST_DIR}/../cmake/RunKeraSampleSmoke.cmake"
        RESULT_VARIABLE result
        ERROR_VARIABLE diagnostic
    )
    if(expected_error STREQUAL "")
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "Clean validation output failed: ${diagnostic}")
        endif()
    elseif(result EQUAL 0 OR NOT diagnostic MATCHES "${expected_error}")
        message(FATAL_ERROR "Expected '${expected_error}' for '${message_text}', got: ${diagnostic}")
    endif()
endfunction()

check_validation("${enabled} [ERROR] Failed to initialize renderer" "did not complete")
check_validation("${enabled}" "did not complete" --zero-resize-smoke)
check_validation("${enabled} Sample zero-size resize completed." "" --zero-resize-smoke)
set(completed "Sample smoke frame limit reached.")
set(enabled "${enabled} ${completed}")
check_validation("${enabled}" "")
check_validation("Current Enables: None. ${completed}" "synchronization validation was not confirmed")
check_validation("${enabled} SYNC-HAZARD-READ-AFTER-WRITE" "synchronization hazard detected")
check_validation("${enabled} [ERROR] Vulkan validation: mock" "emitted Vulkan validation errors")
