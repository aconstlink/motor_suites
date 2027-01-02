set( tests
    00_permutation_table
    01_value_noise
    02_gradient_noise
    03_fbm
)

foreach( app_name IN LISTS tests )
    add_executable( ${app_name} ${app_name}.cpp noise_test.hpp )
    target_link_libraries( ${app_name} PRIVATE motor::noise )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_noise" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )

    if( BUILD_TESTING )
        add_test( NAME ${app_name} COMMAND ${app_name} )
        set_tests_properties( ${app_name} PROPERTIES LABELS "noise" TIMEOUT 10 )
    endif()
endforeach()
