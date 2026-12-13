#pragma once

#include "CFG.h"

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <type_traits>
#include <variant>
#include <cstdlib>
#include <cctype>


// Вывод CFG
class CFGPrinter {
private:

    // Получение текстового названия операции
    static const char* get_operation_name(IROperationKind kind) {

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


    // Преобразование аргумента IR в строку
    static std::string format_value(const IRValue& value) {

        return std::visit([](const auto& item) -> std::string {

            using T = std::decay_t<decltype(item)>;

            std::ostringstream out;

            // Если аргумент является IRObject
            if constexpr (std::is_same_v<T, std::shared_ptr<IRObject>>) {

                if (item) {
                    out << item->get_name();
                }
                else {
                    out << "<null>";
                }
            }

            // Если аргумент является IRConstant
            else if constexpr (std::is_same_v<T, std::shared_ptr<IRConstant>>) {

                if (!item) {
                    return "<null>";
                }

                return std::visit([](const auto& constant) -> std::string {

                    using ValueType = std::decay_t<decltype(constant)>;

                    std::ostringstream constant_out;

                    if constexpr (std::is_same_v<ValueType, std::string>) {
                        constant_out << "\"" << constant << "\"";
                    }
                    else if constexpr (std::is_same_v<ValueType, char>) {
                        constant_out << "'" << constant << "'";
                    }
                    else if constexpr (std::is_same_v<ValueType, bool>) {
                        constant_out << (constant ? "true" : "false");
                    }
                    else {
                        constant_out << constant;
                    }

                    return constant_out.str();

                }, item->get_value());
            }

            // Если аргумент является меткой
            else if constexpr (std::is_same_v<T, std::shared_ptr<IRLabel>>) {

                if (item) {
                    out << item->get_name();
                }
                else {
                    out << "<null>";
                }
            }

            // Если аргумент является строкой
            else if constexpr (std::is_same_v<T, std::string>) {
                out << "\"" << item << "\"";
            }

            return out.str();

        }, value);
    }


    // Преобразование операции в строку
    static std::string format_operation(const IROperation& operation) {

        std::ostringstream out;

        // Получаем название операции
        out << get_operation_name(operation.get_kind());

        // Получаем фиксированные аргументы
        const auto& fixed_arguments = operation.get_fixed_arguments();

        for (size_t i = 0; i < fixed_arguments.size(); ++i) {

            if (i == 0) {
                out << " ";
            }
            else {
                out << ", ";
            }

            out << format_value(fixed_arguments[i]);
        }

        // Получаем дополнительные аргументы
        const auto& variable_arguments = operation.get_variable_arguments();

        if (!variable_arguments.empty()) {

            out << " (";

            for (size_t i = 0; i < variable_arguments.size(); ++i) {

                if (i > 0) {
                    out << ", ";
                }

                out << format_value(variable_arguments[i]);
            }

            out << ")";
        }

        return out.str();
    }


    // Получение текстового названия ребра
    static const char* get_edge_name(CFGEdgeKind kind) {

        switch (kind) {

            case CFGEdgeKind::FALLTHROUGH: return "FALLTHROUGH";
            case CFGEdgeKind::JUMP: return "JUMP";
            case CFGEdgeKind::TRUE_BRANCH: return "TRUE_BRANCH";
            case CFGEdgeKind::FALSE_BRANCH: return "FALSE_BRANCH";
            case CFGEdgeKind::CALL_RETURN: return "CALL_RETURN";

            default: return "UNKNOWN";
        }
    }


    // Получение имени вершины
    static std::string get_node_name(CFGFunction::NodeIterator node) {

        const auto& data = node->get_data();

        if (!data.label) {
            return "<null>";
        }

        return data.label->get_name();
    }


    // Экранирование специальных символов для Graphviz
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


    // Получение имени файла для функции
    static std::string get_file_base(const std::string& function_name) {

        std::string result = "cfg_";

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


public:

    // Вывод содержимого CFG
    static void print_cfg(const CFGTranslationUnit& cfg) {

        std::cout << "Control flow graph\n";

        // Проходим по всем функциям
        for (const auto& function : cfg.get_functions()) {

            std::cout << "\nFUNCTION " << function->get_name() << "\n";

            // Получаем все вершины графа
            const auto nodes = function->get_nodes_iterator();

            std::cout << "Nodes: " << nodes.size() << "\n";
            std::cout << "Edges: " << function->get_edge_count() << "\n";


            // Выводим содержимое каждой вершины
            for (auto node : nodes) {

                const auto& data = node->get_data();

                std::cout << "\nNODE " << get_node_name(node) << ":\n";

                // Выводим операции внутри вершины
                for (const auto& operation : data.operations) {

                    std::cout << "    "
                              << format_operation(*operation)
                              << "\n";
                }
            }


            // Выводим рёбра графа
            std::cout << "\nEDGES:\n";

            bool has_edges = false;

            for (auto node : nodes) {

                // Получаем исходящие рёбра вершины
                for (auto edge : node->get_out_edges()) {

                    has_edges = true;

                    auto target = edge->get_to();

                    std::cout << "    "
                              << get_node_name(node)
                              << " --"
                              << get_edge_name(edge->get_data().kind)
                              << "--> "
                              << get_node_name(target)
                              << "\n";
                }
            }

            if (!has_edges) {
                std::cout << "    No edges\n";
            }

            std::cout << "\n--------------------------------------\n";
        }
    }


    // Генерация DOT-файлов для всех функций
    static void generate_dot_files(const CFGTranslationUnit& cfg, const std::string& suffix = "") {

        // Проходим по всем функциям
        for (const auto& function : cfg.get_functions()) {

            std::string base = get_file_base(function->get_name());

            std::string filename = base + suffix + ".dot";

            std::ofstream out(filename);

            if (!out.is_open()) {
                throw std::runtime_error("Could not open CFG DOT file!");
            }

            // Получаем граф функции
            const auto& graph = function->get_graph();

            // Форматирование вершин
            auto node_formatter = [](const CFGNodeData& data) {

                std::ostringstream label;

                if (data.label) {
                    label << data.label->get_name();
                }
                else {
                    label << "<null>";
                }

                // Добавляем операции внутрь вершины
                for (const auto& operation : data.operations) {

                    label << "\n"
                          << CFGPrinter::format_operation(*operation);
                }

                return "label=\"" +
                       CFGPrinter::escape_dot(label.str()) +
                       "\", shape=box, style=filled, fillcolor=lightgray, fontname=\"Courier\"";
            };


            // Форматирование рёбер
            auto edge_formatter = [](const CFGEdgeData& data) {

                return "label=\"" +
                       std::string(CFGPrinter::get_edge_name(data.kind)) +
                       "\", fontname=\"Courier\"";
            };


            // Экспортируем граф через orgraph_t
            graph.dump_dot(out, node_formatter, edge_formatter);

            out.close();

            std::cout << "File '" << filename << "' generated successfully!\n";
        }
    }


    // Генерация PNG-файлов через Graphviz
    static void generate_png_files(const CFGTranslationUnit& cfg, const std::string& suffix = "") {

        // Проходим по всем функциям
        for (const auto& function : cfg.get_functions()) {

            std::string base = get_file_base(function->get_name());

            std::string dot_filename = base + suffix + ".dot";
            std::string png_filename = base + suffix + ".png";

            // Запускаем Graphviz
            std::string command =
                "dot -Tpng \"" + dot_filename +
                "\" -o \"" + png_filename + "\"";

            int result = std::system(command.c_str());

            if (result != 0) {
                throw std::runtime_error(
                    "Graphviz failed to generate PNG: " + png_filename
                );
            }

            std::cout << "File '" << png_filename << "' generated successfully!\n";
        }
    }
};