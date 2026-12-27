
set( tests
    "00_text_renderer.cpp"
    "01_00_primitive_renderer_2d.cpp"
    "01_01_primitive_renderer_2d.cpp"
    "02_primitive_renderer_3d.cpp"
    "03_sprite_renderer.cpp"
    "04_sprite_sheet.cpp"
    "05_spline_rendering_3d.cpp"
    "06_keyframes_3d.cpp"
    "07_ppp_hdr.cpp"
    "08_ppp_hdr_fxaa.cpp"
    "09_pr3d_collide.cpp"
    "11_ppp_ssao.cpp"
    "12_ppp_dof.cpp"
    "13_ppp_ssdo.cpp"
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
      PRIVATE motor::io 
      PRIVATE motor::concurrent 
      PRIVATE motor::memory
      PRIVATE motor::application
      PRIVATE motor::graphics
      PRIVATE motor::platform
      PRIVATE motor::gfx
      PRIVATE motor::property
      PRIVATE motor::format )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_gfx" )

    set( data_path ${CMAKE_CURRENT_LIST_DIR} ) 
    target_compile_definitions( ${app_name} PRIVATE -DDATAPATH="${data_path}")

    install( TARGETS ${app_name} EXPORT suites-targets 
      RUNTIME DESTINATION bin )

endforeach()

add_executable( 10_bounding_volumes "10_bounding_volumes.cpp" )
target_link_libraries( 10_bounding_volumes PRIVATE motor::math motor::log motor::memory )
set_target_properties( 10_bounding_volumes PROPERTIES FOLDER "suites/suite_gfx" )
install( TARGETS 10_bounding_volumes EXPORT suites-targets RUNTIME DESTINATION bin )

if( BUILD_TESTING )
    add_test( NAME gfx_bounding_volumes COMMAND 10_bounding_volumes )
    set_tests_properties( gfx_bounding_volumes PROPERTIES TIMEOUT 30 LABELS "gfx;collide" )
endif()
