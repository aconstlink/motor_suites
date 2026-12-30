set( tests
    00_mtr
    01_container
)

if( MOTOR_MEMORY_OBSERVER )
    list( APPEND tests 02_memory_observer )
endif()

foreach( app_name IN LISTS tests )
    add_executable( ${app_name} ${app_name}.cpp memory_test.hpp )
    target_link_libraries( ${app_name} PRIVATE motor::memory )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_memory" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )

    if( BUILD_TESTING )
        add_test( NAME ${app_name} COMMAND ${app_name} )
    endif()
endforeach()

if( BUILD_TESTING )
    add_custom_target( suite_memory_tests )
    add_dependencies( suite_memory_tests ${tests} )
endif()
