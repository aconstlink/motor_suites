#include <cstdlib>
#include <limits>
#include <new>
#include <string>
#include <vector>

// Reproduce allocator rebinding without depending on Motor's allocator.
struct allocation_log
{
    std::size_t allocations = 0;
    std::size_t releases = 0;
};

template< class T >
struct allocator
{
    using value_type = T;
    allocation_log * log = nullptr;

    allocator() = default;
    explicit allocator( allocation_log & usage ) noexcept : log( &usage ) {}

    template< class U >
    allocator( allocator<U> const & other ) noexcept : log( other.log ) {}

    template< class U >
    bool operator==( allocator<U> const & other ) const noexcept { return log == other.log; }

    T * allocate( std::size_t n )
    {
        if( n > std::numeric_limits<std::size_t>::max() / sizeof( T ) )
            throw std::bad_array_new_length();
        auto * ptr = static_cast<T *>( std::malloc( n ? n * sizeof( T ) : 1 ) );
        if( !ptr ) throw std::bad_alloc();
        if( log ) ++log->allocations;
        return ptr;
    }

    void deallocate( T * ptr, std::size_t ) noexcept
    {
        if( log ) ++log->releases;
        std::free( ptr );
    }
};

using text = std::basic_string<char, std::char_traits<char>, allocator<char>>;
struct record
{
    int id = 0;
    text message;
};

struct owner
{
    std::vector<record, allocator<record>> data;

    explicit owner( allocation_log & log ) : data( allocator<record>( log ) )
    {
        data.resize( 5 );
    }
};

int main()
{
    allocation_log log;
    {
        owner instance( log );
        if( instance.data.size() != 5 || instance.data.get_allocator().log != &log ) return 1;
        allocator<char> chars( instance.data.get_allocator() );
        text message( 100, 'x', chars );
        if( message.size() != 100 || message.get_allocator().log != &log ) return 1;
    }
    return log.allocations > 0 && log.allocations == log.releases ? 0 : 1;
}
