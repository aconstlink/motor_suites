set( tests
    00_variable_set
    01_wire_bridge
)

foreach( app_name IN LISTS tests )
    add_executable( ${app_name} ${app_name}.cpp )
    target_link_libraries( ${app_name} PRIVATE motor::graphics motor::memory )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_graphics_nov" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )

    if( BUILD_TESTING )
        add_test( NAME ${app_name} COMMAND ${app_name} )
    endif()
endforeach()

target_link_libraries( 01_wire_bridge PRIVATE motor::wire )
