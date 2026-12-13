#pragma once

#include <string>
#include <vector>
#include <memory>
#include <variant>
#include <iostream>
#include <cstdint>   // int32_t
#include <stdexcept> // std::invalid_argument
#include <utility>   // std::move
#include <unordered_set> 
#include "../frontend/AST.h"

enum class IRObjectKind {
    GLOBAL,     // Глобальная переменная 
    VARIABLE,   // Локальная переменная
    TEMP,       // Временное значение (для автоматических объектов)

};

class IRObject {
private:
    IRObjectKind _kind; // Категория объекта
    TypeInfo _type;     // Тип объекта
    std::string _name;  // Имя объекта
public:
    // Конструктор объекта
    IRObject(IRObjectKind kind, TypeInfo type, const std::string& name)
        : _kind(kind), _type(type), _name(name) {}

    // Геттер категории объекта
    IRObjectKind get_kind() const { 
        return _kind; 
    }
    
    // Геттер типа объекта
    const TypeInfo& get_type() const {
        return _type;
    }
    // Геттер имени объекта
    const std::string& get_name() const {
        return _name;
    }
};

// Значения констант
using IRConstantValue = std::variant<int32_t, char, bool, std::string>;

class IRConstant {
private:

    TypeInfo _type;         // Тип константы
    IRConstantValue _value; // Значение константы


public:

    // Конструктор константы
    IRConstant(TypeInfo type, IRConstantValue value)
        : _type(type), _value(value) {}

    // Геттер типа константы
    const TypeInfo& get_type() const {
        return _type;
    }

    // Геттер значения константы
    const IRConstantValue& get_value() const {
        return _value;
    }
};

class IRLabel {
private:

    // имя метки уникальное в пределах функции
    std::string _name;

public:

    // конструктор
    explicit IRLabel(const std::string& name)
        : _name(name) {}

    // Геттер иени метки
    const std::string& get_name() const {
        return _name;
    }
};

using IRValue = std::variant<
    std::shared_ptr<IRObject>,
    std::shared_ptr<IRConstant>,
    std::shared_ptr<IRLabel>,
    std::string
>;

enum class IROperationKind {

    // Операция создания значения из константы
    CONST,

    // Арифметические операции
    ADD,        // Сложение
    SUB,        // Вычитание
    MUL,        // Умножение
    DIV,        // Деление

    // Битовые операции
    BIT_AND,    // Побитовое И
    BIT_OR,     // Побитовое ИЛИ
    BIT_XOR,    // Побитовое исключающее ИЛИ

    // Операции сравнения
    EQ,         // Равно
    NEQ,        // Не равно
    LT,         // Меньше
    GT,         // Больше
    LEQ,        // Меньше или равно
    GEQ,        // Больше или равно

    // Работа с объектами и указателями
    ASSIGN,     // Присваивание
    ADDRESS,    // Получение адреса объекта
    LOAD,       // Чтение значения по указателю
    STORE,      // Запись значения по указателю
    ARRAY_INDEX,// Получение адреса элемента массива
    FIELD,      // Получение адреса поля структуры

    // Преобразование типов
    CAST,

    // Переходы
    LABEL,      // Метка
    JUMP,       // Безусловный переход
    BRANCH,     // Условный переход

    // Вызовы функций
    CALL,       // Вызов по имени

    // Возврат из функции
    RETURN
};

class IROperation {
private:
    // Вид операции
    IROperationKind _kind;

    // Аргументы фиусированной длины
    std::vector<IRValue> _fixed_arguments;

    // Аргументы переменной длины
    std::vector<IRValue> _variable_arguments;

    // Вспомогательные методы:
    // Проверяет количество аргументов операции
    void check_arguments_count(size_t expected) const {

        // Количество фиксированных аргументов должно совпадать с ожидаемым
        if (_fixed_arguments.size() != expected) {
            throw std::runtime_error(
                "Incorrect number of fixed arguments!"
            );
        }

        // Для проверяемых сейчас операций дополнительные аргументы запрещены
        if (!_variable_arguments.empty()) {
            throw std::runtime_error(
                "Unexpected variable arguments!"
            );
        }
    }

    // Получает объект из фиксированного аргумента
    std::shared_ptr<IRObject> get_object(size_t index) const {

        // Проверяем, что аргумент с таким индексом существует
        if (index >= _fixed_arguments.size()) {
            throw std::runtime_error(
                "Argument index out of range!"
            );
        }

        // std::get_if<T> пытается получить значение типа T из std::variant
        const auto* object_ptr = std::get_if<std::shared_ptr<IRObject>>(  // Если variant хранит другой тип, get_if возвращает nullptr.
                &_fixed_arguments[index]                                  // object_ptr здесь является указателем на shared_ptr<IRObject> внутри variant.
            );


        if (!object_ptr || !(*object_ptr)) {
            throw std::runtime_error(
                "Argument must be a non-null IRObject!"
            );
        }

        return *object_ptr;
    }

