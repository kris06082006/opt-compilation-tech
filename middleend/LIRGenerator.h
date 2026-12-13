#pragma once

#include "LIR.h"
#include "CFG.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

// Переводит линейное IR или CFG вместе с IR в низкоуровневые инструкции LIR
class LIRGenerator {
private:
    static constexpr size_t POINTER_SIZE = 8;
    using ObjectLocation = std::variant<LIRRegister, LIRMemoryOperand, LIRGlobalOperand>;

    // Данные, необходимые во время перевода одной функции
    // locations связывает каждый IR-объект с его местом хранения в LIR
    struct FunctionContext {
        const IRFunction& source;
        LIRFunction& target;
        std::unordered_map<const IRObject*, ObjectLocation> locations;
    };

    std::unordered_map<std::string, int32_t> _field_offsets;

    // Округляет размер до ближайшей границы выравнивания
    static size_t align_up(size_t value, size_t alignment) {
        if (alignment == 0) {
            return value;
        }

        return ((value + alignment - 1) / alignment) * alignment;
    }

    // Определяет размер типа в байтах для размещения в памяти
    static size_t type_size(const TypeInfo& type) {
        if (type.is_function) {
            return 0;
        }
        for (TypeModifier modifier : type.modifiers) {
            if (modifier == TypeModifier::POINTER || modifier == TypeModifier::ARRAY) {
                return POINTER_SIZE;
            }
        }
        switch (type.base_type) {
            case VarType::I32: return 4;
            case VarType::CHAR: return 1;
            case VarType::BOOL: return 1;
            case VarType::VOID: return 0;
        }
        throw std::runtime_error("Unknown type size!");
    }

    // Проверяет, можно ли хранить объект в виртуальном регистре
    static bool is_register_candidate(const TypeInfo& type) {
        return !type.is_function &&
               type.base_type != VarType::VOID &&
               type_size(type) <= POINTER_SIZE;
    }

    // Создаёт инструкцию LIR и добавляет её в функцию
    static void emit(LIRFunction& function, LIROperationKind kind, std::vector<LIROperand> operands) {
        function.add_operation(std::make_shared<LIROperation>(kind, std::move(operands)));
    }

    // Получает IRObject из фиксированного аргумента IR-операции
    static std::shared_ptr<IRObject> get_object_argument(const IROperation& operation, size_t index) {
        const auto& args = operation.get_fixed_arguments();
        if (index >= args.size()) {
            throw std::runtime_error("IR object argument index is out of range!");
        }
        const auto* object = std::get_if<std::shared_ptr<IRObject>>(&args[index]);
        if (!object || !(*object)) {
            throw std::runtime_error("Expected a valid IRObject argument!");
        }
        return *object;
    }

    // Получает метку из фиксированного аргумента IR-операции
    static std::shared_ptr<IRLabel> get_label_argument(const IROperation& operation, size_t index) {
        const auto& args = operation.get_fixed_arguments();
        if (index >= args.size()) {
            throw std::runtime_error("IR label argument index is out of range!");
        }
        const auto* label = std::get_if<std::shared_ptr<IRLabel>>(&args[index]);
        if (!label || !(*label)) {
            throw std::runtime_error("Expected a valid IRLabel argument!");
        }
        return *label;
    }

    // Получает строковый аргумент IR-операции
    static std::string get_string_argument(const IROperation& operation, size_t index) {
        const auto& args = operation.get_fixed_arguments();
        if (index >= args.size()) {
            throw std::runtime_error("IR string argument index is out of range!");
        }
        const auto* value = std::get_if<std::string>(&args[index]);
        if (!value) {
            throw std::runtime_error("Expected a string IR argument!");
        }
        return *value;
    }

    // Находит объекты, адрес которых берётся в программе
    static std::unordered_set<const IRObject*> find_address_taken(const IRFunction& function, const std::vector<std::shared_ptr<IROperation>>& operations) {
        std::unordered_set<const IRObject*> result;
        for (const auto& operation : operations) {
            if (!operation) {
                throw std::runtime_error("IR contains a null operation!");
            }
            if (operation->get_kind() == IROperationKind::ADDRESS) {
                result.insert(get_object_argument(*operation, 0).get());
            }
            if (operation->get_kind() == IROperationKind::FIELD) {
                auto object = get_object_argument(*operation, 0);
                if (object->get_type().modifiers.empty() || object->get_type().modifiers.front() != TypeModifier::POINTER) {
                    result.insert(object.get());
                }
            }
        }
        for (const auto& parameter : function.get_parameters()) {
            if (!parameter) {
                throw std::runtime_error("IR contains a null parameter!");
            }
        }
        return result;
    }

