#pragma once

#include "IR.h"

#include <cctype>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// Статистика встраивания функций
struct InlineOptimizationStats {
    size_t calls_seen = 0;                 // Найдено вызовов функций
    size_t calls_inlined = 0;              // Вызовы, заменённые телом функции
    size_t skipped_large_callee = 0;       // Функции, размер которых не меньше N
    size_t skipped_caller_limit = 0;       // Вызовы, не прошедшие ограничение M
    size_t skipped_recursive = 0;          // Вызовы, связанные с рекурсией
    size_t skipped_unknown_function = 0;   // Вызовы функций, которых нет в IR
    size_t skipped_argument_count = 0;      // Вызовы с неподходящим числом аргументов
    size_t operations_before = 0;          // Число операций до оптимизации
    size_t operations_after = 0;           // Число операций после оптимизации
};

// Встраивает небольшие функции непосредственно в места их вызова
class InlineOptimizer {
private:
    using ObjectMap = std::unordered_map<const IRObject*, std::shared_ptr<IRObject>>;
    using LabelMap = std::unordered_map<std::string, std::shared_ptr<IRLabel>>;
    using FunctionMap = std::unordered_map<std::string, std::shared_ptr<IRFunction>>;

    // Результат замены одного CALL
    struct InlineExpansion {
        std::vector<std::shared_ptr<IRObject>> objects;       // Новые объекты вызывающей функции
        std::vector<std::shared_ptr<IROperation>> operations;  // Операции вместо CALL
    };

    size_t _max_callee_operations;  // N — строгий предел размера вызываемой функции
    size_t _max_caller_operations;  // M — предел размера вызывающей функции после встраивания

    // Заменяет символы, которые нельзя использовать в имени объекта или метки
    static std::string sanitize_name(const std::string& value) {
        std::string result = value;

        for (char& character : result) {
            if (!std::isalnum(static_cast<unsigned char>(character)) && character != '_') {
                character = '_';
            }
        }

        return result;
    }

    // Создаёт уникальное имя объекта или метки
    static std::string make_unique_name(
        const std::string& prefix,
        std::unordered_set<std::string>& used_names
    ) {
        std::string name = prefix;
        size_t suffix = 1;

        while (used_names.find(name) != used_names.end()) {
            name = prefix + "_" + std::to_string(suffix++);
        }

        used_names.insert(name);
        return name;
    }

    // Получает имя функции из первого аргумента CALL
    static bool get_called_function_name(const IROperation& operation, std::string& name) {
        if (operation.get_kind() != IROperationKind::CALL) {
            return false;
        }

        const auto& arguments = operation.get_fixed_arguments();

        if (arguments.empty()) {
            return false;
        }

        const auto* function_name = std::get_if<std::string>(&arguments[0]);

        if (!function_name || function_name->empty()) {
            return false;
        }

        name = *function_name;
        return true;
    }

    // Проверяет, может ли функция через цепочку CALL дойти до другой функции
    static bool can_reach_function(
        const std::string& current_name,
        const std::string& target_name,
        const FunctionMap& functions,
        std::unordered_set<std::string>& visited
    ) {
        if (current_name == target_name) {
            return true;
        }

        if (!visited.insert(current_name).second) {
            return false;
        }

        const auto function_it = functions.find(current_name);

        if (function_it == functions.end() || !function_it->second) {
            return false;
        }

        for (const auto& operation : function_it->second->get_operations()) {
            if (!operation || operation->get_kind() != IROperationKind::CALL) {
                continue;
            }

            std::string called_name;

            if (get_called_function_name(*operation, called_name) &&
                can_reach_function(called_name, target_name, functions, visited)) {
                return true;
            }
        }

        return false;
    }

    // Не встраивает вызов, если вызываемая функция сама может вызвать caller
    static bool is_recursive_edge(
        const std::string& caller_name,
        const std::string& callee_name,
        const FunctionMap& functions
    ) {
        std::unordered_set<std::string> visited;
        return can_reach_function(callee_name, caller_name, functions, visited);
    }

