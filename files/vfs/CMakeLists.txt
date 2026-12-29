if (NOT DEFINED OPENMW_MYGUI_FILES_ROOT)
    return()
endif()

# Copy resource files into the build directory
set(SDIR ${CMAKE_CURRENT_SOURCE_DIR})
set(DDIRRELATIVE resources/vfs/textures)

set(TEXTURE_FILES
    textures/omw_menu_scroll_down.dds
    textures/omw_menu_scroll_up.dds
    textures/omw_menu_scroll_left.dds
    textures/omw_menu_scroll_right.dds
    textures/omw_menu_scroll_center_h.dds
    textures/omw_menu_scroll_center_v.dds
)

copy_all_resource_files(${CMAKE_CURRENT_SOURCE_DIR} ${OPENMW_MYGUI_FILES_ROOT} ${DDIRRELATIVE} "${TEXTURE_FILES}")

# The server's own pictures and tips for the loading screen and the menu
set(MT_FILES
    mt/logo.png
    mt/loading_aldruhn.jpg
    mt/loading_balmora.jpg
    mt/loading_ebonheart.jpg
    mt/loading_ghostgate.jpg
    mt/loading_party.jpg
    mt/loading_sadrith_mora.jpg
    mt/loading_seyda_neen.jpg
    mt/loading_tel_fyr.jpg
    mt/loading_vivec.jpg
    mt/tips.txt
)

copy_all_resource_files(${CMAKE_CURRENT_SOURCE_DIR} ${OPENMW_MYGUI_FILES_ROOT} resources/vfs/mt "${MT_FILES}")

# The pictures on the emote wheel, made by files/emotes/icons.py
set(EMOTE_ICON_FILES
    mt/emotes/idle2.png
    mt/emotes/idle2_beast.png
    mt/emotes/idle3.png
    mt/emotes/idle4.png
    mt/emotes/idle4_female.png
    mt/emotes/idle5.png
    mt/emotes/idle5_female.png
    mt/emotes/idle6.png
    mt/emotes/idle6_beast.png
    mt/emotes/idle7.png
    mt/emotes/idle8.png
    mt/emotes/idle9.png
    mt/emotes/idle9_beast.png
    mt/emotes/mtarms.png
    mt/emotes/mtbow.png
    mt/emotes/mtchair.png
    mt/emotes/mtcheer.png
    mt/emotes/mtclap.png
    mt/emotes/mtdance.png
    mt/emotes/mtdbow.png
    mt/emotes/mtdcurtsy.png
    mt/emotes/mtddeepbow.png
    mt/emotes/mtddespair.png
    mt/emotes/mtddismiss.png
    mt/emotes/mtdenough.png
    mt/emotes/mtdexplain.png
    mt/emotes/mtdfacepalm.png
    mt/emotes/mtdflourish.png
    mt/emotes/mtdgo.png
    mt/emotes/mtdheadshake.png
    mt/emotes/mtdhello.png
    mt/emotes/mtdno.png
    mt/emotes/mtdrespect.png
    mt/emotes/mtdsalute.png
    mt/emotes/mtdscold.png
    mt/emotes/mtdshrug.png
    mt/emotes/mtdsigh.png
    mt/emotes/mtdthumbsup.png
    mt/emotes/mtdtiphat.png
    mt/emotes/mtdwave.png
    mt/emotes/mtfacepalm.png
    mt/emotes/mtkneel.png
    mt/emotes/mtlaugh.png
    mt/emotes/mtlie.png
    mt/emotes/mtpoint.png
    mt/emotes/mtpray.png
    mt/emotes/mtpushups.png
    mt/emotes/mtrelax.png
    mt/emotes/mtsalute.png
    mt/emotes/mtshrug.png
    mt/emotes/mtsit.png
    mt/emotes/mtwave.png
)

copy_all_resource_files(${CMAKE_CURRENT_SOURCE_DIR} ${OPENMW_MYGUI_FILES_ROOT} resources/vfs/mt/emotes "${EMOTE_ICON_FILES}")

# The buttons on the rows of a menu, made by files/menu/icons.py
set(MENU_ICON_FILES
    mt/menu/cross.png
    mt/menu/quill.png
)

copy_all_resource_files(${CMAKE_CURRENT_SOURCE_DIR} ${OPENMW_MYGUI_FILES_ROOT} resources/vfs/mt/menu "${MENU_ICON_FILES}")

# Our own emotes, made by files/emotes/export.py
copy_resource_file("${SDIR}/animations/xbase_anim/mt_emotes.kf" "${OPENMW_MYGUI_FILES_ROOT}" "resources/vfs/animations/xbase_anim/mt_emotes.kf")
copy_resource_file("${SDIR}/animations/xbase_animkna/mt_emotes.kf" "${OPENMW_MYGUI_FILES_ROOT}" "resources/vfs/animations/xbase_animkna/mt_emotes.kf")

# The emotes by dubiousNPC (CC0), made by files/emotes/dubious.py
copy_resource_file("${SDIR}/animations/xbase_anim/mt_emotes_dubious.kf" "${OPENMW_MYGUI_FILES_ROOT}" "resources/vfs/animations/xbase_anim/mt_emotes_dubious.kf")
copy_resource_file("${SDIR}/animations/xbase_animkna/mt_emotes_dubious.kf" "${OPENMW_MYGUI_FILES_ROOT}" "resources/vfs/animations/xbase_animkna/mt_emotes_dubious.kf")
