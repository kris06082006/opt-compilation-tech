#pragma once

#include "CFG.h"
#include "OptimizeFunc.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// Информация об одном естественном цикле CFG
struct LoopInfo {
    std::string header;
    std::set<std::string> nodes;
    std::set<std::string> latches;
};

// Результат анализа одной функции
struct FunctionLoopAnalysis {
    std::string function_name;
    std::vector<std::string> rpo;
    std::map<std::string, std::set<std::string>> dominators;
    std::vector<LoopInfo> loops;
};

// Результат анализа всех функций
struct LoopAnalysis {
    std::vector<FunctionLoopAnalysis> functions;
};

// Счётчики анализа и выноса инвариантов
struct LoopOptimizationStats {
    size_t loops_found = 0;
    size_t invariants_moved = 0;
    size_t preheaders_created = 0;
    size_t passes = 0;
};

// Строит RPO, находит доминаторы и естественные циклы, затем выносит инвариантные вычисления
class LoopOptimizer {
private:
    using NodeIterator = CFGFunction::NodeIterator;

    // Возвращает имя вершины CFG
    static std::string get_node_name(NodeIterator node) {
        if (!node->get_data().label) throw std::runtime_error("CFG node has no label!");
        return node->get_data().label->get_name();
    }

    // Строит обратный постфиксный порядок обхода от входной вершины
    static std::vector<std::string> build_rpo(CFGFunction& function) {
        auto nodes = function.get_nodes_iterator();
        if (nodes.empty()) return {};

        std::unordered_set<std::string> visited;
        std::vector<std::string> post_order;

        // DFS записывает вершину после обработки всех её потомков
        std::function<void(NodeIterator)> dfs = [&](NodeIterator node) {
            const std::string name = get_node_name(node);
            if (!visited.insert(name).second) return;

            for (auto edge : node->get_out_edges()) dfs(edge->get_to());

            post_order.push_back(name);
        };

        // Первая вершина CFG считается входом функции
        dfs(nodes.front());

        // Обратный постфиксный порядок получается разворотом постфиксного
        std::reverse(post_order.begin(), post_order.end());
        return post_order;
    }

    // Находит доминаторы итеративным пересечением множеств предшественников
    static std::map<std::string, std::set<std::string>> find_dominators(CFGFunction& function, const std::vector<std::string>& rpo) {
        std::map<std::string, std::set<std::string>> dominators;
        if (rpo.empty()) return dominators;

        std::unordered_map<std::string, NodeIterator> nodes;
        std::set<std::string> all_nodes(rpo.begin(), rpo.end());

        for (auto node : function.get_nodes_iterator()) nodes.emplace(get_node_name(node), node);

        const std::string entry = rpo.front();

        // В начале каждая вершина, кроме входа, потенциально доминируется всеми вершинами
        for (const auto& name : rpo) dominators[name] = all_nodes;
        dominators[entry] = {entry};

        bool changed;
        do {
            changed = false;

            // Входная вершина всегда доминируется только самой собой
            for (size_t i = 1; i < rpo.size(); ++i) {
                const std::string& name = rpo[i];
                std::set<std::string> common;
                bool first = true;

                // Пересекаем доминаторы всех достижимых предшественников
                for (auto edge : nodes.at(name)->get_in_edges()) {
                    const std::string pred = get_node_name(edge->get_from());
                    auto pred_dom = dominators.find(pred);
                    if (pred_dom == dominators.end()) continue;

                    if (first) {
                        common = pred_dom->second;
                        first = false;
                    } else {
                        std::set<std::string> intersection;
                        std::set_intersection(common.begin(), common.end(), pred_dom->second.begin(), pred_dom->second.end(), std::inserter(intersection, intersection.begin()));
                        common.swap(intersection);
                    }
                }

                // Сама вершина всегда входит в собственное множество доминаторов
                common.insert(name);

                if (common != dominators[name]) {
                    dominators[name] = std::move(common);
                    changed = true;
                }
            }
        } while (changed);

        return dominators;
    }