    // Заменяет ссылки на объекты и метки при копировании операции
    static IRValue remap_value(
        const IRValue& value,
        const ObjectMap& objects,
        const LabelMap* labels = nullptr
    ) {
        if (const auto* object = std::get_if<std::shared_ptr<IRObject>>(&value)) {
            if (!(*object)) {
                throw std::runtime_error("Inline optimizer found a null IRObject!");
            }

            const auto object_it = objects.find(object->get());

            if (object_it != objects.end()) {
                return object_it->second;
            }

            // Глобальные объекты не копируются при встраивании
            if ((*object)->get_kind() == IRObjectKind::GLOBAL) {
                return *object;
            }

            throw std::runtime_error("Inline optimizer cannot map a local IRObject!");
        }

        if (const auto* constant = std::get_if<std::shared_ptr<IRConstant>>(&value)) {
            if (!(*constant)) {
                throw std::runtime_error("Inline optimizer found a null IRConstant!");
            }

            return *constant; // Константы неизменяемые, их можно использовать повторно
        }

        if (const auto* label = std::get_if<std::shared_ptr<IRLabel>>(&value)) {
            if (!(*label)) {
                throw std::runtime_error("Inline optimizer found a null IRLabel!");
            }

            if (labels) {
                const auto label_it = labels->find((*label)->get_name());

                if (label_it == labels->end()) {
                    throw std::runtime_error("Inline optimizer cannot map an IRLabel!");
                }

                return label_it->second;
            }

            return *label; // Метки caller остаются без изменений
        }

        return value; // Строковые аргументы операций не меняются
    }

    // Создаёт копию операции с новыми ссылками на объекты и метки
    static std::shared_ptr<IROperation> clone_operation(
        const IROperation& operation,
        const ObjectMap& objects,
        const LabelMap* labels = nullptr
    ) {
        std::vector<IRValue> fixed_arguments;
        std::vector<IRValue> variable_arguments;

        for (const auto& argument : operation.get_fixed_arguments()) {
            fixed_arguments.push_back(remap_value(argument, objects, labels));
        }

        for (const auto& argument : operation.get_variable_arguments()) {
            variable_arguments.push_back(remap_value(argument, objects, labels));
        }

        auto result = std::make_shared<IROperation>(
            operation.get_kind(),
            std::move(fixed_arguments),
            std::move(variable_arguments)
        );

        result->validate();
        return result;
    }

    // Собирает имена объектов, уже занятые в caller
    static std::unordered_set<std::string> collect_object_names(const IRFunction& function) {
        std::unordered_set<std::string> names;

        for (const auto& object : function.get_objects()) {
            if (object) {
                names.insert(object->get_name());
            }
        }

        return names;
    }

    // Собирает имена меток, уже занятые в caller
    static std::unordered_set<std::string> collect_label_names(const IRFunction& function) {
        std::unordered_set<std::string> names;

        for (const auto& operation : function.get_operations()) {
            if (!operation) {
                continue;
            }

            for (const auto& argument : operation->get_fixed_arguments()) {
                if (const auto* label = std::get_if<std::shared_ptr<IRLabel>>(&argument)) {
                    if (*label) {
                        names.insert((*label)->get_name());
                    }
                }
            }
        }

        return names;
    }

