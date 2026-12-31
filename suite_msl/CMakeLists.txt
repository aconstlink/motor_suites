set( tests
    01_msl_from_file
    02_parser_test
    03_noise_buildins
    04_hlsl_clip_depth
)

foreach( app_name IN LISTS tests )
    add_executable( ${app_name} ${app_name}.cpp msl_test.hpp )
    target_link_libraries( ${app_name} PRIVATE motor::msl )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_msl" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()

target_link_libraries( 01_msl_from_file PRIVATE motor::io )
target_compile_definitions( 01_msl_from_file PRIVATE DATAPATH="${CMAKE_CURRENT_SOURCE_DIR}" )

if( WIN32 )
    target_link_libraries( 04_hlsl_clip_depth PRIVATE d3dcompiler )
endif()

if( BUILD_TESTING )
    add_test( NAME msl_from_file COMMAND 01_msl_from_file )
    add_test( NAME msl_parser COMMAND 02_parser_test )
    add_test( NAME msl_noise_buildins COMMAND 03_noise_buildins )
    add_test( NAME msl_hlsl_clip_depth COMMAND 04_hlsl_clip_depth )

    set_tests_properties( msl_from_file msl_parser msl_noise_buildins msl_hlsl_clip_depth
        PROPERTIES TIMEOUT 30 LABELS "msl" )
    set_property( TEST msl_hlsl_clip_depth APPEND PROPERTY LABELS "graphics" )
endif()
