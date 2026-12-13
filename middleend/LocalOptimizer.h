#pragma once

#include "CFG.h"
#include "OptimizeFunc.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Счётчики выполненных локальных оптимизаций
struct LocalOptimizationStats {
    size_t constant_propagation = 0;
    size_t constant_folding = 0;
    size_t algebraic_simplification = 0;
    size_t dead_code = 0;
    size_t iters = 0;
};

// Выполняет локальные оптимизации отдельно внутри каждого базового блока CFG
class LocalOptimizer {
private:
    // Хранит известные константы: ключ — объект, значение — его известное значение
    using ConstantMap = std::unordered_map<const IRObject*, IRConstantValue>;

    // Возвращает известное числовое значение объекта
    static std::optional<int64_t> get_known_number(const std::shared_ptr<IRObject>& object, const ConstantMap& known) {
        auto it = known.find(object.get());
        if (it == known.end()) return std::nullopt;

        return OptUtils::get_number(it->second);
    }

    // Создаёт значение константы с учётом типа объекта
    // Если результат не помещается в тип или тип не поддерживается, оптимизация не выполняется
    static std::optional<IRConstantValue> make_value(int64_t value, const TypeInfo& type) {
        if (type.is_function || !type.modifiers.empty()) return std::nullopt;

        switch (type.base_type) {
            case VarType::I32:
                if (value < std::numeric_limits<int32_t>::min() || value > std::numeric_limits<int32_t>::max()) return std::nullopt;
                return IRConstantValue{static_cast<int32_t>(value)};

            case VarType::CHAR:
                if (value < std::numeric_limits<char>::min() || value > std::numeric_limits<char>::max()) return std::nullopt;
                return IRConstantValue{static_cast<char>(value)};

            case VarType::BOOL:
                return IRConstantValue{value != 0};

            default:
                return std::nullopt;
        }
    }

    // Заменяет операцию созданием константы и обновляет таблицу известных значений
    static bool replace_with_number(std::shared_ptr<IROperation>& operation, const std::shared_ptr<IRObject>& dest, int64_t number, ConstantMap& known) {
        auto value = make_value(number, dest->get_type());
        if (!value) return false;

        auto constant = std::make_shared<IRConstant>(dest->get_type(), *value);
        auto replacement = std::make_shared<IROperation>(IROperationKind::CONST, std::vector<IRValue>{constant, dest});
        replacement->validate();

        operation = std::move(replacement);
        known[dest.get()] = *value;
        return true;
    }

    // Заменяет операцию константой известного значения
    static bool replace_with_value(std::shared_ptr<IROperation>& operation, const std::shared_ptr<IRObject>& dest, const IRConstantValue& value, ConstantMap& known) {
        auto number = OptUtils::get_number(value);
        if (!number) return false;

        return replace_with_number(operation, dest, *number, known);
    }

    // Заменяет бинарную операцию обычным присваиванием (например, ADD a, 0, result превращается в ASSIGN a, result)
    static bool replace_with_assign(std::shared_ptr<IROperation>& operation, const std::shared_ptr<IRObject>& source, const std::shared_ptr<IRObject>& dest, ConstantMap& known) {
        auto replacement = std::make_shared<IROperation>(IROperationKind::ASSIGN, std::vector<IRValue>{source, dest});
        replacement->validate();
        operation = std::move(replacement);

        // После присваивания результат имеет то же известное значение, что и источник
        auto it = known.find(source.get());
        if (it != known.end()) {
            IRConstantValue value = it->second;
            known[dest.get()] = value;
        }
        else {
            known.erase(dest.get());
        }

        return true;
    }

    // Проверяет относится ли операция к бинарным
    static bool is_binary(IROperationKind kind) {
        switch (kind) {
            case IROperationKind::ADD:
            case IROperationKind::SUB:
            case IROperationKind::MUL:
            case IROperationKind::DIV:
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

            default:
                return false;
        }
    }

