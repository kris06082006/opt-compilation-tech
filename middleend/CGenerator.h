#pragma once

#include "LIR.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

// Генерирует C-код из LIR с использованием макросов псевдоассемблера
class CGenerator {
private:
    static constexpr size_t REGISTER_COUNT = 12;
    static constexpr size_t MAX_SPILLS = 256;

    static constexpr int RETURN_REGISTER = 0;
    static constexpr int TEMP_REGISTER = 1;
    static constexpr int SP_REGISTER = 14;
    static constexpr int BP_REGISTER = 15;

    // Описание константы, которая будет объявлена в глобальной области C
    struct ConstantInfo {
        std::string name;
        LIRImmediate value;
    };

    // Данные, необходимые для генерации всей программы
    struct Context {
        std::unordered_map<std::string, std::string> global_names;
        std::unordered_map<std::string, std::string> function_names;
        std::unordered_map<std::string, std::string> spill_names;
        std::unordered_map<std::string, size_t> spill_counts;
        std::unordered_map<std::string, std::string> constant_names;
        std::vector<ConstantInfo> constants;
    };

    // Данные одной функции во время генерации
    struct FunctionContext {
        const LIRFunction& function;
        std::string name;
        std::string spill_name;
        size_t spill_count;
    };

    // Преобразует имя в допустимый идентификатор языка C
    static std::string sanitize_name(const std::string& name) {
        std::string result;

        for (unsigned char ch : name) {
            if (std::isalnum(ch) || ch == '_') {
                result += static_cast<char>(ch);
            }
            else {
                result += '_';
            }
        }

        if (result.empty() || std::isdigit(static_cast<unsigned char>(result[0]))) {
            result = "_" + result;
        }

        return result;
    }

    // Возвращает имя глобального объекта в сгенерированном C-коде
    static std::string global_name(const std::string& name, const Context& context) {
        auto it = context.global_names.find(name);

        if (it == context.global_names.end()) {
            throw std::runtime_error("Unknown LIR global object: " + name);
        }

        return it->second;
    }

    // Возвращает имя функции в сгенерированном C-коде
    static std::string function_name(const std::string& name, const Context& context) {
        auto it = context.function_names.find(name);

        if (it == context.function_names.end()) {
            throw std::runtime_error("Unknown LIR function: " + name);
        }

        return it->second;
    }

    // Возвращает базовый C-тип для фундаментального типа проекта
    static std::string base_c_type(const TypeInfo& type) {
        switch (type.base_type) {
            case VarType::I32:
                return "int32_t";

            case VarType::CHAR:
                return "int8_t";

            case VarType::BOOL:
                return "uint8_t";

            case VarType::VOID:
                return "void";
        }

        throw std::runtime_error("Unknown LIR base type!");
    }

    // Преобразует тип LIR в тип глобального объекта C
    static std::string global_c_type(const TypeInfo& type) {
        if (type.is_function) {
            throw std::runtime_error("Function type cannot be used as a global object!");
        }

        std::string result = base_c_type(type);

        for (TypeModifier modifier : type.modifiers) {
            if (modifier == TypeModifier::POINTER || modifier == TypeModifier::ARRAY) {
                result += " *";
            }
        }

        if (result == "void") {
            throw std::runtime_error("Global object cannot have type void!");
        }

        return result;
    }

    // Выбирает тип хранения для глобальной константы
    static std::string constant_c_type(const LIRImmediate& value) {
        if (std::holds_alternative<std::string>(value.value)) {
            return "char";
        }

        if (!value.type.modifiers.empty()) {
            return "uint64_t";
        }

        return base_c_type(value.type);
    }

    // Преобразует строку в безопасный строковый литерал C
    static std::string quote_string(const std::string& value) {
        std::ostringstream out;
        out << '"';

        for (unsigned char ch : value) {
            if (ch == '\\') {
                out << "\\\\";
            }
            else if (ch == '"') {
                out << "\\\"";
            }
            else if (ch == '\n') {
                out << "\\n";
            }
            else if (ch == '\r') {
                out << "\\r";
            }
            else if (ch == '\t') {
                out << "\\t";
            }
            else if (ch == '\0') {
                out << "\\000";
            }
            else if (ch >= 32 && ch <= 126) {
                out << static_cast<char>(ch);
            }
            else {
                out << '\\';
                out << static_cast<char>('0' + ((ch >> 6) & 7));
                out << static_cast<char>('0' + ((ch >> 3) & 7));
                out << static_cast<char>('0' + (ch & 7));
            }
        }

        out << '"';
        return out.str();
    }

