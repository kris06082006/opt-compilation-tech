#pragma once

#include "IR.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

// Вид регистра: виртуальный регистр или один из двух служебных регистров
enum class LIRRegisterKind {
    VIRTUAL,
    SP,
    BP
};

// Описание регистра LIR: виртуального, SP или BP
struct LIRRegister {
    LIRRegisterKind kind;
    size_t id;
    TypeInfo type;

    // Создаёт регистр заданного вида, номера и типа.
    LIRRegister(LIRRegisterKind kind, size_t id, TypeInfo type)
        : kind(kind), id(id), type(std::move(type)) {
    }

    // Возвращает служебный регистр вершины стека
    static LIRRegister sp() {
        return LIRRegister(LIRRegisterKind::SP, 0, TypeInfo{VarType::I32, {TypeModifier::POINTER}, false, {}});
    }

    // Возвращает служебный регистр начала кадра стека
    static LIRRegister bp() {
        return LIRRegister(LIRRegisterKind::BP, 0, TypeInfo{VarType::I32, {TypeModifier::POINTER}, false, {}});
    }
};

// Непосредственный операнд, который хранит константное значение
struct LIRImmediate {
    TypeInfo type;
    IRConstantValue value;

    // Создаёт непосредственный операнд из константного значения
    LIRImmediate(TypeInfo type, IRConstantValue value)
        : type(std::move(type)), value(std::move(value)) {
    }
};

// Операнд памяти: адрес вычисляется как base + offset
struct LIRMemoryOperand {
    LIRRegister base;
    int32_t offset;
    TypeInfo type;

    // Описывает ячейку памяти как базовый регистр плюс смещение.
    LIRMemoryOperand(LIRRegister base, int32_t offset, TypeInfo type)
        : base(std::move(base)), offset(offset), type(std::move(type)) {
    }
};

// Операнд глобальной переменной
struct LIRGlobalOperand {
    std::string name;
    TypeInfo type;

    // Создаёт операнд глобальной переменной
    LIRGlobalOperand(std::string name, TypeInfo type)
        : name(std::move(name)), type(std::move(type)) {
        if (this->name.empty()) {
            throw std::invalid_argument("Global name cannot be empty!");
        }
    }
};

// Операнд метки, используемой командами перехода
struct LIRLabelOperand {
    std::string name;

    // Создаёт операнд метки перехода
    explicit LIRLabelOperand(std::string name)
        : name(std::move(name)) {
        if (this->name.empty()) {
            throw std::invalid_argument("Label name cannot be empty!");
        }
    }
};

// Операнд с именем функции для инструкции CALL
struct LIRFunctionOperand {
    std::string name;

    // Создаёт операнд с именем вызываемой функции
    explicit LIRFunctionOperand(std::string name)
        : name(std::move(name)) {
        if (this->name.empty()) {
            throw std::invalid_argument("Function name cannot be empty!");
        }
    }
};

// Все виды операндов, которые могут встречаться в инструкциях LIR
using LIROperand = std::variant<
    LIRRegister,
    LIRImmediate,
    LIRMemoryOperand,
    LIRGlobalOperand,
    LIRLabelOperand,
    LIRFunctionOperand
>;

// Описание локального объекта, который хранится в кадре стека
struct LIRStackSlot {
    std::string name;
    TypeInfo type;
    int32_t offset;
    size_t size;

    // Создаёт описание переменной, размещённой в кадре стека
    LIRStackSlot(std::string name, TypeInfo type, int32_t offset, size_t size)
        : name(std::move(name)), type(std::move(type)), offset(offset), size(size) {
        if (this->name.empty()) {
            throw std::invalid_argument("Stack slot name cannot be empty!");
        }

        if (this->size == 0) {
            throw std::invalid_argument("Stack slot size cannot be zero!");
        }
    }

    // Преобразует слот стека в операнд обращения к памяти относительно BP
    LIRMemoryOperand get_memory_operand() const {
        return LIRMemoryOperand(LIRRegister::bp(), offset, type);
    }
};

