#include <iostream>
#include <cassert>
#include <fstream> 
#include <string>
#include "../tools/graph.hpp"
#include "../tools/tree.hpp"

int main() {
    std::cout << "--- Graph Test ---" << std::endl;
    graph::orgraph_t<int, int> my_graph;
    
    auto node_1 = my_graph.create_node(1);
    auto node_2 = my_graph.create_node(2);
    auto node_3 = my_graph.create_node(3);

    auto edge_1_2 = my_graph.create_edge(node_1, node_2, 12);
    auto edge_2_3 = my_graph.create_edge(node_2, node_3, 23);
    auto edge_3_1 = my_graph.create_edge(node_3, node_1, 31); // Cycle

    assert(my_graph.check());
    std::cout << "Graph is valid." << std::endl;

    std::ofstream dot_file("test_graph.dot");
    auto int_formatter = [](int data) {
        return "label=\"" + std::to_string(data) + "\"";
    };
    my_graph.dump_dot(dot_file, int_formatter, int_formatter);
    dot_file.close();

    my_graph.delete_node(node_2);
    assert(my_graph.check());
    std::cout << "Node deleted successfully.\n" << std::endl;


    std::cout << "--- Tree Test ---" << std::endl;
    tree::tree_t<int, int> my_tree;
    
    auto t_root = my_tree.create_node(10);
    auto t_child1 = my_tree.create_node(20);
    auto t_child2 = my_tree.create_node(30);

    my_tree.create_edge(t_root, t_child1, 120);
    my_tree.create_edge(t_root, t_child2, 130);

    assert(my_tree.check());
    std::cout << "Tree is valid. No cycles. Root: " << my_tree.get_root()->get_data() << std::endl;

    // Create a cycle
    my_tree.create_edge(t_child1, t_root, 210);
    
    assert(!my_tree.check()); 
    std::cout << "Cycle detected. Tree is invalid." << std::endl;

    return 0;
}