    // Получение константы. Получает константу из фиксированного аргумента операции
    std::shared_ptr<IRConstant> get_constant(size_t index) const {
        if (index >= _fixed_arguments.size()) {
            throw std::runtime_error("Constant agument index out of range!");
        }

        // Пытаемся получить shared_ptr<IRConstant> из std::variant
        const auto* constant_ptr = std::get_if<std::shared_ptr<IRConstant>>(&_fixed_arguments[index]);

        if (!constant_ptr || !(*constant_ptr)) {
            throw std::runtime_error("Argument must be a non-null IRConstant!");
        }

        return *constant_ptr;
    }


    // Проверяемттип объекта
    void check_type(const std::shared_ptr<IRObject>& object, VarType expected) const {

        // Получаем описание типа объекта
        const TypeInfo& type = object->get_type();

        // Проверяем, что типы совпадают 
        if (type.base_type != expected) {
            throw std::runtime_error(
                "Incorrect argument type!"
            );
        }

        // Запрещаем указатели и массивы в проверяемых операциях
        if (!type.modifiers.empty()) {
            throw std::runtime_error(
                "Expected scalar type, not pointer or array!"
            );
        }

        // Запрещаем функциональный тип
        if (type.is_function) {
            throw std::runtime_error(
                "Function type is not allowed!"
            );
        }
    }

    // Сравнение типов двух объектов
    void check_same_type(const std::shared_ptr<IRObject>& first, const std::shared_ptr<IRObject>& second) const {

        // Получаем тип первого объекта
        const TypeInfo& a = first->get_type();
        // Получаем тип второго объекта
        const TypeInfo& b = second->get_type();

        // Базовые типы должны совпадать
        if (a.base_type != b.base_type) {
            throw std::runtime_error(
                "Base types do not match!"
            );
        }

        // Модификаторы должны совпадать
        if (a.modifiers != b.modifiers) {
            throw std::runtime_error("Type modifiers do not match!");
        }

        // Непосредственно присваивать функций нельзя
        if (a.is_function || b.is_function) {
            throw std::runtime_error("Cannot assign function objects!");
        }

        // Прямое присваивание массивов запрещено
        // Указатели при этом могут присваиваться
        if (!a.modifiers.empty() && a.modifiers.back() == TypeModifier::ARRAY) {
            throw std::runtime_error("Array assignment is not supported!");
        }

        // Значения типа VOID присваивать нельзя
        if (a.base_type == VarType::VOID && a.modifiers.empty()) {
            throw std::runtime_error("Cannot assign VOID values!");
        }
    }

    // Проверяет соответствие двух типов
    void check_type_match(const TypeInfo& expected_type,const TypeInfo& actual_type) const {

        // Сравниваем базовые типы
        if (expected_type.base_type != actual_type.base_type ||

            // Сравниваем модификаторы типов
            expected_type.modifiers != actual_type.modifiers ||
            
            // Проверяем, что оба типа имеют одинаковый признак функции
            expected_type.is_function != actual_type.is_function) {

            throw std::runtime_error("Types do not match!");
        }
    }
public:
    // Конструктор операции
    IROperation(
        IROperationKind kind,
        std::vector<IRValue> fixed_arguments,
        std::vector<IRValue> variable_arguments = {}
    )
        : _kind(kind),
          _fixed_arguments(std::move(fixed_arguments)),
          _variable_arguments(std::move(variable_arguments))
          {
                if (_fixed_arguments.size() > 3) {
                    throw std::invalid_argument(
                        "An operation cannot have more than 3 fixed arguments!"
                    );
                }
            }
    
    // Геттер вида операции
    IROperationKind get_kind() const {
        return _kind;
    }

    // Геттер фиксированных аргументов
    const std::vector<IRValue>& get_fixed_arguments() const {
        return _fixed_arguments;
    }

    // Геттер дополнительных аргументов
    const std::vector<IRValue>& get_variable_arguments() const {
        return _variable_arguments;
    }

