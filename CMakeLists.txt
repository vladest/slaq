cmake_minimum_required(VERSION 3.21)

project(slaq
    VERSION 0.1.2
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 6.12 REQUIRED COMPONENTS
    Core
    CorePrivate
    Concurrent
    Gui
    GuiPrivate
    Network
    NetworkAuth
    Qml
    QmlPrivate
    Quick
    QuickPrivate
    QuickControls2
    QuickControls2Private
    QuickTemplates2
    QuickTemplates2Private
    Multimedia
    WebSockets
    Widgets
    Xml
)

qt_standard_project_setup(REQUIRES 6.12)

option(SLAQ_PACKAGE_DEB "Build a self-contained Qt runtime for the Linux DEB package" OFF)

option(SLAQ_ENABLE_BREAKPAD "Enable QtBreakpad crash handler" ON)

# QGumboParser sources
set(QGUMBO_C_SOURCES
    src/QGumboParser/gumbo-parser/src/attribute.c
    src/QGumboParser/gumbo-parser/src/char_ref.c
    src/QGumboParser/gumbo-parser/src/error.c
    src/QGumboParser/gumbo-parser/src/parser.c
    src/QGumboParser/gumbo-parser/src/string_buffer.c
    src/QGumboParser/gumbo-parser/src/string_piece.c
    src/QGumboParser/gumbo-parser/src/tag.c
    src/QGumboParser/gumbo-parser/src/tokenizer.c
    src/QGumboParser/gumbo-parser/src/utf8.c
    src/QGumboParser/gumbo-parser/src/util.c
    src/QGumboParser/gumbo-parser/src/vector.c
)

set(QGUMBO_CXX_SOURCES
    src/QGumboParser/qgumboattribute.cpp
    src/QGumboParser/qgumbodocument.cpp
    src/QGumboParser/qgumbonode.cpp
)

set(QGUMBO_HEADERS
    src/QGumboParser/HtmlTag.h
    src/QGumboParser/qgumboattribute.h
    src/QGumboParser/qgumbodocument.h
    src/QGumboParser/qgumbonode.h
)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(${QGUMBO_C_SOURCES} PROPERTIES
        COMPILE_OPTIONS "-Wno-unused-parameter;-Wno-sign-compare;-Wno-old-style-declaration"
    )
endif()

# QtQmlModels helper
set(MODELSHELPER_SOURCES
    src/modelshelper/QQmlObjectListModel.cpp
    src/modelshelper/QQmlVariantListModel.cpp
)
set(MODELSHELPER_HEADERS
    src/modelshelper/QQmlObjectListModel.h
    src/modelshelper/QQmlVariantListModel.h
)

# SortFilterProxyModel
set(QMLSORTER_SOURCES
    src/qmlsorter/qqmlsortfilterproxymodel.cpp
    src/qmlsorter/filters/filter.cpp
    src/qmlsorter/filters/filtercontainer.cpp
    src/qmlsorter/filters/rolefilter.cpp
    src/qmlsorter/filters/valuefilter.cpp
    src/qmlsorter/filters/indexfilter.cpp
    src/qmlsorter/filters/regexpfilter.cpp
    src/qmlsorter/filters/rangefilter.cpp
    src/qmlsorter/filters/expressionfilter.cpp
    src/qmlsorter/filters/filtercontainerfilter.cpp
    src/qmlsorter/filters/anyoffilter.cpp
    src/qmlsorter/filters/alloffilter.cpp
    src/qmlsorter/filters/filtersqmltypes.cpp
    src/qmlsorter/sorters/sorter.cpp
    src/qmlsorter/sorters/sortercontainer.cpp
    src/qmlsorter/sorters/rolesorter.cpp
    src/qmlsorter/sorters/stringsorter.cpp
    src/qmlsorter/sorters/expressionsorter.cpp
    src/qmlsorter/sorters/sortersqmltypes.cpp
    src/qmlsorter/proxyroles/proxyrole.cpp
    src/qmlsorter/proxyroles/proxyrolecontainer.cpp
    src/qmlsorter/proxyroles/joinrole.cpp
    src/qmlsorter/proxyroles/switchrole.cpp
    src/qmlsorter/proxyroles/expressionrole.cpp
    src/qmlsorter/proxyroles/proxyrolesqmltypes.cpp
    src/qmlsorter/proxyroles/singlerole.cpp
    src/qmlsorter/proxyroles/regexprole.cpp
)

