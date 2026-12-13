#pragma once

#include "CFG.h"
#include "OptimizeFunc.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// Счётчики удаления недостижимого кода
struct UnreachableCodeStats {
    size_t comparisons_folded = 0;
    size_t branches_simplified = 0;
    size_t blocks_removed = 0;
    size_t operations_removed = 0;
};

// Удаляет недостижимые блоки и упрощает переходы с известными условиями
class UnreachableCodeEliminator {
private:
    using NodeIterator = CFGFunction::NodeIterator;

    // Хранит числовые константы, известные внутри одного базового блока
    using ConstantMap = std::unordered_map<const IRObject*, int64_t>;

    // Получает метку из фиксированного аргумента операции
    // Эта функция нужна только здесь, поэтому остаётся в данном классе
    static std::shared_ptr<IRLabel> get_label(const IROperation& operation, size_t index) {
        const auto& args = operation.get_fixed_arguments();
        if (index >= args.size()) return nullptr;

        const auto* label = std::get_if<std::shared_ptr<IRLabel>>(&args[index]);
        if (!label || !(*label)) return nullptr;

        return *label;
    }

    // Проверяет является ли операция сравнением двух значений
    static bool is_comparison(IROperationKind kind) {
        return kind == IROperationKind::EQ || kind == IROperationKind::NEQ ||
               kind == IROperationKind::LT || kind == IROperationKind::GT ||
               kind == IROperationKind::LEQ || kind == IROperationKind::GEQ;
    }

    // Вычисляет результат сравнения двух известных чисел
    // Если тип операции не является сравнением, возвращает nullopt
    static std::optional<bool> compare(IROperationKind kind, int64_t left, int64_t right) {
        switch (kind) {
            case IROperationKind::EQ: return left == right;
            case IROperationKind::NEQ: return left != right;
            case IROperationKind::LT: return left < right;
            case IROperationKind::GT: return left > right;
            case IROperationKind::LEQ: return left <= right;
            case IROperationKind::GEQ: return left >= right;

            default:
                return std::nullopt;
        }
    }

    // Заменяет сравнение на создание логической константы
    // Например, 2 < 5 превращается в CONST true, result
    static void replace_comparison(std::shared_ptr<IROperation>& operation, const std::shared_ptr<IRObject>& dest, bool result) {
        auto constant = std::make_shared<IRConstant>(dest->get_type(), IRConstantValue{result});
        auto replacement = std::make_shared<IROperation>(IROperationKind::CONST, std::vector<IRValue>{constant, dest});
        replacement->validate();

        operation = std::move(replacement);
    }

    // Упрощает сравнения и условные переходы внутри одного базового блока
    // Одновременно запоминает, какой переход останется после вычисления условия
    static void simplify_node(NodeIterator node, UnreachableCodeStats& stats, std::unordered_map<std::string, std::string>& branch_targets) {
        ConstantMap known;
        auto& operations = node->get_data().operations;

        if (!node->get_data().label) throw std::runtime_error("CFG node has no label!");
        const std::string node_name = node->get_data().label->get_name();

        // Идём по операциям в порядке выполнения и запоминаем известные константы
        for (auto& operation : operations) {
            if (!operation) throw std::runtime_error("CFG contains a null operation!");

            IROperationKind kind = operation->get_kind();

            // После CONST значение объекта становится известным
            if (kind == IROperationKind::CONST) {
                auto constant = OptUtils::get_constant(*operation, 0);
                auto dest = OptUtils::get_object(*operation, 1);
                if (!constant || !dest) throw std::runtime_error("Invalid CONST operation!");

                auto number = OptUtils::get_number(constant->get_value());
                if (number) known[dest.get()] = *number;
                else known.erase(dest.get());

                continue;
            }

            // При ASSIGN переносим известное значение источника в объект назначения
            if (kind == IROperationKind::ASSIGN) {
                auto source = OptUtils::get_object(*operation, 0);
                auto dest = OptUtils::get_object(*operation, 1);
                if (!source || !dest) throw std::runtime_error("Invalid ASSIGN operation!");

                auto it = known.find(source.get());
                if (it != known.end()) known[dest.get()] = it->second;
                else known.erase(dest.get());

                continue;
            }

            // Если оба операнда сравнения известны, вычисляем результат заранее
            if (is_comparison(kind)) {
                auto left = OptUtils::get_object(*operation, 0);
                auto right = OptUtils::get_object(*operation, 1);
                auto dest = OptUtils::get_object(*operation, 2);
                if (!left || !right || !dest) throw std::runtime_error("Invalid comparison operation!");

                auto left_it = known.find(left.get());
                auto right_it = known.find(right.get());

                if (left_it != known.end() && right_it != known.end()) {
                    auto result = compare(kind, left_it->second, right_it->second);
                    if (result) {
                        replace_comparison(operation, dest, *result);
                        known[dest.get()] = *result ? 1 : 0;
                        ++stats.comparisons_folded;
                        continue;
                    }
                }

                // Если хотя бы один операнд неизвестен, результат сравнения тоже неизвестен
                known.erase(dest.get());
                continue;
            }

            // Если условие перехода известно, заменяем BRANCH на обычный JUMP
            if (kind == IROperationKind::BRANCH) {
                auto condition = OptUtils::get_object(*operation, 0);
                auto true_label = get_label(*operation, 1);
                auto false_label = get_label(*operation, 2);
                if (!condition || !true_label || !false_label) throw std::runtime_error("Invalid BRANCH operation!");

                auto it = known.find(condition.get());
                if (it != known.end()) {
                    auto target = it->second != 0 ? true_label : false_label;
                    auto replacement = std::make_shared<IROperation>(IROperationKind::JUMP, std::vector<IRValue>{target});
                    replacement->validate();

                    operation = std::move(replacement);
                    branch_targets[node_name] = target->get_name();
                    ++stats.branches_simplified;
                }

                continue;
            }

            // Вызов функции и запись в память могут изменить ранее известные значения
            if (kind == IROperationKind::CALL || kind == IROperationKind::STORE) known.clear();

            // Если операция записывает в объект, прежнее известное значение этого объекта больше не подходит
            auto dest = OptUtils::get_write(*operation);
            if (dest) known.erase(dest.get());
        }
    }

