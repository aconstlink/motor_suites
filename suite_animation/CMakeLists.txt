
set( tests
  00_timed_state_machine 01_animation 03_wire_animation
    )

foreach( app_name IN ITEMS ${tests} )
    motor_vs_src_dir( ${app_name}.cpp )
    add_executable( ${app_name} ${app_name}.cpp )
    target_link_libraries( ${app_name} PRIVATE motor::application motor::platform motor::tool )
    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_animation" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
    target_compile_definitions( ${app_name} PRIVATE DATAPATH="${CMAKE_CURRENT_LIST_DIR}" )
endforeach()

target_link_libraries( 01_animation PRIVATE motor::io motor::gfx motor::scene motor::format motor::wire )

target_link_libraries( 03_wire_animation PRIVATE
    motor::io motor::concurrent motor::memory motor::graphics
    motor::gfx motor::property motor::format motor::wire )