    // Формирует уникальный ключ для поиска одинаковых констант
    static std::string constant_key(const LIRImmediate& value) {
        std::ostringstream out;

        out << static_cast<int>(value.type.base_type) << ':';

        for (TypeModifier modifier : value.type.modifiers) {
            out << static_cast<int>(modifier) << ',';
        }

        out << ':' << value.value.index() << ':';

        std::visit([&out](const auto& item) {
            using T = std::decay_t<decltype(item)>;

            if constexpr (std::is_same_v<T, std::string>) {
                out << item;
            }
            else if constexpr (std::is_same_v<T, char>) {
                out << static_cast<int>(static_cast<unsigned char>(item));
            }
            else if constexpr (std::is_same_v<T, bool>) {
                out << (item ? 1 : 0);
            }
            else {
                out << item;
            }
        }, value.value);

        return out.str();
    }

    // Добавляет константу в общий список и возвращает её имя
    static std::string add_constant(const LIRImmediate& value, Context& context) {
        const std::string key = constant_key(value);
        auto it = context.constant_names.find(key);

        if (it != context.constant_names.end()) {
            return it->second;
        }

        const std::string name = "lir_const_" + std::to_string(context.constants.size());

        context.constant_names.emplace(key, name);
        context.constants.push_back({name, value});

        return name;
    }

    // Считает количество виртуальных регистров, которые не помещаются в r[2]...r[13]
    static size_t get_spill_count(const LIRFunction& function) {
        size_t max_id = 0;

        for (const auto& reg : function.get_virtual_registers()) {
            if (reg.kind == LIRRegisterKind::VIRTUAL) {
                max_id = std::max(max_id, reg.id);
            }
        }

        if (max_id <= REGISTER_COUNT) {
            return 0;
        }

        return max_id - REGISTER_COUNT;
    }

    // Подготавливает таблицы имён и собирает все константы программы
    static void prepare_context(const LIRTranslationUnit& lir, Context& context) {
        for (const auto& global : lir.get_global_objects()) {
            context.global_names.emplace(global.name, "lir_global_" + sanitize_name(global.name));
        }

        for (const auto& function : lir.get_functions()) {
            if (!function) {
                throw std::runtime_error("LIR contains a null function!");
            }

            const std::string& name = function->get_name();
            context.function_names.emplace(name, "lir_fn_" + sanitize_name(name));

            const size_t spill_count = get_spill_count(*function);

            if (spill_count > MAX_SPILLS) {
                throw std::runtime_error("Too many spilled virtual registers in function: " + name);
            }

            context.spill_counts.emplace(name, spill_count);

            if (spill_count != 0) {
                context.spill_names.emplace(name, "lir_spills_" + sanitize_name(name));
            }

            for (const auto& operation : function->get_operations()) {
                if (!operation) {
                    throw std::runtime_error("LIR contains a null operation!");
                }

                operation->validate();

                for (const auto& operand : operation->get_operands()) {
                    if (const auto* immediate = std::get_if<LIRImmediate>(&operand)) {
                        add_constant(*immediate, context);
                    }
                    else if (const auto* memory = std::get_if<LIRMemoryOperand>(&operand)) {
                        if (memory->offset != 0) {
                            add_constant(
                                LIRImmediate(TypeInfo{VarType::I32, {}}, memory->offset),
                                context
                            );
                        }
                    }
                }
            }
        }

        if (context.function_names.find("main") == context.function_names.end()) {
            throw std::runtime_error("LIR program does not contain main function!");
        }
    }

    // Возвращает физический номер регистра для виртуального, SP или BP
    static int physical_register(const LIRRegister& reg) {
        if (reg.kind == LIRRegisterKind::SP) {
            return SP_REGISTER;
        }

        if (reg.kind == LIRRegisterKind::BP) {
            return BP_REGISTER;
        }

        if (reg.id == 0 || reg.id > REGISTER_COUNT) {
            throw std::runtime_error("Virtual register requires a spill slot!");
        }

        return static_cast<int>(reg.id + 1);
    }