    // Строит естественные циклы по обратным рёбрам, ведущим в доминирующую вершину
    static std::vector<LoopInfo> find_loops(CFGFunction& function, const std::vector<std::string>& rpo, const std::map<std::string, std::set<std::string>>& dominators) {
        std::map<std::string, LoopInfo> loops;
        std::unordered_map<std::string, NodeIterator> nodes;

        for (auto node : function.get_nodes_iterator()) nodes.emplace(get_node_name(node), node);

        std::unordered_set<std::string> reachable(rpo.begin(), rpo.end());

        // Ребро latch -> header является обратным, если header доминирует latch
        for (const auto& from : rpo) {
            for (auto edge : nodes.at(from)->get_out_edges()) {
                const std::string to = get_node_name(edge->get_to());
                auto dom_it = dominators.find(from);
                if (dom_it == dominators.end() || dom_it->second.find(to) == dom_it->second.end()) continue;

                LoopInfo& loop = loops[to];
                loop.header = to;
                loop.nodes.insert(to);
                loop.nodes.insert(from);
                loop.latches.insert(from);

                // Собираем вершины, которые ведут назад к заголовку цикла
                std::vector<std::string> pending;
                if (from != to) pending.push_back(from);

                while (!pending.empty()) {
                    const std::string current = pending.back();
                    pending.pop_back();

                    for (auto in_edge : nodes.at(current)->get_in_edges()) {
                        const std::string pred = get_node_name(in_edge->get_from());
                        if (reachable.find(pred) == reachable.end()) continue;

                        if (loop.nodes.insert(pred).second && pred != to) pending.push_back(pred);
                    }
                }
            }
        }

        std::vector<LoopInfo> result;
        for (auto& item : loops) result.push_back(std::move(item.second));

        // Вложенные циклы обрабатываем раньше внешних
        std::sort(result.begin(), result.end(), [](const LoopInfo& a, const LoopInfo& b) {
            if (a.nodes.size() != b.nodes.size()) return a.nodes.size() < b.nodes.size();
            return a.header < b.header;
        });

        return result;
    }

    // Выполняет RPO, поиск доминаторов и поиск циклов для одной функции
    static FunctionLoopAnalysis analyze_function(CFGFunction& function) {
        FunctionLoopAnalysis result;
        result.function_name = function.get_name();
        result.rpo = build_rpo(function);
        result.dominators = find_dominators(function, result.rpo);
        result.loops = find_loops(function, result.rpo, result.dominators);
        return result;
    }

    // Проверяет, можно ли безопасно переносить операцию перед циклом
    static bool is_candidate(IROperationKind kind) {
        switch (kind) {
            case IROperationKind::CONST:
            case IROperationKind::ASSIGN:
            case IROperationKind::ADD:
            case IROperationKind::SUB:
            case IROperationKind::MUL:
            case IROperationKind::BIT_AND:
            case IROperationKind::BIT_OR:
            case IROperationKind::BIT_XOR:
            case IROperationKind::EQ:
            case IROperationKind::NEQ:
            case IROperationKind::LT:
            case IROperationKind::GT:
            case IROperationKind::LEQ:
            case IROperationKind::GEQ:
                return true;

            // DIV, LOAD, STORE и вызовы не переносим из-за возможных ошибок и побочных эффектов
            default:
                return false;
        }
    }

