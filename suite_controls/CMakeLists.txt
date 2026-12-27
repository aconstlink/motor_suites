set( interactive_tests
    04_window_and_device
    05_window_and_gamepad
    06_00_midi_observer
    06_01_midi_akai
    06_02_midi_korg
)

set( tests 00_devices 01_input_mapping ${interactive_tests} )

foreach( app_name IN LISTS tests )
    motor_vs_src_dir( ${app_name}.cpp )

    add_executable( ${app_name} ${app_name}.cpp )
    target_link_libraries( ${app_name} PRIVATE motor::controls motor::memory )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_controls" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()

# Only the interactive examples need a platform carrier.
foreach( app_name IN LISTS interactive_tests )
    target_link_libraries( ${app_name} PRIVATE motor::application motor::platform motor::log )
endforeach()

if( BUILD_TESTING )
    add_test( NAME 00_devices COMMAND 00_devices )
    add_test( NAME 01_input_mapping COMMAND 01_input_mapping )
endif()
