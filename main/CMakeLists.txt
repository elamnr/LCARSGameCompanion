# Recorded clips are optional. A missing one becomes an empty placeholder, and
# the firmware then plays its synthesized tone instead.
foreach(clip rattle done join fanfare tick alarm confirm)
    if(NOT EXISTS "${CMAKE_CURRENT_LIST_DIR}/sounds/${clip}.pcm")
        file(WRITE "${CMAKE_CURRENT_LIST_DIR}/sounds/${clip}.pcm" "")
    endif()
endforeach()

idf_component_register(
    SRCS "main.cpp" "input.cpp" "app_home.cpp" "app_dice.cpp" "app_chooser.cpp" "app_timer.cpp" "app_score.cpp" "app_coin.cpp" "app_spinner.cpp" "app_settings.cpp" "sound.cpp" "settings.cpp" "ui.cpp"
         "fonts/bl_antonio_16.c" "fonts/bl_antonio_20.c" "fonts/bl_antonio_28.c" "fonts/bl_antonio_40.c"
         "fonts/bl_antonio_72.c" "fonts/bl_antonio_120.c" "fonts/bl_saira_16.c" "fonts/bl_saira_28.c"
    INCLUDE_DIRS "."
    EMBED_FILES "sounds/rattle.pcm" "sounds/done.pcm" "sounds/join.pcm" "sounds/fanfare.pcm"
                "sounds/tick.pcm" "sounds/alarm.pcm" "sounds/confirm.pcm")