set(QMLSORTER_HEADERS
    src/qmlsorter/qqmlsortfilterproxymodel.h
    src/qmlsorter/filters/filter.h
    src/qmlsorter/filters/filtercontainer.h
    src/qmlsorter/filters/rolefilter.h
    src/qmlsorter/filters/valuefilter.h
    src/qmlsorter/filters/indexfilter.h
    src/qmlsorter/filters/regexpfilter.h
    src/qmlsorter/filters/rangefilter.h
    src/qmlsorter/filters/expressionfilter.h
    src/qmlsorter/filters/filtercontainerfilter.h
    src/qmlsorter/filters/anyoffilter.h
    src/qmlsorter/filters/alloffilter.h
    src/qmlsorter/sorters/sorter.h
    src/qmlsorter/sorters/sortercontainer.h
    src/qmlsorter/sorters/rolesorter.h
    src/qmlsorter/sorters/stringsorter.h
    src/qmlsorter/sorters/expressionsorter.h
    src/qmlsorter/proxyroles/proxyrole.h
    src/qmlsorter/proxyroles/proxyrolecontainer.h
    src/qmlsorter/proxyroles/joinrole.h
    src/qmlsorter/proxyroles/switchrole.h
    src/qmlsorter/proxyroles/expressionrole.h
    src/qmlsorter/proxyroles/singlerole.h
    src/qmlsorter/proxyroles/regexprole.h
)

# QtBreakpad
set(BREAKPAD_SOURCES
    src/qtbreakpad/qtsystemexceptionhandler.cpp
)
set(BREAKPAD_HEADERS
    src/qtbreakpad/qtsystemexceptionhandler.h
)

if(SLAQ_ENABLE_BREAKPAD)
    list(APPEND BREAKPAD_SOURCES
        src/qtbreakpad/src/common/string_conversion.cc
        src/qtbreakpad/src/common/convert_UTF.c
        src/qtbreakpad/src/common/md5.cc
    )
    if(UNIX AND NOT APPLE)
        list(APPEND BREAKPAD_SOURCES
            src/qtbreakpad/src/client/minidump_file_writer.cc
            src/qtbreakpad/src/client/linux/log/log.cc
            src/qtbreakpad/src/client/linux/handler/exception_handler.cc
            src/qtbreakpad/src/client/linux/handler/minidump_descriptor.cc
            src/qtbreakpad/src/common/linux/guid_creator.cc
            src/qtbreakpad/src/client/linux/dump_writer_common/thread_info.cc
            src/qtbreakpad/src/client/linux/dump_writer_common/ucontext_reader.cc
            src/qtbreakpad/src/client/linux/minidump_writer/linux_dumper.cc
            src/qtbreakpad/src/client/linux/minidump_writer/minidump_writer.cc
            src/qtbreakpad/src/client/linux/minidump_writer/linux_ptrace_dumper.cc
            src/qtbreakpad/src/client/linux/microdump_writer/microdump_writer.cc
            src/qtbreakpad/src/common/linux/file_id.cc
            src/qtbreakpad/src/common/linux/elfutils.cc
            src/qtbreakpad/src/common/linux/linux_libc_support.cc
            src/qtbreakpad/src/common/linux/memory_mapped_file.cc
            src/qtbreakpad/src/common/linux/safe_readlink.cc
            src/qtbreakpad/src/client/linux/crash_generation/crash_generation_client.cc
        )
    elseif(WIN32)
        list(APPEND BREAKPAD_SOURCES
            src/qtbreakpad/src/common/windows/guid_string.cc
            src/qtbreakpad/src/client/windows/handler/exception_handler.cc
            src/qtbreakpad/src/client/windows/crash_generation/minidump_generator.cc
            src/qtbreakpad/src/client/windows/crash_generation/client_info.cc
            src/qtbreakpad/src/client/windows/crash_generation/crash_generation_client.cc
        )
    elseif(APPLE)
        enable_language(OBJCXX)
        list(APPEND BREAKPAD_SOURCES
            src/qtbreakpad/src/client/minidump_file_writer.cc
            src/qtbreakpad/src/client/mac/crash_generation/crash_generation_client.cc
            src/qtbreakpad/src/client/mac/handler/exception_handler.cc
            src/qtbreakpad/src/client/mac/handler/minidump_generator.cc
            src/qtbreakpad/src/client/mac/handler/breakpad_nlist_64.cc
            src/qtbreakpad/src/client/mac/handler/dynamic_images.cc
            src/qtbreakpad/src/client/mac/handler/protected_memory_allocator.cc
            src/qtbreakpad/src/common/mac/bootstrap_compat.cc
            src/qtbreakpad/src/common/mac/file_id.cc
            src/qtbreakpad/src/common/mac/macho_id.cc
            src/qtbreakpad/src/common/mac/macho_reader.cc
            src/qtbreakpad/src/common/mac/macho_utilities.cc
            src/qtbreakpad/src/common/mac/macho_walker.cc
            src/qtbreakpad/src/common/mac/string_utilities.cc
            src/qtbreakpad/src/common/mac/MachIPC.mm
        )
    endif()