    // Возвращает операнды, которые читает операция-кандидат
    static std::vector<std::shared_ptr<IRObject>> get_reads(const IROperation& operation) {
        std::vector<std::shared_ptr<IRObject>> reads;
        auto first = OptUtils::get_object(operation, 0);
        auto second = OptUtils::get_object(operation, 1);

        switch (operation.get_kind()) {
            case IROperationKind::ASSIGN:
                if (first) reads.push_back(first);
                break;

            case IROperationKind::ADD:
            case IROperationKind::SUB:
            case IROperationKind::MUL:
            case IROperationKind::BIT_AND:
            case IROperationKind::BIT_OR:
            case IROperationKind::BIT_XOR:
            case IROperationKind::EQ:
            case IROperationKind::NEQ:
            case IROperationKind::LT:
            case IROperationKind::GT:
            case IROperationKind::LEQ:
            case IROperationKind::GEQ:
                if (first) reads.push_back(first);
                if (second) reads.push_back(second);
                break;

            default:
                break;
        }

        return reads;
    }

    // Проверяет, что результат операции является скалярным временным объектом
    static bool is_temp_result(const std::shared_ptr<IRObject>& object) {
        return object && object->get_kind() == IRObjectKind::TEMP &&
               object->get_type().modifiers.empty() && !object->get_type().is_function;
    }

    // Ищет операции, результат которых не меняется между итерациями цикла
    static std::vector<std::shared_ptr<IROperation>> find_invariants(CFGFunction& function, const LoopInfo& loop, const std::vector<std::string>& rpo) {
        std::unordered_map<const IRObject*, size_t> writes;
        std::unordered_set<const IROperation*> moved;
        std::unordered_set<const IRObject*> invariant_objects;
        std::vector<std::shared_ptr<IROperation>> result;
        bool has_unknown_effect = false;

        // Сначала считаем записи в объекты внутри цикла и отмечаем операции с побочными эффектами
        for (auto node : function.get_nodes_iterator()) {
            const std::string name = get_node_name(node);
            if (loop.nodes.find(name) == loop.nodes.end()) continue;

            for (const auto& operation : node->get_data().operations) {
                if (!operation) throw std::runtime_error("CFG contains a null operation!");

                const IROperationKind kind = operation->get_kind();
                if (kind == IROperationKind::CALL || kind == IROperationKind::STORE) has_unknown_effect = true;
                auto dest = OptUtils::get_write(*operation);
                if (dest) ++writes[dest.get()];
            }
        }

        bool changed;
        do {
            changed = false;

            // Идём в RPO и сохраняем исходный порядок операций внутри каждой вершины
            for (const auto& name : rpo) {
                if (loop.nodes.find(name) == loop.nodes.end()) continue;

                auto node = function.find_node(name);
                for (const auto& operation : node->get_data().operations) {
                    if (!operation || moved.find(operation.get()) != moved.end() || !is_candidate(operation->get_kind())) continue;

                    auto dest = OptUtils::get_write(*operation);
                    if (!is_temp_result(dest) || writes[dest.get()] != 1) continue;

                    auto reads = get_reads(*operation);
                    if (has_unknown_effect && !reads.empty()) continue;

                    bool ready = true;

                    // Операнд подходит, если он не изменяется в цикле или уже вычислен как инвариант
                    for (const auto& object : reads) {
                        auto write_it = writes.find(object.get());
                        if (write_it != writes.end() && invariant_objects.find(object.get()) == invariant_objects.end()) {
                            ready = false;
                            break;
                        }
                    }

                    if (!ready) continue;

                    moved.insert(operation.get());
                    invariant_objects.insert(dest.get());
                    result.push_back(operation);
                    changed = true;
                }
            }
        } while (changed);

        return result;
    }

    // Возвращает уникальную метку для нового блока перед циклом
    static std::string create_preheader_name(const std::vector<NodeIterator>& nodes) {
        std::unordered_set<std::string> used;
        for (auto node : nodes) used.insert(get_node_name(node));

        size_t number = 0;
        std::string name;
        do {
            name = "LICM_PRE_" + std::to_string(number++);
        } while (used.find(name) != used.end());

        return name;
    }

