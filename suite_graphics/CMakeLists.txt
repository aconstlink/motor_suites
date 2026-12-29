set( tests
    00_simple_rendering
    01_simple_msl
    02_framebuffer
    03_01_multi_geometry
    03_03_dyn_multi_geometry
    04_framebuffer_mrt
    05_array_object_raw
    06_array_object
    07_texture_array_raw
    08_texture_array
    09_00_stream_out
    09_01_stream_out
    09_02_stream_out
    09_03_stream_out
    10_00_gs_pass_through_raw
    10_01_gs_pass_through
    10_02_gs_generate
    10_03_gs_streamout
    11_0_msl_auto
    11_1_msl_libraries
    11_2_msl_buildins_1
    11_3_msl_buildins_2
    12_noise_texture
    15_wire_shader_slots
    16_ghosting
)

foreach( app_name IN LISTS tests )
    add_executable( ${app_name} ${app_name}.cpp )
    target_link_libraries( ${app_name} PRIVATE motor::application motor::platform motor::graphics )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_graphics" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()

foreach( app_name IN ITEMS 00_simple_rendering 01_simple_msl 02_framebuffer )
    target_sources( ${app_name} PRIVATE shader_quad.hpp )
endforeach()

target_link_libraries( 03_03_dyn_multi_geometry PRIVATE motor::geometry )
target_link_libraries( 04_framebuffer_mrt PRIVATE motor::geometry motor::gfx )

foreach( app_name IN ITEMS 05_array_object_raw 06_array_object )
    target_sources( ${app_name} PRIVATE array_scene.hpp )
    target_link_libraries( ${app_name} PRIVATE motor::geometry )
endforeach()

set( texture_tests 07_texture_array_raw 08_texture_array )
set( shader_tests
    11_0_msl_auto
    11_1_msl_libraries
    11_2_msl_buildins_1
    11_3_msl_buildins_2
    15_wire_shader_slots
)

foreach( app_name IN LISTS texture_tests shader_tests )
    target_sources( ${app_name} PRIVATE shader_quad.hpp )
    target_compile_definitions( ${app_name} PRIVATE DATAPATH="${CMAKE_CURRENT_SOURCE_DIR}" )
    target_link_libraries( ${app_name} PRIVATE motor::io )
endforeach()

foreach( app_name IN LISTS texture_tests )
    target_sources( ${app_name} PRIVATE texture_array.hpp )
    target_link_libraries( ${app_name} PRIVATE motor::format )
endforeach()

foreach( app_name IN LISTS shader_tests )
    target_sources( ${app_name} PRIVATE shader_source.hpp )
endforeach()

target_link_libraries( 10_03_gs_streamout PRIVATE motor::tool )

target_sources( 12_noise_texture PRIVATE shader_quad.hpp )
target_link_libraries( 12_noise_texture PRIVATE motor::noise )

target_link_libraries( 15_wire_shader_slots PRIVATE
    motor::geometry motor::gfx motor::wire motor::property motor::tool
)