    // Создаёт копии объектов, меток и операций вызываемой функции
    static InlineExpansion build_expansion(
        const IRFunction& callee,
        const std::vector<IRValue>& actual_arguments,
        const std::shared_ptr<IRObject>& call_result,
        std::unordered_set<std::string>& used_object_names,
        std::unordered_set<std::string>& used_label_names,
        size_t inline_id
    ) {
        InlineExpansion expansion;
        ObjectMap callee_objects;
        LabelMap callee_labels;

        // Создаём отдельные локальные копии параметров
        for (const auto& parameter : callee.get_parameters()) {
            if (!parameter) {
                throw std::runtime_error("Inline optimizer found a null parameter!");
            }

            std::string name = make_unique_name(
                "inl_" + std::to_string(inline_id) + "_" + sanitize_name(callee.get_name()) + "_" + sanitize_name(parameter->get_name()),
                used_object_names
            );

            auto copy = std::make_shared<IRObject>(parameter->get_kind(), parameter->get_type(), name);
            callee_objects.emplace(parameter.get(), copy);
            expansion.objects.push_back(copy);
        }

        // Копируем локальные переменные и временные объекты вызываемой функции
        for (const auto& object : callee.get_objects()) {
            if (!object) {
                throw std::runtime_error("Inline optimizer found a null local object!");
            }

            if (callee_objects.find(object.get()) != callee_objects.end()) {
                continue;
            }

            if (object->get_kind() == IRObjectKind::GLOBAL) {
                callee_objects.emplace(object.get(), object);
                continue;
            }

            std::string name = make_unique_name(
                "inl_" + std::to_string(inline_id) + "_" + sanitize_name(callee.get_name()) + "_" + sanitize_name(object->get_name()),
                used_object_names
            );

            auto copy = std::make_shared<IRObject>(object->get_kind(), object->get_type(), name);
            callee_objects.emplace(object.get(), copy);
            expansion.objects.push_back(copy);
        }

        // Каждой метке callee назначаем новое имя, чтобы метки функций не пересекались
        for (const auto& operation : callee.get_operations()) {
            if (!operation) {
                throw std::runtime_error("Inline optimizer found a null callee operation!");
            }

            for (const auto& argument : operation->get_fixed_arguments()) {
                if (const auto* label = std::get_if<std::shared_ptr<IRLabel>>(&argument)) {
                    if (!(*label)) {
                        throw std::runtime_error("Inline optimizer found a null label!");
                    }

                    const std::string& old_name = (*label)->get_name();

                    if (callee_labels.find(old_name) == callee_labels.end()) {
                        std::string new_name = make_unique_name(
                            "inl_" + std::to_string(inline_id) + "_" + sanitize_name(callee.get_name()) + "_" + sanitize_name(old_name),
                            used_label_names
                        );
                        callee_labels.emplace(old_name, std::make_shared<IRLabel>(new_name));
                    }
                }
            }
        }

        // Метка входа отделяет встроенный код от предыдущих операций caller
        auto entry_label = std::make_shared<IRLabel>(make_unique_name(
            "inl_" + std::to_string(inline_id) + "_" + sanitize_name(callee.get_name()) + "_entry",
            used_label_names
        ));

        // Метка продолжения возвращает управление к коду после исходного CALL
        auto continuation_label = std::make_shared<IRLabel>(make_unique_name(
            "inl_" + std::to_string(inline_id) + "_" + sanitize_name(callee.get_name()) + "_after",
            used_label_names
        ));

        auto entry = std::make_shared<IROperation>(IROperationKind::LABEL, std::vector<IRValue>{entry_label});
        entry->validate();
        expansion.operations.push_back(entry);

        // Копируем фактические аргументы в локальные параметры встроенной функции
        for (size_t i = 0; i < callee.get_parameters().size(); ++i) {
            auto parameter_copy = callee_objects.at(callee.get_parameters()[i].get());
            const IRValue& argument = actual_arguments[i];

            if (const auto* source = std::get_if<std::shared_ptr<IRObject>>(&argument)) {
                auto assign = std::make_shared<IROperation>(
                    IROperationKind::ASSIGN,
                    std::vector<IRValue>{*source, parameter_copy}
                );
                assign->validate();
                expansion.operations.push_back(assign);
            }
            else if (const auto* constant = std::get_if<std::shared_ptr<IRConstant>>(&argument)) {
                auto create_constant = std::make_shared<IROperation>(
                    IROperationKind::CONST,
                    std::vector<IRValue>{*constant, parameter_copy}
                );
                create_constant->validate();
                expansion.operations.push_back(create_constant);
            }
            else {
                throw std::runtime_error("Inline optimizer found an invalid CALL argument!");
            }
        }

        // Копируем тело callee и превращаем каждый RETURN в переход к продолжению
        const auto& callee_operations = callee.get_operations();

        for (const auto& operation : callee_operations) {
            if (operation->get_kind() != IROperationKind::RETURN) {
                expansion.operations.push_back(clone_operation(*operation, callee_objects, &callee_labels));
                continue;
            }

            const auto& return_arguments = operation->get_fixed_arguments();

            // Если результат CALL используется, записываем возвращаемое значение в него
            if (call_result && !return_arguments.empty()) {
                const IRValue& return_value = return_arguments[0];

                if (std::holds_alternative<std::shared_ptr<IRObject>>(return_value)) {
                    IRValue source = remap_value(return_value, callee_objects, &callee_labels);
                    auto assign = std::make_shared<IROperation>(
                        IROperationKind::ASSIGN,
                        std::vector<IRValue>{source, call_result}
                    );
                    assign->validate();
                    expansion.operations.push_back(assign);
                }
                else if (std::holds_alternative<std::shared_ptr<IRConstant>>(return_value)) {
                    IRValue constant = remap_value(return_value, callee_objects, &callee_labels);
                    auto create_constant = std::make_shared<IROperation>(
                        IROperationKind::CONST,
                        std::vector<IRValue>{constant, call_result}
                    );
                    create_constant->validate();
                    expansion.operations.push_back(create_constant);
                }
                else {
                    throw std::runtime_error("Inline optimizer found an invalid RETURN value!");
                }
            }

            auto jump = std::make_shared<IROperation>(IROperationKind::JUMP, std::vector<IRValue>{continuation_label});
            jump->validate();
            expansion.operations.push_back(jump);
        }

        // Если последняя операция не завершает поток управления, добавляем переход к продолжению
        bool needs_final_jump = true;

        if (!callee_operations.empty()) {
            IROperationKind last_kind = callee_operations.back()->get_kind();
            needs_final_jump = last_kind != IROperationKind::JUMP &&
                               last_kind != IROperationKind::BRANCH &&
                               last_kind != IROperationKind::RETURN;
        }

        if (needs_final_jump) {
            auto jump = std::make_shared<IROperation>(IROperationKind::JUMP, std::vector<IRValue>{continuation_label});
            jump->validate();
            expansion.operations.push_back(jump);
        }

        auto continuation = std::make_shared<IROperation>(IROperationKind::LABEL, std::vector<IRValue>{continuation_label});
        continuation->validate();
        expansion.operations.push_back(continuation);

        return expansion;
    }

