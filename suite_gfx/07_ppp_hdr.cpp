#include <motor/platform/global.h>

#include <motor/concurrent/global.h>
#include <motor/format/global.h>
#include <motor/format/future_items.hpp>
#include <motor/gfx/manager/msl_manager.h>
#include <motor/gfx/postprocess/hdr_postprocess_pipeline.h>
#include <motor/log/global.h>
#include <motor/math/utility/fn.hpp>

#include <motor/scene/component/name_component.hpp>
#include <motor/scene/visitor/graphics/add_msl_to_set_visitor.hpp>
#include <motor/scene/visitor/graphics/connect_msl_slot_visitor.hpp>
#include <motor/scene/visitor/graphics/light_pass_render_visitor.h>
#include <motor/scene/visitor/graphics/render_visitor.h>
#include <motor/scene/visitor/trafo_visitor.h>
#include <motor/scene/visitor/variable_update_visitor.hpp>

#include <motor/tool/imgui/imgui_property.h>
#include <motor/wire/slot/output_slot.h>

using namespace motor::core::types;

namespace
{
// Render an animated glTF scene into the HDR pipeline with separate depth and light passes.
class hdr_app : public motor::application::app
{
    motor_this_typedefs( hdr_app );

    using frontend_t = motor::graphics::gen4::frontend_ptr_t;
    using backend_t = motor::graphics::gen4::backend_t;
    using vec3_t = motor::math::vec3f_t;

    static constexpr uint_t width = 960;
    static constexpr uint_t height = 540;
    static constexpr size_t light_pass = 2;
    static constexpr size_t depth_pass = 3;

    motor::io::database_mtr_t _db = nullptr;
    motor::gfx::msl_manager_mtr_t _shaders = nullptr;
    motor::gfx::hdr_postprocess_pipeline_t _pipe;
    bool_t _show_temp_rt = false;

    motor::scene::node_mtr_t _root = nullptr;
    motor::vector< motor::format::scene_item::camera_item > _cameras;
    size_t _camera_id = 0;

    motor::wire::time_node_mtr_t _start = nullptr;
    motor::wire::funk_node_mtr_t _merge = nullptr;
    motor::format::scene_item::animations_t _animations;
    motor::concurrent::sync_object_t _pose_ready;
    float_t _duration = 0.0f;
    float_t _time = 0.0f;

    motor_typedefs( motor::wire::output_slot< float_t >, float_os );
    motor_typedefs( motor::wire::output_slot< vec3_t >, vec3_os );

    float_os_mtr_t _shininess = motor::shared( float_os_t( 80.0f ) );
    float_os_mtr_t _specular_strength = motor::shared( float_os_t( 30.0f ) );
    float_os_mtr_t _light_intensity = motor::shared( float_os_t( 2.0f ) );
    vec3_os_mtr_t _hemi_top_color = motor::shared( vec3_os_t( vec3_t( 0.0f, 0.0f, 10.0f ) ) );

    bool_t import_scene( void_t ) noexcept
    {
        auto * registry = motor::format::global::register_default_modules(
            motor::shared( motor::format::module_registry_t(), "mod registry" ) );

        motor::property::property_sheet_t properties;
        properties.add_property< motor::string_t >(
            "base_name", motor::property::generic_property< motor::string_t >( "07_ppp_hdr" ) );

        auto future = registry->import_from( motor::io::location_t( "assets.test_scene1.gltf" ),
            _db, motor::shared( std::move( properties ) ) );
        auto * item = future.get();
        motor::release( motor::move( registry ) );

        if( auto * const scene = dynamic_cast< motor::format::scene_item_ptr_t >( item ) )
        {
            _root = motor::move( scene->root );
            _cameras = std::move( scene->cameras );

            _start = motor::move( scene->start_node );
            _merge = motor::move( scene->merger_node );
            _animations = std::move( scene->animations );
            _duration = float_t( scene->keyframe_time_max ) / 1000.0f;
        }

        motor::format::release( motor::move( item ) );

        return _root && !_cameras.empty() && _start && _merge && !_animations.empty() &&
               _duration > 0.0f;
    }