    // Строит новый CFG только из блоков, достижимых от входного блока
    static std::shared_ptr<CFGFunction> remove_unreachable(CFGFunction& function, const std::unordered_map<std::string, std::string>& branch_targets, UnreachableCodeStats& stats) {
        auto nodes = function.get_nodes_iterator();
        auto result = std::make_shared<CFGFunction>(function.get_name());
        if (nodes.empty()) return result;

        std::unordered_set<std::string> reachable;
        std::vector<NodeIterator> pending{nodes.front()};

        // Обходим граф от первой вершины: она считается точкой входа функции
        while (!pending.empty()) {
            auto node = pending.back();
            pending.pop_back();

            if (!node->get_data().label) throw std::runtime_error("CFG node has no label!");
            const std::string name = node->get_data().label->get_name();

            // Уже посещённую вершину повторно не обрабатываем, чтобы не зациклиться
            if (!reachable.insert(name).second) continue;

            // Для упрощённого BRANCH учитываем только выбранную ветвь
            auto branch = branch_targets.find(name);
            if (branch != branch_targets.end()) {
                pending.push_back(function.find_node(branch->second));
            }
            else {
                // Для остальных вершин сохраняем все существующие переходы
                for (auto edge : node->get_out_edges()) pending.push_back(edge->get_to());
            }
        }

        std::unordered_map<std::string, NodeIterator> new_nodes;

        // Создаём вершины нового графа только для тех блоков, которые удалось достичь
        for (auto node : nodes) {
            const auto& data = node->get_data();
            if (!data.label) throw std::runtime_error("CFG node has no label!");

            const std::string name = data.label->get_name();

            if (reachable.find(name) == reachable.end()) {
                ++stats.blocks_removed;
                stats.operations_removed += data.operations.size();
                continue;
            }

            auto new_node = result->add_node(data.label);
            new_nodes.emplace(name, new_node);

            // Переносим операции блока без изменения их порядка
            for (const auto& operation : data.operations) result->add_operation(new_node, operation);
        }

        // Восстанавливаем рёбра между оставшимися вершинами
        for (auto node : nodes) {
            const std::string source_name = node->get_data().label->get_name();
            if (reachable.find(source_name) == reachable.end()) continue;

            auto branch = branch_targets.find(source_name);
            if (branch != branch_targets.end()) {
                // После известного условия оставляем только выбранный переход
                result->add_edge(new_nodes.at(source_name), new_nodes.at(branch->second), CFGEdgeKind::JUMP);
                continue;
            }

            // Если условие не было известно, переносим все рёбра к достижимым блокам
            for (auto edge : node->get_out_edges()) {
                auto target = edge->get_to();
                const std::string target_name = target->get_data().label->get_name();

                if (reachable.find(target_name) != reachable.end()) {
                    result->add_edge(new_nodes.at(source_name), new_nodes.at(target_name), edge->get_data().kind);
                }
            }
        }

        return result;
    }

public:
    // Упрощает константные условия и удаляет недостижимые блоки во всех функциях
    UnreachableCodeStats optimize(CFGTranslationUnit& cfg) const {
        UnreachableCodeStats stats;
        CFGTranslationUnit new_cfg;

        // Каждая функция обрабатывается отдельно, чтобы графы разных функций не смешивались
        for (const auto& function : cfg.get_functions()) {
            if (!function) throw std::runtime_error("CFG contains a null function!");

            std::unordered_map<std::string, std::string> branch_targets;

            // Сначала вычисляем константные сравнения и выбираем известные переходы
            for (auto node : function->get_nodes_iterator()) simplify_node(node, stats, branch_targets);

            // Затем строим новый граф, в который попадают только достижимые блоки
            new_cfg.add_function(remove_unreachable(*function, branch_targets, stats));
        }

        // Заменяем старый CFG новым уже очищенным графом
        cfg = std::move(new_cfg);

        return stats;
    }
};
