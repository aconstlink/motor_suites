#include <motor/core/document.hpp>
#include <motor/memory/global.h>
#include <string_view>

namespace
{
    bool check_input()
    {
        motor::core::document doc( "This is a line\n\t{\n\t   this   also\n\t\t{\n  \t\tand this\n\t}\n}" );
        constexpr std::string_view expected[] =
            { "This", "is", "a", "line", "{", "this", "also", "{", "and", "this", "}", "}" };
        constexpr size_t counts[] = { 4, 1, 2, 1, 2, 1, 1 };
        constexpr size_t indents[] = { 0, 1, 1, 2, 2, 1, 0 };

        bool ok = true;
        size_t line = 0, index = 0;
        doc.for_each_line( [&]( motor::core::document::line_view const & view )
        {
            ok = ok && line < 7 && view.indent() == indents[line] && view.get_num_tokens() == counts[line];
            for( size_t i = 0; i < view.get_num_tokens(); ++i, ++index )
                ok = ok && index < 12 && view.get_token( i ) == expected[index];
            ++line;
        } );
        if( !ok || line != 7 || index != 12 ) return false;

        index = 0;
        doc.for_each_token( [&]( size_t, size_t, std::string_view const & token )
        {
            ok = ok && index < 12 && token == expected[index];
            ++index;
        } );
        return ok && index == 12;
    }

    bool check_output()
    {
        motor::core::document doc;
        doc.println( "hello line   " );
        doc.println( "" );
        doc.println( "in vec3_t pos : position ;" );
        doc.println( " " );
        doc.println( "{" );
        doc.section_open();
        doc.println( "hello another line " );
        doc.section_close();
        doc.println( "}" );
        return doc.to_string() == "hello line\n\nin vec3_t pos : position ;\n\n{\n\thello another line\n}\n";
    }
}

int main()
{
    auto const initial = motor::memory::global::get_sib();
    if( !check_input() ) return 1;
    if( !check_output() ) return 2;
    return motor::memory::global::get_sib() == initial ? 0 : 3;
}
