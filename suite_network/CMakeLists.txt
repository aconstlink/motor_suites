set( tests
    00_client_localhost
    00_server_localhost
    03_client_in_app
)

foreach( app_name IN LISTS tests )
    add_executable( ${app_name} ${app_name}.cpp localhost.hpp )
    target_link_libraries( ${app_name} PRIVATE motor::network motor::platform )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_network" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()

target_sources( 00_client_localhost PRIVATE localhost_client.hpp )
target_sources( 03_client_in_app PRIVATE localhost_client.hpp )
target_link_libraries( 03_client_in_app PRIVATE motor::application )
