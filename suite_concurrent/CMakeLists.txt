set( tests
    00_test_task
    01_parallel_for
    03_tasks
    04_thread_pool
    05_parallel_for
)

foreach( app_name IN LISTS tests )
    motor_vs_src_dir( ${app_name}.cpp )
    add_executable( ${app_name} ${app_name}.cpp )
    target_link_libraries( ${app_name} PRIVATE motor::concurrent motor::memory )
    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_concurrent" )
    if( BUILD_TESTING )
        add_test( NAME ${app_name} COMMAND ${app_name} )
        set_tests_properties( ${app_name} PROPERTIES TIMEOUT 30 )
    endif()
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()

target_link_libraries( 01_parallel_for PRIVATE motor::log )
target_link_libraries( 05_parallel_for PRIVATE motor::log )