    // Копирует caller и встраивает в него подходящие вызовы функций
    std::shared_ptr<IRFunction> optimize_function(
        const IRFunction& source_function,
        const FunctionMap& functions,
        InlineOptimizationStats& stats
    ) const {
        auto result = std::make_shared<IRFunction>(source_function.get_name(), source_function.get_return_type());
        ObjectMap caller_objects;
        std::unordered_set<const IRObject*> parameter_addresses;

        // Копируем параметры caller и запоминаем соответствие старых и новых объектов
        for (const auto& parameter : source_function.get_parameters()) {
            if (!parameter) {
                throw std::runtime_error("Inline optimizer found a null caller parameter!");
            }

            auto copy = std::make_shared<IRObject>(parameter->get_kind(), parameter->get_type(), parameter->get_name());
            result->add_parameter(copy);
            caller_objects.emplace(parameter.get(), copy);
            parameter_addresses.insert(parameter.get());
        }

        // Копируем локальные объекты caller
        for (const auto& object : source_function.get_objects()) {
            if (!object) {
                throw std::runtime_error("Inline optimizer found a null caller object!");
            }

            if (parameter_addresses.find(object.get()) != parameter_addresses.end()) {
                continue;
            }

            if (object->get_kind() == IRObjectKind::GLOBAL) {
                caller_objects.emplace(object.get(), object);
                continue;
            }

            auto copy = std::make_shared<IRObject>(object->get_kind(), object->get_type(), object->get_name());
            result->add_object(copy);
            caller_objects.emplace(object.get(), copy);
        }

        auto used_object_names = collect_object_names(source_function);
        auto used_label_names = collect_label_names(source_function);
        size_t current_size = source_function.get_operations().size();
        size_t inline_id = 0;

        for (const auto& operation : source_function.get_operations()) {
            if (!operation) {
                throw std::runtime_error("Inline optimizer found a null caller operation!");
            }

            std::string callee_name;

            if (get_called_function_name(*operation, callee_name)) {
                ++stats.calls_seen;
                const auto callee_it = functions.find(callee_name);

                if (callee_it == functions.end()) {
                    ++stats.skipped_unknown_function;
                }
                else {
                    const auto& callee = *callee_it->second;

                    // Сначала проверяем рекурсию
                    // Рекурсивные вызовы нельзя встраивать независимо от размера функции
                    if (is_recursive_edge(source_function.get_name(), callee_name, functions)) {
                        ++stats.skipped_recursive;
                    }
                    // Затем проверяем размер вызываемой функции
                    else if (callee.get_operations().size() >= _max_callee_operations) {
                        ++stats.skipped_large_callee;
                    }
                    // Число аргументов должно совпадать с числом параметров
                    else if (operation->get_variable_arguments().size() != callee.get_parameters().size()) {
                        ++stats.skipped_argument_count;
                    }
                    else {
                        std::vector<IRValue> actual_arguments;

                        for (const auto& argument : operation->get_variable_arguments()) {
                            actual_arguments.push_back(remap_value(argument, caller_objects));
                        }

                        // Второй фиксированный аргумент CALL — объект для результата, если он нужен
                        std::shared_ptr<IRObject> call_result;
                        const auto& fixed_arguments = operation->get_fixed_arguments();

                        if (fixed_arguments.size() == 2) {
                            IRValue mapped_result = remap_value(fixed_arguments[1], caller_objects);
                            const auto* object = std::get_if<std::shared_ptr<IRObject>>(&mapped_result);

                            if (!object || !(*object)) {
                                throw std::runtime_error("Inline optimizer found an invalid CALL result!");
                            }

                            call_result = *object;
                        }

                        InlineExpansion expansion = build_expansion(
                            callee,
                            actual_arguments,
                            call_result,
                            used_object_names,
                            used_label_names,
                            inline_id++
                        );

                        // Проверяем размер caller после предполагаемой замены CALL
                        size_t projected_size = current_size - 1 + expansion.operations.size();

                        if (projected_size <= _max_caller_operations) {
                            for (const auto& object : expansion.objects) {
                                result->add_object(object);
                            }

                            for (const auto& inline_operation : expansion.operations) {
                                result->add_operation(inline_operation);
                            }

                            current_size = projected_size;
                            ++stats.calls_inlined;
                            continue;
                        }

                        ++stats.skipped_caller_limit;
                    }
                }
            }

            // Неподходящий CALL и все остальные операции просто копируем
            result->add_operation(clone_operation(*operation, caller_objects));
        }

        return result;
    }

public:
    // N — строгий порог размера callee, M — максимальный размер caller после встраивания
    explicit InlineOptimizer(size_t max_callee_operations = 10, size_t max_caller_operations = 100)
        : _max_callee_operations(max_callee_operations),
          _max_caller_operations(max_caller_operations) {
        if (_max_callee_operations == 0 || _max_caller_operations == 0) {
            throw std::invalid_argument("Inline optimizer thresholds must be positive!");
        }
    }