    // Подбирает уникальное имя для слота кадра стека
    static std::string unique_slot_name(const std::string& base, std::unordered_set<std::string>& used, size_t& suffix) {
        if (used.insert(base).second) {
            return base;
        }
        std::string candidate;
        do {
            candidate = base + "$" + std::to_string(suffix++);
        } while (!used.insert(candidate).second);
        return candidate;
    }

    // Размещает объекты в регистрах, глобальной памяти или кадре стека
    void allocate_objects(FunctionContext& context, const std::vector<std::shared_ptr<IRObject>>& globals, const std::vector<std::shared_ptr<IROperation>>& operations) const {
        const auto address_taken = find_address_taken(context.source, operations);

        std::unordered_set<std::string> used_slot_names;
        size_t suffix = 1;
        size_t frame_size = 0;

        for (const auto& global : globals) {
            if (!global) {
                throw std::runtime_error("IR contains a null global object!");
            }
            context.locations.emplace(
                global.get(),
                LIRGlobalOperand(global->get_name(), global->get_type())
            );
        }

        for (const auto& object : context.source.get_objects()) {
            if (!object) {
                throw std::runtime_error("IR contains a null local object!");
            }
            if (object->get_kind() == IRObjectKind::GLOBAL) {
                context.locations.emplace(
                    object.get(),
                    LIRGlobalOperand(object->get_name(), object->get_type())
                );
                continue;
            }

            const bool needs_memory = address_taken.count(object.get()) != 0 || !is_register_candidate(object->get_type());
            if (!needs_memory) {
                context.locations.emplace(
                    object.get(),
                    context.target.create_virtual_register(object->get_type())
                );
                continue;
            }

            const size_t size = type_size(object->get_type());
            if (size == 0) {
                throw std::runtime_error("Cannot allocate a zero-sized object: " + object->get_name());
            }
            const size_t alignment = std::min(size, POINTER_SIZE);
            frame_size = align_up(frame_size, alignment);
            frame_size += size;
            if (frame_size > static_cast<size_t>(std::numeric_limits<int32_t>::max())) {
                throw std::runtime_error("Stack frame is too large!");
            }

            const int32_t offset = -static_cast<int32_t>(frame_size);
            const std::string slot_name = unique_slot_name(
                object->get_name(),
                used_slot_names,
                suffix
            );
            LIRStackSlot slot(slot_name, object->get_type(), offset, size);
            LIRMemoryOperand memory = slot.get_memory_operand();
            context.target.add_stack_slot(std::move(slot));
            context.locations.emplace(object.get(), std::move(memory));
        }

        // Размер кадра округляем, чтобы стек сохранял требуемое выравнивание
        context.target.set_stack_frame_size(align_up(frame_size, POINTER_SIZE));
    }

    // Возвращает место хранения конкретного IR-объекта
    static const ObjectLocation& get_location(const FunctionContext& context, const std::shared_ptr<IRObject>& object) {
        if (!object) {
            throw std::runtime_error("Null IR object!");
        }
        const auto it = context.locations.find(object.get());
        if (it == context.locations.end()) {
            throw std::runtime_error("IR object has no LIR location: " + object->get_name());
        }
        return it->second;
    }

    // Читает объект: возвращает регистр или загружает значение из памяти
    static LIROperand read_object(FunctionContext& context, const std::shared_ptr<IRObject>& object) {
        const ObjectLocation& location = get_location(context, object);
        if (const auto* reg = std::get_if<LIRRegister>(&location)) {
            return *reg;
        }

        LIRRegister result = context.target.create_virtual_register(object->get_type());
        if (const auto* memory = std::get_if<LIRMemoryOperand>(&location)) {
            emit(context.target, LIROperationKind::LOAD, {result, *memory});
        }
        else {
            emit(context.target, LIROperationKind::LOAD, {result, std::get<LIRGlobalOperand>(location)});
        }
        return result;
    }

