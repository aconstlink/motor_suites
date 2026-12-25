set( tests
    01_density_field
    02_density_normals
    03_active_cells
    04_tetra_cases
    )

foreach( app_name IN ITEMS ${tests} )
    motor_vs_src_dir( ${app_name}.cpp )
    add_executable( ${app_name} ${app_name}.cpp )
    target_link_libraries( ${app_name} PRIVATE
        motor::application motor::platform motor::tool motor::gfx motor::graphics )
    set_target_properties( ${app_name} PROPERTIES FOLDER "suites/suite_voxel" )
    install( TARGETS ${app_name} EXPORT suites-targets RUNTIME DESTINATION bin )
endforeach()
