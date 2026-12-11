if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "SLAQ_PACKAGE_DEB requires Linux")
endif()
if(NOT TARGET slaq-login-helper)
    message(FATAL_ERROR "The DEB build needs the WebKitGTK login helper. Install libwebkit2gtk-4.1-dev.")
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(SLAQ_RUNTIME_DESTINATION lib/slaq/bin)
set_target_properties(slaq PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
install(PROGRAMS "${CMAKE_CURRENT_LIST_DIR}/slaq" DESTINATION bin)
install(FILES slaq.desktop DESTINATION share/applications)
install(FILES icons/slaq.svg DESTINATION share/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION share/doc/slaq RENAME copyright)
install(FILES "${CMAKE_CURRENT_LIST_DIR}/qt.conf" DESTINATION "${SLAQ_RUNTIME_DESTINATION}")

# Scan the QRC application's imports as well as the plugins Qt loads at runtime.
# The SDK's directory layout is preserved for its origin-relative library paths.
install(CODE "
    execute_process(COMMAND \"${Python3_EXECUTABLE}\"
        \"${CMAKE_CURRENT_LIST_DIR}/bundle-qt.py\"
        \"$<TARGET_FILE:slaq>\" \"$<TARGET_FILE:Qt6::qmlimportscanner>\"
        \"${PROJECT_SOURCE_DIR}/qml\" \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/lib/slaq\"
        COMMAND_ERROR_IS_FATAL ANY)
")

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME slaq)
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Qt desktop client for Slack")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Slaq maintainers")
set(CPACK_DEBIAN_PACKAGE_SECTION net)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS_PRIVATE_DIRS "./usr/lib/slaq/lib")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6 (>= 2.35), ca-certificates, libssl3")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "yt-dlp, enchant-2")
include(CPack)
