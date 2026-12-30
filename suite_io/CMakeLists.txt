set( tests
    00_load
    01_load_store
    02_async
    04_database_load
    05_database_monitor
    06_database_pack
)

foreach( app_name IN LISTS tests )
    add_executable( ${app_name} ${app_name}.cpp io_test.hpp )
    target_link_libraries( ${app_name} PRIVATE motor::io motor::log motor::memory )
    target_compile_definitions( ${app_name} PRIVATE
        IO_TEST_ROOT="${CMAKE_CURRENT_BINARY_DIR}/test_data/${app_name}/$<CONFIG>"
    )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_io" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )

    if( BUILD_TESTING )
        add_test( NAME ${app_name} COMMAND ${app_name} )
        set_tests_properties( ${app_name} PROPERTIES TIMEOUT 15 )
    endif()
endforeach()

foreach( app_name IN ITEMS 00_load 02_async 04_database_load )
    target_compile_definitions( ${app_name} PRIVATE DATAPATH="${CMAKE_CURRENT_SOURCE_DIR}/working" )
endforeach()
