# Quantum vKVM releases start at 4.0.0; 3.x and earlier are InputLeap releases
set(QVKVM_VERSION_MAJOR 4)
set(QVKVM_VERSION_MINOR 0)
set(QVKVM_VERSION_PATCH 0)
if((NOT DEFINED QVKVM_VERSION_DESC) OR (QVKVM_VERSION_DESC STREQUAL git))
    set(QVKVM_VERSION_DESC "")
    find_program (GIT_BINARY git)
    if (GIT_BINARY)
        # no shell runs this: quotes around the format would be in the output
        execute_process (
            COMMAND "${GIT_BINARY}" log --pretty=format:git-%cs-%h -1
            WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
            OUTPUT_VARIABLE QVKVM_VERSION_DESC
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
    endif()
    # no git, or a source archive without its history
    if (QVKVM_VERSION_DESC STREQUAL "")
        set(QVKVM_VERSION_DESC unknown)
    endif()
endif()

string(TIMESTAMP QVKVM_BUILD_DATE "%Y%m%d" UTC)
string(TIMESTAMP QVKVM_BUILD_TIME "%H%M" UTC)

set(QVKVM_VERSION "${QVKVM_VERSION_MAJOR}.${QVKVM_VERSION_MINOR}.${QVKVM_VERSION_PATCH}-${QVKVM_VERSION_DESC}")
message(STATUS "Full Quantum vKVM version string is '" ${QVKVM_VERSION} "'")

# only for the files that show the version (common/Version.cpp and the
# Windows .rc files): given to every file, the commit in it made each commit
# recompile everything, defeating the compiler cache
set(QVKVM_VERSION_DEFINITIONS
    "QVKVM_VERSION=\"${QVKVM_VERSION}\""
    QVKVM_VERSION_MAJOR=${QVKVM_VERSION_MAJOR}
    QVKVM_VERSION_MINOR=${QVKVM_VERSION_MINOR}
    QVKVM_VERSION_PATCH=${QVKVM_VERSION_PATCH})