    // Оптимизирует функции единицы трансляции и возвращает статистику
    InlineOptimizationStats optimize(IRTranslationUnit& translation_unit) const {
        InlineOptimizationStats stats;
        FunctionMap functions;

        // Собираем функции по именам и считаем исходное число операций
        for (const auto& function : translation_unit.get_functions()) {
            if (!function) {
                throw std::runtime_error("IRTranslationUnit contains a null function!");
            }

            if (!functions.emplace(function->get_name(), function).second) {
                throw std::runtime_error("Duplicate function name in IRTranslationUnit!");
            }

            stats.operations_before += function->get_operations().size();
        }

        IRTranslationUnit optimized_unit;

        // Глобальные объекты остаются общими и не копируются
        for (const auto& object : translation_unit.get_global_objects()) {
            optimized_unit.add_global_object(object);
        }

        // Создаём новые функции с уже встроенными вызовами
        for (const auto& function : translation_unit.get_functions()) {
            optimized_unit.add_function(optimize_function(*function, functions, stats));
        }

        // Проверяем операции и порядок использования временных объектов
        for (const auto& function : optimized_unit.get_functions()) {
            for (const auto& operation : function->get_operations()) {
                operation->validate();
            }

            function->validate_operation_order(optimized_unit.get_global_objects());
            stats.operations_after += function->get_operations().size();
        }

        translation_unit = std::move(optimized_unit);
        return stats;
    }
};