    // Вычисляет бинарную операцию если оба операнда известны
    static std::optional<IRConstantValue> fold_binary(IROperationKind kind, int64_t left, int64_t right, const TypeInfo& type) {
        int64_t result = 0;

        switch (kind) {
            case IROperationKind::ADD: result = left + right; break;
            case IROperationKind::SUB: result = left - right; break;
            case IROperationKind::MUL: result = left * right; break;

            case IROperationKind::DIV:
                if (right == 0 || (left == std::numeric_limits<int32_t>::min() && right == -1)) return std::nullopt;
                result = left / right;
                break;

            case IROperationKind::BIT_AND: result = static_cast<int32_t>(left) & static_cast<int32_t>(right); break;
            case IROperationKind::BIT_OR: result = static_cast<int32_t>(left) | static_cast<int32_t>(right); break;
            case IROperationKind::BIT_XOR: result = static_cast<int32_t>(left) ^ static_cast<int32_t>(right); break;
            case IROperationKind::EQ: result = left == right; break;
            case IROperationKind::NEQ: result = left != right; break;
            case IROperationKind::LT: result = left < right; break;
            case IROperationKind::GT: result = left > right; break;
            case IROperationKind::LEQ: result = left <= right; break;
            case IROperationKind::GEQ: result = left >= right; break;

            default:
                return std::nullopt;
        }

        return make_value(result, type);
    }

    // Применяет простые алгебраические тождества
    static bool simplify_binary(std::shared_ptr<IROperation>& operation, IROperationKind kind, const std::shared_ptr<IRObject>& left, const std::shared_ptr<IRObject>& right, const std::shared_ptr<IRObject>& dest, std::optional<int64_t> left_num, std::optional<int64_t> right_num, ConstantMap& known) {
        auto assign_left = [&]() { return replace_with_assign(operation, left, dest, known); };
        auto assign_right = [&]() { return replace_with_assign(operation, right, dest, known); };
        auto set_zero = [&]() { return replace_with_number(operation, dest, 0, known); };
        auto set_one = [&]() { return replace_with_number(operation, dest, 1, known); };

        if (left.get() == right.get()) {
            switch (kind) {
                case IROperationKind::SUB:
                case IROperationKind::BIT_XOR:
                case IROperationKind::NEQ:
                case IROperationKind::LT:
                case IROperationKind::GT:
                    return set_zero();

                case IROperationKind::EQ:
                case IROperationKind::LEQ:
                case IROperationKind::GEQ:
                    return set_one();

                case IROperationKind::BIT_AND:
                case IROperationKind::BIT_OR:
                    return assign_left();

                default:
                    break;
            }
        }

        // Упрощения с нулём и единицей для арифметических операций
        switch (kind) {
            case IROperationKind::ADD:
                if (left_num && *left_num == 0) return assign_right();
                if (right_num && *right_num == 0) return assign_left();
                break;

            case IROperationKind::SUB:
                if (right_num && *right_num == 0) return assign_left();
                break;

            case IROperationKind::MUL:
                if ((left_num && *left_num == 0) || (right_num && *right_num == 0)) return set_zero();
                if (left_num && *left_num == 1) return assign_right();
                if (right_num && *right_num == 1) return assign_left();
                break;

            case IROperationKind::DIV:
                if (right_num && *right_num == 1) return assign_left();
                if (left_num && *left_num == 0 && right_num && *right_num != 0) return set_zero();
                break;

            case IROperationKind::BIT_AND:
                if ((left_num && *left_num == 0) || (right_num && *right_num == 0)) return set_zero();
                if (left_num && *left_num == -1) return assign_right();
                if (right_num && *right_num == -1) return assign_left();
                break;

            case IROperationKind::BIT_OR:
            case IROperationKind::BIT_XOR:
                if (left_num && *left_num == 0) return assign_right();
                if (right_num && *right_num == 0) return assign_left();
                break;

            default:
                break;
        }

        return false;
    }

