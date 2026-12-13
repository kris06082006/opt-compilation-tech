#pragma once

#include "CFG.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <variant>

namespace OptUtils {

    // Получает IRObject из фиксированного аргумента операции
    inline std::shared_ptr<IRObject> get_object(const IROperation& operation, std::size_t index) {
        const auto& args = operation.get_fixed_arguments();
        if (index >= args.size()) return nullptr;

        const auto* object = std::get_if<std::shared_ptr<IRObject>>(&args[index]);
        if (!object || !(*object)) return nullptr;

        return *object;
    }

    // Получает IRConstant из фиксированного аргумента операции, чтобы прочитать значение операции CONST
    inline std::shared_ptr<IRConstant> get_constant(const IROperation& operation, std::size_t index) {
        const auto& args = operation.get_fixed_arguments();
        if (index >= args.size()) return nullptr;

        const auto* constant = std::get_if<std::shared_ptr<IRConstant>>(&args[index]);
        if (!constant || !(*constant)) return nullptr;

        return *constant;
    }

    // Преобразует числовую IR-константу в int64_t для вычислений внутри оптимизаторов
    inline std::optional<int64_t> get_number(const IRConstantValue& value) {
        if (const auto* number = std::get_if<int32_t>(&value)) return *number;
        if (const auto* number = std::get_if<char>(&value)) return *number;
        if (const auto* number = std::get_if<bool>(&value)) return *number ? 1 : 0;

        return std::nullopt;
    }

    // Определяет объект назначения операции (например, для ADD a, b, result вернёт result, а для CONST 10, a вернёт a)
    inline std::shared_ptr<IRObject> get_write(const IROperation& operation) {
        switch (operation.get_kind()) {
            // результат записывается во второй аргумент
            case IROperationKind::CONST:
            case IROperationKind::ASSIGN:
            case IROperationKind::ADDRESS:
            case IROperationKind::LOAD:
            case IROperationKind::CAST:
                return get_object(operation, 1);

            // результат находится в третьем аргументе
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
            case IROperationKind::ARRAY_INDEX:
            case IROperationKind::FIELD:
                return get_object(operation, 2);

            // CALL может записывать результат во второй аргумент, если он указан
            case IROperationKind::CALL:
                if (operation.get_fixed_arguments().size() == 2) return get_object(operation, 1);
                return nullptr;

            default:
                return nullptr;
        }
    }

}