    void_t connect_light_inputs( motor::wire::inputs_ref_t inputs ) noexcept
    {
        auto const connect = [ &inputs ]( char_cptr_t const name, float_os_mtr_t const output )
        {
            auto * const input = inputs.borrow_or_add(
                name, motor::shared( motor::wire::input_slot< float_t >( 0.0f ) ) );

            if( input )
            {
                input->connect( motor::share( output ) );
            }
        };

        connect( "shininess", _shininess );
        connect( "specular_strength", _specular_strength );
        connect( "light_intensity", _light_intensity );

        auto * const color = inputs.borrow_or_add(
            "hemi_top_color", motor::shared( motor::wire::input_slot< vec3_t >() ) );

        if( color )
        {
            color->connect( motor::share( _hemi_top_color ) );
        }
    }

    void_t init_shaders( void_t ) noexcept
    {
        _shaders = motor::shared( motor::gfx::msl_manager_t( motor::share( _db ) ) );

        _shaders->register_funk(
            [ this ]( motor::string_in_t name, motor::graphics::msl_object_mtr_t const msl )
        {
            size_t const pass = name == "light_pass" ? light_pass : depth_pass;
            motor::scene::add_msl_to_set_visitor_t add( pass, motor::share( msl ) );
            motor::scene::node_t::traverser( _root ).apply( &add );

            if( pass == light_pass )
            {
                motor::scene::connect_msl_slot_visitor_t connect( light_pass,
                    [ this ]( motor::wire::inputs_ref_t inputs )
                { this_t::connect_light_inputs( inputs ); } );
                motor::scene::node_t::traverser( _root ).apply( &connect );
            }
        } );

        _shaders->add( "light_pass", motor::io::location_t( "07_ppp_hdr.shaders.light_pass.msl" ) );
        _shaders->add( "depth_pass", motor::io::location_t( "07_ppp_hdr.shaders.depth_pass.msl" ) );
    }

    void_t on_init( void_t ) noexcept override
    {
        _db = motor::shared(
            motor::io::database( motor::io::path_t( DATAPATH ), "./working", "data" ) );

        if( !this_t::import_scene() )
        {
            motor::log::global_t::error(
                "07_ppp_hdr requires an animated scene with a camera in assets.test_scene1.gltf." );
            close();
            return;
        }

        _merge->set_funk(
            [ this ]( motor::wire::funk_node_ptr_t const ) { _pose_ready.set_and_signal(); } );

        this_t::init_shaders();

        _pipe.init();
        _pipe.on_resize_window( width, height );
        _pipe.set_map_to_screen_texture_temp( _pipe.borrow_hdr_fb( 0 )->name() + ".0" );

        // Use the imported geometry's winding order in both passes.
        auto const configure_culling = []( motor::graphics::render_state_sets_ref_t states )
        {
            states.polygon_s.do_change = true;
            states.polygon_s.ss.do_activate = true;
            states.polygon_s.ss.fm = motor::graphics::fill_mode::fill;
            states.polygon_s.ss.ff = motor::graphics::front_face::counter_clock_wise;
            states.polygon_s.ss.cm = motor::graphics::cull_mode::back;
            return true;
        };

        _pipe.borrow_zpre_states()->access_render_state( 0, configure_culling );
        _pipe.borrow_hdr_states()->access_render_state( 0, configure_culling );

        auto window = motor::application::window_info_t::create( 100, 100, int_t( width ),
            int_t( height ), motor::application::graphics_generation::gen4_auto );
        window.window_name = "07 | HDR postprocessing";
        create_window( window );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed )
        {
            close();
        }

        if( sv.resize_changed && sv.resize_msg.w && sv.resize_msg.h )
        {
            _pipe.on_resize_window( uint_t( sv.resize_msg.w ), uint_t( sv.resize_msg.h ) );
        }
    }

    void_t on_update( update_data_in_t ud ) noexcept override
    {
        if( !_shaders )
        {
            return;
        }

        _shaders->on_update();

        _time = motor::math::fn< float_t >::mod( _time + ud.sec_dt, _duration );
        _start->borrow_time_is()->set_value( _time );

        // Wait for all mixers before reading local transforms.
        _pose_ready.reset();
        motor::concurrent::global_t::schedule(
            _start->get_task(), motor::concurrent::schedule_type::pool );
        _pose_ready.wait();

        motor::scene::variable_update_visitor_t variables;
        motor::scene::node_t::traverser( _root ).apply( &variables );

        motor::scene::trafo_visitor_t transforms;
        motor::scene::node_t::traverser( _root ).apply( &transforms );
    }

