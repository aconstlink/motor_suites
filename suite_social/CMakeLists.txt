

set( tests
    "00_twitch_irc_parser.cpp"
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
      PRIVATE motor::application
      PRIVATE motor::platform
      PRIVATE motor::io
      PRIVATE motor::social)

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_social" )

    set( data_path ${CMAKE_CURRENT_LIST_DIR} ) 
    target_compile_definitions( ${app_name} PRIVATE -DDATAPATH="${data_path}")

    install( TARGETS ${app_name} EXPORT suites-targets 
      RUNTIME DESTINATION bin )

endforeach()

# Manual live example. Keep the existing local credential directory in place.
add_executable( 02_client_twitch_irc 02_client_twitch_irc.cpp )
target_link_libraries( 02_client_twitch_irc PRIVATE motor::network motor::platform motor::social motor::io )
target_compile_definitions( 02_client_twitch_irc PRIVATE DATAPATH="${CMAKE_CURRENT_SOURCE_DIR}/../suite_network" )
set_target_properties( 02_client_twitch_irc PROPERTIES FOLDER "suites/suite_social" )
install( TARGETS 02_client_twitch_irc EXPORT suites-targets RUNTIME DESTINATION bin )
