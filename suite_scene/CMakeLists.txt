set( geometry_tests
    01_scene_render
    02_scene_variables
    03_scene_animation
    04_scene_animation
    06_manager_render
    07_multi_render_per_msl
    08_light_pass
)

set( gltf_tests 05_scene_gltf 09_lights_gltf )
set( visual_tests ${geometry_tests} ${gltf_tests} )

foreach( app_name IN ITEMS 00_base_test ${visual_tests} )
    add_executable( ${app_name} ${app_name}.cpp )
    target_link_libraries( ${app_name} PRIVATE motor::scene )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_scene" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()

foreach( app_name IN LISTS visual_tests )
    target_link_libraries( ${app_name} PRIVATE
        motor::application motor::platform motor::gfx motor::graphics )
endforeach()

foreach( app_name IN LISTS geometry_tests )
    target_sources( ${app_name} PRIVATE scene_geometry.hpp )
    target_link_libraries( ${app_name} PRIVATE motor::geometry )
endforeach()

foreach( app_name IN LISTS gltf_tests )
    target_link_libraries( ${app_name} PRIVATE motor::io motor::format )
    target_compile_definitions( ${app_name} PRIVATE DATAPATH="${CMAKE_CURRENT_SOURCE_DIR}" )
endforeach()

foreach( app_name IN ITEMS 02_scene_variables 06_manager_render 08_light_pass ${gltf_tests} )
    target_link_libraries( ${app_name} PRIVATE motor::tool )
endforeach()

foreach( app_name IN ITEMS 06_manager_render 07_multi_render_per_msl 08_light_pass )
    target_sources( ${app_name} PRIVATE scene_objects.hpp )
    target_link_libraries( ${app_name} PRIVATE motor::io )
endforeach()

target_link_libraries( 03_scene_animation PRIVATE motor::wire )
foreach( app_name IN ITEMS 04_scene_animation ${gltf_tests} )
    target_sources( ${app_name} PRIVATE scene_animation.hpp )
    target_link_libraries( ${app_name} PRIVATE motor::wire motor::concurrent )
endforeach()

if( BUILD_TESTING )
    add_test( NAME 00_base_test COMMAND 00_base_test )
    set_tests_properties( 00_base_test PROPERTIES LABELS "scene" TIMEOUT 10 )
endif()