    // Возвращает объекты значения которых читает операция
    // Эта информация нужна для проверки живых переменных при удалении мёртвого кода
    static std::vector<std::shared_ptr<IRObject>> get_reads(const IROperation& operation) {
        std::vector<std::shared_ptr<IRObject>> reads;

        auto add_read = [&](size_t index) {
            auto object = OptUtils::get_object(operation, index);
            if (object) reads.push_back(object);
        };

        switch (operation.get_kind()) {
            case IROperationKind::ASSIGN:
            case IROperationKind::ADDRESS:
            case IROperationKind::LOAD:
            case IROperationKind::CAST:
                add_read(0);
                break;

            case IROperationKind::ADD:
            case IROperationKind::SUB:
            case IROperationKind::MUL:
            case IROperationKind::DIV:
            case IROperationKind::BIT_AND:
            case IROperationKind::BIT_OR:
            case IROperationKind::BIT_XOR:
            case IROperationKind::EQ:
            case IROperationKind::NEQ:
            case IROperationKind::LT:
            case IROperationKind::GT:
            case IROperationKind::LEQ:
            case IROperationKind::GEQ:
            case IROperationKind::STORE:
            case IROperationKind::ARRAY_INDEX:
                add_read(0);
                add_read(1);
                break;

            case IROperationKind::FIELD:
            case IROperationKind::BRANCH:
                add_read(0);
                break;

            case IROperationKind::CALL:
                // Аргументы CALL могут находиться в списке переменных аргументов
                for (const auto& argument : operation.get_variable_arguments()) {
                    const auto* object = std::get_if<std::shared_ptr<IRObject>>(&argument);
                    if (object && *object) reads.push_back(*object);
                }
                break;

            case IROperationKind::RETURN:
                add_read(0);
                break;

            default:
                break;
        }

        return reads;
    }

    // Проверяет можно ли удалить операцию если её результат нигде не используется (операции с побочными эффектами сюда не входят и поэтому не удаляются)
    static bool is_removable(IROperationKind kind) {
        switch (kind) {
            case IROperationKind::CONST:
            case IROperationKind::ADD:
            case IROperationKind::SUB:
            case IROperationKind::MUL:
            case IROperationKind::DIV:
            case IROperationKind::BIT_AND:
            case IROperationKind::BIT_OR:
            case IROperationKind::BIT_XOR:
            case IROperationKind::EQ:
            case IROperationKind::NEQ:
            case IROperationKind::LT:
            case IROperationKind::GT:
            case IROperationKind::LEQ:
            case IROperationKind::GEQ:
            case IROperationKind::ASSIGN:
            case IROperationKind::ADDRESS:
            case IROperationKind::CAST:
            case IROperationKind::ARRAY_INDEX:
            case IROperationKind::FIELD:
                return true;

            default:
                return false;
        }
    }

    // Заменяет известные аргументы вызова функции константами
    // После CALL таблица известных значений очищается, так как функция может изменить доступную ей память
    static bool propagate_call_arguments(std::shared_ptr<IROperation>& operation, const ConstantMap& known) {
        auto fixed = operation->get_fixed_arguments();
        auto variable = operation->get_variable_arguments();
        bool changed = false;

        for (auto& argument : variable) {
            auto* object = std::get_if<std::shared_ptr<IRObject>>(&argument);
            if (!object || !(*object)) continue;

            auto it = known.find(object->get());
            if (it == known.end() || !OptUtils::get_number(it->second)) continue;

            argument = std::make_shared<IRConstant>((*object)->get_type(), it->second);
            changed = true;
        }

        if (changed) {
            auto replacement = std::make_shared<IROperation>(IROperationKind::CALL, std::move(fixed), std::move(variable));
            replacement->validate();
            operation = std::move(replacement);
        }

        return changed;
    }

    // Заменяет возвращаемый объект константой если его значение известно
    static bool propagate_return_value(std::shared_ptr<IROperation>& operation, const ConstantMap& known) {
        auto args = operation->get_fixed_arguments();
        if (args.size() != 1) return false;

        auto* object = std::get_if<std::shared_ptr<IRObject>>(&args[0]);
        if (!object || !(*object)) return false;

        auto it = known.find(object->get());
        if (it == known.end() || !OptUtils::get_number(it->second)) return false;

        args[0] = std::make_shared<IRConstant>((*object)->get_type(), it->second);

        auto replacement = std::make_shared<IROperation>(IROperationKind::RETURN, std::move(args));
        replacement->validate();
        operation = std::move(replacement);

        return true;
    }

