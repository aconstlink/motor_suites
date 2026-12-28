set( gi_sources
    03_gi.cpp
    cornell.hpp
    radiosity.hpp
    voxel_cones.hpp
)

motor_vs_src_dir( 03_gi.cpp )
add_executable( 03_gi ${gi_sources} )
target_link_libraries( 03_gi PRIVATE
    motor::io
    motor::concurrent
    motor::memory
    motor::application
    motor::graphics
    motor::platform
    motor::gfx
    motor::property
)

set_target_properties( 03_gi PROPERTIES FOLDER "suites/techniques/gi" )
install( TARGETS 03_gi EXPORT suites-targets RUNTIME DESTINATION bin )