    //---------------------------------------------------------------
    void validate() const {

        // switch выбирает нужную группу операций по значению _kind.
        switch (_kind) {

            // Арифметические И битовые операции
            case IROperationKind::ADD:
            case IROperationKind::SUB:
            case IROperationKind::MUL:
            case IROperationKind::DIV:
            case IROperationKind::BIT_AND:
            case IROperationKind::BIT_OR:
            case IROperationKind::BIT_XOR:

                check_arguments_count(3);

                check_type(get_object(0), VarType::I32);
                check_type(get_object(1), VarType::I32);
                check_type(get_object(2), VarType::I32);

                break;


            // Операции сравнения
            case IROperationKind::EQ:
            case IROperationKind::NEQ:
            case IROperationKind::LT:
            case IROperationKind::GT:
            case IROperationKind::LEQ:
            case IROperationKind::GEQ:

                check_arguments_count(3);

                check_type(get_object(0), VarType::I32);
                check_type(get_object(1), VarType::I32);
                check_type(get_object(2), VarType::BOOL);

                break;

            // Присваивание
            case IROperationKind::ASSIGN:
                check_arguments_count(2);

                check_same_type(get_object(0), get_object(1));

                break;
            
            case IROperationKind::CONST: {
                check_arguments_count(2);

                auto constant = get_constant(0);
                auto result = get_object(1);

                const TypeInfo& type = constant->get_type();
                const IRConstantValue& value = constant->get_value();

                check_type(result, type.base_type);

                // Проверяем, является ли константа строкой типа char[]
                bool is_string =
                    type.base_type == VarType::CHAR &&
                    type.modifiers.size() == 1 &&
                    type.modifiers.front() == TypeModifier::ARRAY &&
                    std::holds_alternative<std::string>(value);

                // Разрешаем только скалярные типы и строковые константы
                if ((!type.modifiers.empty() && !is_string) || type.is_function) {
                    throw std::runtime_error("CONST requires a scalar type or string!");
                }

                bool valid = false;

                if (type.base_type == VarType::I32) {
                    valid = type.modifiers.empty() && value.index() == 0;
                }
                else if (type.base_type == VarType::CHAR) {
                    valid = (type.modifiers.empty() && value.index() == 1) || is_string;
                }
                else if (type.base_type == VarType::BOOL) {
                    valid = type.modifiers.empty() && value.index() == 2;
                }

                if (!valid) {
                    throw std::runtime_error("CONST value does not match its type!");
                }

                break;
}
            
            // получение адреса объекта
            case IROperationKind::ADDRESS: {

                check_arguments_count(2);

                // Получаем исходный объект.
                auto source = get_object(0);

                // Получаем результат операции.
                auto result = get_object(1);

                // Получаем тип исходного объекта (i32)
                const TypeInfo& source_type = source->get_type();

                // Получаем тип результирующего объекта (ptr$ i32)
                const TypeInfo& result_type = result->get_type();

                // Проверяем, что результат действительно является указателе
                if (result_type.modifiers.empty() ||
                    result_type.modifiers.front() != TypeModifier::POINTER) {
                    throw std::runtime_error("ADDRESS result must be a pointer!");
                }

                // Создаём копию типа исходного объекта (i32)
                    TypeInfo expected_type = source_type;

                // Добавляем POINTER в начало списка модификаторов (i32 ->) ptr$ i32
                expected_type.modifiers.insert(expected_type.modifiers.begin(),TypeModifier::POINTER);

                check_type_match(expected_type, result_type);

                break;
            }

            // чтение значиения по указателю
            case IROperationKind::LOAD: {
                check_arguments_count(2);

                // Получаем объект-указатель
                auto pointer = get_object(0);

                // Получаем объект, в который запишем результат чтения
                auto result = get_object(1);

                // Получаем тип указателя (ptr$ i32)
                const TypeInfo& pointer_type = pointer->get_type();

                // Проверяем, что первый аргумент действительно является указателем
                // Если список модификаторов пустой или первый модификатор
                if (pointer_type.modifiers.empty() ||
                    pointer_type.modifiers.front() != TypeModifier::POINTER) {
                    throw std::runtime_error("LOAD requires a pointer!");
                }

                // Создаём копию типа указателя (ptr$ i32)
                TypeInfo expected_type = pointer_type;

                // Убираем модификатор POINTER (i32) - тип результат чтения 
                expected_type.modifiers.erase(expected_type.modifiers.begin());

                // Получаем тип объекта, в который записываем результат.
                const TypeInfo& result_type = result->get_type();

                check_type_match(expected_type, result_type);
                break;
            }
            // Запись значения по указателю
            case IROperationKind::STORE: {
                check_arguments_count(2);

                // Получаем объект-указатель
                auto pointer = get_object(0);

                // Получаем объект, значение которого хотим записать
                auto value = get_object(1);

                // Получаем тип указателя
                const TypeInfo& pointer_type = pointer->get_type();

                // Проверяем, что первый аргумент действительно является указателем
                if (pointer_type.modifiers.empty() ||
                    pointer_type.modifiers.front() != TypeModifier::POINTER) {
                    throw std::runtime_error("STORE requires a pointer!");
                }

                // Создаём копию типа указателя
                TypeInfo expected_type = pointer_type;

                // Убираем первый модификатор POINTER (ptr$ i32 -> i32)
                expected_type.modifiers.erase(expected_type.modifiers.begin());

                // Получаем тип записываемого значения
                const TypeInfo& value_type = value->get_type();

                check_type_match(expected_type, value_type);

                break;
            }
            // Получение адреса элемента массива (arr[i])
            case IROperationKind::ARRAY_INDEX: {
                check_arguments_count(3);

                // Получаем массив или указатель
                auto array = get_object(0);

                // Получаем объект, содержащий индекс элемента
                auto index = get_object(1);

                // Получаем объект для хранения результата
                auto result = get_object(2);

                // Получаем тип массива.
                const TypeInfo& array_type = array->get_type();

                // Проверяем, что первый аргумент является массивом или указателем
                if (array_type.modifiers.empty() ||
                    (array_type.modifiers.front() != TypeModifier::ARRAY &&
                    array_type.modifiers.front() != TypeModifier::POINTER)) {
                    throw std::runtime_error("ARRAY_INDEX requires an array or pointer!");
                }

                // Проверяем, что индекс имеет тип I32
                check_type(index, VarType::I32);

                // Создаём копию типа массива для определения типа результата
                TypeInfo expected_type = array_type;

                // Если исходный объект является массивом, заменяем первый модификатор ARRAY на POINTER
                if (expected_type.modifiers.front() == TypeModifier::ARRAY) {

                    // Удаляем первый модификатор ARRAY
                    expected_type.modifiers.erase(
                        expected_type.modifiers.begin()
                    );

                    // Добавляем POINTER в начало списка модификаторов
                    expected_type.modifiers.insert(
                        expected_type.modifiers.begin(),
                        TypeModifier::POINTER
                    );
                }

                // Получаем тип результирующего объекта
                const TypeInfo& result_type = result->get_type();

                check_type_match(expected_type, result_type);

                break;
            }
            // Получение адреса поля структуры
            case IROperationKind::FIELD: {
                // первый — объект структуры
                // второй — имя поля
                // третий — объект для хранения полученного адреса
                check_arguments_count(3);

                // Получаем объект структуры
                auto object = get_object(0);

                // Пытаемся получить имя поля из второго аргумента
                // Имя поля должно храниться в виде std::string
                const auto* field_name = std::get_if<std::string>(&_fixed_arguments[1]);

                // Проверяем, что имя поля существует и не является пустой строкой
                if (!field_name || field_name->empty()) {
                    throw std::runtime_error("FIELD requires a field name!");
                }

                // Получаем объект для хранения адреса поля
                auto result = get_object(2);

                // Получаем тип результирующего объекта
                const TypeInfo& result_type = result->get_type();

                // Проверяем, что результат является указателем
                if (result_type.modifiers.empty() ||
                    result_type.modifiers.front() != TypeModifier::POINTER) {
                    throw std::runtime_error("FIELD result must be a pointer!");
                }

                // Проверяем, что исходный объект не является функцией
                if (object->get_type().is_function) {
                    throw std::runtime_error("FIELD cannot access a function!");
                }

                break;
            }

            // Преобразование типа (y = (char)x)
            case IROperationKind::CAST: {
                check_arguments_count(2);

                // Получаем исходный объект.
                auto source = get_object(0);

                // Получаем результирующий объект.
                auto result = get_object(1);

                // Получаем тип исходного объекта.
                const TypeInfo& source_type = source->get_type();

                // Получаем тип результирующего объекта.
                const TypeInfo& result_type = result->get_type();

                // Проверяем, что оба типа являются скалярными
                if (!source_type.modifiers.empty() ||
                    !result_type.modifiers.empty() ||
                    source_type.is_function ||
                    result_type.is_function) {
                    throw std::runtime_error("CAST supports only scalar types!");
                }

                // Проверяем, что преобразование не использует тип VOID
                if (source_type.base_type == VarType::VOID ||
                    result_type.base_type == VarType::VOID) {
                    throw std::runtime_error("CAST cannot use VOID type!");
                }

                break;
            }

            // Объявление метки
            case IROperationKind::LABEL: {
                // принимаемый аргумент — объект метки
                check_arguments_count(1);

                // Пытаемся получить метку из первого аргумента
                // Аргумент должен содержать shared_ptr<IRLabel>
                const auto* label = std::get_if<std::shared_ptr<IRLabel>>(&_fixed_arguments[0]);

                // Проверяем, что аргумент является меткой и что указатель на неё не пустой
                if (!label || !(*label)) {
                    throw std::runtime_error("LABEL requires a valid label!");
                }

                break;
            }

            // Безусловный переход
            case IROperationKind::JUMP: {

                // принимаемый аргумент — метку перехода
                check_arguments_count(1);

                // Пытаемся получить метку из первого аргумента
                const auto* label =
                    std::get_if<std::shared_ptr<IRLabel>>(
                        &_fixed_arguments[0]
                    );

                // Проверяем, что аргумент является существующей меткой
                if (!label || !(*label)) {
                    throw std::runtime_error("JUMP requires a valid label!");
                }

                break;
            }
            // Условный переход
            case IROperationKind::BRANCH: {
                check_arguments_count(3);

                // Получаем объект, содержащий условие перехода
                auto condition = get_object(0);

                // Проверяем, что условие типа BOOL
                check_type(condition, VarType::BOOL);

                // Проверяем вторую и третью позиции аргументов
                for (size_t i = 1; i < 3; ++i) {

                    // Пытаемся получить метку из текущего аргумента.
                    const auto* label = std::get_if<std::shared_ptr<IRLabel>>(&_fixed_arguments[i]);

                    // Проверяем, что аргумент содержит непустой указатель на метку.
                    if (!label || !(*label)) {
                        throw std::runtime_error(
                            "BRANCH requires two valid labels!"
                        );
                    }
                }

                break;
            }
            // Вызов функции по имени
            case IROperationKind::CALL: {
                // Первый аргумент обязателен — имя функции.
                // Второй необязателен — объект для результата вызова.
                // Больше двух аргументов быть не должно.
                if (_fixed_arguments.empty() || _fixed_arguments.size() > 2) {
                    throw std::runtime_error("Incorrect CALL arguments!");
                }

                // Получаем имя вызываемой функции
                const auto* function_name = std::get_if<std::string>(&_fixed_arguments[0]);

                // Проверяем, что имя функции существует и не является пустым
                if (!function_name || function_name->empty()) {
                    throw std::runtime_error("CALL requires a function name!");
                }

                // Если передан второй фиксированный аргумент,
                // проверяем, что он является корректным объектом IRObject
                if (_fixed_arguments.size() == 2) {
                    get_object(1);
                }

                // Проверяем дополнительные аргументы вызова функции
                // Каждый аргумент должен быть объектом или константой
                for (const auto& argument : _variable_arguments) {

                    // Проверяем, что аргумент содержит один из допустимых типов
                    bool valid_argument = std::holds_alternative<std::shared_ptr<IRObject>>(argument) ||
                                          std::holds_alternative<std::shared_ptr<IRConstant>>(argument);

                    // Если передан другой тип аргумента, вызов некорректен
                    if (!valid_argument) {
                        throw std::runtime_error("Invalid CALL argument!");
                    }
                }

                break;
            }
            // Возврат из функции
            case IROperationKind::RETURN: {

                // RETURN принимает не более одного фиксированного аргумента
                // Дополнительные аргументы здесь не используются
                if (_fixed_arguments.size() > 1 ||
                    !_variable_arguments.empty()) {
                    throw std::runtime_error("Incorrect RETURN arguments!");
                }

                // Если передан аргумент, проверяем его корректность.
                if (_fixed_arguments.size() == 1) {

                    // Возвращаем объект или константу
                    // Метки и строки нельзя
                    bool valid_value =
                        std::holds_alternative<std::shared_ptr<IRObject>>(
                            _fixed_arguments[0]
                        ) ||
                        std::holds_alternative<std::shared_ptr<IRConstant>>(
                            _fixed_arguments[0]
                        );

                    // Если передан недопустимый тип значения, выбрасываем ошибку.
                    if (!valid_value) {
                        throw std::runtime_error("Invalid RETURN value!");
                    }

                    // Если возвращается IRObject, проверяем, что указатель на объект не является пустым.
                    if (const auto* object = std::get_if<std::shared_ptr<IRObject>>(&_fixed_arguments[0])) {
                        if (!(*object)) {
                            throw std::runtime_error("RETURN object is null!");
                        }
                    }

                    // Если возвращается IRConstant, проверяем, что указатель на константу не является пустым.
                    if (const auto* constant = std::get_if<std::shared_ptr<IRConstant>>(&_fixed_arguments[0])) {
                        if (!(*constant)) {
                            throw std::runtime_error("RETURN constant is null!");
                        }
                    }
                }

                break;
            }
        default:

                throw std::runtime_error(
                    "Validation for this operation is not implemented!"
                );

        }

    }
};

