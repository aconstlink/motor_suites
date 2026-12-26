set( tests
    00_simple_audio_gen
    01_simple_audio_gen
    02_audio_capture_helper
    03_audio_capture_visual
)

foreach( app_name IN LISTS tests )
    motor_vs_src_dir( ${app_name}.cpp )
    add_executable( ${app_name} ${app_name}.cpp )
    target_link_libraries( ${app_name} PRIVATE motor::audio motor::memory motor::platform motor::log )
    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_audio" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()

foreach( app_name IN ITEMS 00_simple_audio_gen 01_simple_audio_gen 03_audio_capture_visual )
    target_link_libraries( ${app_name} PRIVATE motor::application motor::tool motor::concurrent )
endforeach()