    // Заменяет цель JUMP или BRANCH, если она указывала на заголовок цикла
    static std::shared_ptr<IROperation> redirect_operation(const std::shared_ptr<IROperation>& operation, const std::string& header, const std::shared_ptr<IRLabel>& preheader) {
        if (!operation || (operation->get_kind() != IROperationKind::JUMP && operation->get_kind() != IROperationKind::BRANCH)) return operation;

        auto args = operation->get_fixed_arguments();
        bool changed = false;

        size_t first = operation->get_kind() == IROperationKind::JUMP ? 0 : 1;
        size_t last = operation->get_kind() == IROperationKind::JUMP ? 1 : 3;

        for (size_t i = first; i < last && i < args.size(); ++i) {
            auto* label = std::get_if<std::shared_ptr<IRLabel>>(&args[i]);
            if (label && *label && (*label)->get_name() == header) {
                args[i] = preheader;
                changed = true;
            }
        }

        if (!changed) return operation;

        // JUMP и BRANCH создаются без validate, так как их проверка в IR пока не реализована
        return std::make_shared<IROperation>(operation->get_kind(), std::move(args), operation->get_variable_arguments());
    }

    // Проверяет, можно ли использовать существующий блок как preheader
    static std::string find_existing_preheader(CFGFunction& function, const LoopInfo& loop, const std::string& header) {
        auto header_node = function.find_node(header);
        auto incoming = header_node->get_in_edges();

        std::vector<std::pair<std::string, CFGEdgeKind>> outside;
        for (auto edge : incoming) {
            const std::string from = get_node_name(edge->get_from());
            if (loop.nodes.find(from) == loop.nodes.end()) outside.push_back({from, edge->get_data().kind});
        }

        if (outside.size() != 1) return "";

        auto pred = function.find_node(outside.front().first);
        if (pred->get_out_edges().size() != 1) return "";

        const CFGEdgeKind kind = outside.front().second;
        if (kind == CFGEdgeKind::FALLTHROUGH) {
            auto nodes = function.get_nodes_iterator();
            size_t pred_index = nodes.size();
            size_t header_index = nodes.size();

            for (size_t i = 0; i < nodes.size(); ++i) {
                if (get_node_name(nodes[i]) == outside.front().first) pred_index = i;
                if (get_node_name(nodes[i]) == header) header_index = i;
            }

            if (pred_index + 1 != header_index) return "";
            return outside.front().first;
        }

        if (kind == CFGEdgeKind::JUMP) {
            const auto& operations = pred->get_data().operations;
            if (operations.empty() || operations.back()->get_kind() != IROperationKind::JUMP) return "";
            return outside.front().first;
        }

        return "";
    }

    // Проверяет, можно ли создать preheader без нарушения линейного порядка блоков
    static bool can_create_preheader(CFGFunction& function, const LoopInfo& loop) {
        auto nodes = function.get_nodes_iterator();
        auto header = function.find_node(loop.header);
        size_t header_index = nodes.size();

        for (size_t i = 0; i < nodes.size(); ++i) if (nodes[i] == header) header_index = i;
        if (header_index == nodes.size()) return false;

        bool has_outside_predecessor = false;

        for (auto edge : header->get_in_edges()) {
            const std::string from = get_node_name(edge->get_from());
            if (loop.nodes.find(from) != loop.nodes.end()) continue;

            has_outside_predecessor = true;

            if (edge->get_data().kind == CFGEdgeKind::FALLTHROUGH || edge->get_data().kind == CFGEdgeKind::CALL_RETURN) {
                size_t from_index = nodes.size();
                for (size_t i = 0; i < nodes.size(); ++i) if (get_node_name(nodes[i]) == from) from_index = i;
                if (from_index + 1 != header_index) return false;
            }
        }

        // Если внешних входов нет, заголовок цикла должен быть входом функции
        if (!has_outside_predecessor && header_index != 0) return false;

        return true;
    }