    void_t on_first_frame(
        window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        _pipe.init_render( fe );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        _shaders->on_render( fe );

        auto * const camera = _cameras[ _camera_id ].cam;
        fe->use( _pipe.borrow_hdr_fb( 0 ) );

        fe->push( _pipe.borrow_zpre_states() );

        motor::scene::render_visitor_t depth( depth_pass, fe, camera );
        motor::scene::node_t::traverser( _root ).apply( &depth );

        fe->pop( backend_t::pop_type::render_state );

        fe->push( _pipe.borrow_hdr_states() );

        motor::gfx::directional_light_t light( vec3_t( 0.0f, -1.0f, 0.0f ) );
        motor::scene::light_pass_render_visitor_t lighting( light_pass, 0, fe, camera, &light );
        motor::scene::node_t::traverser( _root ).apply( &lighting );

        fe->pop( backend_t::pop_type::render_state );

        fe->unuse( backend_t::unuse_type::framebuffer );
        _pipe.render( fe, _show_temp_rt );
    }

    void_t on_frame_done( void_t ) noexcept override
    {
        if( _shaders )
        {
            _shaders->on_frame_done();
        }
    }

    void_t camera_controls( void_t ) noexcept
    {
        if( ImGui::BeginCombo( "Scene camera", _cameras[ _camera_id ].camera_name.c_str() ) )
        {
            for( size_t i = 0; i < _cameras.size(); ++i )
            {
                bool_t const selected = _camera_id == i;

                if( ImGui::Selectable( _cameras[ i ].camera_name.c_str(), selected ) )
                {
                    _camera_id = i;
                }

                if( selected )
                {
                    ImGui::SetItemDefaultFocus();
                }
            }

            ImGui::EndCombo();
        }
    }

    void_t light_controls( void_t ) noexcept
    {
        auto const slider = []( char_cptr_t const name, float_os_mtr_t const slot,
                                float_t const min_value, float_t const max_value )
        {
            float_t value = slot->get_value();

            if( ImGui::SliderFloat( name, &value, min_value, max_value ) )
            {
                slot->set_and_exchange( value );
            }
        };

        slider( "Shininess", _shininess, 0.0f, 100.0f );
        slider( "Specular strength", _specular_strength, 0.0f, 100.0f );
        slider( "Light intensity", _light_intensity, 0.1f, 10.0f );

        auto const color = _hemi_top_color->get_value();
        float_t rgb[ 3 ] = { color.x(), color.y(), color.z() };

        if( ImGui::SliderFloat3( "Upper hemisphere color", rgb, 0.1f, 10.0f ) )
        {
            _hemi_top_color->set_and_exchange( vec3_t( rgb ) );
        }
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "Post Process" ) )
        {
            this_t::camera_controls();
            ImGui::Checkbox( "Show HDR render target", &_show_temp_rt );

            bool_t changed = false;

            for( auto const & sheet : _pipe.property_sheets() )
            {
                changed |= motor::tool::imgui_property::handle( sheet.first, *sheet.second );
            }

            if( changed )
            {
                _pipe.update_properies();
            }
        }
        ImGui::End();

        if( ImGui::Begin( "Light Variables" ) )
        {
            this_t::light_controls();
        }
        ImGui::End();

        return true;
    }

    void_t on_last_frame(
        window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        _shaders->on_render_release( fe );
        _pipe.release_render( fe );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _shaders ) );
        _pipe.release();

        motor::wire::release( motor::move( _start ) );
        motor::wire::release( motor::move( _merge ) );

        for( auto & clip : _animations )
        {
            motor::wire::release( motor::move( clip.node ) );
            motor::wire::release( motor::move( clip.weight ) );
        }

        for( auto & camera : _cameras )
        {
            motor::release( motor::move( camera.cam ) );
            motor::release( motor::move( camera.node ) );
        }

        motor::wire::release( motor::move( _shininess ) );
        motor::wire::release( motor::move( _specular_strength ) );
        motor::wire::release( motor::move( _light_intensity ) );
        motor::wire::release( motor::move( _hemi_top_color ) );

        motor::release( motor::move( _root ) );
        motor::release( motor::move( _db ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< hdr_app >();
}
