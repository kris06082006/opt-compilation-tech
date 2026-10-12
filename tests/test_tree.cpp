#include <catch2/catch_test_macros.hpp>
#include "../tools/tree.hpp"

TEST_CASE("Tree Basic Properties", "[tree][root]") {
    tree::tree_t<int, int> t;

    SECTION("Empty tree is valid") {
        REQUIRE(t.check() == true);
        // Пустое дерево возвращает пустой итератор
    }

    SECTION("Single node tree is valid") {
        auto root = t.create_node(10);
        
        REQUIRE(t.check() == true);
        REQUIRE(t.get_root() == root);
        REQUIRE(t.get_root()->get_data() == 10);
    }

    SECTION("Valid multi-level tree with branches") {
        auto root = t.create_node(1);
        auto child1 = t.create_node(2);
        auto child2 = t.create_node(3);
        auto leaf1 = t.create_node(4);
        auto leaf2 = t.create_node(5);

        t.create_edge(root, child1, 12);
        t.create_edge(root, child2, 13);
        t.create_edge(child1, leaf1, 24);
        t.create_edge(child1, leaf2, 25);

        // Эта проверка покрывает корректный возврат в DFS,
        // так как алгоритму придется спускаться и подниматься по параллельным веткам
        REQUIRE(t.check() == true);
        REQUIRE(t.get_root() == root);
    }
}

TEST_CASE("Tree Invalid Topologies", "[tree][invalid]") {
    tree::tree_t<int, int> t;

    SECTION("Multiple roots (Disconnected components)") {
        t.create_node(1);
        t.create_node(2);
        // Два узла без дуг = 2 корня. Дерево невалидно (root_count != 1)
        REQUIRE(t.check() == false); 
    }

    SECTION("Multiple parents for one node") {
        auto root = t.create_node(1);
        auto parent1 = t.create_node(2);
        auto parent2 = t.create_node(3);
        auto shared_child = t.create_node(4);

        t.create_edge(root, parent1, 12);
        t.create_edge(root, parent2, 13);
        t.create_edge(parent1, shared_child, 24);
        t.create_edge(parent2, shared_child, 34); // Ошибка: у child два родителя

        REQUIRE(t.check() == false);
    }
}

TEST_CASE("Tree Cycle Detection", "[tree][cycle]") {
    tree::tree_t<int, int> t;
    
    auto root = t.create_node(1);
    auto child1 = t.create_node(2);
    auto child2 = t.create_node(3);
    
    t.create_edge(root, child1, 12);
    t.create_edge(child1, child2, 23);

    SECTION("Self-loop cycle") {
        t.create_edge(child2, child2, 33); // Узел ссылается сам на себя
        REQUIRE(t.check() == false);
    }

    SECTION("Deep back-edge cycle") {
        t.create_edge(child2, root, 31); // Внук ссылается на деда
        REQUIRE(t.check() == false);
    }

    SECTION("Full ring (No roots at all)") {
        auto r1 = t.create_node(10);
        auto r2 = t.create_node(20);
        auto r3 = t.create_node(30);

        t.create_edge(r1, r2, 12);
        t.create_edge(r2, r3, 23);
        t.create_edge(r3, r1, 31);
        
        // Корней нет (у всех есть входящие дуги), get_root() вернет empty iterator
        REQUIRE(t.check() == false); 
    }
}