#pragma once

#include "LIR.h"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>


// Строит граф потока управления по низкоуровневым инструкциям LIR
// и сохраняет его в форматах DOT и PNG.
class LIRGraphPrinter {
private:

    // Одна вершина графа содержит последовательность инструкций LIR.
    struct BasicBlock {
        std::string name;
        std::vector<std::string> labels;
        std::vector<std::shared_ptr<LIROperation>> operations;
    };


    // Ребро соединяет два блока и хранит тип перехода.
    struct GraphEdge {
        size_t from;
        size_t to;
        std::string label;
    };


    // Возвращает текстовое имя инструкции LIR.
    static const char* get_operation_name(LIROperationKind kind) {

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


    // Преобразует регистр в текстовое имя: v1, v2, sp или bp.
    static std::string format_register(const LIRRegister& reg) {

        if (reg.kind == LIRRegisterKind::SP) {
            return "sp";
        }

        if (reg.kind == LIRRegisterKind::BP) {
            return "bp";
        }

        return "v" + std::to_string(reg.id);
    }


    // Преобразует непосредственное значение в строку.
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


    // Формирует строку адреса памяти, например [bp - 4] или [v2 + 8].
    static std::string format_memory(const LIRMemoryOperand& memory) {

        std::string result = "[" + format_register(memory.base);

        if (memory.offset > 0) {
            result += " + " + std::to_string(memory.offset);
        }
        else if (memory.offset < 0) {
            result += " - " +
                      std::to_string(-static_cast<int64_t>(memory.offset));
        }

        return result + "]";
    }


    // Преобразует любой операнд LIR в строку для Graphviz.
    static std::string format_operand(const LIROperand& operand) {

        return std::visit(
            [](const auto& value) -> std::string {
                using T = std::decay_t<decltype(value)>;

                if constexpr (std::is_same_v<T, LIRRegister>) {
                    return format_register(value);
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


    // Формирует полную текстовую запись одной инструкции LIR.
    static std::string format_operation(const LIROperation& operation) {

        std::ostringstream out;

        out << get_operation_name(operation.get_kind());

        const auto& operands = operation.get_operands();

        for (size_t i = 0; i < operands.size(); ++i) {
            if (i == 0) {
                out << " ";
            }
            else {
                out << ", ";
            }

            out << format_operand(operands[i]);
        }

        return out.str();
    }


    // Проверяет, является ли инструкция безусловным или условным переходом
    // либо завершением функции.
    static bool is_terminator(LIROperationKind kind) {

        return kind == LIROperationKind::JMP ||
               kind == LIROperationKind::JZ ||
               kind == LIROperationKind::JNZ ||
               kind == LIROperationKind::RET;
    }


    // Возвращает имя метки из операнда инструкции перехода.
    static std::string get_label_name(
        const LIROperation& operation,
        size_t operand_index
    ) {

        const auto& operands = operation.get_operands();

        if (operand_index >= operands.size()) {
            throw std::runtime_error("LIR jump has no target operand!");
        }

        const auto* label = std::get_if<LIRLabelOperand>(&operands[operand_index]);

        if (!label) {
            throw std::runtime_error("LIR jump target is not a label!");
        }

        return label->name;
    }


    // Добавляет готовый блок в список и очищает временный блок.
    static void finish_block(
        BasicBlock& current,
        std::vector<BasicBlock>& blocks,
        size_t& anonymous_number
    ) {

        if (current.labels.empty() && current.operations.empty()) {
            return;
        }

        if (current.name.empty()) {
            current.name = "BB_" + std::to_string(anonymous_number++);
        }

        blocks.push_back(std::move(current));
        current = BasicBlock{};
    }


    // Разбивает линейную последовательность LIR на базовые блоки.
    // Новый блок начинается с метки или после завершающей инструкции.
    static std::vector<BasicBlock> build_blocks(const LIRFunction& function) {

        std::vector<BasicBlock> blocks;
        BasicBlock current;
        size_t anonymous_number = 0;

        const auto& operations = function.get_operations();

        for (const auto& operation : operations) {

            if (!operation) {
                throw std::runtime_error("LIR contains a null operation!");
            }

            const LIROperationKind kind = operation->get_kind();

            // LABEL обозначает начало следующего базового блока.
            if (kind == LIROperationKind::LABEL) {

                const std::string label_name = get_label_name(*operation, 0);

                if (!current.operations.empty()) {
                    finish_block(current, blocks, anonymous_number);
                }

                if (current.name.empty()) {
                    current.name = label_name;
                }

                current.labels.push_back(label_name);
                continue;
            }

            // Генератор LIR записывает условный переход парой:
            // JNZ condition, true_label
            // JMP false_label
            // Поэтому эту пару нельзя разделять на два блока.
            if (!current.operations.empty()) {

                const LIROperationKind previous_kind =
                    current.operations.back()->get_kind();

                const bool conditional_jump_pair =
                    (previous_kind == LIROperationKind::JNZ ||
                     previous_kind == LIROperationKind::JZ) &&
                    kind == LIROperationKind::JMP;

                if (is_terminator(previous_kind) && !conditional_jump_pair) {
                    finish_block(current, blocks, anonymous_number);
                }
            }

            if (current.name.empty()) {
                current.name = "BB_" + std::to_string(anonymous_number++);
            }

            current.operations.push_back(operation);
        }

        finish_block(current, blocks, anonymous_number);

        return blocks;
    }


    // Находит блок, который начинается с указанной метки.
    static size_t find_block_by_label(
        const std::unordered_map<std::string, size_t>& label_to_block,
        const std::string& label
    ) {

        const auto it = label_to_block.find(label);

        if (it == label_to_block.end()) {
            throw std::runtime_error(
                "LIR graph references an unknown label: " + label
            );
        }

        return it->second;
    }


    // Добавляет ребро к блоку, следующему по порядку.
    static void add_fallthrough_edge(
        size_t block_index,
        const std::vector<BasicBlock>& blocks,
        std::vector<GraphEdge>& edges,
        const std::string& edge_name = "FALLTHROUGH"
    ) {

        if (block_index + 1 < blocks.size()) {
            edges.push_back({
                block_index,
                block_index + 1,
                edge_name
            });
        }
    }


    // Строит рёбра графа на основе JMP, JNZ, JZ, CALL и RET.
    static std::vector<GraphEdge> build_edges(
        const std::vector<BasicBlock>& blocks
    ) {

        std::vector<GraphEdge> edges;
        std::unordered_map<std::string, size_t> label_to_block;

        // Сначала связываем все метки с соответствующими блоками.
        for (size_t i = 0; i < blocks.size(); ++i) {

            for (const auto& label : blocks[i].labels) {
                label_to_block[label] = i;
            }
        }

        // Затем анализируем последнюю инструкцию каждого блока.
        for (size_t i = 0; i < blocks.size(); ++i) {

            const auto& operations = blocks[i].operations;

            if (operations.empty()) {
                add_fallthrough_edge(i, blocks, edges);
                continue;
            }

            const LIROperationKind last_kind =
                operations.back()->get_kind();

            // Обрабатываем пару условного и безусловного переходов.
            if (operations.size() >= 2 && last_kind == LIROperationKind::JMP) {

                const LIROperationKind previous_kind =
                    operations[operations.size() - 2]->get_kind();

                if (previous_kind == LIROperationKind::JNZ ||
                    previous_kind == LIROperationKind::JZ) {

                    const auto& conditional_jump = *operations[operations.size() - 2];
                    const auto& unconditional_jump = *operations.back();

                    const std::string conditional_target =
                        get_label_name(conditional_jump, 1);

                    const std::string unconditional_target =
                        get_label_name(unconditional_jump, 0);

                    const bool jump_if_nonzero =
                        previous_kind == LIROperationKind::JNZ;

                    edges.push_back({
                        i,
                        find_block_by_label(label_to_block, conditional_target),
                        jump_if_nonzero ? "TRUE_BRANCH" : "FALSE_BRANCH"
                    });

                    edges.push_back({
                        i,
                        find_block_by_label(label_to_block, unconditional_target),
                        jump_if_nonzero ? "FALSE_BRANCH" : "TRUE_BRANCH"
                    });

                    continue;
                }
            }

            // Безусловный переход.
            if (last_kind == LIROperationKind::JMP) {

                const std::string target = get_label_name(*operations.back(), 0);

                edges.push_back({
                    i,
                    find_block_by_label(label_to_block, target),
                    "JUMP"
                });

                continue;
            }

            // Условный переход без второй инструкции JMP.
            if (last_kind == LIROperationKind::JNZ) {

                const std::string target = get_label_name(*operations.back(), 1);

                edges.push_back({
                    i,
                    find_block_by_label(label_to_block, target),
                    "TRUE_BRANCH"
                });

                add_fallthrough_edge(i, blocks, edges, "FALSE_BRANCH");
                continue;
            }

            if (last_kind == LIROperationKind::JZ) {

                const std::string target = get_label_name(*operations.back(), 1);

                edges.push_back({
                    i,
                    find_block_by_label(label_to_block, target),
                    "FALSE_BRANCH"
                });

                add_fallthrough_edge(i, blocks, edges, "TRUE_BRANCH");
                continue;
            }

            // После RET функция завершена, исходящих рёбер нет.
            if (last_kind == LIROperationKind::RET) {
                continue;
            }

            // Если CALL завершает блок, следующая вершина продолжает
            // выполнение после возврата из вызываемой функции.
            if (last_kind == LIROperationKind::CALL) {
                add_fallthrough_edge(i, blocks, edges, "CALL_RETURN");
                continue;
            }

            // Обычное последовательное выполнение.
            add_fallthrough_edge(i, blocks, edges);
        }

        return edges;
    }


    // Экранирует символы, которые имеют специальное значение в DOT.
    static std::string escape_dot(const std::string& text) {

        std::string result;

        for (char c : text) {

            switch (c) {
                case '\\':
                    result += "\\\\";
                    break;

                case '"':
                    result += "\\\"";
                    break;

                case '\n':
                    result += "\\n";
                    break;

                case '\r':
                    break;

                default:
                    result += c;
                    break;
            }
        }

        return result;
    }


    // Формирует подпись вершины: имя блока и инструкции внутри него.
    static std::string format_block(const BasicBlock& block) {

        std::ostringstream label;

        label << block.name;

        if (block.labels.size() > 1) {
            label << " (";

            for (size_t i = 0; i < block.labels.size(); ++i) {
                if (i > 0) {
                    label << ", ";
                }

                label << block.labels[i];
            }

            label << ")";
        }

        if (block.operations.empty()) {
            label << "\n<empty block>";
        }

        for (const auto& operation : block.operations) {
            label << "\n" << format_operation(*operation);
        }

        return label.str();
    }


    // Преобразует имя функции в безопасную часть имени файла.
    static std::string get_file_base(const std::string& function_name) {

        std::string result = "lir_";

        for (unsigned char c : function_name) {

            if (std::isalnum(c) || c == '_') {
                result += static_cast<char>(c);
            }
            else {
                result += '_';
            }
        }

        return result;
    }


    // Записывает DOT-граф одной функции в поток.
    static void write_function_dot(
        const LIRFunction& function,
        std::ostream& out
    ) {

        const std::vector<BasicBlock> blocks = build_blocks(function);
        const std::vector<GraphEdge> edges = build_edges(blocks);

        out << "digraph LIR {\n";
        out << "    rankdir=TB;\n";
        out << "    graph [label=\"LIR: "
            << escape_dot(function.get_name())
            << "\\nStack frame: "
            << function.get_stack_frame_size()
            << " bytes\", labelloc=t, fontsize=18, fontname=\"Courier\"];\n";

        out << "    node [shape=box, style=filled, "
               "fillcolor=lightgray, fontname=\"Courier\"];\n";

        out << "    edge [fontname=\"Courier\", fontsize=10];\n\n";

        // Записываем вершины графа.
        for (size_t i = 0; i < blocks.size(); ++i) {

            out << "    node_" << i
                << " [label=\""
                << escape_dot(format_block(blocks[i]))
                << "\"];\n";
        }

        out << "\n";

        // Записываем рёбра между вершинами.
        for (const auto& edge : edges) {

            out << "    node_" << edge.from
                << " -> node_" << edge.to
                << " [label=\""
                << escape_dot(edge.label)
                << "\"];\n";
        }

        out << "}\n";
    }


public:

    // Создаёт DOT-файл для каждой функции программы.
    static void generate_dot_files(const LIRTranslationUnit& lir) {

        for (const auto& function : lir.get_functions()) {

            if (!function) {
                throw std::runtime_error("LIR contains a null function!");
            }

            const std::string filename =
                get_file_base(function->get_name()) + ".dot";

            std::ofstream out(filename);

            if (!out.is_open()) {
                throw std::runtime_error(
                    "Could not open LIR DOT file: " + filename
                );
            }

            write_function_dot(*function, out);

            out.close();

            std::cout << "File '" << filename
                      << "' generated successfully!\n";
        }
    }


    // Преобразует ранее созданные DOT-файлы в PNG с помощью Graphviz.
    static void generate_png_files(const LIRTranslationUnit& lir) {

        for (const auto& function : lir.get_functions()) {

            if (!function) {
                throw std::runtime_error("LIR contains a null function!");
            }

            const std::string base = get_file_base(function->get_name());

            const std::string dot_filename = base + ".dot";
            const std::string png_filename = base + ".png";

            const std::string command =
                "dot -Tpng \"" + dot_filename +
                "\" -o \"" + png_filename + "\"";

            const int result = std::system(command.c_str());

            if (result != 0) {
                throw std::runtime_error(
                    "Graphviz failed to generate PNG: " + png_filename
                );
            }

            std::cout << "File '" << png_filename
                      << "' generated successfully!\n";
        }
    }


    // Создаёт сразу DOT- и PNG-файлы для всех функций.
    static void generate_graph_files(const LIRTranslationUnit& lir) {

        generate_dot_files(lir);
        generate_png_files(lir);
    }
};
