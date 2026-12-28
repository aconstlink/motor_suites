set( tests
    00_format_load
    01_sprite_sheet
    02_aseprite_json_import
    03_wavefront_obj
    04_gltf
)

foreach( app_name IN LISTS tests )
    motor_vs_src_dir( ${app_name}.cpp )

    add_executable( ${app_name} ${app_name}.cpp format_test.hpp )
    target_link_libraries( ${app_name} PRIVATE motor::format motor::io motor::log motor::memory )
    target_compile_definitions( ${app_name} PRIVATE DATAPATH="${CMAKE_CURRENT_SOURCE_DIR}" )

    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_format" )

    if( BUILD_TESTING )
        add_test( NAME ${app_name} COMMAND ${app_name} )
    endif()

    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()

target_compile_definitions( 01_sprite_sheet PRIVATE
    EXPORT_PATH="${CMAKE_CURRENT_BINARY_DIR}/sprite_sheet/$<CONFIG>"
)

target_link_libraries( 04_gltf PRIVATE motor::scene motor::wire )
