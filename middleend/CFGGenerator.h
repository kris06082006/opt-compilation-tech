#pragma once

#include "CFG.h"

#include <string>
#include <vector>
#include <memory>
#include <unordered_set>
#include <stdexcept>


// Генератор графа потока управления
class CFGGenerator {
private:

    // Проверяем, заканчивает ли операция текущий узел
    bool is_terminator(IROperationKind kind) const {

        return kind == IROperationKind::JUMP ||
               kind == IROperationKind::BRANCH ||
               kind == IROperationKind::CALL ||
               kind == IROperationKind::RETURN;
    }


    // Получаем метку из аргумента операции
    std::shared_ptr<IRLabel> get_label_argument(const IROperation& operation, size_t index) const {
        const auto& arguments = operation.get_fixed_arguments();
        if (index >= arguments.size()) {
            throw std::runtime_error("Label argument index out of range!");
        }

        // Получаем метку из аргумента
        const auto* label = std::get_if<std::shared_ptr<IRLabel>>(&arguments[index]);

        if (!label || !(*label)) {
            throw std::runtime_error("Invalid label argument!");
        }

        return *label;
    }


    // Создаём новую уникальную метку
    std::shared_ptr<IRLabel> create_label(size_t& label_counter, std::unordered_set<std::string>& used_labels) const {
        std::string name;
        do {
            name = "CFG_" + std::to_string(label_counter++);
        }
        while (used_labels.find(name) != used_labels.end());
        
        used_labels.insert(name);
        return std::make_shared<IRLabel>(name);
    }


    // Создаём операцию LABEL
    std::shared_ptr<IROperation> create_label_operation(const std::shared_ptr<IRLabel>& label) const {
        auto operation = std::make_shared<IROperation>(IROperationKind::LABEL, std::vector<IRValue>{label});
        operation->validate();
        return operation;
    }

    // Подготавливаем последовательность операций и добавляем недостающие метки
    std::vector<std::shared_ptr<IROperation>> prepare_operations(const IRFunction& function) const {
        const auto& source_operations = function.get_operations();
        std::vector<std::shared_ptr<IROperation>> operations;

        // Множество уже существующих меток
        std::unordered_set<std::string> used_labels;

        // Собираем имена существующих меток
        for (const auto& operation : source_operations) {

            if (!operation) {
                throw std::runtime_error("IR contains a null operation!");
            }

            if (operation->get_kind() == IROperationKind::LABEL) {

                if (operation->get_fixed_arguments().size() != 1 || !operation->get_variable_arguments().empty()) {
                    throw std::runtime_error("Invalid LABEL operation!");
                }

                auto label = get_label_argument(*operation, 0);

                if (!used_labels.insert(label->get_name()).second) {
                    throw std::runtime_error("Duplicate IR label!");
                }
            }
        }

        size_t label_counter = 0;

        // Если первая операция не является меткой, создаём метку входа
        if (!source_operations.empty() && source_operations.front()->get_kind() != IROperationKind::LABEL) {

            auto label = create_label(label_counter, used_labels);
            operations.push_back(create_label_operation(label));
        }


        // Проходим по всем операциям линейного IR
        for (size_t i = 0; i < source_operations.size(); ++i) {

            const auto& operation = source_operations[i];
            operations.push_back(operation);

            // Если операция завершает узел и после неё нет метки,
            // создаём новую метку для следующего узла
            if (is_terminator(operation->get_kind()) && i + 1 < source_operations.size() && source_operations[i + 1]->get_kind() != IROperationKind::LABEL) {

                auto label = create_label(label_counter, used_labels);
                operations.push_back(create_label_operation(label));
            }
        }

        return operations;
    }