    // Проверяет, хранится ли виртуальный регистр в глобальном слоте переполнения
    static bool is_spilled(const LIRRegister& reg) {
        return reg.kind == LIRRegisterKind::VIRTUAL && reg.id > REGISTER_COUNT;
    }

    // Возвращает индекс слота для виртуального регистра, который не поместился в регистры
    static size_t spill_index(const LIRRegister& reg) {
        if (!is_spilled(reg)) {
            throw std::runtime_error("Register does not have a spill slot!");
        }

        return reg.id - REGISTER_COUNT - 1;
    }

    // Возвращает регистр из операнда или сообщает об ошибке
    static const LIRRegister& get_register(const LIROperand& operand) {
        const auto* reg = std::get_if<LIRRegister>(&operand);

        if (!reg) {
            throw std::runtime_error("Expected LIR register operand!");
        }

        return *reg;
    }

    // Загружает значение виртуального регистра в выбранный физический регистр
    static void read_register(const LIRRegister& reg, int target, const FunctionContext& function, std::ostream& out) {
        if (is_spilled(reg)) {
            out << "    LEA(" << target << ", " << function.spill_name
                << "[" << spill_index(reg) << "]);\n";
            out << "    LOAD(" << target << ", " << target << ");\n";
            return;
        }

        const int source = physical_register(reg);

        if (source != target) {
            out << "    MOV(" << target << ", " << source << ");\n";
        }
    }

    // Сохраняет значение физического регистра в слот виртуального регистра
    static void write_spill(const LIRRegister& reg, int source, const FunctionContext& function, std::ostream& out) {
        const int address = source == TEMP_REGISTER ? RETURN_REGISTER : TEMP_REGISTER;

        out << "    LEA(" << address << ", " << function.spill_name
            << "[" << spill_index(reg) << "]);\n";
        out << "    STORE(" << address << ", " << source << ");\n";
    }

    // Возвращает имя макроса загрузки значения заданного типа
    static const char* load_macro(const TypeInfo& type) {
        if (!type.modifiers.empty()) {
            return "LOAD";
        }

        switch (type.base_type) {
            case VarType::I32:
                return "LOAD32";

            case VarType::CHAR:
            case VarType::BOOL:
                return "LOAD8";

            case VarType::VOID:
                throw std::runtime_error("Cannot load a void value!");
        }

        throw std::runtime_error("Unknown type in LOAD!");
    }

    // Возвращает имя макроса записи значения заданного типа
    static const char* store_macro(const TypeInfo& type) {
        if (!type.modifiers.empty()) {
            return "STORE";
        }

        switch (type.base_type) {
            case VarType::I32:
                return "STORE32";

            case VarType::CHAR:
            case VarType::BOOL:
                return "STORE8";

            case VarType::VOID:
                throw std::runtime_error("Cannot store a void value!");
        }

        throw std::runtime_error("Unknown type in STORE!");
    }

    // Загружает глобальную константу в выбранный регистр через LEA и LOAD
    static void load_immediate(int target, const LIRImmediate& value, const Context& context, std::ostream& out) {
        const auto it = context.constant_names.find(constant_key(value));

        if (it == context.constant_names.end()) {
            throw std::runtime_error("LIR constant was not registered!");
        }

        out << "    LEA(" << target << ", " << it->second << ");\n";

        if (!std::holds_alternative<std::string>(value.value)) {
            out << "    " << load_macro(value.type) << "(" << target << ", " << target << ");\n";
        }
    }

    // Вычисляет адрес операнда памяти и записывает его в выбранный регистр
    static void memory_address(const LIRMemoryOperand& memory, int target, int offset_reg, const FunctionContext& function, const Context& context, std::ostream& out) {
        read_register(memory.base, target, function, out);

        if (memory.offset != 0) {
            LIRImmediate offset(TypeInfo{VarType::I32, {}}, memory.offset);
            load_immediate(offset_reg, offset, context, out);
            out << "    ADD(" << target << ", " << target << ", " << offset_reg << ");\n";
        }
    }

