
#include <motor/memory/global.h>
#include <motor/log/global.h>

#include <motor/std/string>
#include <motor/std/vector>

namespace this_file
{
    using namespace motor::core::types ;

    class test_class
    {
        motor::vector< int_t > _some_data ;

    public:

        test_class( void_t ) noexcept {}
        ~test_class( void_t ) noexcept {}

    };
    motor_typedef( test_class ) ;

    void_t funk( test_class_mtr_safe_t x ) noexcept
    {
        // x was copied
        motor::release( motor::move( x ) ) ;
    }
}

// this test helped finding a bug in mtr release
// functionality.
int main( int argc, char ** argv )
{
    {
        auto o = motor::memory::global_t::create<this_file::test_class>() ;

        //motor::memory::global_t::release( o ) ;
        motor::release( motor::move( o ) ) ;
    }

    {
        auto o = motor::memory::global_t::create<this_file::test_class>() ;

        //motor::memory::global_t::release( o ) ;
        this_file::test_class_mtr_t o2 = motor::move( o ) ;

        motor::release( motor::move( o2 ) ) ;
    }

    {
        auto o = motor::memory::global_t::create<this_file::test_class>() ;

        // funk is supposed to take additional ownership
        this_file::funk( motor::share( o ) ) ;
        // funk is supposed to take over this scopes ownership
        this_file::funk( motor::unique( o ) ) ;
        // should be nullptr 
        motor::release( motor::move( o ) ) ;
    }

    motor::log::global_t::deinit() ;
    motor::memory::global_t::dump_to_std() ;
    
    return 0 ;
}
