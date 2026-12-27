set(BUTTONWATCHER_SOURCES
    main.cpp
    buttonwatcher.cpp
    buttonwatcher_adaptor.cpp
)

qt_add_executable(buttonwatcher ${BUTTONWATCHER_SOURCES})

target_link_libraries(buttonwatcher PRIVATE
    Qt6::Core
    Qt6::DBus
)

install(TARGETS buttonwatcher
    RUNTIME DESTINATION ${CMAKE_INSTALL_FULL_SBINDIR})