    // Загружает значение из памяти или глобального объекта в физический регистр
    static void load_memory_value(int target, const LIROperand& source, const FunctionContext& function, const Context& context, std::ostream& out) {
        TypeInfo type;

        if (const auto* memory = std::get_if<LIRMemoryOperand>(&source)) {
            memory_address(*memory, TEMP_REGISTER, RETURN_REGISTER, function, context, out);
            type = memory->type;
        }
        else if (const auto* global = std::get_if<LIRGlobalOperand>(&source)) {
            out << "    LEA(" << TEMP_REGISTER << ", " << global_name(global->name, context) << ");\n";
            type = global->type;
        }
        else {
            throw std::runtime_error("LOAD source must be a memory or global operand!");
        }

        out << "    " << load_macro(type) << "(" << target << ", " << TEMP_REGISTER << ");\n";
    }

    // Загружает любой допустимый источник в физический регистр
    static int source_register(const LIROperand& source, int scratch, const FunctionContext& function, const Context& context, std::ostream& out) {
        if (const auto* reg = std::get_if<LIRRegister>(&source)) {
            if (is_spilled(*reg)) {
                read_register(*reg, scratch, function, out);
                return scratch;
            }

            return physical_register(*reg);
        }

        if (const auto* immediate = std::get_if<LIRImmediate>(&source)) {
            load_immediate(scratch, *immediate, context, out);
            return scratch;
        }

        throw std::runtime_error("Expected a register or immediate source!");
    }

    // Загружает регистр, константу или значение из памяти в выбранный регистр
    static void load_operand(int target, const LIROperand& operand, const FunctionContext& function, const Context& context, std::ostream& out) {
        if (const auto* reg = std::get_if<LIRRegister>(&operand)) {
            read_register(*reg, target, function, out);
            return;
        }

        if (const auto* immediate = std::get_if<LIRImmediate>(&operand)) {
            load_immediate(target, *immediate, context, out);
            return;
        }

        load_memory_value(target, operand, function, context, out);
    }

    // Генерирует перенос значения между регистром и непосредственным или виртуальным источником
    static void emit_move(const std::vector<LIROperand>& operands, const FunctionContext& function, const Context& context, std::ostream& out) {
        const LIRRegister& destination = get_register(operands[0]);
        const bool destination_spilled = is_spilled(destination);
        const int target = destination_spilled ? RETURN_REGISTER : physical_register(destination);
        const int source = source_register(operands[1], destination_spilled ? TEMP_REGISTER : RETURN_REGISTER, function, context, out);

        if (target != source) {
            out << "    MOV(" << target << ", " << source << ");\n";
        }

        if (destination_spilled) {
            write_spill(destination, target, function, out);
        }
    }

    // Генерирует арифметическую, битовую или сравнительную инструкцию
    static void emit_binary(LIROperationKind kind, const std::vector<LIROperand>& operands, const FunctionContext& function, const Context& context, std::ostream& out) {
        const LIRRegister& destination = get_register(operands[0]);
        const bool destination_spilled = is_spilled(destination);
        const int target = destination_spilled ? RETURN_REGISTER : physical_register(destination);

        const int left = source_register(operands[1], RETURN_REGISTER, function, context, out);
        const int right = source_register(operands[2], TEMP_REGISTER, function, context, out);

        const char* macro = nullptr;

        switch (kind) {
            case LIROperationKind::ADD: macro = "ADD"; break;
            case LIROperationKind::SUB: macro = "SUB"; break;
            case LIROperationKind::MUL: macro = "MUL"; break;
            case LIROperationKind::DIV: macro = "DIV"; break;
            case LIROperationKind::AND: macro = "AND"; break;
            case LIROperationKind::OR: macro = "OR"; break;
            case LIROperationKind::XOR: macro = "XOR"; break;
            case LIROperationKind::CMP_EQ: macro = "CMP_EQ"; break;
            case LIROperationKind::CMP_NEQ: macro = "CMP_NE"; break;
            case LIROperationKind::CMP_LT: macro = "CMP_LT"; break;
            case LIROperationKind::CMP_GT: macro = "CMP_GT"; break;
            case LIROperationKind::CMP_LEQ: macro = "CMP_LE"; break;
            case LIROperationKind::CMP_GEQ: macro = "CMP_GE"; break;
            default:
                throw std::runtime_error("Unsupported binary LIR operation!");
        }

        out << "    " << macro << "(" << target << ", " << left << ", " << right << ");\n";

        if (destination_spilled) {
            write_spill(destination, target, function, out);
        }
    }