    // Выполняет пропагацию констант и алгебраические упрощения в одном базовом блоке
    // Таблица known создаётся заново для каждого блока, поэтому оптимизация остаётся локальной
    static void optimize_node(CFGFunction::NodeIterator node, LocalOptimizationStats& stats) {
        ConstantMap known;
        auto& operations = node->get_data().operations;

        // Идём по операциям сверху вниз, чтобы использовать уже известные значения
        for (auto& operation : operations) {
            if (!operation) throw std::runtime_error("CFG contains a null operation!");

            IROperationKind kind = operation->get_kind();

            // CONST сообщает оптимизатору, что значение объекта теперь известно
            if (kind == IROperationKind::CONST) {
                auto constant = OptUtils::get_constant(*operation, 0);
                auto dest = OptUtils::get_object(*operation, 1);
                if (!constant || !dest) throw std::runtime_error("Invalid CONST operation!");

                if (OptUtils::get_number(constant->get_value())) known[dest.get()] = constant->get_value();
                else known.erase(dest.get());

                continue;
            }

            // ASSIGN можно заменить на CONST, если источник уже известен как константа
            if (kind == IROperationKind::ASSIGN) {
                auto source = OptUtils::get_object(*operation, 0);
                auto dest = OptUtils::get_object(*operation, 1);
                if (!source || !dest) throw std::runtime_error("Invalid ASSIGN operation!");

                auto it = known.find(source.get());
                if (it != known.end() && replace_with_value(operation, dest, it->second, known)) {
                    ++stats.constant_propagation;
                }
                else {
                    known.erase(dest.get());
                }

                continue;
            }

            // Для бинарных операций сначала пробуем вычислить результат, затем применить тождества
            if (is_binary(kind)) {
                auto left = OptUtils::get_object(*operation, 0);
                auto right = OptUtils::get_object(*operation, 1);
                auto dest = OptUtils::get_object(*operation, 2);
                if (!left || !right || !dest) throw std::runtime_error("Invalid binary operation!");

                auto left_num = get_known_number(left, known);
                auto right_num = get_known_number(right, known);

                // Если оба операнда известны, заменяем вычисление готовой константой
                if (left_num && right_num) {
                    auto value = fold_binary(kind, *left_num, *right_num, dest->get_type());
                    if (value && replace_with_value(operation, dest, *value, known)) {
                        ++stats.constant_folding;
                        continue;
                    }
                }

                // Если вычислить оба операнда нельзя, проверяем упрощения вроде x + 0 или x * 1
                if (simplify_binary(operation, kind, left, right, dest, left_num, right_num, known)) {
                    ++stats.algebraic_simplification;
                    continue;
                }

                // Результат неизвестен, поэтому старое значение назначения больше нельзя считать константой
                known.erase(dest.get());
                continue;
            }

            // CAST сохраняет известную константу если преобразование поддерживается
            if (kind == IROperationKind::CAST) {
                auto source = OptUtils::get_object(*operation, 0);
                auto dest = OptUtils::get_object(*operation, 1);
                if (!source || !dest) throw std::runtime_error("Invalid CAST operation!");

                auto it = known.find(source.get());
                if (it != known.end()) {
                    auto number = OptUtils::get_number(it->second);
                    if (number && replace_with_number(operation, dest, *number, known)) {
                        ++stats.constant_folding;
                        continue;
                    }
                }

                known.erase(dest.get());
                continue;
            }

            // Передаём известные константы в аргументы вызова, затем забываем значения из-за возможных изменений памяти
            if (kind == IROperationKind::CALL) {
                if (propagate_call_arguments(operation, known)) ++stats.constant_propagation;
                known.clear();
                continue;
            }

            // Если возвращаемый объект известен, RETURN можно сразу заменить константой
            if (kind == IROperationKind::RETURN) {
                if (propagate_return_value(operation, known)) ++stats.constant_propagation;
                continue;
            }

            // STORE может изменить память, поэтому после него консервативно забываем известные значения
            if (kind == IROperationKind::STORE) known.clear();

            // Любая другая операция, записывающая в объект, делает прежнее значение этого объекта неизвестным
            auto dest = OptUtils::get_write(*operation);
            if (dest) known.erase(dest.get());
        }
    }