class IRFunction {
private:
    // Название функции
    std::string _name;

    // ТИп возвращаемого значения функции
    TypeInfo _return_type;

    // Параметры функции
    std::vector<std::shared_ptr<IRObject>> _parameters;

    // Локальные объекты функции
    std::vector<std::shared_ptr<IRObject>> _objects;

    // Последовательность операций функции
    std::vector<std::shared_ptr<IROperation>> _operations;

    // Структура, хранящая информацию об аргументах операции (какие читаем, какие записываем)
    struct ArgumentRoles {
        // аргументы, из которых читаем используемые значения
        std::vector<size_t> read_args;
        // аргументы, в которые записывается результат операции
        std::vector<size_t> write_args;
        // Показывает, использует ли операция дополнительные аргументы.
        bool read_variable_args = false;
    };

// Проверка аргумента, из которого читаем значение

    void check_read_argument(
        const IRValue& argument,
        const std::unordered_set<const IRObject*>& registered_objects,
        const std::unordered_set<const IRObject*>& defined_temporaries) const {

        // Пытаемся получить IRObject из аргумента.
        const auto* object = std::get_if<std::shared_ptr<IRObject>>(&argument);

        // Если аргумент действительно является IRObject.
        if (object != nullptr) {

            // Проверяем, что указатель на объект не пустой.
            if (!(*object)) {
                throw std::runtime_error("Read argument is null!");
            }

            // Получаем обычный указатель на объект.
            const IRObject* object_address = (*object).get();

            // Проверяем, зарегистрирован ли объект в функции
            // или среди глобальных объектов программы.
            if (registered_objects.find(object_address) == registered_objects.end()) {
                throw std::runtime_error("Read argument is not registered!");
            }

            // Проверяем, является ли объект временным значением.
            if ((*object)->get_kind() == IRObjectKind::TEMP) {

                // Если TEMP ещё не создавался, использовать его нельзя.
                if (defined_temporaries.find(object_address) == defined_temporaries.end()) {
                    throw std::runtime_error("TEMP used before definition!");
                }
            }

            // Проверки для IRObject завершены.
            return;
        }

        // Если аргумент не IRObject, пробуем получить IRConstant.
        const auto* constant = std::get_if<std::shared_ptr<IRConstant>>(&argument);

        // Константы не нужно проверять на порядок создания:
        // они уже содержат своё значение.
        if (constant != nullptr) {

            // Проверяем, что указатель на константу не пустой.
            if (!(*constant)) {
                throw std::runtime_error("Read constant is null!");
            }

            return;
        }

        // Если аргумент не является ни объектом, ни константой,
        // использовать его как читаемое значение нельзя.
        throw std::runtime_error("Invalid read argument!");
}


// Проверка аргумента, в который записываем результат.

