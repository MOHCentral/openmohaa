# Keep independent regression cases self-contained. Optional game tests use
# a local installation supplied when configuring the build.
set(OPENMOHAA_TEST_GAME_DATA "" CACHE PATH "Stock game directory for optional integration tests")
file(GLOB regression_cases CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/cases/*.cmake")
foreach(regression_case IN LISTS regression_cases)
    include("${regression_case}")
endforeach()

enable_testing()

include(tests/lz77)
include(tests/script_md5)
include(tests/particle)
include(tests/discord)
include(tests/sound_overflow)
include(tests/str)
include(tests/ghost)
include(tests/stopwatch)
include(tests/security_fixes)
include(tests/ban_reload)
include(tests/servercmd_filter)
include(tests/connectionless_print)
include(tests/stuffsrv)
include(tests/terrain_collision)
