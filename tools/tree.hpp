#ifndef TREE_HPP
#define TREE_HPP

#include "graph.hpp"
#include <vector>
#include <algorithm>

namespace tree {

template <typename Tnode_data, typename Tedge_data>
class tree_t : public graph::orgraph_t<Tnode_data, Tedge_data> {
public:
    using base_graph = graph::orgraph_t<Tnode_data, Tedge_data>;
    using node_iterator = typename base_graph::node_iterator;

    node_iterator get_root() {
        auto nodes = this->get_nodes_iterator();

        for (auto it : nodes) {
            if (it->get_in_edges().empty()) {
                return it;
            }
        }

        return node_iterator{};
    }

    bool check() {
        // вызываем проверку базового класса
        if (!base_graph::check()) {
            return false;
        }

        auto nodes = this->get_nodes_iterator();
        // пустое дерево считаем валидным
        if (nodes.empty()) {
            return true;
        }

        // проверяем что корень один и что у кажого узла ровно 1 родитель
        size_t root_count = 0;
        for (auto it : nodes) {
            if (it->get_in_edges().empty()) {  
                root_count++;
            }
            else if (it->get_in_edges().size() > 1) {
                return false;
            }
        }

        if (root_count != 1) {
            return false;
        }

        // списки для поиска циклов через обход в глубину (DFS)
        std::vector<node_iterator> visited;   // Все узлы, где мы уже побывали
        std::vector<node_iterator> cur_path; // Узлы только на текущем пути от корня
        
        if (has_cycle(get_root(), visited, cur_path)) {
            return false;
        }

        if (visited.size() != nodes.size()) {
            return false;
        }
        
        return true;
    }

private:
    // Рекурсивный метод поиска циклов
    bool has_cycle(node_iterator current, std::vector<node_iterator>& visited, std::vector<node_iterator>& current_path) {
        // заходим в узел, отмечаем его как проверенный и добавляем в текущий маршрут
        visited.push_back(current);
        current_path.push_back(current);

        // перебираем все дуги, растущие из этого узла вниз
        for (auto edge_it : current->get_out_edges()) {
            auto next_node = edge_it->get_to();

            // если узел, в который мы смотрим, уже находится в нашем маршруте (current_path),
            // значит, дуга ведет назад к одному из предков. Это цикл.
            if (std::find(current_path.begin(), current_path.end(), next_node) != current_path.end()) {
                return true; 
            }

            // если этот узел еще никогда не посещался, спускаемся в него (вызываем рекурсию)
            if (std::find(visited.begin(), visited.end(), next_node) == visited.end()) {
                if (has_cycle(next_node, visited, current_path)) {
                    return true;
                }
            }
        }

        // делаем шаг назад: мы проверили все ветки этого узла до самого конца (дошли до листа).
        // при возврате на уровень вверх убираем узел из текущего маршрута, чтобы он 
        // не мешал проверять параллельные ветки дерева.
        current_path.erase(std::remove(current_path.begin(), current_path.end(), current), current_path.end());
        return false;
    }
};
}

#endif

