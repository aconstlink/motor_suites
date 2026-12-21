

set( tests
    "00_wire.cpp"
    "01_wire_node.cpp"
    "02_wire_node.cpp"
    "03_wire_node_w_slots.cpp"
    "04_variables.cpp"
    "05_trigger_filter_node.cpp"
    )

if( EXISTS "${CMAKE_CURRENT_LIST_DIR}/../motor/wire/kit/time_trafo_node.hpp" )
    list( APPEND tests "06_time_trafo_node.cpp" )
else()
    message( STATUS "Skipping 06_time_trafo_node: motor does not provide time_trafo_node.hpp" )
endif()

foreach( _test ${tests} )

    string( LENGTH ${_test} len )
    math( EXPR app_name_len "${len}-4")
    string( SUBSTRING ${_test} 0 ${app_name_len} app_name )

    #message( length: ${app_name_len})
    #message( substr: ${app_name})

    motor_vs_src_dir( ${_test} ) 

    add_executable( ${app_name} ${_test} ) 
    target_link_libraries( ${app_name} 
      PRIVATE motor::application
      PRIVATE motor::platform
      PRIVATE motor::io
      PRIVATE motor::wire )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_wire" )

    set( data_path ${CMAKE_CURRENT_LIST_DIR} ) 
    target_compile_definitions( ${app_name} PRIVATE -DDATAPATH="${data_path}")

    install( TARGETS ${app_name} EXPORT suites-targets 
      RUNTIME DESTINATION bin )

endforeach()

target_link_libraries( 05_trigger_filter_node PRIVATE motor::gfx motor::format )