    // Преобразует значение IR в соответствующий операнд LIR
    static LIROperand read_value(FunctionContext& context, const IRValue& value) {
        if (const auto* object = std::get_if<std::shared_ptr<IRObject>>(&value)) {
            return read_object(context, *object);
        }
        if (const auto* constant = std::get_if<std::shared_ptr<IRConstant>>(&value)) {
            if (!(*constant)) {
                throw std::runtime_error("Null IR constant!");
            }
            return LIRImmediate((*constant)->get_type(), (*constant)->get_value());
        }
        throw std::runtime_error("Unsupported IR value in LIR generation!");
    }

    // Выбирает регистр, в который будет записан результат операции
    static LIRRegister destination_register(FunctionContext& context, const std::shared_ptr<IRObject>& object, bool& needs_store) {
        const ObjectLocation& location = get_location(context, object);
        if (const auto* reg = std::get_if<LIRRegister>(&location)) {
            needs_store = false;
            return *reg;
        }
        needs_store = true;
        return context.target.create_virtual_register(object->get_type());
    }

    // Сохраняет результат в память, если объект не помещён в регистр
    static void finish_destination(FunctionContext& context, const std::shared_ptr<IRObject>& object, const LIRRegister& result, bool needs_store) {
        if (!needs_store) {
            return;
        }
        const ObjectLocation& location = get_location(context, object);
        if (const auto* memory = std::get_if<LIRMemoryOperand>(&location)) {
            emit(context.target, LIROperationKind::STORE, {*memory, result});
        }
        else if (const auto* global = std::get_if<LIRGlobalOperand>(&location)) {
            emit(context.target, LIROperationKind::STORE, {*global, result});
        }
        else {
            throw std::runtime_error("Invalid spilled destination!");
        }
    }

    // Записывает значение в выбранное место хранения объекта
    static void write_object(FunctionContext& context, const std::shared_ptr<IRObject>& object, const LIROperand& value) {
        const ObjectLocation& location = get_location(context, object);
        if (const auto* reg = std::get_if<LIRRegister>(&location)) {
            if (const auto* source_reg = std::get_if<LIRRegister>(&value)) {
                if (source_reg->kind == reg->kind && source_reg->id == reg->id) {
                    return;
                }
            }
            emit(context.target, LIROperationKind::MOV, {*reg, value});
        } 
        else if (const auto* memory = std::get_if<LIRMemoryOperand>(&location)) {
            emit(context.target, LIROperationKind::STORE, {*memory, value});
        } 
        else {
            emit(context.target, LIROperationKind::STORE, {std::get<LIRGlobalOperand>(location), value});
        }
    }

    // Получает адрес объекта, который должен находиться в памяти
    static LIROperand address_of_object(FunctionContext& context, const std::shared_ptr<IRObject>& object) {
        const ObjectLocation& location = get_location(context, object);
        if (const auto* memory = std::get_if<LIRMemoryOperand>(&location)) {
            return *memory;
        }
        if (const auto* global = std::get_if<LIRGlobalOperand>(&location)) {
            return *global;
        }
        throw std::runtime_error("ADDRESS source was not placed in memory: " + object->get_name());
    }

    // Преобразует IR-метку в операнд метки LIR
    static LIRLabelOperand label_operand(const std::shared_ptr<IRLabel>& label) {
        if (!label) {
            throw std::runtime_error("Null IR label!");
        }
        return LIRLabelOperand(label->get_name());
    }

    // Убирает первый модификатор указателя и возвращает тип значения по адресу
    static TypeInfo pointed_type(TypeInfo type) {
        if (type.modifiers.empty() || type.modifiers.front() != TypeModifier::POINTER) {
            throw std::runtime_error("Expected a pointer type!");
        }
        type.modifiers.erase(type.modifiers.begin());
        return type;
    }

    // Создаёт операнд памяти по адресу, который хранится в регистре
    static LIRMemoryOperand indirect_memory(const LIRRegister& pointer, TypeInfo value_type) {
        return LIRMemoryOperand(pointer, 0, std::move(value_type));
    }

