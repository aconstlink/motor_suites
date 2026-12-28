set( visual_tests
    01_vis_convex_hull_2d
    02_vis_ear_triangulation_2d
)

set( tests 00_geometry ${visual_tests} )

foreach( app_name IN LISTS tests )
    motor_vs_src_dir( ${app_name}.cpp )

    add_executable( ${app_name} ${app_name}.cpp )
    target_link_libraries( ${app_name} PRIVATE motor::geometry )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_geometry" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()

target_link_libraries( 00_geometry PRIVATE motor::memory )

foreach( app_name IN LISTS visual_tests )
    target_link_libraries( ${app_name} PRIVATE motor::application motor::platform motor::gfx )
endforeach()

target_link_libraries( 01_vis_convex_hull_2d PRIVATE motor::noise )

if( BUILD_TESTING )
    add_test( NAME 00_geometry COMMAND 00_geometry )
endif()