    void check_write_argument(
        const IRValue& argument,
        const std::unordered_set<const IRObject*>& registered_objects,
        std::unordered_set<const IRObject*>& defined_temporaries) const {

        // Получаем IRObject из аргумента
        const auto* object = std::get_if<std::shared_ptr<IRObject>>(&argument);

        // Результат операции обязательно должен записываться в объект.
        if (object == nullptr || !(*object)) {
            throw std::runtime_error("Write argument must be a non-null IRObject!");
        }

        // Получаем обычный указатель на объект
        const IRObject* object_address = (*object).get();

        // Проверяем, есть ли объект в registered_objects
        if (registered_objects.find(object_address) == registered_objects.end()) {
            throw std::runtime_error("Write argument is not registered!");
        }

        // Если результат записывается во временный объект, считаем этот TEMP созданным
        if ((*object)->get_kind() == IRObjectKind::TEMP) {
            defined_temporaries.insert(object_address);
        }
    }


public:
    explicit IRFunction(const std::string& name, TypeInfo return_type)
        : _name(name), _return_type(std::move(return_type)) {}
    
    // Геттер имени функции
    const std::string& get_name() const {
        return _name;
    }

    // Геттер возвращаемого типа
    const TypeInfo& get_return_type() const {
        return _return_type;
    }

