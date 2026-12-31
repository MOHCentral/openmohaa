cmake_minimum_required(VERSION 3.25)

if(NOT EXISTS "${BOT_SERVER}" OR NOT EXISTS "${BOT_GAME}")
    message(FATAL_ERROR "Build omohaaded and game before running bot_grenade")
endif()

get_filename_component(data "${BOT_DATA}" ABSOLUTE)
if(CMAKE_HOST_WIN32)
    set(temp_dir "$ENV{TEMP}")
elseif(DEFINED ENV{TMPDIR} AND NOT "$ENV{TMPDIR}" STREQUAL "")
    set(temp_dir "$ENV{TMPDIR}")
else()
    set(temp_dir "/tmp")
endif()
string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef suffix)
cmake_path(APPEND temp_dir "openmohaa-bot-grenade-${suffix}" OUTPUT_VARIABLE root)
set(base "${root}/data")
set(profile "${root}/profile")
file(MAKE_DIRECTORY "${profile}/${BOT_FOLDER}/maps/dm")
file(CHMOD "${root}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)

set(folders main)
set(second_grenade steilhandgranate)
if(NOT BOT_FOLDER STREQUAL "main")
    list(APPEND folders "${BOT_FOLDER}")
    set(second_grenade mills_grenade)
endif()
foreach(folder IN LISTS folders)
    file(MAKE_DIRECTORY "${base}/${folder}")
    file(GLOB packs "${data}/${folder}/[Pp][Aa][Kk]*.pk3")
    if(NOT packs)
        message(FATAL_ERROR "No stock packs found in ${data}/${folder}")
    endif()
    foreach(pack IN LISTS packs)
        get_filename_component(name "${pack}" NAME)
        string(TOLOWER "${name}" lower_name)
        if(lower_name MATCHES "^pak([0-7]|6[a-z][a-z][a-z][a-z])[.]pk3$")
            file(CREATE_LINK "${pack}" "${base}/${folder}/${lower_name}" SYMBOLIC COPY_ON_ERROR)
        endif()
    endforeach()
endforeach()
set(scenario bot_grenade)
if(BOT_GRENADE_LEAD)
    set(scenario bot_grenade_lead)
endif()
configure_file("${CMAKE_CURRENT_LIST_DIR}/${scenario}.scr.in" "${profile}/${BOT_FOLDER}/maps/dm/mohdm1.scr" @ONLY)

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "HOME=${profile}" "${BOT_SERVER}"
        +set fs_basepath "${base}" +set fs_homepath "${profile}"
        +set com_target_game "${BOT_GAME_ID}" +set dedicated 1 +set net_enabled 0
        +set sv_gamespy 0 +set com_updatecheck_enabled 0 +set developer 1
        +set g_gametype 2 +set sv_maxclients 2 +set sv_maxbots 2 +set sv_sharedbots 0
        +set sv_numbots 2 +set g_bot_initial_spawn_delay 1
        +map dm/mohdm1
    WORKING_DIRECTORY "${root}"
    OUTPUT_FILE "${root}/server.log" ERROR_FILE "${root}/server.log"
    RESULT_VARIABLE result TIMEOUT 45)
file(READ "${root}/server.log" log)
string(REPLACE "\r\n" "\n" log "${log}")

string(REGEX MATCHALL "\nBOT_GRENADE_[^\n]+" markers "${log}")
string(REPLACE ";" "" markers "${markers}")
if(NOT result STREQUAL "0" OR log MATCHES "Script Error|\nBOT_GRENADE_FAIL=")
    message(FATAL_ERROR "Grenade scenario failed (${result}). See ${root}/server.log.${markers}")
endif()
set(expected_markers
    "WEAPON_loaded=models/weapons/m1_garand.tik"
    "WEAPON_grenade_only=models/weapons/m2frag_grenade.tik"
    "AMMO_BEFORE_grenade_only=2"
    "PROJECTILE_grenade_only_1=models/projectiles/m2fgrenade_primary.tik"
    "AMMO_AFTER_grenade_only_1=1"
    "PROJECTILE_grenade_only_2=models/projectiles/m2fgrenade_primary.tik"
    "AMMO_AFTER_grenade_only_2=0"
    "WEAPON_unarmed=none"
    "WEAPON_pistol=models/weapons/colt45.tik"
    "PISTOL_AMMO=0"
    "WEAPON_empty_pistol=models/weapons/${second_grenade}.tik"
    "AMMO_BEFORE_empty_pistol=1"
    "PROJECTILE_empty_pistol_1=models/projectiles/${second_grenade}_primary.tik"
    "AMMO_AFTER_empty_pistol_1=0"
    "WEAPON_melee_fallback=models/weapons/colt45.tik"
    "WEAPON_rearm=models/weapons/m1_garand.tik"
    "WEAPON_before_pickup=models/weapons/m2frag_grenade.tik"
    "WEAPON_pickup=models/weapons/m1_garand.tik"
    "DONE")
if(BOT_GRENADE_LEAD)
    set(expected_markers "DEFAULT=0" "LATERAL_PASS" "STATIONARY_PASS" "OCCLUSION_PASS" "DONE")
endif()
foreach(expected IN LISTS expected_markers)
    string(FIND "\n${log}\n" "\nBOT_GRENADE_${expected}\n" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Missing ${expected}. See ${root}/server.log.${markers}")
    endif()
endforeach()
message(STATUS "Grenade scenario passed.${markers}")
file(REMOVE_RECURSE "${root}")
