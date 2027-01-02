foreach( app_name IN ITEMS 00_twitch_irc_parser 02_client_twitch_irc )
    add_executable( ${app_name} ${app_name}.cpp )
    target_link_libraries( ${app_name} PRIVATE motor::social )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_social" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()

if( BUILD_TESTING )
    add_test( NAME 00_twitch_irc_parser COMMAND 00_twitch_irc_parser )
    set_tests_properties( 00_twitch_irc_parser PROPERTIES LABELS "social" TIMEOUT 10 )
endif()

# Only the manual live example needs the local Twitch configuration.
target_link_libraries( 02_client_twitch_irc PRIVATE motor::network motor::platform motor::io )
target_compile_definitions( 02_client_twitch_irc PRIVATE DATAPATH="${CMAKE_CURRENT_SOURCE_DIR}/../suite_network" )