    // Геттер списка параметров
    const std::vector<std::shared_ptr<IRObject>>&
    get_parameters() const {
        return _parameters;
    }

    // Геттер всех локальных объектов
    const std::vector<std::shared_ptr<IRObject>>&
    get_objects() const {
        return _objects;
    }

    // Геттер всех операций функции
    const std::vector<std::shared_ptr<IROperation>>&
    get_operations() const {
        return _operations;
    }

    // Добавление локального объекта функции
    // object — указатель на создаваемый ранее объект
    void add_object(std::shared_ptr<IRObject> object) {

        if (!object) {
            throw std::invalid_argument(
                "Cannot add null object to IRFunction!"
            );
        }
        _objects.push_back(std::move(object));
    }


    // Добавление параметра функции. Параметр одновременно является локальным объектом функции
    void add_parameter(std::shared_ptr<IRObject> parameter) {

        if (!parameter) {
            throw std::invalid_argument(
                "Cannot add null parameter!"
            );
        }

        // Добавляем параметр в список параметров
        _parameters.push_back(parameter);

        // Добавляем тот же объект в общий список локальных объектов функции
        _objects.push_back(std::move(parameter));
    }


    // Добавление операции в линейное IR функции. operation — указатель на операцию
    void add_operation(std::shared_ptr<IROperation> operation) {

        if (!operation) {
            throw std::invalid_argument(
                "Cannot add null operation!"
            );
        }

        _operations.push_back(std::move(operation));
    }

