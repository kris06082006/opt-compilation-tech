#ifndef GRAPH_HPP
#define GRAPH_HPP

#include <list>
#include <vector>
#include <utility>
#include <iterator>
#include <ostream>
#include <type_traits>

#include <stdexcept>

// Макрос проверки
#ifdef DEBUG
    #define GRAPH_ASSERT(condition, message) \
        do { \
            if (!(condition)) { \
                throw std::logic_error(message); \
            } \
        } while (false)
#else
    #define GRAPH_ASSERT(condition, message) do { } while (false)
#endif

namespace graph {
// структура, для хранения пустоты, если пользователь выберет тип void
struct void_data_t {};

// проверка на разрешенные типы
template<typename T>
constexpr bool is_valid_data_v = (std::is_copy_constructible_v<T> && std::is_copy_assignable_v<T>) || std::is_void_v<T>;

// шаблонный класс орграфа
template <typename Tnode_data, 
          typename Tedge_data, 
          typename = std::enable_if_t<is_valid_data_v<Tnode_data>>, // std::enable_if_t запрещает компиляцию, 
          typename = std::enable_if_t<is_valid_data_v<Tedge_data>>  // если типы Tnode_data или Tedge_data не пройдут проверку выше
>
class orgraph_t {

public:
    class node_t;
    class edge_t;

    using node_iterator = typename std::list<node_t>::iterator;
    using const_node_iterator = typename std::list<node_t>::const_iterator;
    using edge_iterator = typename std::list<edge_t>::iterator;
    using const_edge_iterator = typename std::list<edge_t>::const_iterator;


    class node_t {
    private:
        friend class orgraph_t;
        // если передан тип void, используем void_data_t, наче используем сам тип данных.
        using node_storage_t = std::conditional_t<std::is_void_v<Tnode_data>, void_data_t, Tnode_data>;
        node_storage_t _data;

        std::list<edge_iterator> _in_edges;
        std::list<edge_iterator> _out_edges;
        
    public:
        // шаблонный конструктор, принимает любое количество аргументов (Args&&...)
        template<typename... Args>
        explicit node_t(Args&&... args) {
            if constexpr (std::is_void_v<Tnode_data>) {
                _data = void_data_t{};
            }
            else {
                _data = Tnode_data(std::forward<Args>(args)...);
            }
        } 

        auto& get_data() {
            return _data;
        }

        const auto& get_data() const {
            return _data;
        }
        
        const std::list<edge_iterator>& get_in_edges() const { return _in_edges; }
        const std::list<edge_iterator>& get_out_edges() const { return _out_edges; }
    };

    class edge_t {
    private:
        friend class orgraph_t;
        // если передан тип void, используем void_data_t, наче используем сам тип данных.
        using edge_storage_t = std::conditional_t<std::is_void_v<Tedge_data>, void_data_t, Tedge_data>;
        edge_storage_t _data;

        node_iterator _from;
        node_iterator _to;

    public:
        template<typename... Args>
        explicit edge_t(node_iterator from, node_iterator to, Args&&... args) 
            : _from(from), _to(to) 
        {
            if constexpr (std::is_void_v<Tedge_data>) {
                _data = void_data_t{};
            } 
            else {
                _data = Tedge_data(std::forward<Args>(args)...);
            }
        }
        auto& get_data() {
            return _data;
        }

        const auto& get_data() const {
            return _data;
        }
        
        node_iterator get_from() const { return _from; }
        node_iterator get_to() const { return _to; }
    };

    virtual ~orgraph_t() = default;

private:
    std::list<node_t> _nodes;
    std::list<edge_t> _edges;

public:

    // Метод возвращает массив итераторов на все узлы графа
    std::vector<node_iterator> get_nodes_iterator() {
        std::vector<node_iterator> iterators;
        for (auto it = _nodes.begin(); it != _nodes.end(); ++it){
            iterators.push_back(it);
        }
        return iterators;
    }

