#include <iostream>
#include <cassert>
#include "graph.hpp"

int main() {
    graph::orgraph_t<int, int> my_graph;
    
    auto node_1 = my_graph.create_node(1);
    auto node_2 = my_graph.create_node(2);
    auto node_3 = my_graph.create_node(3);

    auto edge_1_2 = my_graph.create_edge(node_1, node_2, 12);
    auto edge_2_3 = my_graph.create_edge(node_2, node_3, 23);
    auto edge_3_1 = my_graph.create_edge(node_3, node_1, 31);

    assert(my_graph.check());
    std::cout << "Seccess!" << std::endl;

    my_graph.delete_node(node_2);
    assert(my_graph.check());
    std::cout << "Seccess!" << std::endl;

    return 0;
}