// Описание параметра функции и места, где он хранится
struct LIRParameter {
    std::string name;
    TypeInfo type;
    LIROperand location;

    // Сохраняет имя, тип и фактическое место размещения параметра
    LIRParameter(std::string name, TypeInfo type, LIROperand location)
        : name(std::move(name)), type(std::move(type)), location(std::move(location)) {
        if (this->name.empty()) {
            throw std::invalid_argument("Parameter name cannot be empty!");
        }

        if (!std::holds_alternative<LIRRegister>(this->location) &&
            !std::holds_alternative<LIRMemoryOperand>(this->location)) {
            throw std::invalid_argument("Parameter location must be a register or memory!");
        }
    }
};

// Набор простых инструкций низкоуровневого представления
enum class LIROperationKind {
    MOV,
    ADD,
    SUB,
    MUL,
    DIV,
    AND,
    OR,
    XOR,

    CMP_EQ,
    CMP_NEQ,
    CMP_LT,
    CMP_GT,
    CMP_LEQ,
    CMP_GEQ,

    LEA,
    LOAD,
    STORE,

    LABEL,
    JMP,
    JZ,
    JNZ,

    PUSH,
    POP,
    CALL,
    RET,

    CAST
};

// Одна низкоуровневая инструкция и её операнды
class LIROperation {
private:
    LIROperationKind _kind;
    std::vector<LIROperand> _operands;

    // Проверяет, что у инструкции допустимое количество операндов
    void check_operand_count(size_t min_count, size_t max_count) const {
        if (_operands.size() < min_count || _operands.size() > max_count) {
            throw std::runtime_error("Incorrect number of LIR operands!");
        }
    }

    // Проверяет, хранится ли в указанной позиции регистр
    bool is_register(size_t index) const {
        return index < _operands.size() &&
               std::holds_alternative<LIRRegister>(_operands[index]);
    }

    // Проверяет, хранится ли в указанной позиции непосредственное значение
    bool is_immediate(size_t index) const {
        return index < _operands.size() &&
               std::holds_alternative<LIRImmediate>(_operands[index]);
    }

    // Проверяет, хранится ли в указанной позиции адрес памяти
    bool is_memory(size_t index) const {
        return index < _operands.size() &&
               std::holds_alternative<LIRMemoryOperand>(_operands[index]);
    }

    // Проверяет, хранится ли в указанной позиции глобальная переменная
    bool is_global(size_t index) const {
        return index < _operands.size() &&
               std::holds_alternative<LIRGlobalOperand>(_operands[index]);
    }

    // Проверяет, хранится ли в указанной позиции метка
    bool is_label(size_t index) const {
        return index < _operands.size() &&
               std::holds_alternative<LIRLabelOperand>(_operands[index]);
    }

    // Проверяет, хранится ли в указанной позиции имя функции
    bool is_function(size_t index) const {
        return index < _operands.size() &&
               std::holds_alternative<LIRFunctionOperand>(_operands[index]);
    }

    // Проверяет, является ли операнд адресом памяти или глобальной переменной
    bool is_memory_location(size_t index) const {
        return is_memory(index) || is_global(index);
    }

    // Проверяет, является ли операнд регистром или константой
    bool is_register_or_immediate(size_t index) const {
        return is_register(index) || is_immediate(index);
    }

    // Проверяет, что операнд является регистром логического типа BOOL
    bool is_bool_register(size_t index) const {
        const auto* reg = index < _operands.size()
            ? std::get_if<LIRRegister>(&_operands[index])
            : nullptr;

        return reg && reg->type.base_type == VarType::BOOL && reg->type.modifiers.empty();
    }

public:
    // Создаёт инструкцию и сразу проверяет корректность её операндов
    LIROperation(LIROperationKind kind, std::vector<LIROperand> operands)
        : _kind(kind), _operands(std::move(operands)) {
        validate();
    }