    // Генерирует начало функции: сохраняет BP и выделяет кадр стека
    static void emit_prologue(FunctionContext& context) {
        emit(context.target, LIROperationKind::PUSH, {LIRRegister::bp()});
        emit(context.target, LIROperationKind::MOV, {LIRRegister::bp(), LIRRegister::sp()});
        if (context.target.get_stack_frame_size() != 0) {
            emit(context.target, LIROperationKind::SUB,
                {
                    LIRRegister::sp(),
                    LIRRegister::sp(),
                    LIRImmediate(
                        TypeInfo{VarType::I32, {}},
                        static_cast<int32_t>(context.target.get_stack_frame_size())
                    )
                }
            );
        }
    }

    // Генерирует завершение функции: восстанавливает SP и BP
    static void emit_epilogue(LIRFunction& function) {
        emit(function, LIROperationKind::MOV, {LIRRegister::sp(), LIRRegister::bp()});
        emit(function, LIROperationKind::POP, {LIRRegister::bp()});
    }

    // Переносит входные параметры из области аргументов в их места хранения
    static void load_parameters(FunctionContext& context) {
        size_t incoming_offset = 2 * POINTER_SIZE;
        for (const auto& parameter : context.source.get_parameters()) {
            const ObjectLocation& location = get_location(context, parameter);
            LIRMemoryOperand incoming(
            LIRRegister::bp(),
            static_cast<int32_t>(incoming_offset),
            parameter->get_type()
        );
            if (const auto* reg = std::get_if<LIRRegister>(&location)) {
                emit(context.target, LIROperationKind::LOAD, {*reg, incoming});
            } else {
                LIRRegister temporary = context.target.create_virtual_register(parameter->get_type());
                emit(context.target, LIROperationKind::LOAD, {temporary, incoming});
                if (const auto* memory = std::get_if<LIRMemoryOperand>(&location)) {
                    emit(context.target, LIROperationKind::STORE, {*memory, temporary});
                }
                else {
                    throw std::runtime_error("Invalid parameter location!");
                }
            }
            incoming_offset += POINTER_SIZE;
        }
    }

