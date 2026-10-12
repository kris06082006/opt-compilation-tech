#include <catch2/catch_test_macros.hpp>
#include <sstream>
#include <string>
#include "../tools/graph.hpp"

TEST_CASE("Graph Node Operations", "[orgraph][node]") {
    graph::orgraph_t<int, int> g;

    SECTION("Create nodes and get data") {
        auto n1 = g.create_node(10);
        auto n2 = g.create_node(20);

        REQUIRE(n1->get_data() == 10);
        REQUIRE(n2->get_data() == 20);
        REQUIRE(g.get_nodes_iterator().size() == 2);
        REQUIRE(g.check() == true);
    }

    SECTION("Modify node data") {
        auto n1 = g.create_node(5);
        n1->get_data() = 42; // Проверяем неконстантный геттер
        REQUIRE(n1->get_data() == 42);
    }
}

TEST_CASE("Graph Edge Operations", "[orgraph][edge]") {
    graph::orgraph_t<int, std::string> g; // Проверяем разные типы для узлов и дуг

    auto n1 = g.create_node(1);
    auto n2 = g.create_node(2);
    auto n3 = g.create_node(3);

    SECTION("Create edges and verify connections") {
        auto e1 = g.create_edge(n1, n2, "edge_1_2");

        REQUIRE(e1->get_data() == "edge_1_2");
        REQUIRE(e1->get_from() == n1);
        REQUIRE(e1->get_to() == n2);

        // Проверяем списки связей в узлах
        REQUIRE(n1->get_out_edges().size() == 1);
        REQUIRE(n1->get_in_edges().empty());
        
        REQUIRE(n2->get_in_edges().size() == 1);
        REQUIRE(n2->get_out_edges().empty());
        
        REQUIRE(g.check() == true);
    }

    SECTION("Replace previous node") {
        auto e = g.create_edge(n1, n2, "e");
        g.replace_prev_node(e, n3); // Переносим начало дуги с n1 на n3

        REQUIRE(e->get_from() == n3);
        REQUIRE(n1->get_out_edges().empty()); // У n1 больше нет исходящих
        REQUIRE(n3->get_out_edges().size() == 1); // У n3 появилась исходящая
        REQUIRE(g.check() == true);

        // Проверка холостого вызова (замена на того же предка)
        g.replace_prev_node(e, n3);
        REQUIRE(e->get_from() == n3);
    }

    SECTION("Replace next node") {
        auto e = g.create_edge(n1, n2, "e");
        g.replace_next_node(e, n3); // Переносим конец дуги с n2 на n3

        REQUIRE(e->get_to() == n3);
        REQUIRE(n2->get_in_edges().empty());
        REQUIRE(n3->get_in_edges().size() == 1);
        REQUIRE(g.check() == true);

        // Проверка холостого вызова
        g.replace_next_node(e, n3);
        REQUIRE(e->get_to() == n3);
    }
}

TEST_CASE("Graph Deletion Operations", "[orgraph][delete]") {
    graph::orgraph_t<int, int> g;
    auto n1 = g.create_node(1);
    auto n2 = g.create_node(2);
    auto n3 = g.create_node(3);

    auto e12 = g.create_edge(n1, n2, 12);
    auto e23 = g.create_edge(n2, n3, 23);
    auto e31 = g.create_edge(n3, n1, 31);

    SECTION("Delete edge explicitly") {
        g.delete_edge(e12);
        
        REQUIRE(n1->get_out_edges().empty());
        REQUIRE(n2->get_in_edges().empty());
        REQUIRE(g.check() == true);
    }

    SECTION("Delete node cascades to edges") {
        g.delete_node(n2); // Должны удалиться e12 и e23
        
        REQUIRE(g.get_nodes_iterator().size() == 2); // Остались n1 и n3
        REQUIRE(n1->get_out_edges().empty()); // e12 удалена
        REQUIRE(n3->get_in_edges().empty());  // e23 удалена
        
        // Дуга e31 должна остаться нетронутой
        REQUIRE(n3->get_out_edges().size() == 1);
        REQUIRE(n1->get_in_edges().size() == 1);
        
        REQUIRE(g.check() == true);
    }
}

TEST_CASE("Graph Void Type Specialization", "[orgraph][void]") {
    // Проверяем работу std::conditional_t для типа void
    graph::orgraph_t<void, void> g;

    SECTION("Can create nodes and edges with void types") {
        auto n1 = g.create_node();
        auto n2 = g.create_node();
        auto e = g.create_edge(n1, n2);

        // Убеждаемся, что всё скомпилировалось, связи работают, а граф валиден
        REQUIRE(g.get_nodes_iterator().size() == 2);
        REQUIRE(n1->get_out_edges().size() == 1);
        REQUIRE(g.check() == true);
    }
}

TEST_CASE("Graph DOT Export", "[orgraph][export]") {
    graph::orgraph_t<int, int> g;
    auto n1 = g.create_node(100);
    auto n2 = g.create_node(200);
    g.create_edge(n1, n2, 300);

    SECTION("Dump to DOT format") {
        std::ostringstream oss;
        
        auto formatter = [](int data) {
            return "label=\"" + std::to_string(data) + "\"";
        };

        g.dump_dot(oss, formatter, formatter);
        std::string dot_output = oss.str();

        // Проверяем наличие ключевых элементов формата DOT в строке
        REQUIRE(dot_output.find("digraph G {") != std::string::npos);
        REQUIRE(dot_output.find("label=\"100\"") != std::string::npos);
        REQUIRE(dot_output.find("label=\"200\"") != std::string::npos);
        REQUIRE(dot_output.find("label=\"300\"") != std::string::npos);
        REQUIRE(dot_output.find("->") != std::string::npos); // Проверка символа связи
    }
}