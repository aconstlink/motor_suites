set( tests
    00_basic_allocator
    00_memory
    01_basics
    02_containers
    04_vector_pod
    07_document
    08_id_registry
)

foreach( app_name IN LISTS tests )
    motor_vs_src_dir( ${app_name}.cpp )
    add_executable( ${app_name} ${app_name}.cpp )
    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_basics" )
    if( BUILD_TESTING )
        add_test( NAME ${app_name} COMMAND ${app_name} )
    endif()
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()

foreach( app_name IN ITEMS 00_memory 01_basics 02_containers 04_vector_pod 07_document )
    target_link_libraries( ${app_name} PRIVATE motor::memory )
endforeach()

target_link_libraries( 07_document PRIVATE motor::core )
target_link_libraries( 08_id_registry PRIVATE motor::core motor::log )
