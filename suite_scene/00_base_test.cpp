// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include <motor/scene/component/code_component.h>
#include <motor/scene/node/logic_group.h>
#include <motor/scene/node/logic_leaf.h>
#include <motor/scene/visitor/code_exe_visitor.h>
#include <motor/scene/visitor/log_visitor.h>

#include <motor/log/global.h>
#include <motor/std/vector>
#include <cstdio>

using namespace motor::core::types;

namespace
{
bool_t check_tree( void_t )
{
    motor::vector< motor::scene::node_ptr_t > visited;
    auto const record = [ &visited ]( motor::scene::node_ptr_t const node )
    {
        visited.push_back( node );
    };

    motor::scene::logic_group_t root;
    auto group = motor::shared( motor::scene::logic_group_t() );
    auto leaf = motor::shared( motor::scene::logic_leaf_t() );

    if( !group->add_component( motor::shared( motor::scene::code_component_t( record ) ) ) ||
        !leaf->add_component( motor::shared( motor::scene::code_component_t( record ) ) ) )
    {
        std::fputs( "Could not attach the code components.\n", stderr );
        return false;
    }

    auto const duplicate =
        motor::shared( motor::scene::code_component_t( []( motor::scene::node_ptr_t const ) {} ) );
    if( group->add_component( duplicate ) )
    {
        std::fputs( "The group accepted a second code component.\n", stderr );
        return false;
    }

    auto * const group_node = group.mtr();
    auto * const leaf_node = leaf.mtr();

    if( group->add_child( motor::move( leaf ) ) != motor::scene::ok ||
        root.add_child( motor::move( group ) ) != motor::scene::ok )
    {
        std::fputs( "Could not build the scene tree.\n", stderr );
        return false;
    }

    if( root.get_num_children() != 1 || root.borrow_child( 0 ) != group_node ||
        group_node->borrow_parent() != &root || group_node->get_num_children() != 1 ||
        group_node->borrow_child( 0 ) != leaf_node || leaf_node->borrow_parent() != group_node )
    {
        std::fputs( "The parent and child links do not match.\n", stderr );
        return false;
    }

    motor::scene::node_t::traverser tree( &root );
    motor::scene::log_visitor_t log;
    tree.apply( &log );

    motor::scene::code_exe_visitor_t execute;
    tree.apply( &execute );

    if( visited.size() != 2 || visited[ 0 ] != group_node || visited[ 1 ] != leaf_node )
    {
        std::fputs(
            "Expected exactly one call on the group followed by one on the leaf.\n", stderr );
        return false;
    }

    return true;
}
} // namespace

int_t main( void_t )
{
    bool_t const passed = check_tree();
    motor::log::global_t::deinit();
    return passed ? 0 : 1;
}