    ArgumentRoles get_argument_roles(const IROperation& operation) const {
        // Создаём структуру для хранения информации о назначении аргументов
        ArgumentRoles roles;
        // Получаем вид текущей операции
        IROperationKind kind = operation.get_kind();
        // Получаем фиксированные аргументы операции
        const auto& arguments = operation.get_fixed_arguments();
        // В зависимости от вида операции определяем назначение аргументов
        switch (kind) {
            case IROperationKind::CONST:    // CONST 10, t1
            case IROperationKind::ASSIGN:   // ASSIGN t1, a
            case IROperationKind::ADDRESS:  // ADDRESS a, t1
            case IROperationKind::LOAD:     // LOAD p, t1
            case IROperationKind::CAST: {   // CAST t1, t2
                roles.read_args.push_back(0);
                roles.write_args.push_back(1);
                break;
            }
            case IROperationKind::ADD:      // ADD t1, t2, t3 
            case IROperationKind::SUB:
            case IROperationKind::MUL:
            case IROperationKind::DIV:
            case IROperationKind::BIT_AND:
            case IROperationKind::BIT_OR:
            case IROperationKind::BIT_XOR:
            case IROperationKind::EQ:
            case IROperationKind::NEQ:
            case IROperationKind::LT:
            case IROperationKind::GT:       // GT t1, t2, t3
            case IROperationKind::LEQ:
            case IROperationKind::GEQ: {
                roles.read_args.push_back(0);
                roles.read_args.push_back(1);
                roles.write_args.push_back(2);
                break;
            }
            // Запись по указателю
            case IROperationKind::STORE: {      // STORE p, t1
                roles.read_args.push_back(0);
                roles.read_args.push_back(1);
                break;
            }
            // Получение адреса элемента массива
            case IROperationKind::ARRAY_INDEX: {    // ARRAY_INDEX arr, i, t1
                roles.read_args.push_back(0);
                roles.read_args.push_back(1);
                roles.write_args.push_back(2); 
                break;
            }

            case IROperationKind::FIELD: {  // FIELD object, "age", t1
                roles.read_args.push_back(0);
                roles.write_args.push_back(2);
                break;
            }

            case IROperationKind::LABEL:    // LABEL L1
            case IROperationKind::JUMP: {
                break;
            }
            case IROperationKind::BRANCH: {     // BRANCH flag, L1, L2
                roles.read_args.push_back(0);
                break;
            }
            case IROperationKind::CALL: {       // CALL "sum", t1 (a, b)
                if (arguments.size() == 2) {
                    roles.write_args.push_back(1);
                }
                roles.read_variable_args = true;
                break;
            }
            case IROperationKind::RETURN: {
                if (!arguments.empty()) {
                    roles.read_args.push_back(0);
                }
                break;
            }
            default: {
                throw std::runtime_error("Cannot determine operation argument roles!");
            }
        }
        return roles;
    }
    
/////////////////////////////////////////////////////////////////////////////////////

// Проверка правильного порядка использования объектов внутри последовательности операций функции
    void validate_operation_order(
        const std::vector<std::shared_ptr<IRObject>>& global_objects = {}
        ) const {

        // Множество всех локальных объектов функции
        std::unordered_set<const IRObject*> local_objects;

        // Множество всех доступных объектов:
        // локальных и глобальных
        std::unordered_set<const IRObject*> registered_objects;

        // Множество временных объектов, которые уже созданы
        std::unordered_set<const IRObject*> defined_temporaries;

        // Собираем локальные объекты функции
        for (const auto& object : _objects) {

            if (!object) {
                throw std::runtime_error("IRFunction contains a null local object!");
            }

            local_objects.insert(object.get());
            registered_objects.insert(object.get());
        }


        // Собираем глобальные объекты функции
        for (const auto& global_object : global_objects) {

            if (!global_object) {
                throw std::runtime_error("IRTranslationUnit contains a null global object!");
            }

            if (global_object->get_kind() != IRObjectKind::GLOBAL) {
                throw std::runtime_error("Object in global_objects must have GLOBAL kind!");
            }

            registered_objects.insert(global_object.get());
        }

        // Проверяем параметры функции
        for (const auto& parameter : _parameters) {

            if (!parameter) {
                throw std::runtime_error("IRFunction contains a null parameter!");
            }

            // Параметр должен находиться среди локальных объектов функции.
            if (local_objects.find(parameter.get()) == local_objects.end()) {
                throw std::runtime_error("Function parameter is not registered as a local object!");
            }

            // Параметры доступны с самого начала выполнения функции, считаем их уже созданными.
            defined_temporaries.insert(parameter.get());
        }


        // Последовательно проверяем операции функции.

        // Проходим по операциям в том порядке, в котором они расположены в линейном IR.
        for (const auto& operation : _operations) {

            if (!operation) {
                throw std::runtime_error("IRFunction contains a null operation!");
            }

            // Определяем, какие аргументы операции читаются, какие получают результат
            ArgumentRoles roles = get_argument_roles(*operation);

            // Получаем фиксированные аргументы текущей операции
            const auto& fixed_arguments = operation->get_fixed_arguments();

            // Получаем дополнительные аргументы текущей операции
            const auto& variable_arguments = operation->get_variable_arguments();


            // Проверяем аргументы, из которых читаем значения
            for (size_t index : roles.read_args) {

                if (index >= fixed_arguments.size()) {
                    throw std::runtime_error("Read argument index out of range!");
                }

                // Проверяем существование объекта и то, что TEMP уже был создан
                check_read_argument(fixed_arguments[index], registered_objects, defined_temporaries);
            }


            // Проверяем дополнительные аргументы

            // Если операция использует аргументы переменной длины, то проверяем каждый дополнительный аргумент
            if (roles.read_variable_args) {

                for (const auto& argument : variable_arguments) {

                    // Проверяем существование объекта и порядок его использования
                    check_read_argument(argument, registered_objects, defined_temporaries);
                }
            }

            // Если операция не предусматривает дополнительных аргументов, но они переданы - это ошибка
            else if (!variable_arguments.empty()) {

                throw std::runtime_error("Unexpected variable arguments!");
            }


            // Обрабатываем аргументы, в которые записывается результат

            for (size_t index : roles.write_args) {

                if (index >= fixed_arguments.size()) {
                    throw std::runtime_error("Write argument index out of range!");
                }

                // Проверяем, что результат записывается в зарегистрированный объек

                // Если это TEMP, добавляем его в множество созданных временных объектов
                check_write_argument(fixed_arguments[index], registered_objects, defined_temporaries);
            }
        }
}
};


