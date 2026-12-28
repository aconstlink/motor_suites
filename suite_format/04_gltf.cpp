#include "format_test.hpp"

#include <motor/scene/global.h>
#include <motor/wire/release.hpp>

using namespace motor::core::types;

namespace
{
bool_t check_scene( motor::format::scene_item_cref_t scene )
{
    if( !scene.root || scene.materials.size() != 1 || scene.materials.front().name != "Material" )
    {
        std::fprintf( stderr, "Expected a scene root and one material named Material.\n" );
        return false;
    }

    if( scene.cameras.size() != 1 )
    {
        std::fprintf( stderr, "Expected one camera in simple_camera.gltf.\n" );
        return false;
    }

    auto const & camera = scene.cameras.front();

    if( camera.camera_name != "Camera" || !camera.node || !camera.cam ||
        !camera.cam->is_perspective() )
    {
        std::fprintf( stderr, "Expected a perspective camera named Camera.\n" );
        return false;
    }

    if( !scene.start_node || !scene.merger_node || scene.animations.size() != 1 )
    {
        std::fprintf( stderr, "Expected an animation graph with one clip.\n" );
        return false;
    }

    auto const & clip = scene.animations.front();

    if( clip.name != "CameraAction" || !clip.node || !clip.weight || scene.keyframe_time_min != 0 ||
        scene.keyframe_time_max != 1791 )
    {
        std::fprintf( stderr, "Expected CameraAction from 0 to 1791 ms.\n" );
        return false;
    }

    return true;
}

bool_t import_scene( motor::format::module_registry_ref_t modules, motor::io::database_ref_t db )
{
    motor::io::location_t const location( "gltf.simple_camera.simple_camera.gltf" );
    auto * item = modules.import_from( location, &db ).get();

    auto * scene = dynamic_cast< motor::format::scene_item_ptr_t >( item );
    bool_t const ok = scene && check_scene( *scene );

    if( scene )
    {
        // Disconnect the animation graph before releasing the scene and its cameras.
        motor::wire::release( motor::move( scene->start_node ) );
        motor::wire::release( motor::move( scene->merger_node ) );

        for( auto & clip : scene->animations )
        {
            motor::wire::release( motor::move( clip.node ) );
            motor::wire::release( motor::move( clip.weight ) );
        }
    }
    else
    {
        std::fprintf( stderr, "Could not import simple_camera.gltf as a scene.\n" );
    }

    motor::format::release( motor::move( item ) );
    return ok;
}
} // namespace

int_t main( void_t )
{
    motor::scene::global::init();
    int_t const result = format_test::run( import_scene );
    motor::scene::global::deinit();

    return result;
}
