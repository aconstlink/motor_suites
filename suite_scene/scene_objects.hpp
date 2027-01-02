// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include <motor/scene/component/graphics/geometry_name_component.hpp>
#include <motor/scene/component/graphics/msl_set_component.hpp>
#include <motor/scene/component/name_component.hpp>
#include <motor/scene/component/trafo3d_component.h>
#include <motor/scene/node/logic_group.h>
#include <motor/scene/node/logic_leaf.h>

namespace scene_objects
{
using namespace motor::core::types;

// The shader manager attaches a variable set to each named leaf once its shader is ready.
inline void_t add_object( motor::scene::logic_group_ref_t root, motor::string_in_t name,
    motor::string_in_t geometry, motor::math::vec3f_in_t position )
{
    motor::math::m3d::trafof_t transform;
    transform.set_translation( position );

    motor::scene::logic_leaf_t object;
    object.add_component( motor::shared( motor::scene::name_component_t( name ) ) );
    object.add_component( motor::shared( motor::scene::trafo3d_component_t( transform ) ) );
    object.add_component( motor::shared( motor::scene::geometry_name_component_t( geometry ) ) );
    object.add_component( motor::shared( motor::scene::msl_set_component_t() ) );

    root.add_child( motor::shared( std::move( object ) ) );
}

inline motor::math::vec4f_t color( motor::string_in_t name, float_t const intensity )
{
    if( name == "Blue cube" )
    {
        return motor::math::vec4f_t( 0.0f, 0.0f, intensity, 1.0f );
    }
    if( name == "Red tetrahedron" )
    {
        return motor::math::vec4f_t( intensity, 0.0f, 0.0f, 1.0f );
    }
    return motor::math::vec4f_t( 0.0f, intensity, 0.0f, 1.0f );
}

inline motor::string_t color_shader( void_t )
{
    return R"(
    config scene_color
    {
        vertex_shader
        {
            mat4_t proj : projection ;
            mat4_t view : view ;
            mat4_t world : world ;

            in vec3_t pos : position ;
            in vec3_t nrm : normal ;
            out vec4_t pos : position ;
            out vec3_t nrm : normal ;

            void main()
            {
                out.pos = proj * view * world * vec4_t( in.pos * 10.0, 1.0 ) ;
                out.nrm = normalize( world * vec4_t( in.nrm, 0.0 ) ).xyz ;
            }
        }

        pixel_shader
        {
            vec4_t color ;
            in vec3_t nrm : normal ;
            out vec4_t color0 : color0 ;

            void main()
            {
                vec3_t dir = normalize( vec3_t( 1.0, 1.0, 0.5 ) ) ;
                float_t light = max( 0.0, dot( normalize( in.nrm ), dir ) ) ;
                out.color0 = vec4_t( color.xyz * light, 1.0 ) ;
            }
        }
    })";
}
} // namespace scene_objects
