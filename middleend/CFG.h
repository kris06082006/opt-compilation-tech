#pragma once

#include "IR.h"
#include "../tools/graph.hpp"

#include <string>
#include <vector>
#include <memory>
#include <unordered_map>
#include <stdexcept>


// Виды рёбер графа
enum class CFGEdgeKind {

    FALLTHROUGH,    // Переход к следующему узлу
    JUMP,           // Безусловный переход
    TRUE_BRANCH,    // Переход при истинном условии
    FALSE_BRANCH,   // Переход при ложном условии
    CALL_RETURN     // Продолжение выполнения после возврата из функции
};


// Данные вершины CFG
struct CFGNodeData {
    std::shared_ptr<IRLabel> label;                         // Метка начала узла
    std::vector<std::shared_ptr<IROperation>> operations;   // Операции внутри узла

    CFGNodeData() = default;

    explicit CFGNodeData(std::shared_ptr<IRLabel> label) : label(std::move(label)) {}
};


// Данные ребра CFG
struct CFGEdgeData {
    CFGEdgeKind kind = CFGEdgeKind::FALLTHROUGH;    // Тип перехода

    CFGEdgeData() = default;

    explicit CFGEdgeData(CFGEdgeKind kind) : kind(kind) {}
};


// Граф потока управления одной функции
class CFGFunction {
public:

    using Graph = graph::orgraph_t<CFGNodeData, CFGEdgeData>;   // Тип используемого ориентированного графа

    using NodeIterator = typename Graph::node_iterator; // Типы итераторов вершин
    using EdgeIterator = typename Graph::edge_iterator; // Типы итераторов ребер


private:
    std::string _name;                                             // Имя функции
    Graph _graph;                                                  // Ориентированный граф функции
    std::unordered_map<std::string, NodeIterator> _label_to_node;  // Соответствие меток вершинам графа

public:

    // Конструктор графа функции
    explicit CFGFunction(const std::string& name) : _name(name) {}


    // Запрещаем копирование графа, поскольку его рёбра хранят итераторы на вершины
    CFGFunction(const CFGFunction&) = delete;
    CFGFunction& operator=(const CFGFunction&) = delete;


    // Геттер имени функции
    const std::string& get_name() const {
        return _name;
    }


    // Добавление вершины в граф
    NodeIterator add_node(const std::shared_ptr<IRLabel>& label) {

        if (!label) {
            throw std::invalid_argument("CFG node requires a valid label!");
        }

        const std::string& name = label->get_name();

        if (_label_to_node.find(name) != _label_to_node.end()) {
            throw std::runtime_error("Duplicate CFG label!");
        }

        // Создаём вершину через универсальный граф
        auto node = _graph.create_node(label);

        // Запоминаем соответствие метки и вершины
        _label_to_node.emplace(name, node);

        return node;
    }


    // Добавление операции в вершину
    void add_operation(NodeIterator node, const std::shared_ptr<IROperation>& operation) {

        if (!operation) {
            throw std::invalid_argument("Cannot add null operation to CFG node!");
        }

        node->get_data().operations.push_back(operation);
    }


    // Добавление ребра между вершинами
    void add_edge(NodeIterator from, NodeIterator to, CFGEdgeKind kind) {

        // Создаём ребро через универсальный граф
        _graph.create_edge(from, to, kind);
    }


    // Поиск вершины по метке
    NodeIterator find_node(const std::string& label) const {

        auto it = _label_to_node.find(label);

        if (it == _label_to_node.end()) {
            throw std::runtime_error("CFG target label not found: " + label);
        }

        return it->second;
    }


    // Получение всех вершин графа
    std::vector<NodeIterator> get_nodes_iterator() {
        return _graph.get_nodes_iterator();
    }


    // Получение количества вершин
    size_t get_node_count() {
        return _graph.get_nodes_iterator().size();
    }


    // Получение количества рёбер
    size_t get_edge_count() {

        size_t count = 0;

        for (auto node : _graph.get_nodes_iterator()) {
            count += node->get_out_edges().size();
        }

        return count;
    }


    // Геттер графа
    Graph& get_graph() {
        return _graph;
    }


    // Константный геттер графа
    const Graph& get_graph() const {
        return _graph;
    }
};


// CFG всей программы
class CFGTranslationUnit {
private:

    // Графы всех функций программы
    std::vector<std::shared_ptr<CFGFunction>> _functions;


public:

    // Добавление графа функции
    void add_function(std::shared_ptr<CFGFunction> function) {

        if (!function) {
            throw std::invalid_argument("Cannot add null function to CFG!");
        }

        _functions.push_back(std::move(function));
    }


    // Геттер графов функций
    const std::vector<std::shared_ptr<CFGFunction>>& get_functions() const {
        return _functions;
    }
};