    // Переводит одну IR-операцию в одну или несколько инструкций LIR
    void translate_operation(FunctionContext& context, const IROperation& operation) const {
        const auto& args = operation.get_fixed_arguments();
        const auto& variable_args = operation.get_variable_arguments();

        switch (operation.get_kind()) {
            // Записываем константу в выбранный регистр или ячейку памяти
            case IROperationKind::CONST: {
                auto constant = std::get<std::shared_ptr<IRConstant>>(args.at(0));
                auto destination = get_object_argument(operation, 1);

                write_object(context, destination, LIRImmediate(constant->get_type(), constant->get_value()));

                break;
            }

            // Переносим значение одного IR-объекта в другой
            case IROperationKind::ASSIGN: {
                auto source = get_object_argument(operation, 0);
                auto destination = get_object_argument(operation, 1);

                write_object(context, destination, read_object(context, source));

                break;
            }

            // Арифметику, битовые операции и сравнения переводим в соответствующие инструкции LIR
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
            case IROperationKind::GEQ: {
                auto left = get_object_argument(operation, 0);
                auto right = get_object_argument(operation, 1);
                auto destination = get_object_argument(operation, 2);
                bool needs_store = false;
                LIRRegister result = destination_register(context, destination, needs_store);
                LIROperationKind kind = LIROperationKind::ADD;
                switch (operation.get_kind()) {
                    case IROperationKind::ADD:
                        kind = LIROperationKind::ADD;
                        break;

                    case IROperationKind::SUB:
                        kind = LIROperationKind::SUB;
                        break;

                    case IROperationKind::MUL:
                        kind = LIROperationKind::MUL;
                        break;

                    case IROperationKind::DIV:
                        kind = LIROperationKind::DIV;
                        break;

                    case IROperationKind::BIT_AND:
                        kind = LIROperationKind::AND;
                        break;

                    case IROperationKind::BIT_OR:
                        kind = LIROperationKind::OR;
                        break;

                    case IROperationKind::BIT_XOR:
                        kind = LIROperationKind::XOR;
                        break;

                    case IROperationKind::EQ:
                        kind = LIROperationKind::CMP_EQ;
                        break;

                    case IROperationKind::NEQ:
                        kind = LIROperationKind::CMP_NEQ;
                        break;

                    case IROperationKind::LT:
                        kind = LIROperationKind::CMP_LT;
                        break;

                    case IROperationKind::GT:
                        kind = LIROperationKind::CMP_GT;
                        break;

                    case IROperationKind::LEQ:
                        kind = LIROperationKind::CMP_LEQ;
                        break;

                    case IROperationKind::GEQ:
                        kind = LIROperationKind::CMP_GEQ;
                        break;

                    default:
                        break;
                }
                emit(context.target, kind,{
                        result,
                        read_object(context, left),
                        read_object(context, right)
                    }
                );
                finish_destination(context, destination, result, needs_store);
                break;
            }

            // Получаем адрес объекта и сохраняем его в результирующем регистре
            case IROperationKind::ADDRESS: {
                auto source = get_object_argument(operation, 0);
                auto destination = get_object_argument(operation, 1);
                bool needs_store = false;

                LIRRegister result = destination_register(context, destination, needs_store);

                emit(context.target, LIROperationKind::LEA, {result, address_of_object(context, source)});
                finish_destination(context, destination, result, needs_store);
                break;
            }

            // Читаем значение из памяти по адресу, который хранится в указателе
            case IROperationKind::LOAD: {
                auto pointer = get_object_argument(operation, 0);
                auto destination = get_object_argument(operation, 1);
                LIRRegister pointer_reg = std::get<LIRRegister>(read_object(context, pointer));
                bool needs_store = false;
                LIRRegister result = destination_register(context, destination, needs_store);
                emit(context.target, LIROperationKind::LOAD, {result, indirect_memory(pointer_reg, destination->get_type())});
                finish_destination(context, destination, result, needs_store);
                break;
            }

            // Записываем значение по адресу, который хранится в указателе
            case IROperationKind::STORE: {
                auto pointer = get_object_argument(operation, 0);
                auto value = get_object_argument(operation, 1);
                LIRRegister pointer_reg = std::get<LIRRegister>(read_object(context, pointer));
                emit(context.target, LIROperationKind::STORE, {indirect_memory(pointer_reg, value->get_type()), read_object(context, value)});
                break;
            }

            // Вычисляем адрес элемента массива: base + index * размер элемента
            case IROperationKind::ARRAY_INDEX: {
                auto array = get_object_argument(operation, 0);
                auto index = get_object_argument(operation, 1);
                auto destination = get_object_argument(operation, 2);
                LIRRegister base_reg = std::get<LIRRegister>(read_object(context, array));
                LIRRegister index_reg = std::get<LIRRegister>(read_object(context, index));
                TypeInfo element_type = pointed_type(destination->get_type());
                const size_t element_size = type_size(element_type);
                LIRRegister scaled_index = index_reg;
                if (element_size > 1) {
                    scaled_index = context.target.create_virtual_register(TypeInfo{VarType::I32, {}});
                    emit(context.target, LIROperationKind::MUL,
                        {
                            scaled_index,
                            index_reg,
                            LIRImmediate(TypeInfo{VarType::I32, {}}, static_cast<int32_t>(element_size))
                        }
                    );
                }
                bool needs_store = false;
                LIRRegister result = destination_register(context, destination, needs_store);
                emit(context.target, LIROperationKind::ADD, {result, base_reg, scaled_index});
                finish_destination(context, destination, result, needs_store);
                break;
            }

            // Вычисляем адрес поля структуры с учётом заранее заданного смещения
            case IROperationKind::FIELD: {
                auto object = get_object_argument(operation, 0);
                const std::string field_name = get_string_argument(operation, 1);
                auto destination = get_object_argument(operation, 2);
                const auto offset_it = _field_offsets.find(field_name);
                if (offset_it == _field_offsets.end()) {
                    throw std::runtime_error(
                        "FIELD cannot be lowered: no offset registered for field '" + field_name + "'."
                    );
                }

                TypeInfo field_type = pointed_type(destination->get_type());
                LIRMemoryOperand field_address(LIRRegister::bp(), offset_it->second, field_type);
                if (!object->get_type().modifiers.empty() &&
                    object->get_type().modifiers.front() == TypeModifier::POINTER) {
                    LIRRegister base_reg = std::get<LIRRegister>(
                    read_object(context, object)
                );
                    field_address = LIRMemoryOperand(base_reg, offset_it->second, field_type);
                } 
                else {
                    const ObjectLocation& location = get_location(context, object);
                    if (const auto* memory = std::get_if<LIRMemoryOperand>(&location)) {
                        field_address = LIRMemoryOperand(memory->base, memory->offset + offset_it->second, field_type);
                    }
                    else if (const auto* global = std::get_if<LIRGlobalOperand>(&location)) {
                        LIRRegister base_reg = context.target.create_virtual_register(
                            TypeInfo{VarType::I32, {TypeModifier::POINTER}, false, {}}
                        );
                        emit(context.target, LIROperationKind::LEA, {base_reg, *global});
                        field_address = LIRMemoryOperand(base_reg, offset_it->second, field_type);
                    }
                    else {
                        throw std::runtime_error(
                            "FIELD base object must be in memory or be a pointer!"
                        );
                    }
                }

                bool needs_store = false;
                LIRRegister result = destination_register(context, destination, needs_store);
                emit(context.target, LIROperationKind::LEA, {result, field_address});
                finish_destination(context, destination, result, needs_store);
                break;
            }

            // Выполняем преобразование типа
            case IROperationKind::CAST: {
                auto source = get_object_argument(operation, 0);
                auto destination = get_object_argument(operation, 1);
                bool needs_store = false;
                LIRRegister result = destination_register(context, destination, needs_store);
                emit(context.target, LIROperationKind::CAST, {result, read_object(context, source)});
                finish_destination(context, destination, result, needs_store);
                break;
            }

            // Объявляем метку, на которую могут ссылаться переходы
            case IROperationKind::LABEL:
                emit(context.target, LIROperationKind::LABEL, {label_operand(get_label_argument(operation, 0))});
                break;

            // Выполняем безусловный переход к метке
            case IROperationKind::JUMP:
                emit(context.target, LIROperationKind::JMP, {label_operand(get_label_argument(operation, 0))});
                break;

            // Условный переход: при true идём к первой метке, иначе — ко второй
            case IROperationKind::BRANCH: {
                auto condition = get_object_argument(operation, 0);
                emit(context.target, LIROperationKind::JNZ,
                    {
                        read_object(context, condition),
                        label_operand(get_label_argument(operation, 1))
                    }
                );
                emit(context.target, LIROperationKind::JMP, {label_operand(get_label_argument(operation, 2))});
                break;
            }

            // Передаём аргументы, вызываем функцию и сохраняем её результат
            case IROperationKind::CALL: {
                const std::string function_name = get_string_argument(operation, 0);
                for (size_t i = variable_args.size(); i > 0; --i) {
                    emit(context.target, LIROperationKind::PUSH, {read_value(context, variable_args[i - 1])});
                }

                std::shared_ptr<IRObject> destination;
                bool needs_store = false;
                LIRRegister result = LIRRegister::sp();
                if (args.size() == 2) {
                    destination = get_object_argument(operation, 1);
                    result = destination_register(context, destination, needs_store);
                    emit(context.target, LIROperationKind::CALL, {LIRFunctionOperand(function_name), result});
                } 
                else {
                    emit(context.target, LIROperationKind::CALL, {LIRFunctionOperand(function_name)});
                }

                if (!variable_args.empty()) {
                    const int32_t bytes = static_cast<int32_t>(variable_args.size() * POINTER_SIZE);
                    emit(context.target, LIROperationKind::ADD,
                        {
                            LIRRegister::sp(),
                            LIRRegister::sp(),
                            LIRImmediate(TypeInfo{VarType::I32, {}}, bytes)
                        }
                    );
                }

                if (destination) {
                    finish_destination(context, destination, result, needs_store);
                }
                break;
            }

            // Восстанавливаем стековый кадр и возвращаем значение из функции
            case IROperationKind::RETURN: {
                const bool has_value = !args.empty();
                LIROperand value = LIRImmediate(TypeInfo{VarType::I32, {}}, int32_t{0});
                if (has_value) {
                    value = read_value(context, args[0]);
                }
                emit_epilogue(context.target);
                if (has_value) {
                    emit(context.target, LIROperationKind::RET, {value});
                }
                else {
                    emit(context.target, LIROperationKind::RET, {});
                }
                break;
            }
        }
    }

