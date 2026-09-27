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

template<typename T>
constexpr bool is_valid_data_v = (std::is_copy_constructible_v<T> && std::is_copy_assignable_v<T>) || std::is_void_v<T>;

template <typename Tnode_data, 
          typename Tedge_data, 
          typename = std::enable_if_t<is_valid_data_v<Tnode_data>>,
          typename = std::enable_if_t<is_valid_data_v<Tedge_data>>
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
        Tnode_data data_;

        std::list<edge_iterator> in_edges_;
        std::list<edge_iterator> out_edges_;
        
    public:
        template<typename... Args>
        explicit node_t(Args&&... args) : data_(std::forward<Args>(args)...) {}

        Tnode_data& get_data() { return data_; }
        const Tnode_data& get_data() const { return data_; }
        
        const std::list<edge_iterator>& get_in_edges() const { return in_edges_; }
        const std::list<edge_iterator>& get_out_edges() const { return out_edges_; }
    };

    class edge_t {
    private:
        friend class orgraph_t;
        Tedge_data data_;

        node_iterator from_;
        node_iterator to_;

    public:
        template<typename... Args>
        explicit edge_t(node_iterator from, node_iterator to, Args&&... args) 
            : from_(from), to_(to), data_(std::forward<Args>(args)...) {}

        Tedge_data& get_data() { return data_; }
        const Tedge_data& get_data() const { return data_; }
        
        node_iterator get_from() const { return from_; }
        node_iterator get_to() const { return to_; }
    };

    virtual ~orgraph_t() = default;

private:
    std::list<node_t> nodes_;
    std::list<edge_t> edges_;

public:
    std::vector<node_iterator> get_node_iterator() {
        std::vector<node_iterator> iterators;
        for (auto it = nodes_.begin(); it != nodes_.end(); ++it){
            iterators.push_back(it);
        }
        return iterators;
    }

    /*Метод создания нового узла с произвольными аргументами, передаваемыми в
      конструктор пользовательских данных этого узла. Создаёт узел без связанных дуг.
      Возвращает итератор на созданный узел*/
    template <typename... Args>
    node_iterator create_node (Args&&... args) {
        nodes_.emplace_back(std::forward<Args>(args)...);
        return std::prev(nodes_.end()); 
    }
    /*Метод создания новой дуги с произвольными аргументами, передаваемыми в
      конструктор пользовательских данных дуги. Создаёт дугу между двумя узлами,
      итераторы на которых указаны в аргументах. Возвращает итератор на созданную дугу.
    */
    template <typename... Args>
    edge_iterator create_edge (node_iterator from, node_iterator to, Args&&... args) {
        edges_.emplace_back(from, to, std::forward<Args>(args)...);
        auto edge_it = std::prev(edges_.end());
        from->out_edges_.push_back(edge_it);
        to->in_edges_.push_back(edge_it);

        GRAPH_ASSERT(check(), "Graph broke after creating the edge");
        return edge_it;
    }
    //Метод замены предка дуги. Принимает итератор на дугу и итератор на нового предка дуги.
    void replace_prev_node(edge_iterator edge, node_iterator new_prev) {
        edge->from_->out_edges_.remove(edge);
        edge->from_ = new_prev;
        new_prev->out_edges_.push_back(edge);

        GRAPH_ASSERT(check(), "Graph broke after replacing previous node");
    }
    //Метод замены потомка дуги. Принимает итератор на дугу и итератор на нового потомка дуги.
    void replace_next_node(edge_iterator edge, node_iterator new_next) {
        edge->to_->in_edges_.remove(edge);
        edge->to_ = new_next;
        new_next->in_edges_.push_back(edge);

        GRAPH_ASSERT(check(), "Graph broke after replacing next node");
    }
    //Метод удаления узла. Принимает итератор на удаляемый узел. Удаляет сам узел и все связанные с ним дуги.
    void delete_edge(edge_iterator edge) {
        edge->from_->out_edges_.remove(edge);
        edge->to_->in_edges_.remove(edge);
        edges_.erase(edge);

        GRAPH_ASSERT(check(), "Graph broke after deleting edge");
    }
    //Метод удаления дуги. Принимает итератор на удаляемую дугу. Удаляет только эту дугу.
    void delete_node(node_iterator node) {
        std::list<edge_iterator> out_edges_copy = node->out_edges_;
        std::list<edge_iterator> in_edges_copy = node->in_edges_;

        for (auto it : out_edges_copy) {
            delete_edge(it);
        }

        for (auto it : in_edges_copy) {
            delete_edge(it);
        }
        nodes_.erase(node);

        GRAPH_ASSERT(check(), "Graph broke after deleting node");
    }
    //Метод проверки корректности графа.
    bool check() const {
        size_t edges_count = 0;
        for (auto node_it = nodes_.begin(); node_it != nodes_.end(); ++node_it) { // проходимся по всем узлам графа
            for (auto edge_it : node_it->out_edges_) {                            // проходимся по исходящим дугам текущего узла
                if (edge_it->from_ != node_it) {                                  // проверяем действительно ли исходящим дуги ссылаются на узел как на источник
                    return false;
                }
            }
            for (auto edge_it : node_it->in_edges_) {                             // проходимся по входящим дугам текущего узла
                if (edge_it->to_ != node_it) {                                    // проверяем действительно ли входящие дуги ссылаются на узел как на приемник
                    return false;
                }
            }
            edges_count += node_it->out_edges_.size();                            // считаем общее количество дуг
        }
        if (edges_count != edges_.size()) {                                       // сравниваем посчитанное нами количество дуг с размером списка дуг графа
            return false;
        }

        return true;
    }

    //Метод экспорта графа в формат DOT
    template<typename NodeFormatter, typename EdgeFormatter>
    void dump_dot(std::ostream& os, NodeFormatter format_node, EdgeFormatter format_edge) const {
        os << "digraph G {\n";

        for (auto it = nodes_.begin(); it != nodes_.end(); ++it) {
            os << "  node_" << &(*it) 
               << " [" << format_node(it->get_data()) << "];\n";
        }

        for (auto it = edges_.begin(); it != edges_.end(); ++it) {
            os << "  node_" << &(*(it->from_)) << " -> node_" << &(*(it->to_)) 
               << " [" << format_edge(it->get_data()) << "];\n";
        }

        os << "}\n";
    }
};

}

#endif 