    // Генерирует вычисление адреса глобального объекта или ячейки памяти
    static void emit_lea(const std::vector<LIROperand>& operands, const FunctionContext& function, const Context& context, std::ostream& out) {
        const LIRRegister& destination = get_register(operands[0]);
        const bool destination_spilled = is_spilled(destination);
        const int target = destination_spilled ? RETURN_REGISTER : physical_register(destination);

        if (const auto* global = std::get_if<LIRGlobalOperand>(&operands[1])) {
            out << "    LEA(" << target << ", " << global_name(global->name, context) << ");\n";
        }
        else if (const auto* memory = std::get_if<LIRMemoryOperand>(&operands[1])) {
            memory_address(*memory, target, destination_spilled ? TEMP_REGISTER : RETURN_REGISTER, function, context, out);
        }
        else {
            throw std::runtime_error("LEA source must be a memory or global operand!");
        }

        if (destination_spilled) {
            write_spill(destination, target, function, out);
        }
    }

    // Генерирует чтение значения из памяти
    static void emit_load(const std::vector<LIROperand>& operands, const FunctionContext& function, const Context& context, std::ostream& out) {
        const LIRRegister& destination = get_register(operands[0]);
        const bool destination_spilled = is_spilled(destination);
        const int target = destination_spilled ? RETURN_REGISTER : physical_register(destination);

        load_memory_value(target, operands[1], function, context, out);

        if (destination_spilled) {
            write_spill(destination, target, function, out);
        }
    }

    // Генерирует запись значения в память или глобальный объект
    static void emit_store(const std::vector<LIROperand>& operands, const FunctionContext& function, const Context& context, std::ostream& out) {
        const LIROperand& destination = operands[0];
        TypeInfo type;

        if (const auto* memory = std::get_if<LIRMemoryOperand>(&destination)) {
            memory_address(*memory, TEMP_REGISTER, RETURN_REGISTER, function, context, out);
            type = memory->type;
        }
        else if (const auto* global = std::get_if<LIRGlobalOperand>(&destination)) {
            out << "    LEA(" << TEMP_REGISTER << ", " << global_name(global->name, context) << ");\n";
            type = global->type;
        }
        else {
            throw std::runtime_error("STORE destination must be a memory or global operand!");
        }

        const int source = source_register(operands[1], RETURN_REGISTER, function, context, out);
        out << "    " << store_macro(type) << "(" << TEMP_REGISTER << ", " << source << ");\n";
    }

    // Генерирует преобразование типа с учётом типа результирующего регистра
    static void emit_cast(const std::vector<LIROperand>& operands, const FunctionContext& function, const Context& context, std::ostream& out) {
        const LIRRegister& destination = get_register(operands[0]);
        const bool destination_spilled = is_spilled(destination);
        const int target = destination_spilled ? RETURN_REGISTER : physical_register(destination);
        const int source = source_register(operands[1], destination_spilled ? TEMP_REGISTER : RETURN_REGISTER, function, context, out);

        const char* macro = nullptr;

        if (!destination.type.modifiers.empty()) {
            macro = "MOV";
        }
        else {
            switch (destination.type.base_type) {
                case VarType::I32: macro = "CAST32"; break;
                case VarType::CHAR: macro = "CAST8"; break;
                case VarType::BOOL: macro = "CAST_BOOL"; break;
                case VarType::VOID:
                    throw std::runtime_error("Cannot cast to void!");
            }
        }

        out << "    " << macro << "(" << target << ", " << source << ");\n";

        if (destination_spilled) {
            write_spill(destination, target, function, out);
        }
    }