    // Создаём узлы графа из линейного IR
    std::shared_ptr<CFGFunction> build_nodes(const IRFunction& function) const {

        auto cfg_function = std::make_shared<CFGFunction>(function.get_name());

        // Подготавливаем операции
        auto operations = prepare_operations(function);

        CFGFunction::NodeIterator current_node;
        bool has_current_node = false;

        // Проходим по всем операциям
        for (const auto& operation : operations) {

            // Если встретили метку, начинаем новый узел
            if (operation->get_kind() == IROperationKind::LABEL) {

                // Получаем метку нового узла
                auto label = get_label_argument(*operation, 0);

                current_node = cfg_function->add_node(label);
                has_current_node = true;
            }

            // Если встретили обычную операцию, добавляем её в текущий узел
            else {

                if (!has_current_node) {
                    throw std::runtime_error("CFG node has no starting label!");
                }

                cfg_function->add_operation(current_node, operation);
            }
        }

        return cfg_function;
    }


    // Поиск узла по метке и создание перехода
    void add_edge(CFGFunction& function, CFGFunction::NodeIterator source, const std::shared_ptr<IRLabel>& label, CFGEdgeKind kind) const {

        // Ищем узел, которому принадлежит метка
        auto target = function.find_node(label->get_name());

        function.add_edge(source, target, kind);
    }


    // Создаём рёбра между узлами
    void build_edges(CFGFunction& function) const {

        // Получаем все вершины графа
        const auto nodes = function.get_nodes_iterator();

        // Проходим по всем узлам
        for (size_t i = 0; i < nodes.size(); ++i) {

            auto current_node = nodes[i];
            // Получаем следующий узел
            bool has_next_node = (i + 1 < nodes.size());
            CFGFunction::NodeIterator next_node;

            if (has_next_node) {
                next_node = nodes[i + 1];
            }

            // Получаем операции текущего узла
            const auto& operations = current_node->get_data().operations;

            // Пустой узел переходит к следующему
            if (operations.empty()) {

                if (has_next_node) {
                    function.add_edge(current_node, next_node, CFGEdgeKind::FALLTHROUGH);
                }

                continue;
            }

            // Получаем последнюю операцию узла
            const auto& last_operation = operations.back();

            switch (last_operation->get_kind()) {

                // Безусловный переход
                case IROperationKind::JUMP: {

                    if (last_operation->get_fixed_arguments().size() != 1) {
                        throw std::runtime_error("Invalid JUMP operation!");
                    }

                    auto label = get_label_argument(*last_operation, 0);
                    add_edge(function, current_node, label, CFGEdgeKind::JUMP);
                    break;
                }


                // Условный переход
                case IROperationKind::BRANCH: {

                    if (last_operation->get_fixed_arguments().size() != 3) {
                        throw std::runtime_error("Invalid BRANCH operation!");
                    }

                    // Метка истинной ветки
                    auto true_label = get_label_argument(*last_operation, 1);
                    // Метка ложной ветки
                    auto false_label = get_label_argument(*last_operation, 2);

                    add_edge(function, current_node, true_label, CFGEdgeKind::TRUE_BRANCH);
                    add_edge(function, current_node, false_label, CFGEdgeKind::FALSE_BRANCH);

                    break;
                }


                // Вызов функции
                case IROperationKind::CALL: {

                    // После возврата из функции продолжаем выполнение
                    if (has_next_node) {function.add_edge( current_node, next_node, CFGEdgeKind::CALL_RETURN);
                    }

                    break;
                }


                // Возврат из функции
                case IROperationKind::RETURN: {
                    // После RETURN переходов нет
                    break;
                }


                // Обычное продолжение выполнения
                default: {
                    if (has_next_node) {function.add_edge( current_node,  next_node, CFGEdgeKind::FALLTHROUGH);
                    }

                    break;
                }
            }
        }
    }


public:

    // Генерация CFG для всей программы
    CFGTranslationUnit generate(const IRTranslationUnit& translation_unit) const {

        CFGTranslationUnit cfg;

        // Проходим по всем функциям программы
        for (const auto& function : translation_unit.get_functions()) {

            if (!function) {
                throw std::runtime_error("IR contains a null function!");
            }

            // Создаём узлы функции
            auto cfg_function = build_nodes(*function);

            // Создаём рёбра между узлами
            build_edges(*cfg_function);

            // Добавляем граф функции в общий CFG
            cfg.add_function(std::move(cfg_function));
        }

        return cfg;
    }
};