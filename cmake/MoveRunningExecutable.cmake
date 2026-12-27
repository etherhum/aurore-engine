# MoveRunningExecutable.cmake
#
# Windows keeps the file of a running program open, and the linker then fails with LNK1168.
# It does allow a rename, so this pre-link script moves the running file aside. The program
# keeps its old code until it is restarted.
#
#   cmake -DEXECUTABLE=<path of the .exe> -P MoveRunningExecutable.cmake
#
# The copies are named <name>.in-use-<stamp>.exe. Each run deletes those that no longer run.
# The script never stops a process, and a failure here leaves the error to the linker.

if (CHECK_ONLY)
    file(LOCK "${EXECUTABLE}" GUARD PROCESS TIMEOUT 0)
    return()
endif()

cmake_path(GET EXECUTABLE PARENT_PATH _directory)
cmake_path(GET EXECUTABLE STEM LAST_ONLY _name)

file(GLOB _copies "${_directory}/${_name}.in-use-*.exe")
foreach (_copy IN LISTS _copies)
    # Windows refuses to delete a running copy, and file(REMOVE) does not report it.
    file(REMOVE "${_copy}")
endforeach()

if (NOT EXISTS "${EXECUTABLE}")
    return()
endif()

# file(LOCK) opens the file for writing, as the linker does, and leaves a free file unchanged,
# so that the incremental link can still use it. A running file stops the script that asks:
# the check runs in a child process.
execute_process(COMMAND "${CMAKE_COMMAND}" "-DEXECUTABLE=${EXECUTABLE}" -DCHECK_ONLY=ON
        -P "${CMAKE_CURRENT_LIST_FILE}"
    RESULT_VARIABLE _result OUTPUT_QUIET ERROR_QUIET)
if (_result STREQUAL "0")
    return()
endif()

string(TIMESTAMP _stamp "%Y%m%d-%H%M%S")
string(RANDOM LENGTH 4 _suffix)
set(_moved "${_name}.in-use-${_stamp}-${_suffix}.exe")
file(RENAME "${EXECUTABLE}" "${_directory}/${_moved}" RESULT _result NO_REPLACE)
if (_result STREQUAL "0")
    message(STATUS "${_name}.exe is running: moved to ${_moved}")
else()
    message(STATUS "${_name}.exe is in use and cannot be moved: ${_result}")
endif()
