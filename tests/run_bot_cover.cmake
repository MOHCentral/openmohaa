cmake_minimum_required(VERSION 3.25)

if(NOT EXISTS "${BOT_SERVER}" OR NOT EXISTS "${BOT_GAME}")
    message(FATAL_ERROR "Build the dedicated server and game module before running the bot cover tests")
endif()

set(temp_dir "$ENV{TMPDIR}")
if(temp_dir STREQUAL "")
    set(temp_dir "/tmp")
endif()
string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef suffix)
cmake_path(APPEND temp_dir "openmohaa-bot-cover-${suffix}" OUTPUT_VARIABLE root)
set(base "${root}/data")
set(profile "${root}/home")
file(MAKE_DIRECTORY "${base}/main" "${profile}/main/maps/dm")
file(CHMOD "${root}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)

get_filename_component(data "${BOT_DATA}" ABSOLUTE)
file(GLOB packs "${data}/main/[Pp][Aa][Kk]*.pk3")
foreach(pack IN LISTS packs)
    get_filename_component(name "${pack}" NAME)
    string(TOLOWER "${name}" lower_name)
    if(lower_name MATCHES "^pak([0-6]|6[a-z][a-z][a-z][a-z])[.]pk3$")
        file(CREATE_LINK "${pack}" "${base}/main/${lower_name}" SYMBOLIC)
    endif()
endforeach()
configure_file("${CMAKE_CURRENT_LIST_DIR}/bot_cover.scr" "${profile}/main/maps/dm/mohdm1.scr" COPYONLY)

set(cover_setting)
if(NOT BOT_SCENARIO STREQUAL "default")
    set(cover_setting +set g_bot_cover 1)
endif()
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "HOME=${profile}" "${BOT_SERVER}"
        +set fs_basepath "${base}" +set fs_homepath "${profile}"
        +set dedicated 1 +set net_enabled 0 +set sv_gamespy 0 +set com_updatecheck_enabled 0
        +set com_target_game 0 +set developer 1 +set g_gametype 2 +set g_navigation_legacy 0
        +set sv_maxclients 2 +set sv_maxbots 2 +set sv_sharedbots 0 +set sv_numbots 2 +set sv_fps 20
        +set g_bot_initial_spawn_delay 1 +set g_bot_skill 1 +set g_bot_turn_speed 1200
        +set g_bot_attack_react_min_delay 0.4 +set g_bot_attack_react_random_delay 0
        +set bot_cover_test "${BOT_SCENARIO}" ${cover_setting} +map dm/mohdm1
    WORKING_DIRECTORY "${root}"
    OUTPUT_FILE "${root}/server.log" ERROR_FILE "${root}/server.log"
    RESULT_VARIABLE result TIMEOUT 55)

file(READ "${root}/server.log" log)
string(FIND "\n${log}\n" "\nBOT_COVER_PASS ${BOT_SCENARIO}\n" passed)
if(NOT result STREQUAL "0" OR passed EQUAL -1 OR log MATCHES "Script Error|BOT_COVER_FAIL")
    string(REGEX MATCHALL "\nBOT_COVER_[^\n]+" markers "${log}")
    message(FATAL_ERROR "Bot cover scenario ${BOT_SCENARIO} failed (${result}). See ${root}/server.log.${markers}")
endif()
file(REMOVE_RECURSE "${root}")
