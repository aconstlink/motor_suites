#include "msl_test.hpp"

#include <motor/log/global.h>
#include <motor/msl/generators/glsl4_generator.h>
#include <motor/msl/generators/hlsl5_generator.h>
#include <motor/msl/parser.h>

#include <algorithm>
#include <initializer_list>

#if defined( _WIN32 )
#include <d3dcompiler.h>
#endif

namespace
{
using namespace motor::core::types;
namespace msl = motor::msl;
using stage_t = msl::shader_type;

size_t occurrences( motor::string_cref_t code, motor::string_cref_t token )
{
    size_t count = 0;
    for( size_t pos = code.find( token ); pos != motor::string_t::npos;
        pos = code.find( token, pos + token.size() ) )
    {
        ++count;
    }

    return count;
}

motor::string_t output_name(
    msl::generated_code_t::shader_cref_t shader, msl::binding const binding )
{
    for( auto const & variable : shader.variables )
    {
        if( variable.fq == msl::flow_qualifier::out && variable.binding == binding )
        {
            return variable.name;
        }
    }

    return {};
}

#if defined( _WIN32 )
bool_t compile_hlsl( motor::string_cref_t code, stage_t const stage )
{
    char_cptrc_t entry = stage == stage_t::vertex_shader     ? "VS"
                         : stage == stage_t::geometry_shader ? "GS"
                                                             : "PS";
    char_cptrc_t target = stage == stage_t::vertex_shader     ? "vs_5_0"
                          : stage == stage_t::geometry_shader ? "gs_5_0"
                                                              : "ps_5_0";

    ID3DBlob * bytecode = nullptr;
    ID3DBlob * errors = nullptr;
    auto const hr = D3DCompile( code.data(), code.size(), "msl_clip_depth", nullptr, nullptr, entry,
        target, D3DCOMPILE_ENABLE_STRICTNESS, 0, &bytecode, &errors );

    if( FAILED( hr ) && errors != nullptr )
    {
        motor::log::global_t::error( motor::string_t(
            static_cast< char_cptr_t >( errors->GetBufferPointer() ), errors->GetBufferSize() ) );
    }

    if( errors != nullptr ) errors->Release();
    if( bytecode != nullptr ) bytecode->Release();

    return SUCCEEDED( hr );
}
#endif

motor::string_t source( char_cptrc_t name, char_cptrc_t geometry, bool_t const pixel )
{
    // Returns in user-defined and injected noise helpers must not convert clip depth.
    motor::string_t code = motor::string_t( "config " ) + name + R"(
    {
        vertex_shader
        {
            in vec4_t vertex : position ;
            out vec4_t clip_coord : position ;
            out vec4_t raw_coord : texcoord0 ;

            float_t keep( float_t v ) { return v ; }

            void main()
            {
                out.clip_coord = in.vertex ;
                out.raw_coord = in.vertex ;

                if( in.vertex.x < 0.0 ) { return ; }
                out.clip_coord.x = keep( in.vertex.x ) ;
                out.clip_coord.y = noise_1d( in.vertex.y ) ;
            }
        }
    )";

    if( geometry != nullptr )
    {
        code += motor::string_t( "geometry_shader { in points ; out " ) + geometry +
                R"([ max_verts = 3 ] ;
            inout vec4_t clip_coord : position ;
            inout vec4_t raw_coord : texcoord0 ;

            void main()
            {
                int_t i = 0 ;
                if( in[i].clip_coord.x < -100.0 ) { return ; }

                out.clip_coord = in[i].clip_coord ;
                out.raw_coord = in[i].raw_coord ;
                emit_vertex() ;
                emit_vertex() ;

                out.clip_coord.x = out.clip_coord.x + 1.0 ;
                emit_vertex() ;
                end_primitive() ;
            }
        }
        )";
    }

    if( pixel )
    {
        code += R"(
        pixel_shader
        {
            in vec4_t raw_coord : texcoord0 ;
            out vec4_t color : color ;
            out float_t fragment_depth : depth ;

            void main()
            {
                out.color = in.raw_coord ;
                out.fragment_depth = 0.375 ;
            }
        }
        )";
    }

    return code + "}";
}