    // Генерирует вызов функции и переносит её результат в нужное место
    static void emit_call(const std::vector<LIROperand>& operands, const FunctionContext& function, const Context& context, std::ostream& out) {
        const auto* called_function = std::get_if<LIRFunctionOperand>(&operands[0]);

        if (!called_function) {
            throw std::runtime_error("CALL requires a function operand!");
        }

        if (function.spill_count != 0) {
            out << "    SAVE_SPILLS(" << function.spill_name << ", " << function.spill_count << ");\n";
        }

        out << "    CALL(" << function_name(called_function->name, context) << ");\n";

        if (function.spill_count != 0) {
            out << "    SAVE_RETURN();\n";
            out << "    RESTORE_SPILLS(" << function.spill_name << ", " << function.spill_count << ");\n";
            out << "    RESTORE_RETURN();\n";
        }

        if (operands.size() == 2) {
            const LIRRegister& destination = get_register(operands[1]);

            if (is_spilled(destination)) {
                write_spill(destination, RETURN_REGISTER, function, out);
            }
            else {
                out << "    MOV(" << physical_register(destination) << ", " << RETURN_REGISTER << ");\n";
            }
        }
    }

    // Генерирует одну инструкцию LIR в виде макроса псевдоассемблера
    static void emit_operation(const LIROperation& operation, const FunctionContext& function, const Context& context, std::ostream& out) {
        const auto& operands = operation.get_operands();

        switch (operation.get_kind()) {
            case LIROperationKind::MOV:
                emit_move(operands, function, context, out);
                break;

            case LIROperationKind::ADD:
            case LIROperationKind::SUB:
            case LIROperationKind::MUL:
            case LIROperationKind::DIV:
            case LIROperationKind::AND:
            case LIROperationKind::OR:
            case LIROperationKind::XOR:
            case LIROperationKind::CMP_EQ:
            case LIROperationKind::CMP_NEQ:
            case LIROperationKind::CMP_LT:
            case LIROperationKind::CMP_GT:
            case LIROperationKind::CMP_LEQ:
            case LIROperationKind::CMP_GEQ:
                emit_binary(operation.get_kind(), operands, function, context, out);
                break;

            case LIROperationKind::LEA:
                emit_lea(operands, function, context, out);
                break;

            case LIROperationKind::LOAD:
                emit_load(operands, function, context, out);
                break;

            case LIROperationKind::STORE:
                emit_store(operands, function, context, out);
                break;

            case LIROperationKind::LABEL: {
                const auto* label = std::get_if<LIRLabelOperand>(&operands[0]);

                if (!label) {
                    throw std::runtime_error("LABEL requires a label operand!");
                }

                out << "    LABEL(lir_label_" << sanitize_name(label->name) << ");\n";
                break;
            }

            case LIROperationKind::JMP: {
                const auto* label = std::get_if<LIRLabelOperand>(&operands[0]);

                if (!label) {
                    throw std::runtime_error("JMP requires a label operand!");
                }

                out << "    JMP(lir_label_" << sanitize_name(label->name) << ");\n";
                break;
            }

            case LIROperationKind::JZ:
            case LIROperationKind::JNZ: {
                const LIRRegister& condition = get_register(operands[0]);
                const auto* label = std::get_if<LIRLabelOperand>(&operands[1]);

                if (!label) {
                    throw std::runtime_error("Conditional jump requires a label operand!");
                }

                const int condition_reg = is_spilled(condition) ? RETURN_REGISTER : physical_register(condition);

                if (is_spilled(condition)) {
                    read_register(condition, condition_reg, function, out);
                }

                out << "    " << (operation.get_kind() == LIROperationKind::JZ ? "JZ" : "JNZ")
                    << "(" << condition_reg << ", lir_label_" << sanitize_name(label->name) << ");\n";
                break;
            }

            case LIROperationKind::PUSH:
                load_operand(RETURN_REGISTER, operands[0], function, context, out);
                out << "    PUSH(" << RETURN_REGISTER << ");\n";
                break;

            case LIROperationKind::POP: {
                const LIRRegister& destination = get_register(operands[0]);

                if (is_spilled(destination)) {
                    out << "    POP(" << RETURN_REGISTER << ");\n";
                    write_spill(destination, RETURN_REGISTER, function, out);
                }
                else {
                    out << "    POP(" << physical_register(destination) << ");\n";
                }

                break;
            }

            case LIROperationKind::CALL:
                emit_call(operands, function, context, out);
                break;

            case LIROperationKind::RET:
                if (!operands.empty()) {
                    const int source = source_register(operands[0], RETURN_REGISTER, function, context, out);

                    if (source != RETURN_REGISTER) {
                        out << "    MOV(" << RETURN_REGISTER << ", " << source << ");\n";
                    }
                }

                out << "    RET();\n";
                break;

            case LIROperationKind::CAST:
                emit_cast(operands, function, context, out);
                break;
        }
    }