    // Перестраивает граф, создавая preheader или используя уже существующий
    static std::shared_ptr<CFGFunction> move_to_preheader(CFGFunction& function, const LoopInfo& loop, const std::vector<std::shared_ptr<IROperation>>& moved_ops, const std::string& existing_preheader) {
        auto nodes = function.get_nodes_iterator();
        auto header_node = function.find_node(loop.header);
        size_t header_index = nodes.size();

        for (size_t i = 0; i < nodes.size(); ++i) if (nodes[i] == header_node) header_index = i;
        if (header_index == nodes.size()) throw std::runtime_error("Loop header is not in CFG!");

        const bool create_new = existing_preheader.empty();
        const std::string preheader_name = create_new ? create_preheader_name(nodes) : existing_preheader;
        auto preheader_label = create_new ? std::make_shared<IRLabel>(preheader_name) : function.find_node(preheader_name)->get_data().label;

        std::unordered_set<const IROperation*> moved_set;
        for (const auto& operation : moved_ops) moved_set.insert(operation.get());

        std::unordered_set<std::string> redirect_sources;
        if (create_new) {
            for (auto edge : header_node->get_in_edges()) {
                const std::string source = get_node_name(edge->get_from());
                if (loop.nodes.find(source) != loop.nodes.end()) continue;

                if (edge->get_data().kind == CFGEdgeKind::JUMP || edge->get_data().kind == CFGEdgeKind::TRUE_BRANCH || edge->get_data().kind == CFGEdgeKind::FALSE_BRANCH) redirect_sources.insert(source);
            }
        }

        auto result = std::make_shared<CFGFunction>(function.get_name());
        std::unordered_map<std::string, NodeIterator> new_nodes;

        // Создаём вершины в прежнем порядке, вставляя новый preheader прямо перед заголовком цикла
        for (size_t i = 0; i < nodes.size(); ++i) {
            if (create_new && i == header_index) {
                auto preheader_node = result->add_node(preheader_label);
                new_nodes.emplace(preheader_name, preheader_node);

                // Перенесённые вычисления выполняются один раз перед входом в цикл
                for (const auto& operation : moved_ops) result->add_operation(preheader_node, operation);

                // После вычислений управление переходит к заголовку цикла
                auto jump = std::make_shared<IROperation>(IROperationKind::JUMP, std::vector<IRValue>{header_node->get_data().label});
                result->add_operation(preheader_node, jump);
            }

            const std::string name = get_node_name(nodes[i]);
            auto new_node = result->add_node(nodes[i]->get_data().label);
            new_nodes.emplace(name, new_node);

            const auto& old_ops = nodes[i]->get_data().operations;

            if (!create_new && name == existing_preheader) {
                // В существующем preheader вычисления ставятся перед завершающим JUMP
                size_t insert_at = old_ops.size();
                if (!old_ops.empty() && old_ops.back()->get_kind() == IROperationKind::JUMP) --insert_at;

                for (size_t j = 0; j <= old_ops.size(); ++j) {
                    if (j == insert_at) {
                        for (const auto& operation : moved_ops) result->add_operation(new_node, operation);
                    }
                    if (j < old_ops.size()) result->add_operation(new_node, old_ops[j]);
                }

                continue;
            }

            // Удаляем перенесённые операции из исходных блоков
            for (const auto& operation : old_ops) {
                if (moved_set.find(operation.get()) != moved_set.end()) continue;

                // Внешние переходы должны вести в новый preheader, а не сразу в цикл
                if (redirect_sources.find(name) != redirect_sources.end()) {
                    result->add_operation(new_node, redirect_operation(operation, loop.header, preheader_label));
                } else {
                    result->add_operation(new_node, operation);
                }
            }
        }

        // Переносим рёбра, меняя цель внешних переходов на preheader
        for (auto node : nodes) {
            const std::string from = get_node_name(node);

            for (auto edge : node->get_out_edges()) {
                std::string to = get_node_name(edge->get_to());
                if (create_new && to == loop.header && loop.nodes.find(from) == loop.nodes.end()) to = preheader_name;

                result->add_edge(new_nodes.at(from), new_nodes.at(to), edge->get_data().kind);
            }
        }

        // Сам preheader соединяется с заголовком цикла безусловным переходом
        if (create_new) result->add_edge(new_nodes.at(preheader_name), new_nodes.at(loop.header), CFGEdgeKind::JUMP);

        return result;
    }