    // Возвращает вид инструкции
    LIROperationKind get_kind() const {
        return _kind;
    }

    // Возвращает список операндов инструкции
    const std::vector<LIROperand>& get_operands() const {
        return _operands;
    }

    // Проверяет количество и типы операндов в зависимости от вида инструкции
    void validate() const {
        switch (_kind) {
            // Перемещение: регистр назначения и регистр или константа-источник
            case LIROperationKind::MOV:
                check_operand_count(2, 2);
                if (!is_register(0) || !is_register_or_immediate(1)) {
                    throw std::runtime_error(
                        "MOV requires register destination and register/immediate source!"
                    );
                }
                break;

            // Арифметические, битовые операции и операции сравнения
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
                check_operand_count(3, 3);
                if (!is_register(0) || !is_register_or_immediate(1) || !is_register_or_immediate(2)) {
                    throw std::runtime_error(
                        "Arithmetic/comparison operation has invalid operands!"
                    );
                }
                break;

            // LEA вычисляет адрес, LOAD читает значение из памяти
            case LIROperationKind::LEA:
            case LIROperationKind::LOAD:
                check_operand_count(2, 2);
                if (!is_register(0) || !is_memory_location(1)) {
                    throw std::runtime_error(
                        "LEA/LOAD requires register destination and memory source!"
                    );
                }
                break;

            // STORE записывает значение в память или глобальную переменную
            case LIROperationKind::STORE:
                check_operand_count(2, 2);
                if (!is_memory_location(0) || !is_register_or_immediate(1)) {
                    throw std::runtime_error(
                        "STORE requires memory destination and register/immediate source!"
                    );
                }
                break;

            // Объявление метки и безусловный переход к ней
            case LIROperationKind::LABEL:
            case LIROperationKind::JMP:
                check_operand_count(1, 1);
                if (!is_label(0)) {
                    throw std::runtime_error("LABEL/JMP requires a label!");
                }
                break;

            // Условные переходы по логическому регистру
            case LIROperationKind::JZ:
            case LIROperationKind::JNZ:
                check_operand_count(2, 2);
                if (!is_bool_register(0) || !is_label(1)) {
                    throw std::runtime_error("JZ/JNZ requires a bool register and a label!");
                }
                break;

            // Операции со стеком, вызовом функции и возвратом из неё
            case LIROperationKind::PUSH:
                check_operand_count(1, 1);
                if (!is_register_or_immediate(0) && !is_memory_location(0)) {
                    throw std::runtime_error("PUSH has an invalid operand!");
                }
                break;

            case LIROperationKind::POP:
                check_operand_count(1, 1);
                if (!is_register(0)) {
                    throw std::runtime_error("POP requires a register!");
                }
                break;

            case LIROperationKind::CALL:
                check_operand_count(1, 2);
                if (!is_function(0) || (_operands.size() == 2 && !is_register(1))) {
                    throw std::runtime_error(
                        "CALL requires a function and optional result register!"
                    );
                }
                break;

            case LIROperationKind::RET:
                check_operand_count(0, 1);
                if (!_operands.empty() && !is_register_or_immediate(0)) {
                    throw std::runtime_error("RET requires a register or immediate value!");
                }
                break;

            case LIROperationKind::CAST:
                check_operand_count(2, 2);
                if (!is_register(0) || !is_register_or_immediate(1)) {
                    throw std::runtime_error(
                        "CAST requires register destination and register/immediate source!"
                    );
                }
                break;
        }
    }
};

// Полное низкоуровневое представление одной функции
class LIRFunction {
private:
    std::string _name;
    TypeInfo _return_type;
    std::vector<LIRParameter> _parameters;
    std::vector<LIRStackSlot> _stack_slots;
    std::vector<LIRRegister> _virtual_registers;
    size_t _next_virtual_register = 1;
    std::vector<std::shared_ptr<LIROperation>> _operations;
    size_t _stack_frame_size = 0;

public:
    // Создаёт описание LIR-функции
    LIRFunction(const std::string& name, TypeInfo return_type)
        : _name(name), _return_type(std::move(return_type)) {
        if (_name.empty()) {
            throw std::invalid_argument("Function name cannot be empty!");
        }
    }