    // Выводит объявления глобальных объектов программы
    static void emit_globals(const LIRTranslationUnit& lir, const Context& context, std::ostream& out) {
        for (const auto& global : lir.get_global_objects()) {
            out << "static " << global_c_type(global.type) << " "
                << global_name(global.name, context) << " = 0;\n";
        }

        if (!lir.get_global_objects().empty()) {
            out << '\n';
        }
    }

    // Выводит все константы как глобальные статические объекты
    static void emit_constants(const Context& context, std::ostream& out) {
        for (const auto& constant : context.constants) {
            if (const auto* string = std::get_if<std::string>(&constant.value.value)) {
                out << "static const char " << constant.name << "[] = "
                    << quote_string(*string) << ";\n";
            }
            else {
                std::string literal = std::visit([](const auto& value) -> std::string {
                    using T = std::decay_t<decltype(value)>;

                    if constexpr (std::is_same_v<T, char>) {
                        return std::to_string(static_cast<int>(static_cast<unsigned char>(value)));
                    }
                    else if constexpr (std::is_same_v<T, bool>) {
                        return value ? "1" : "0";
                    }
                    else if constexpr (std::is_same_v<T, std::string>) {
                        return "0";
                    }
                    else {
                        return std::to_string(value);
                    }
                }, constant.value.value);

                out << "static const " << constant_c_type(constant.value) << " "
                    << constant.name << " = " << literal << ";\n";
            }
        }

        if (!context.constants.empty()) {
            out << '\n';
        }
    }

    // Выводит глобальные массивы для виртуальных регистров, не поместившихся в r
    static void emit_spills(const LIRTranslationUnit& lir, const Context& context, std::ostream& out) {
        for (const auto& function : lir.get_functions()) {
            const size_t count = context.spill_counts.at(function->get_name());

            if (count != 0) {
                out << "static uint64_t " << context.spill_names.at(function->get_name())
                    << "[" << count << "] = {0};\n";
            }
        }

        if (!lir.get_functions().empty()) {
            out << '\n';
        }
    }

    // Выводит объявления функций до их определений
    static void emit_prototypes(const LIRTranslationUnit& lir, const Context& context, std::ostream& out) {
        for (const auto& function : lir.get_functions()) {
            out << "static void " << function_name(function->get_name(), context) << "(void);\n";
        }

        out << '\n';
    }

    // Выводит тело одной функции
    static void emit_function(const LIRFunction& source, const Context& context, std::ostream& out) {
        const std::string& name = source.get_name();
        const size_t spill_count = context.spill_counts.at(name);
        const std::string spill_name = spill_count == 0 ? "" : context.spill_names.at(name);

        FunctionContext function{source, function_name(name, context), spill_name, spill_count};

        out << "static void " << function.name << "(void) {\n";

        for (const auto& operation : source.get_operations()) {
            emit_operation(*operation, function, context, out);
        }

        out << "}\n\n";
    }

public:
    // Генерирует C-файл из LIR и подключает указанный заголовок псевдоассемблера
    void generate(const LIRTranslationUnit& lir, const std::string& filename, const std::string& runtime_header = "../pseudo_asm/pseudo_asm.h") const {
        Context context;
        prepare_context(lir, context);

        std::ofstream out(filename);

        if (!out.is_open()) {
            throw std::runtime_error("Cannot open C output file: " + filename);
        }

        out << "#include \"" << runtime_header << "\"\n\n";

        emit_globals(lir, context, out);
        emit_constants(context, out);
        emit_spills(lir, context, out);
        emit_prototypes(lir, context, out);

        for (const auto& function : lir.get_functions()) {
            emit_function(*function, context, out);
        }

        out << "PSEUDO_MAIN(" << function_name("main", context) << ")\n";
    }
};
