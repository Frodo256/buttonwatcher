cmake_minimum_required(VERSION 3.20)

project(ButtonWatcher
    VERSION 0.1.0
    DESCRIPTION "AsteroidOS lower-button gesture service"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 COMPONENTS Core DBus REQUIRED)

include(GNUInstallDirs)

add_subdirectory(src)

configure_file(buttonwatcher.service.in
    ${CMAKE_BINARY_DIR}/buttonwatcher.service
    @ONLY)

install(FILES ${CMAKE_BINARY_DIR}/buttonwatcher.service
    DESTINATION ${CMAKE_INSTALL_FULL_LIBDIR}/systemd/system)
install(FILES org.asteroidos.ButtonWatcher.conf
    DESTINATION /etc/dbus-1/system.d)

set(CPACK_GENERATOR "DEB")
string(TOLOWER "${CMAKE_PROJECT_NAME}" lcproject_name)
set(CPACK_DEBIAN_FILE_NAME "${lcproject_name}-${CMAKE_PROJECT_VERSION}.ipk")
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "armv7vehf-neon")
set(CPACK_DEBIAN_PACKAGE_SECTION "misc")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "qtbase")
set(CPACK_STRIP_FILES TRUE)
if (NOT CPACK_PACKAGE_CONTACT)
    set(CPACK_PACKAGE_CONTACT "AsteroidOS <community@asteroidos.org>")
endif ()
include(CPack)