endif()

# Core application sources
set(SLAQ_SOURCES
    src/main.cpp
    src/slackclient.cpp
    src/slackoauthmanager.cpp
    src/navigationstate.cpp
    src/slackconfig.cpp
    src/networkaccessmanagerfactory.cpp
    src/networkaccessmanager.cpp
    src/slackstream.cpp
    src/messageformatter.cpp
    src/notificationlistener.cpp
    src/filemodel.cpp
    src/emojiprovider.cpp
    src/imagescache.cpp
    src/slackclientthreadspawner.cpp
    src/downloadmanager.cpp
    src/teaminfo.cpp
    src/slackmodels/ChatsModel.cpp
    src/slackmodels/appmessageparts.cpp
    src/slackmodels/MessagesModel.cpp
    src/slackmodels/UsersModel.cpp
    src/slackmodels/searchmessagesmodel.cpp
    src/slackmodels/FilesSharesModel.cpp
    src/slaqtext/slaqtext.cpp
    src/spellchecker.cpp
    src/richtextcomposer.cpp
    src/embeddedlogin/slackembeddedlogin.cpp
    src/youtubevideourlparser.cpp
)

set(SLAQ_HEADERS
    src/slacksecurity.h
    src/slackclient.h
    src/slackoauthmanager.h
    src/navigationstate.h
    src/slackconfig.h
    src/networkaccessmanagerfactory.h
    src/networkaccessmanager.h
    src/slackstream.h
    src/messageformatter.h
    src/notificationlistener.h
    src/filemodel.h
    src/emojiprovider.h
    src/imagescache.h
    src/slackclientthreadspawner.h
    src/emojiinfo.h
    src/teaminfo.h
    src/downloadmanager.h
    src/debugblock.h
    src/slackmodels/ChatsModel.h
    src/slackmodels/MessagesModel.h
    src/slackmodels/UsersModel.h
    src/slackmodels/searchmessagesmodel.h
    src/slackmodels/FilesSharesModel.h
    src/slaqtext/slaqtext.h
    src/slaqtext/slaqtext_p.h
    src/richtextcomposer.h
    src/embeddedlogin/slackembeddedlogin.h
    src/youtubevideourlparser.h
)

set(SLAQ_RESOURCES
    filetypes.qrc
    qml.qrc
    data.qrc
    fonts.qrc
)

qt_add_executable(slaq
    ${SLAQ_SOURCES}
    ${SLAQ_HEADERS}
    ${QGUMBO_C_SOURCES}
    ${QGUMBO_CXX_SOURCES}
    ${QGUMBO_HEADERS}
    ${MODELSHELPER_SOURCES}
    ${MODELSHELPER_HEADERS}
    ${QMLSORTER_SOURCES}
    ${QMLSORTER_HEADERS}
    ${BREAKPAD_SOURCES}
    ${BREAKPAD_HEADERS}
    ${SLAQ_RESOURCES}
)

target_include_directories(slaq PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/slackmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/src/slaqtext
    ${CMAKE_CURRENT_SOURCE_DIR}/src/QGumboParser
    ${CMAKE_CURRENT_SOURCE_DIR}/src/modelshelper
    ${CMAKE_CURRENT_SOURCE_DIR}/src/qmlsorter
    ${CMAKE_CURRENT_SOURCE_DIR}/src/qtbreakpad
    ${CMAKE_CURRENT_SOURCE_DIR}/src/qtbreakpad/src
)

target_compile_definitions(slaq PRIVATE
    SLAQ_VERSION="${PROJECT_VERSION}"
    $<$<CONFIG:Debug>:SLAQ_DEBUG>
    $<$<NOT:$<CONFIG:Debug>>:SLAQ_RELEASE>
)

if(SLAQ_ENABLE_BREAKPAD)
    target_compile_definitions(slaq PRIVATE ENABLE_QT_BREAKPAD)
endif()

if(MSVC)
    target_compile_definitions(slaq PRIVATE __PRETTY_FUNCTION__=__FUNCSIG__)
endif()

target_link_libraries(slaq PRIVATE
    Qt6::Core
    Qt6::CorePrivate
    Qt6::Concurrent
    Qt6::Gui
    Qt6::GuiPrivate
    Qt6::Network
    Qt6::NetworkAuth
    Qt6::Qml
    Qt6::QmlPrivate
    Qt6::Quick
    Qt6::QuickPrivate
    Qt6::QuickControls2
    Qt6::QuickControls2Private
    Qt6::QuickTemplates2
    Qt6::QuickTemplates2Private
    Qt6::Multimedia
    Qt6::WebSockets
    Qt6::Widgets
    Qt6::Xml
)