class IRTranslationUnit {
private:
    //Контейнер для функций
    std::vector<std::shared_ptr<IRFunction>> _functions;

    // Контейнер для глобальных объектов
    std::vector<std::shared_ptr<IRObject>> _global_objects;

public:
    // Конструктор
    IRTranslationUnit() = default;

    // Добавляет функцию в единицу трансляции
    void add_function(std::shared_ptr<IRFunction> functions) {

        if (!functions) {
            throw std::invalid_argument(
                "Cannot add null function to translation unit!"
            );
        }
        _functions.push_back(std::move(functions));
    }

    // Добавляет глобальный объект программы.
    void add_global_object(std::shared_ptr<IRObject> object) {

        if (!object) {
            throw std::invalid_argument(
                "Cannot add null global object!"
            );
        }
        // Проверяем категорию объекта
        if (object->get_kind() != IRObjectKind::GLOBAL) {

            // Если объект локальный или временный, запрещаем добавлять его в глобальный контейнер.
            throw std::invalid_argument(
                "Object must have GLOBAL kind!"
            );
        }
        _global_objects.push_back(std::move(object));
    }

    //Геттер вектора всех функций
    const std::vector<std::shared_ptr<IRFunction>>& get_functions() const {
        return _functions;
    }

    // Геттер вектора глобальных объектов
    const std::vector<std::shared_ptr<IRObject>>& get_global_objects() const {

        return _global_objects;
    }
};





