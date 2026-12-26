
set( tests
    "00_variable_set.cpp"
    "01_wire_bridge.cpp"
    )

foreach( _test ${tests} )

    string( LENGTH ${_test} len )
    math( EXPR app_name_len "${len}-4")
    string( SUBSTRING ${_test} 0 ${app_name_len} app_name )

    #message( length: ${app_name_len})
    #message( substr: ${app_name})

    motor_vs_src_dir( ${_test} ) 

    add_executable( ${app_name} ${_test} ) 
    target_link_libraries( ${app_name} 
      PRIVATE motor::concurrent 
      PRIVATE motor::memory
      PRIVATE motor::graphics )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_graphics_nov" )

    install( TARGETS ${app_name} EXPORT suites-targets 
      RUNTIME DESTINATION bin )

endforeach()