if(APPLE AND SLAQ_ENABLE_BREAKPAD)
    target_link_libraries(slaq PRIVATE "-framework Foundation")
endif()

# Embedded browser login backends:
#  - Linux: out-of-process WebKitGTK helper (zero GTK/Qt symbol or main-loop clash)
#  - Other platforms / fallback: QtWebEngineWidgets when available
set(SLAQ_INSTALL_TARGETS slaq)

if(UNIX AND NOT APPLE)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(WEBKITGTK IMPORTED_TARGET QUIET webkit2gtk-4.1 gtk+-3.0)
        if(NOT WEBKITGTK_FOUND)
            pkg_check_modules(WEBKITGTK IMPORTED_TARGET QUIET webkit2gtk-4.0 gtk+-3.0)
        endif()
    endif()
    if(WEBKITGTK_FOUND)
        message(STATUS "Slaq: Enabling WebKitGTK embedded login helper (slaq-login-helper)")
        add_executable(slaq-login-helper
            src/embeddedlogin/webkitgtk_login_helper.cpp
        )
        target_link_libraries(slaq-login-helper PRIVATE PkgConfig::WEBKITGTK)
        add_dependencies(slaq slaq-login-helper)
        target_compile_definitions(slaq PRIVATE SLAQ_HAS_WEBKITGTK_HELPER=1)
        list(APPEND SLAQ_INSTALL_TARGETS slaq-login-helper)
    else()
        message(STATUS "Slaq: WebKitGTK dev libraries not found; skipping slaq-login-helper")
    endif()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    target_link_libraries(slaq PRIVATE Qt6::DBus)
    target_compile_definitions(slaq PRIVATE SLAQ_DESKTOP_DBUS)
endif()

if(NOT SLAQ_PACKAGE_DEB)
    find_package(Qt6 COMPONENTS WebEngineWidgets QUIET)
    if(Qt6WebEngineWidgets_FOUND)
        message(STATUS "Slaq: Enabling QtWebEngine embedded login fallback")
        target_link_libraries(slaq PRIVATE Qt6::WebEngineWidgets)
        target_compile_definitions(slaq PRIVATE SLAQ_HAS_QTWEBENGINE=1)
    endif()
endif()

# Bundled yt-dlp zipapp built from the third_party/yt-dlp git submodule
set(SLAQ_YTDLP_SUBMODULE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/yt-dlp")
set(SLAQ_YTDLP_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/yt-dlp")
if(NOT SLAQ_PACKAGE_DEB AND EXISTS "${SLAQ_YTDLP_SUBMODULE_DIR}/yt_dlp/__main__.py")
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_FOUND)
        message(STATUS "Slaq: Building bundled yt-dlp from third_party/yt-dlp submodule")
        add_custom_command(
            OUTPUT "${SLAQ_YTDLP_OUTPUT}"
            COMMAND "${Python3_EXECUTABLE}"
                    "${CMAKE_CURRENT_SOURCE_DIR}/scripts/build_yt_dlp_zipapp.py"
                    "${SLAQ_YTDLP_SUBMODULE_DIR}"
                    "${SLAQ_YTDLP_OUTPUT}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/scripts/build_yt_dlp_zipapp.py"
                "${SLAQ_YTDLP_SUBMODULE_DIR}/yt_dlp/__main__.py"
                "${SLAQ_YTDLP_SUBMODULE_DIR}/yt_dlp/version.py"
            COMMENT "Packaging bundled yt-dlp zipapp"
            VERBATIM
        )
        add_custom_target(slaq-yt-dlp ALL DEPENDS "${SLAQ_YTDLP_OUTPUT}")
        add_dependencies(slaq slaq-yt-dlp)
    else()
        message(STATUS "Slaq: Python3 not found; skipping bundled yt-dlp build")
    endif()
endif()

set_target_properties(slaq PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)

include(GNUInstallDirs)
set(SLAQ_RUNTIME_DESTINATION "${CMAKE_INSTALL_BINDIR}")
if(SLAQ_PACKAGE_DEB)
    include(packaging/deb/CPackDeb.cmake)
endif()
install(TARGETS ${SLAQ_INSTALL_TARGETS}
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${SLAQ_RUNTIME_DESTINATION}
)
if(TARGET slaq-yt-dlp)
    install(PROGRAMS "${SLAQ_YTDLP_OUTPUT}"
        DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()