    /*Метод создания нового узла с произвольными аргументами, передаваемыми в
      конструктор пользовательских данных этого узла. Создаёт узел без связанных дуг.
      Возвращает итератор на созданный узел*/
    template <typename... Args>
    node_iterator create_node (Args&&... args) {
        _nodes.emplace_back(std::forward<Args>(args)...);
        return std::prev(_nodes.end()); 
    }
    /*Метод создания новой дуги с произвольными аргументами, передаваемыми в
      конструктор пользовательских данных дуги. Создаёт дугу между двумя узлами,
      итераторы на которых указаны в аргументах. Возвращает итератор на созданную дугу.
    */
    template <typename... Args>
    edge_iterator create_edge (node_iterator from, node_iterator to, Args&&... args) {
        _edges.emplace_back(from, to, std::forward<Args>(args)...);
        auto edge_it = std::prev(_edges.end());

        //добавляем новую дугу в список исходящих для from и список входящих для to
        from->_out_edges.push_back(edge_it);
        to->_in_edges.push_back(edge_it);

        GRAPH_ASSERT(check(), "Graph broke after creating the edge");
        return edge_it;
    }
    //Метод замены предка дуги. Принимает итератор на дугу и итератор на нового предка дуги.
    void replace_prev_node(edge_iterator edge, node_iterator new_prev) {
        if (edge->_from == new_prev) return;

        // отвязываем дугу от старого предка и привязываем к новому
        edge->_from->_out_edges.remove(edge);
        edge->_from = new_prev;
        new_prev->_out_edges.push_back(edge);

        GRAPH_ASSERT(check(), "Graph broke after replacing previous node");
    }
    //Метод замены потомка дуги. Принимает итератор на дугу и итератор на нового потомка дуги.
    void replace_next_node(edge_iterator edge, node_iterator new_next) {
        if (edge->_to == new_next) return;
        edge->_to->_in_edges.remove(edge);
        edge->_to = new_next;
        new_next->_in_edges.push_back(edge);

        GRAPH_ASSERT(check(), "Graph broke after replacing next node");
    }
    //Метод удаления узла. Принимает итератор на удаляемый узел. Удаляет сам узел и все связанные с ним дуги.
    void delete_edge(edge_iterator edge) {
        edge->_from->_out_edges.remove(edge);
        edge->_to->_in_edges.remove(edge);
        _edges.erase(edge);

        GRAPH_ASSERT(check(), "Graph broke after deleting edge");
    }
    //Метод удаления дуги. Принимает итератор на удаляемую дугу. Удаляет только эту дугу.
    void delete_node(node_iterator node) {

        while (!node->_out_edges.empty()) {
            delete_edge(node->_out_edges.front());
        }

        while (!node->_in_edges.empty()) {
            delete_edge(node->_in_edges.front());
        }

        _nodes.erase(node);

        GRAPH_ASSERT(check(), "Graph broke after deleting node");
    }
    //Метод проверки корректности графа.
    bool check() const {
        size_t edges_count = 0;
        for (auto node_it = _nodes.begin(); node_it != _nodes.end(); ++node_it) { // проходимся по всем узлам графа
            for (auto edge_it : node_it->_out_edges) {                            // проходимся по исходящим дугам текущего узла
                if (edge_it->_from != node_it) {                                  // проверяем действительно ли исходящим дуги ссылаются на узел как на источник
                    return false;
                }
            }
            for (auto edge_it : node_it->_in_edges) {                             // проходимся по входящим дугам текущего узла
                if (edge_it->_to != node_it) {                                    // проверяем действительно ли входящие дуги ссылаются на узел как на приемник
                    return false;
                }
            }
            edges_count += node_it->_out_edges.size();                            // считаем общее количество дуг
        }
        if (edges_count != _edges.size()) {                                       // сравниваем посчитанное нами количество дуг с размером списка дуг графа
            return false;
        }

        return true;
    }

    //Метод экспорта графа в формат DOT
    template<typename NodeFormatter, typename EdgeFormatter>
    void dump_dot(std::ostream& os, NodeFormatter format_node, EdgeFormatter format_edge) const {
        os << "digraph G {\n";

        // Описываем узлы
        for (auto it = _nodes.begin(); it != _nodes.end(); ++it) {
            // Используем адрес узла в памяти (&(*it)) как уникальный идентификатор в файле
            os << "  node_" << &(*it) 
               << " [" << format_node(it->get_data()) << "];\n";
        }

        // Описываем дуги
        for (auto it = _edges.begin(); it != _edges.end(); ++it) {
            os << "  node_" << &(*(it->_from)) << " -> node_" << &(*(it->_to)) 
               << " [" << format_edge(it->get_data()) << "];\n";
        }

        os << "}\n";
    }
};

}

#endif