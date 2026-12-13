#pragma once
#include "IR.h"
#include <iostream>
#include <string>
#include <variant>
#include <memory>


namespace IRPrinter {

    // Получение текстового названия операции
    inline const char* get_operation_name(IROperationKind kind) {

        switch (kind) {
            case IROperationKind::CONST: return "CONST";

            case IROperationKind::ADD: return "ADD";
            case IROperationKind::SUB: return "SUB";
            case IROperationKind::MUL: return "MUL";
            case IROperationKind::DIV: return "DIV";

            case IROperationKind::BIT_AND: return "BIT_AND";
            case IROperationKind::BIT_OR: return "BIT_OR";
            case IROperationKind::BIT_XOR: return "BIT_XOR";

            case IROperationKind::EQ: return "EQ";
            case IROperationKind::NEQ: return "NEQ";
            case IROperationKind::LT: return "LT";
            case IROperationKind::GT: return "GT";
            case IROperationKind::LEQ: return "LEQ";
            case IROperationKind::GEQ: return "GEQ";

            case IROperationKind::ASSIGN: return "ASSIGN";
            case IROperationKind::ADDRESS: return "ADDRESS";
            case IROperationKind::LOAD: return "LOAD";
            case IROperationKind::STORE: return "STORE";
            case IROperationKind::ARRAY_INDEX: return "ARRAY_INDEX";
            case IROperationKind::FIELD: return "FIELD";

            case IROperationKind::CAST: return "CAST";

            case IROperationKind::LABEL: return "LABEL";
            case IROperationKind::JUMP: return "JUMP";
            case IROperationKind::BRANCH: return "BRANCH";

            case IROperationKind::CALL: return "CALL";

            case IROperationKind::RETURN: return "RETURN";

            default: return "UNKNOWN";
        }
    }


    // Вывод одного аргумента IR
    inline void print_ir_value(const IRValue& value) {

        // Если аргумент является IRObject
        if (const auto* object = std::get_if<std::shared_ptr<IRObject>>(&value)) {

            if (*object) {
                std::cout << (*object)->get_name();
            }
            else {
                std::cout << "<null>";
            }

            return;
        }

        // Если аргумент является IRConstant
        if (const auto* constant = std::get_if<std::shared_ptr<IRConstant>>(&value)) {

            if (!(*constant)) {
                std::cout << "<null>";
                return;
            }

            const auto& constant_value = (*constant)->get_value();

            if (const auto* number = std::get_if<int32_t>(&constant_value)) {
                std::cout << *number;
            }
            else if (const auto* character = std::get_if<char>(&constant_value)) {
                std::cout << "'" << *character << "'";
            }
            else if (const auto* boolean = std::get_if<bool>(&constant_value)) {
                std::cout << (*boolean ? "true" : "false");
            }
            else if (const auto* string = std::get_if<std::string>(&constant_value)) {
                std::cout << "\"" << *string << "\"";
            }

            return;
        }

        // Если аргумент является меткой
        if (const auto* label = std::get_if<std::shared_ptr<IRLabel>>(&value)) {

            if (*label) {
                std::cout << (*label)->get_name();
            }
            else {
                std::cout << "<null>";
            }

            return;
        }

        // Если аргумент является строкой
        if (const auto* string = std::get_if<std::string>(&value)) {
            std::cout << "\"" << *string << "\"";
            return;
        }

        std::cout << "<unknown>";
    }


    // Вывод линейного промежуточного представления
    inline void print_ir(const IRTranslationUnit& ir) {

        std::cout << "Linear intermediate representation\n";

        // Проходим по всем функциям программы
        for (const auto& function : ir.get_functions()) {

            std::cout << "\nFUNCTION " << function->get_name() << "\n";

            // Выводим параметры функции
            std::cout << "PARAMETERS:";

            for (const auto& parameter : function->get_parameters()) {
                std::cout << " " << parameter->get_name();
            }

            std::cout << "\n\n";

            // Получаем последовательность операций функции
            const auto& operations = function->get_operations();

            // Выводим каждую операцию в том порядке, в котором она хранится
            for (const auto& operation : operations) {

                // Получаем название операции
                std::cout << get_operation_name(operation->get_kind());

                // Получаем фиксированные аргументы
                const auto& fixed_arguments = operation->get_fixed_arguments();

                // Выводим фиксированные аргументы
                for (size_t i = 0; i < fixed_arguments.size(); ++i) {

                    if (i == 0) {
                        std::cout << " ";
                    }
                    else {
                        std::cout << ", ";
                    }

                    print_ir_value(fixed_arguments[i]);
                }

                // Получаем дополнительные аргументы
                const auto& variable_arguments = operation->get_variable_arguments();

                // Выводим дополнительные аргументы в скобках
                if (!variable_arguments.empty()) {

                    std::cout << " (";

                    for (size_t i = 0; i < variable_arguments.size(); ++i) {

                        if (i > 0) {
                            std::cout << ", ";
                        }

                        print_ir_value(variable_arguments[i]);
                    }

                    std::cout << ")";
                }

                std::cout << "\n";
            }
        }

    }

}