bool_t run_case(
    char_cptrc_t name, char_cptrc_t geometry, std::initializer_list< stage_t > const expected )
{
    bool_t passed = true;
    auto const check = [ & ]( char_cptrc_t description, bool_t const condition )
    {
        motor::log::global_t::test(
            motor::string_t( "[msl clip depth] " ) + name + ": " + description, condition );
        passed = condition && passed;
    };

    bool_t const pixel =
        std::find( expected.begin(), expected.end(), stage_t::pixel_shader ) != expected.end();

    msl::database_t database;
    msl::symbols_t symbols;
    database.insert( msl::parser_t( name ).process( source( name, geometry, pixel ) ), symbols );

    msl::generatable_t resolved;
    if( !msl_test::resolve( database, symbols, name, resolved ) )
    {
        return false;
    }

    msl::generator_t generator( std::move( resolved ) );
    auto const hlsl = generator.generate< msl::hlsl::hlsl5_generator_t >();
    auto const glsl = generator.generate< msl::glsl::glsl4_generator_t >();

    check( "one HLSL source per expected stage",
        msl_test::check_stages( hlsl, msl::api_type::d3d11, expected ) );
    check( "one GLSL source per expected stage",
        msl_test::check_stages( glsl, msl::api_type::gl4, expected ) );
    if( !passed ) return false;

    check( "stream-out contract", ( hlsl.streamout != msl::streamout_type::none ) == !pixel );
    auto const last_stage = geometry == nullptr ? stage_t::vertex_shader : stage_t::geometry_shader;

    for( auto const & shader : hlsl.shaders )
    {
        auto const & raw = shader.codes.front().shader;
        auto const code = msl_test::compact( raw );
        bool_t const convert = pixel && shader.type == last_stage;

        check( "conversion only in the final raster stage",
            ( code.find( "__msl_raster_output__(" ) != motor::string_t::npos ) == convert );

        if( convert )
        {
            auto const position = output_name( shader, msl::binding::position );
            check( "renamed position binding resolved", !position.empty() );

            motor::string_t const value = "value." + position;
            auto const assignment = value + ".z=0.5f*(" + value + ".z+" + value + ".w);";
            motor::string_t const output_type = geometry == nullptr ? "vs_to_ps" : "gs_to_ps";

            check( "one depth conversion in a by-value output helper",
                occurrences( code, assignment ) == 1 &&
                    code.find( "inout" + output_type + "value" ) == motor::string_t::npos &&
                    code.find( "__output__." + position + ".z=" ) == motor::string_t::npos );
        }

        motor::string_t const output = convert ? "__msl_raster_output__(__output__)" : "__output__";
        if( shader.type == stage_t::vertex_shader )
        {
            check( "both early and final vertex returns",
                occurrences( code, "return" + output + ";" ) == 2 );
        }
        else if( shader.type == stage_t::geometry_shader )
        {
            check( "early geometry return precedes the first emit",
                code.find( "return;" ) < code.find( "prim_stream.Append(" ) );
            check( "every emit, including repeated output, uses the correct copy",
                occurrences( code, "prim_stream.Append(" + output + ")" ) == 3 &&
                    occurrences( code, "prim_stream.Append(" ) == 3 );
        }
        else
        {
            auto const depth = output_name( shader, msl::binding::depth );
            check( "explicit pixel depth is untouched",
                !depth.empty() &&
                    code.find( "__output__." + depth + "=0.375;" ) != motor::string_t::npos );
        }

#if defined( _WIN32 )
        check( "generated HLSL compiles", compile_hlsl( raw, shader.type ) );
#endif
    }

    for( auto const & shader : glsl.shaders )
    {
        auto const & code = shader.codes.front().shader;
        check( "GLSL has no depth-conversion helper",
            code.find( "__msl_raster_output__" ) == motor::string_t::npos );
    }

    return passed;
}
} // namespace

int_t main( void_t )
{
    auto const vertex = stage_t::vertex_shader;
    auto const geometry = stage_t::geometry_shader;
    auto const pixel = stage_t::pixel_shader;

    bool_t passed = run_case( "vertex_raster", nullptr, { vertex, pixel } );
    passed = run_case( "geometry_points", "points", { vertex, geometry, pixel } ) && passed;
    passed = run_case( "geometry_lines", "lines", { vertex, geometry, pixel } ) && passed;
    passed = run_case( "geometry_triangles", "triangles", { vertex, geometry, pixel } ) && passed;

    passed = run_case( "vertex_streamout", nullptr, { vertex } ) && passed;
    passed = run_case( "geometry_streamout", "points", { vertex, geometry } ) && passed;

    return msl_test::finish( passed );
}
