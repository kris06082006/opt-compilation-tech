#pragma once

#include "LIR.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <variant>

// Отвечает за текстовое представление LIR в консоли или в файле
class LIRPrinter {
private:
    // Возвращает текстовое имя инструкции по её типу
    static const char* operation_name(LIROperationKind kind) {
        switch (kind) {
            case LIROperationKind::MOV: return "MOV";
            case LIROperationKind::ADD: return "ADD";
            case LIROperationKind::SUB: return "SUB";
            case LIROperationKind::MUL: return "MUL";
            case LIROperationKind::DIV: return "DIV";
            case LIROperationKind::AND: return "AND";
            case LIROperationKind::OR: return "OR";
            case LIROperationKind::XOR: return "XOR";

            case LIROperationKind::CMP_EQ: return "CMP_EQ";
            case LIROperationKind::CMP_NEQ: return "CMP_NEQ";
            case LIROperationKind::CMP_LT: return "CMP_LT";
            case LIROperationKind::CMP_GT: return "CMP_GT";
            case LIROperationKind::CMP_LEQ: return "CMP_LEQ";
            case LIROperationKind::CMP_GEQ: return "CMP_GEQ";

            case LIROperationKind::LEA: return "LEA";
            case LIROperationKind::LOAD: return "LOAD";
            case LIROperationKind::STORE: return "STORE";

            case LIROperationKind::LABEL: return "LABEL";
            case LIROperationKind::JMP: return "JMP";
            case LIROperationKind::JZ: return "JZ";
            case LIROperationKind::JNZ: return "JNZ";

            case LIROperationKind::PUSH: return "PUSH";
            case LIROperationKind::POP: return "POP";
            case LIROperationKind::CALL: return "CALL";
            case LIROperationKind::RET: return "RET";

            case LIROperationKind::CAST: return "CAST";
        }

        return "UNKNOWN";
    }

    // Преобразует регистр в его текстовое имя: sp, bp или vN
    static std::string register_name(const LIRRegister& reg) {
        if (reg.kind == LIRRegisterKind::SP) {
            return "sp";
        }

        if (reg.kind == LIRRegisterKind::BP) {
            return "bp";
        }

        return "v" + std::to_string(reg.id);
    }

    // Преобразует константу в строку с учётом её типа
    static std::string format_immediate(const LIRImmediate& immediate) {
        return std::visit(
            [](const auto& value) -> std::string {
                using T = std::decay_t<decltype(value)>;
                std::ostringstream out;

                if constexpr (std::is_same_v<T, std::string>) {
                    out << '"' << value << '"';
                }
                else if constexpr (std::is_same_v<T, char>) {
                    out << '\'' << value << '\'';
                }
                else if constexpr (std::is_same_v<T, bool>) {
                    out << (value ? "true" : "false");
                }
                else {
                    out << value;
                }

                return out.str();
            },
            immediate.value
        );
    }

    // Формирует запись адреса памяти, например [bp - 4] или [v2 + 8]
    static std::string format_memory(const LIRMemoryOperand& memory) {
        std::string result = "[" + register_name(memory.base);

        if (memory.offset > 0) {
            result += " + " + std::to_string(memory.offset);
        }
        else if (memory.offset < 0) {
            result += " - " +
                      std::to_string(-static_cast<int64_t>(memory.offset));
        }

        return result + "]";
    }

    // Преобразует любой поддерживаемый операнд LIR в строку
    static std::string format_operand(const LIROperand& operand) {
        return std::visit(
            [](const auto& value) -> std::string {
                using T = std::decay_t<decltype(value)>;

                if constexpr (std::is_same_v<T, LIRRegister>) {
                    return register_name(value);
                }
                else if constexpr (std::is_same_v<T, LIRImmediate>) {
                    return format_immediate(value);
                }
                else if constexpr (std::is_same_v<T, LIRMemoryOperand>) {
                    return format_memory(value);
                }
                else if constexpr (std::is_same_v<T, LIRGlobalOperand>) {
                    return "[" + value.name + "]";
                }
                else {
                    return value.name;
                }
            },
            operand
        );
    }

    // Возвращает читаемое имя типа
    static std::string type_name(const TypeInfo& type) {
        if (type.base_type == VarType::VOID && type.modifiers.empty()) {
            return "void";
        }

        return type.to_string();
    }

    // Печатает описание одной функции: параметры, стек, регистры и инструкции
    static void print_function(const LIRFunction& function, std::ostream& out) {
        out << "FUNCTION " << function.get_name()
            << " : " << type_name(function.get_return_type()) << '\n';

        out << "  STACK FRAME: "
            << function.get_stack_frame_size()
            << " bytes\n";

        if (!function.get_parameters().empty()) {
            out << "  PARAMETERS:\n";

            for (const auto& parameter : function.get_parameters()) {
                out << "    " << parameter.name
                    << " : " << type_name(parameter.type)
                    << " -> " << format_operand(parameter.location)
                    << '\n';
            }
        }

        if (!function.get_stack_slots().empty()) {
            out << "  STACK SLOTS:\n";

            for (const auto& slot : function.get_stack_slots()) {
                out << "    " << slot.name
                    << " : " << type_name(slot.type)
                    << " at " << format_memory(slot.get_memory_operand())
                    << " (" << slot.size << " bytes)"
                    << '\n';
            }
        }

        if (!function.get_virtual_registers().empty()) {
            out << "  VIRTUAL REGISTERS:\n";

            for (const auto& reg : function.get_virtual_registers()) {
                out << "    " << register_name(reg)
                    << " : " << type_name(reg.type)
                    << '\n';
            }
        }

        out << "  OPERATIONS:\n";

        for (const auto& operation : function.get_operations()) {
            if (!operation) {
                throw std::runtime_error("LIR contains a null operation!");
            }

            out << "    " << operation_name(operation->get_kind());

            const auto& operands = operation->get_operands();

            for (size_t i = 0; i < operands.size(); ++i) {
                out << (i == 0 ? " " : ", ")
                    << format_operand(operands[i]);
            }

            out << '\n';
        }

        out << '\n';
    }

public:
    // Печатает всю единицу трансляции в переданный поток
    // По умолчанию используется стандартная консоль
    static void print(
        const LIRTranslationUnit& program,
        std::ostream& out = std::cout
    ) {
        out << "LOW-LEVEL INTERMEDIATE REPRESENTATION\n";

        if (!program.get_global_objects().empty()) {
            out << "\nGLOBALS:\n";

            for (const auto& object : program.get_global_objects()) {
                out << "  " << object.name
                    << " : " << type_name(object.type)
                    << '\n';
            }
        }

        for (const auto& function : program.get_functions()) {
            if (!function) {
                throw std::runtime_error("LIR contains a null function!");
            }

            out << '\n';
            print_function(*function, out);
        }
    }

    // Удобный вариант печати LIR непосредственно в консоль
    static void print_lir(const LIRTranslationUnit& program) {
        print(program);
    }

    // Сохраняет текстовое представление LIR в указанный файл
    static void write_to_file(
        const LIRTranslationUnit& program,
        const std::string& filename
    ) {
        std::ofstream out(filename);

        if (!out.is_open()) {
            throw std::runtime_error(
                "Could not open LIR output file: " + filename
            );
        }

        print(program, out);
    }
};
