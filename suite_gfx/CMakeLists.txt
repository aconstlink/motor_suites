set( visual_tests
    00_text_renderer
    01_00_primitive_renderer_2d
    01_01_primitive_renderer_2d
    02_primitive_renderer_3d
    03_sprite_renderer
    04_sprite_sheet
    05_spline_rendering_3d
    06_keyframes_3d
    07_ppp_hdr
    08_ppp_hdr_fxaa
    09_pr3d_collide
    11_ppp_ssao
    12_ppp_dof
    13_ppp_ssdo
)

set( tests ${visual_tests} 10_bounding_volumes )

foreach( app_name IN LISTS tests )
    add_executable( ${app_name} ${app_name}.cpp )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_gfx" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()

foreach( app_name IN LISTS visual_tests )
    target_link_libraries( ${app_name} PRIVATE motor::application motor::platform motor::gfx )
endforeach()

foreach( app_name IN ITEMS 00_text_renderer 03_sprite_renderer 04_sprite_sheet 07_ppp_hdr )
    target_link_libraries( ${app_name} PRIVATE motor::io motor::format )
    target_compile_definitions( ${app_name} PRIVATE DATAPATH="${CMAKE_CURRENT_SOURCE_DIR}" )
endforeach()

target_sources( 03_sprite_renderer PRIVATE sprite_images.hpp )
target_sources( 04_sprite_sheet PRIVATE sprite_images.hpp )

foreach( app_name IN ITEMS 07_ppp_hdr 08_ppp_hdr_fxaa 11_ppp_ssao 12_ppp_dof 13_ppp_ssdo )
    target_link_libraries( ${app_name} PRIVATE motor::wire )
endforeach()

target_link_libraries( 00_text_renderer PRIVATE motor::property )
target_link_libraries( 07_ppp_hdr PRIVATE motor::property motor::concurrent motor::scene )
target_link_libraries( 10_bounding_volumes PRIVATE motor::math motor::log motor::memory )

if( BUILD_TESTING )
    add_test( NAME gfx_bounding_volumes COMMAND 10_bounding_volumes )
    set_tests_properties( gfx_bounding_volumes PROPERTIES TIMEOUT 30 LABELS "gfx;collide" )
endif()
