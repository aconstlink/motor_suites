set( tests
    00_coord_system
    01_vector
    02_matrix
    03_angle
    04_spline_keyframe
    05_quaternion
)

foreach( app_name IN LISTS tests )
    add_executable( ${app_name} ${app_name}.cpp math_test.hpp )
    target_link_libraries( ${app_name} PRIVATE motor::math )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_math" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )

    if( BUILD_TESTING )
        add_test( NAME ${app_name} COMMAND ${app_name} )
    endif()
endforeach()