    // Удаляет неиспользуемые вычисления внутри базовых блоков
    static void eliminate_dead_code(CFGFunction& function, LocalOptimizationStats& stats) {
        auto nodes = function.get_nodes_iterator();
        std::unordered_set<const IRObject*> address_taken;

        // Сначала собираем объекты, адрес которых где-либо используется
        for (auto node : nodes) {
            for (const auto& operation : node->get_data().operations) {
                if (!operation) continue;

                IROperationKind kind = operation->get_kind();
                if (kind == IROperationKind::ADDRESS || kind == IROperationKind::ARRAY_INDEX || kind == IROperationKind::FIELD) {
                    auto object = OptUtils::get_object(*operation, 0);
                    if (object) address_taken.insert(object.get());
                }
            }
        }

        // Обрабатываем каждый блок отдельно, проходя его операции в обратном порядке
        for (size_t node_index = 0; node_index < nodes.size(); ++node_index) {
            std::unordered_set<const IRObject*> live;

            // Считаем живыми объекты, которые читаются в других блоках, это защищает значения, используемые за пределами текущего блока
            for (size_t other = 0; other < nodes.size(); ++other) {
                if (other == node_index) continue;

                for (const auto& operation : nodes[other]->get_data().operations) {
                    if (!operation) continue;
                    for (const auto& object : get_reads(*operation)) live.insert(object.get());
                }
            }

            auto& operations = nodes[node_index]->get_data().operations;
            std::vector<std::shared_ptr<IROperation>> kept;

            // При обратном проходе уже известно, будет ли результат текущей операции использован дальше
            for (size_t i = operations.size(); i-- > 0;) {
                const auto& operation = operations[i];
                auto dest = OptUtils::get_write(*operation);

                bool is_global = dest && dest->get_kind() == IRObjectKind::GLOBAL;
                bool is_address_taken = dest && address_taken.find(dest.get()) != address_taken.end();
                bool is_live = dest && live.find(dest.get()) != live.end();

                // Удаляем только безопасные операции с неиспользуемым результатом, глобальные объекты, объекты с используемым адресом и операции с побочными эффектами сохраняем
                if (dest && !is_global && !is_address_taken && !is_live && is_removable(operation->get_kind())) {
                    ++stats.dead_code;
                    continue;
                }

                // Определение перезаписывает старое значение, а чтения делают соответствующие объекты живыми
                if (dest && !is_global && !is_address_taken) live.erase(dest.get());
                for (const auto& object : get_reads(*operation)) live.insert(object.get());

                kept.push_back(operation);
            }

            // Возвращаем операции в исходный порядок после обратного прохода
            std::reverse(kept.begin(), kept.end());
            operations.swap(kept);
        }
    }

public:
    // Повторяет локальные оптимизации пока очередной проход не перестанет изменять CFG
    LocalOptimizationStats optimize(CFGTranslationUnit& cfg) const {
        LocalOptimizationStats stats;

        for (const auto& function : cfg.get_functions()) {
            if (!function) throw std::runtime_error("CFG contains a null function!");

            bool changed;

            do {
                // На каждом проходе создаём отдельные счётчики изменений
                LocalOptimizationStats pass;

                // Сначала упрощаем операции в блоках, затем удаляем мёртвые вычисления
                for (auto node : function->get_nodes_iterator()) optimize_node(node, pass);
                eliminate_dead_code(*function, pass);

                // Сохраняем суммарную статистику всех проходов
                stats.constant_propagation += pass.constant_propagation;
                stats.constant_folding += pass.constant_folding;
                stats.algebraic_simplification += pass.algebraic_simplification;
                stats.dead_code += pass.dead_code;
                ++stats.iters;

                // Если за проход ничего не изменилось, оптимизация закончена
                changed = pass.constant_propagation != 0 || pass.constant_folding != 0 ||
                        pass.algebraic_simplification != 0 || pass.dead_code != 0;
            } while (changed);
        }

        return stats;
    }
};