    // Полностью переводит одну IR-функцию в LIR
    std::shared_ptr<LIRFunction> translate_function(
        const IRFunction& source,
        const std::vector<std::shared_ptr<IROperation>>& operations,
        const std::vector<std::shared_ptr<IRObject>>& globals
    ) const {
        // Сначала проверяем корректность исходного IR
        source.validate_operation_order(globals);

        auto target = std::make_shared<LIRFunction>(source.get_name(), source.get_return_type());
        FunctionContext context{source, *target, {}};
        allocate_objects(context, globals, operations);

        for (const auto& parameter : source.get_parameters()) {
            const ObjectLocation& location = get_location(context, parameter);
            if (const auto* reg = std::get_if<LIRRegister>(&location)) {
                target->add_parameter(
                    LIRParameter(parameter->get_name(), parameter->get_type(), *reg)
                );
            }
            else if (const auto* memory = std::get_if<LIRMemoryOperand>(&location)) {
                target->add_parameter(LIRParameter(parameter->get_name(), parameter->get_type(), *memory));
            }
            else {
                throw std::runtime_error("Invalid LIR parameter location!");
            }
        }

        emit_prologue(context);
        load_parameters(context);

        bool has_return = false;
        for (const auto& operation : operations) {
            if (!operation) {
                throw std::runtime_error("IR contains a null operation!");
            }
            if (operation->get_kind() == IROperationKind::RETURN) {
                has_return = true;
            }
            translate_operation(context, *operation);
        }

        if (!has_return) {
            if (source.get_return_type().base_type != VarType::VOID || !source.get_return_type().modifiers.empty()) {
                throw std::runtime_error(
                    "Non-void function has no RETURN operation: " + source.get_name()
                );
            }
            emit_epilogue(*target);
            emit(*target, LIROperationKind::RET, {});
        }

        return target;
    }

public:
    // Задаёт смещение поля структуры для обработки операции FIELD
    void set_field_offset(const std::string& field_name, int32_t offset) {
        if (field_name.empty()) {
            throw std::invalid_argument("Field name cannot be empty!");
        }
        _field_offsets[field_name] = offset;
    }

