set( tests
    00_window
    01_window_listener
    02_window_listener
)

foreach( app_name IN LISTS tests )
    motor_vs_src_dir( ${app_name}.cpp )
    add_executable( ${app_name} ${app_name}.cpp )
    target_link_libraries( ${app_name} PRIVATE motor::application motor::memory )
    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_application" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()