    // Возвращает имя функции
    const std::string& get_name() const {
        return _name;
    }

    // Возвращает тип, который функция должна вернуть
    const TypeInfo& get_return_type() const {
        return _return_type;
    }

    // Возвращает параметры функции
    const std::vector<LIRParameter>& get_parameters() const {
        return _parameters;
    }

    // Возвращает переменные, размещённые в кадре стека
    const std::vector<LIRStackSlot>& get_stack_slots() const {
        return _stack_slots;
    }

    // Возвращает все виртуальные регистры функции
    const std::vector<LIRRegister>& get_virtual_registers() const {
        return _virtual_registers;
    }

    // Возвращает последовательность инструкций функции
    const std::vector<std::shared_ptr<LIROperation>>& get_operations() const {
        return _operations;
    }

    // Возвращает размер кадра стека в байтах
    size_t get_stack_frame_size() const {
        return _stack_frame_size;
    }

    // Создаёт новый виртуальный регистр и сохраняет его в списке функции
    LIRRegister create_virtual_register(TypeInfo type) {
        LIRRegister reg(LIRRegisterKind::VIRTUAL, _next_virtual_register++, std::move(type));
        _virtual_registers.push_back(reg);
        return reg;
    }

    // Добавляет параметр, предварительно проверяя уникальность его имени
    void add_parameter(LIRParameter parameter) {
        for (const auto& current : _parameters) {
            if (current.name == parameter.name) {
                throw std::runtime_error("Duplicate LIR parameter name!");
            }
        }

        _parameters.push_back(std::move(parameter));
    }

    // Добавляет переменную, размещённую в кадре стека
    void add_stack_slot(LIRStackSlot slot) {
        for (const auto& current : _stack_slots) {
            if (current.name == slot.name) {
                throw std::runtime_error("Duplicate LIR stack slot name!");
            }
        }

        _stack_slots.push_back(std::move(slot));
    }

    // Устанавливает общий размер кадра стека функции
    void set_stack_frame_size(size_t size) {
        _stack_frame_size = size;
    }

    // Добавляет новую инструкцию в конец последовательности LIR
    void add_operation(std::shared_ptr<LIROperation> operation) {
        if (!operation) {
            throw std::invalid_argument("Cannot add null LIR operation!");
        }

        _operations.push_back(std::move(operation));
    }
};

// Всё LIR-представление программы: глобальные объекты и функции
class LIRTranslationUnit {
private:
    std::vector<std::shared_ptr<LIRFunction>> _functions;
    std::vector<LIRGlobalOperand> _global_objects;

public:
    // Создаёт пустую единицу трансляции
    LIRTranslationUnit() = default;

    // Добавляет функцию, проверяя, что функция с таким именем ещё не добавлена
    void add_function(std::shared_ptr<LIRFunction> function) {
        if (!function) {
            throw std::invalid_argument(
                "Cannot add null function to LIR translation unit!"
            );
        }

        for (const auto& current : _functions) {
            if (current->get_name() == function->get_name()) {
                throw std::runtime_error("Duplicate LIR function name!");
            }
        }

        _functions.push_back(std::move(function));
    }

    // Добавляет глобальную переменную, проверяя уникальность её имени
    void add_global_object(LIRGlobalOperand object) {
        for (const auto& current : _global_objects) {
            if (current.name == object.name) {
                throw std::runtime_error("Duplicate LIR global object name!");
            }
        }

        _global_objects.push_back(std::move(object));
    }

    // Возвращает все функции программы
    const std::vector<std::shared_ptr<LIRFunction>>& get_functions() const {
        return _functions;
    }

    // Возвращает все глобальные переменные программы
    const std::vector<LIRGlobalOperand>& get_global_objects() const {
        return _global_objects;
    }
};