    // Оптимизирует одну функцию и повторяет анализ после каждого переноса
    static std::shared_ptr<CFGFunction> optimize_function(std::shared_ptr<CFGFunction> function, LoopOptimizationStats& stats) {
        if (!function) throw std::runtime_error("CFG contains a null function!");

        bool first_pass = true;

        while (true) {
            FunctionLoopAnalysis analysis = analyze_function(*function);
            if (first_pass) {
                stats.loops_found += analysis.loops.size();
                first_pass = false;
            }

            ++stats.passes;
            bool changed = false;

            // Сначала пробуем вынести инварианты из самых внутренних циклов
            for (const auto& loop : analysis.loops) {
                auto moved_ops = find_invariants(*function, loop, analysis.rpo);
                if (moved_ops.empty()) continue;

                const std::string preheader = find_existing_preheader(*function, loop, loop.header);
                if (preheader.empty() && !can_create_preheader(*function, loop)) continue;

                if (preheader.empty()) ++stats.preheaders_created;
                stats.invariants_moved += moved_ops.size();
                function = move_to_preheader(*function, loop, moved_ops, preheader);
                changed = true;
                break;
            }

            // После переноса пересчитываем RPO, доминаторы и циклы
            if (!changed) break;
        }

        return function;
    }

public:
    // Анализирует все функции программы и возвращает RPO, доминаторы и циклы
    LoopAnalysis analyze(CFGTranslationUnit& cfg) const {
        LoopAnalysis result;
        for (const auto& function : cfg.get_functions()) {
            if (!function) throw std::runtime_error("CFG contains a null function!");
            result.functions.push_back(analyze_function(*function));
        }
        return result;
    }

    // Выводит результаты RPO, доминаторов и поиска циклов в консоль
    static void print_analysis(const LoopAnalysis& analysis) {
        for (const auto& function : analysis.functions) {
            std::cout << "\nFUNCTION " << function.function_name << "\n";

            std::cout << "RPO: ";
            for (size_t i = 0; i < function.rpo.size(); ++i) {
                if (i) std::cout << " -> ";
                std::cout << function.rpo[i];
            }
            if (function.rpo.empty()) std::cout << "<empty>";
            std::cout << '\n';

            std::cout << "DOMINATORS:\n";
            for (const auto& name : function.rpo) {
                std::cout << "  " << name << ": {";
                bool first = true;
                for (const auto& dom : function.dominators.at(name)) {
                    if (!first) std::cout << ", ";
                    std::cout << dom;
                    first = false;
                }
                std::cout << "}\n";
            }

            std::cout << "LOOPS:\n";
            if (function.loops.empty()) std::cout << "  No natural loops found\n";

            for (const auto& loop : function.loops) {
                std::cout << "  Header: " << loop.header << "\n";
                std::cout << "  Latches: {";
                bool first = true;
                for (const auto& latch : loop.latches) {
                    if (!first) std::cout << ", ";
                    std::cout << latch;
                    first = false;
                }
                std::cout << "}\n";
                std::cout << "  Blocks: {";
                first = true;
                for (const auto& node : loop.nodes) {
                    if (!first) std::cout << ", ";
                    std::cout << node;
                    first = false;
                }
                std::cout << "}\n";
            }
        }
    }

    // Выносит инвариантные вычисления в preheader и возвращает статистику
    LoopOptimizationStats optimize(CFGTranslationUnit& cfg) const {
        LoopOptimizationStats stats;
        CFGTranslationUnit result;

        for (const auto& function : cfg.get_functions()) result.add_function(optimize_function(function, stats));

        // Заменяем CFG исходными функциями с уже вынесенными вычислениями
        cfg = std::move(result);
        return stats;
    }
};