    // Генерирует LIR для всех функций и глобальных объектов программы
    LIRTranslationUnit generate(const IRTranslationUnit& source) const {
        LIRTranslationUnit result;
        for (const auto& global : source.get_global_objects()) {
            if (!global) {
                throw std::runtime_error("IR contains a null global object!");
            }
            result.add_global_object(LIRGlobalOperand(global->get_name(), global->get_type()));
        }
        for (const auto& function : source.get_functions()) {
            if (!function) {
                throw std::runtime_error("IR contains a null function!");
            }
            result.add_function(
                translate_function(
                    *function,
                    function->get_operations(),
                    source.get_global_objects()
                )
            );
        }
        return result;
    }

    // Генерирует LIR, обходя узлы CFG и используя IR для описания объектов и типов
    LIRTranslationUnit generate(const CFGTranslationUnit& cfg, const IRTranslationUnit& source) const {
        std::unordered_map<std::string, std::shared_ptr<IRFunction>> functions;
        for (const auto& function : source.get_functions()) {
            if (function) {
                functions.emplace(function->get_name(), function);
            }
        }

        LIRTranslationUnit result;
        for (const auto& global : source.get_global_objects()) {
            if (!global) {
                throw std::runtime_error("IR contains a null global object!");
            }
            result.add_global_object(LIRGlobalOperand(global->get_name(), global->get_type()));
        }

        for (const auto& cfg_function : cfg.get_functions()) {
            if (!cfg_function) {
                throw std::runtime_error("CFG contains a null function!");
            }
            const auto function_it = functions.find(cfg_function->get_name());
            if (function_it == functions.end()) {
                throw std::runtime_error("CFG function has no matching IR function: " + cfg_function->get_name());
            }

            std::vector<std::shared_ptr<IROperation>> operations;
            for (auto node : cfg_function->get_nodes_iterator()) {
                const auto& data = node->get_data();
                if (data.label) {
                    auto label = std::make_shared<IROperation>(
                        IROperationKind::LABEL,
                        std::vector<IRValue>{data.label}
                    );
                    label->validate();
                    operations.push_back(std::move(label));
                }
                operations.insert(operations.end(), data.operations.begin(), data.operations.end());
            }
            result.add_function(translate_function(*function_it->second, operations, source.get_global_objects()));
        }
        return result;
    }
};
