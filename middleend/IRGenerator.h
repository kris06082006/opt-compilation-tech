#pragma once
#include "IR.h"

#include <unordered_map>
#include <cstdint>
#include <vector>

class IRGenerator {
private:
    // Список областей видимости. Каждая область хранит: имя переменной -> её IR-объект.
    using VariableScopes = std::vector<std::unordered_map<std::string, std::shared_ptr<IRObject>>>;
    
    // Информация о функции
    struct FunctionSignature {TypeInfo return_type; std::vector<TypeInfo> parameter_types;};

    // Имя функции -> информация о её типах
    using FunctionSignatures = std::unordered_map<std::string, FunctionSignature>;

    // Поиск переменной по имени с учётом областей видимости
    std::shared_ptr<IRObject> find_variable(const std::string& name,const VariableScopes& scopes) const {

        // Начинаем поиск с самой внутренней области видимости
        for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope) {

            // Ищем переменную в текущей области
            auto it = scope->find(name);

            if (it != scope->end()) {
                return it->second;
            }
        }

        throw std::runtime_error("Variable not found in IRGenerator!");
    }

    // Создание времнного объекта
    std::shared_ptr<IRObject> create_temporary(const TypeInfo& type, IRFunction& function, size_t& temp_counter) const {
        
        std::string name = "t" + std::to_string(temp_counter++); // уникальное имя временного объекта

        auto temporary = std::make_shared<IRObject>(IRObjectKind::TEMP, type, name);

        function.add_object(temporary);

        return temporary;
    }

    // Создание метки
    std::shared_ptr<IRLabel> create_label(size_t& label_counter) const {

        std::string name = "L" + std::to_string(label_counter++); // уникальное имя метки

        // Создаём объект метки
        auto label = std::make_shared<IRLabel>(name);

        return label;
    }

    // Проверяем, завершается ли инструкция возвратом из функции
    bool statement_always_returns(const ASTNode& statement) const {

        // Если инструкция является RETURN, функция завершается
        if (dynamic_cast<const ReturnNode*>(&statement)) {
            return true;
        }

        // Проверяем инструкции внутри блока
        if (const auto* block = dynamic_cast<const BlockNode*>(&statement)) {

            for (const auto& child : block->get_statements()) {

                if (child && statement_always_returns(*child)) {
                    return true;
                }
            }

            return false;
        }

        // Проверяем условную конструкцию
        if (const auto* if_node = dynamic_cast<const IfNode*>(&statement)) {

            const auto& branches = if_node->get_branches();
            const ASTNode* else_body = if_node->get_else_body();

            // Без else условие может оказаться ложным
            if (branches.empty() || !else_body) {
                return false;
            }

            // Проверяем все ветки if и elif
            for (const auto& branch : branches) {

                if (!branch.body || !statement_always_returns(*branch.body)) {
                    return false;
                }
            }

            // Проверяем ветку else
            return statement_always_returns(*else_body);
        }

        return false;
}

    // Преобразование бинарного оператора AST в операцию IR.
    IROperationKind get_ir_operation(BinaryOp operation) const {
        switch (operation) {
            case BinaryOp::ADD:
                return IROperationKind::ADD;

            case BinaryOp::SUB:
                return IROperationKind::SUB;

            case BinaryOp::MUL:
                return IROperationKind::MUL;

            case BinaryOp::DIV:
                return IROperationKind::DIV;

            case BinaryOp::BIT_AND:
                return IROperationKind::BIT_AND;

            case BinaryOp::BIT_OR:
                return IROperationKind::BIT_OR;

            case BinaryOp::BIT_XOR:
                return IROperationKind::BIT_XOR;

            case BinaryOp::EQ:
                return IROperationKind::EQ;

            case BinaryOp::NEQ:
                return IROperationKind::NEQ;

            case BinaryOp::LT:
                return IROperationKind::LT;

            case BinaryOp::GT:
                return IROperationKind::GT;

            case BinaryOp::LEQ:
                return IROperationKind::LEQ;

            case BinaryOp::GEQ:
                return IROperationKind::GEQ;

            default:
                throw std::runtime_error("Unsupported binary operation!");
        }
    }

    // Проверяем совпадение типов двух объектов
    bool same_type(const TypeInfo& left, const TypeInfo& right) const {
        return left.base_type == right.base_type &&
               left.modifiers == right.modifiers;
    }

    // Преобразование строкового литерала в IR
    std::shared_ptr<IRObject> translate_string_literal(const std::string& value, IRFunction& function, size_t& temp_counter) const {

        TypeInfo type{VarType::CHAR, {TypeModifier::ARRAY}};

        auto result = create_temporary(type, function, temp_counter);

        auto constant = std::make_shared<IRConstant>(type, IRConstantValue{value});

        auto operation = std::make_shared<IROperation>(
            IROperationKind::CONST,
            std::vector<IRValue>{constant, result}
        );

        operation->validate();
        function.add_operation(std::move(operation));

        return result;
    }

    // Получение адреса элемента массива
    std::shared_ptr<IRObject> translate_array_element_address(const ArrayAccessNode& access, IRFunction& function, const VariableScopes& variables, const FunctionSignatures& function_signatures, size_t& temp_counter) const {

        const ASTNode* array_expression = access.get_array_expression();
        const ASTNode* index_expression = access.get_index_expression();

        if (!array_expression || !index_expression) {
            throw std::runtime_error("Invalid array access!");
        }

        auto array = translate_expression(*array_expression, function, variables, function_signatures, temp_counter);
        auto index = translate_expression(*index_expression, function, variables, function_signatures, temp_counter);

        TypeInfo pointer_type = array->get_type();

        if (pointer_type.modifiers.empty() ||
            (pointer_type.modifiers.front() != TypeModifier::ARRAY &&
             pointer_type.modifiers.front() != TypeModifier::POINTER)) {
            throw std::runtime_error("Array access requires an array or pointer!");
        }

        if (pointer_type.modifiers.front() == TypeModifier::ARRAY) {
            pointer_type.modifiers.front() = TypeModifier::POINTER;
        }

        auto result = create_temporary(pointer_type, function, temp_counter);

        auto operation = std::make_shared<IROperation>(
            IROperationKind::ARRAY_INDEX,
            std::vector<IRValue>{array, index, result}
        );

        operation->validate();
        function.add_operation(std::move(operation));

        return result;
    }

    // Преобразование вызова функции в IR
    std::shared_ptr<IRObject> translate_function_call(const FuncCallNode& call, IRFunction& function, const VariableScopes& variables, const FunctionSignatures& function_signatures, size_t& temp_counter, bool need_result) const {

        const std::string& name = call.get_function_name();

        auto signature = function_signatures.find(name);
        bool known_function = signature != function_signatures.end();

        if (known_function) {

            if (call.get_arguments().size() != signature->second.parameter_types.size()) {
                throw std::runtime_error("Incorrect function argument count!");
            }

            if (need_result &&
                signature->second.return_type.base_type == VarType::VOID &&
                signature->second.return_type.modifiers.empty()) {
                throw std::runtime_error("Void function cannot return a value!");
            }
        }
        else if (need_result) {
            throw std::runtime_error("Unknown function return type!");
        }

        std::vector<IRValue> arguments;

        for (size_t i = 0; i < call.get_arguments().size(); ++i) {

            const auto& argument = call.get_arguments()[i];

            if (!argument) {
                throw std::runtime_error("Null function argument!");
            }

            auto value = translate_expression(*argument, function, variables, function_signatures, temp_counter);

            if (known_function &&
                !same_type(value->get_type(), signature->second.parameter_types[i])) {
                throw std::runtime_error("Function argument type mismatch!");
            }

            arguments.push_back(value);
        }

        std::vector<IRValue> fixed_arguments{name};

        std::shared_ptr<IRObject> result;

        if (need_result) {

            result = create_temporary(signature->second.return_type, function, temp_counter);

            fixed_arguments.push_back(result);
        }

        auto operation = std::make_shared<IROperation>(
            IROperationKind::CALL,
            fixed_arguments,
            arguments
        );

        operation->validate();
        function.add_operation(std::move(operation));

        return result;
    }

    // Преобразование выражения AST в последовательность операций IR
    std::shared_ptr<IRObject> translate_expression(const ASTNode& expression, IRFunction& function, const VariableScopes& variables, const FunctionSignatures& function_signatures, size_t& temp_counter) const {

    // Числовой литерал
        if (const auto* number = dynamic_cast<const NumNode*>(&expression)) {

            // Получаем тип числовой константы
            TypeInfo type{VarType::I32, {}};

            // Создаём временный объект для результата
            auto result = create_temporary(type, function, temp_counter);

            // Создаём IR-константу
            auto constant = std::make_shared<IRConstant>(type, IRConstantValue{static_cast<int32_t>(number->get_value())});

            // Создаём операцию CONST
            auto operation = std::make_shared<IROperation>(IROperationKind::CONST, std::vector<IRValue>{constant, result});

            // Проверяем операцию
            operation->validate();

            // Добавляем операцию в функцию
            function.add_operation(std::move(operation));

            return result;
        }


    // Имя переменной
        if (const auto* name = dynamic_cast<const NameNode*>(&expression)) {

            // Ищем переменную с учётом всех областей видимости
            return find_variable(name->get_name(), variables);
        }


    // Бинарная операция
        if (const auto* binary = dynamic_cast<const BinaryOpNode*>(&expression)) {

            const ASTNode* left_expression = binary->get_left_expression();

            const ASTNode* right_expression = binary->get_right_expression();

            if (!left_expression || !right_expression) {
                throw std::runtime_error("Binary operation contains a null expression!");
            }

            auto left = translate_expression(*left_expression, function, variables, function_signatures, temp_counter);

            auto right = translate_expression(*right_expression, function, variables, function_signatures, temp_counter);

            IROperationKind kind = get_ir_operation(binary->get_operation());

            TypeInfo result_type;

            switch (binary->get_operation()) {
                case BinaryOp::EQ:
                case BinaryOp::NEQ:
                case BinaryOp::LT:
                case BinaryOp::GT:
                case BinaryOp::LEQ:
                case BinaryOp::GEQ:
                    result_type = TypeInfo{VarType::BOOL, {}};
                    break;

                default:
                    result_type = left->get_type();
                    break;
            }

            // Создаём временный объект для результата
            auto result = create_temporary(result_type, function, temp_counter);

            // Создаём операцию IR
            auto operation = std::make_shared<IROperation>(kind, std::vector<IRValue>{left, right, result});

            operation->validate();

            function.add_operation(std::move(operation));

            return result;
        }

    // Символьный литерал
        if (const auto* character = dynamic_cast<const CharNode*>(&expression)) {

            // Получаем тип символьной константы
            TypeInfo type{VarType::CHAR, {}};

            // Создаём временный объект для результата
            auto result = create_temporary(type, function, temp_counter);

            // Создаём IR-константу
            auto constant = std::make_shared<IRConstant>(
                type,
                IRConstantValue{character->get_value()}
            );

            // Создаём операцию CONST
            auto operation = std::make_shared<IROperation>(
                IROperationKind::CONST,
                std::vector<IRValue>{constant, result}
            );

            // Проверяем операцию
            operation->validate();

            // Добавляем операцию в функцию
            function.add_operation(std::move(operation));

            return result;
        }


    // Логический литерал
        if (const auto* boolean = dynamic_cast<const BoolNode*>(&expression)) {

            // Получаем тип логической константы
            TypeInfo type{VarType::BOOL, {}};

            // Создаём временный объект для результата
            auto result = create_temporary(type, function, temp_counter);

            // Создаём IR-константу
            auto constant = std::make_shared<IRConstant>(
                type,
                IRConstantValue{boolean->get_value()}
            );

            // Создаём операцию CONST
            auto operation = std::make_shared<IROperation>(
                IROperationKind::CONST,
                std::vector<IRValue>{constant, result}
            );

            // Проверяем операцию
            operation->validate();

            // Добавляем операцию в функцию
            function.add_operation(std::move(operation));

            return result;
        }

    // Унарная операция
        if (const auto* unary = dynamic_cast<const UnaryOpNode*>(&expression)) {

            const ASTNode* operand_expression = unary->get_operand();

            if (!operand_expression) {
                throw std::runtime_error("Unary operation has no operand!");
            }

            auto operand = translate_expression(*operand_expression, function, variables, function_signatures, temp_counter);

            if (operand->get_type().base_type != VarType::I32 ||
                !operand->get_type().modifiers.empty()) {
                throw std::runtime_error("Unary operation requires i32!");
            }

            if (unary->get_operation() == UnaryOp::PLUS) {
                return operand;
            }

            TypeInfo type{VarType::I32, {}};

            auto zero = create_temporary(type, function, temp_counter);

            auto constant = std::make_shared<IRConstant>(
                type,
                IRConstantValue{int32_t(0)}
            );

            auto const_operation = std::make_shared<IROperation>(
                IROperationKind::CONST,
                std::vector<IRValue>{constant, zero}
            );

            const_operation->validate();
            function.add_operation(std::move(const_operation));

            auto result = create_temporary(type, function, temp_counter);

            auto operation = std::make_shared<IROperation>(
                IROperationKind::SUB,
                std::vector<IRValue>{zero, operand, result}
            );

            operation->validate();
            function.add_operation(std::move(operation));

            return result;
        }


    // Строковый литерал
        if (const auto* string = dynamic_cast<const StringNode*>(&expression)) {
            return translate_string_literal(string->get_value(), function, temp_counter);
        }

        if (const auto* string = dynamic_cast<const StringLiteralNode*>(&expression)) {
            return translate_string_literal(string->get_value(), function, temp_counter);
        }


    // Доступ к элементу массива
        if (const auto* array_access = dynamic_cast<const ArrayAccessNode*>(&expression)) {

            auto pointer = translate_array_element_address(*array_access, function, variables, function_signatures, temp_counter);

            TypeInfo result_type = pointer->get_type();

            if (result_type.modifiers.empty() ||
                result_type.modifiers.front() != TypeModifier::POINTER) {
                throw std::runtime_error("Invalid array element pointer!");
            }

            result_type.modifiers.erase(result_type.modifiers.begin());

            auto result = create_temporary(result_type, function, temp_counter);

            auto operation = std::make_shared<IROperation>(
                IROperationKind::LOAD,
                std::vector<IRValue>{pointer, result}
            );

            operation->validate();
            function.add_operation(std::move(operation));

            return result;
        }


    // Вызов функции
        if (const auto* call = dynamic_cast<const FuncCallNode*>(&expression)) {

            return translate_function_call(*call, function, variables, function_signatures, temp_counter, true);
        }

        throw std::runtime_error("Unsupported AST expression!");
}


// Преобразование инструкции AST в операции IR
    void translate_statement(const ASTNode& statement, IRFunction& function, VariableScopes& variables, const FunctionSignatures& function_signatures, size_t& temp_counter, size_t& label_counter) const {

    // Блок инструкций { }
        if (const auto* block = dynamic_cast<const BlockNode*>(&statement)) {

            // Создаём новую область видимости для вложенного блока
            variables.emplace_back();

            // Последовательно обрабатываем все инструкции внутри блока
            for (const auto& child : block->get_statements()) {

                // Проверяем, что дочерний узел существует
                if (!child) {
                    throw std::runtime_error("Block contains a null statement!");
                }

                // Рекурсивно преобразуем текущую инструкцию в операции IR
                translate_statement(*child, function, variables, function_signatures, temp_counter, label_counter);
            }

            // Удаляем область видимости после завершения блока
            variables.pop_back();

            return;
        }


    // Вызов функции как отдельная инструкция
        if (const auto* call = dynamic_cast<const FuncCallNode*>(&statement)) {

            translate_function_call(*call, function, variables, function_signatures, temp_counter, false);

            return;
        }


    // Объявление переменной
        if (const auto* declaration = dynamic_cast<const VarDeclNode*>(&statement)) {

            // Получаем имя и тип объявляемой переменной
            const std::string& name = declaration->get_name();
            const TypeInfo& type = declaration->get_type();

            // Проверяем, что переменная ещё не объявлена в текущей области видимости
            if (variables.back().count(name)) {
                throw std::runtime_error("Variable already declared!");
            }

            // Получаем выражение инициализации переменной
            // Например: i32 a = 10 — выражением инициализации будет число 10
            const ASTNode* expression = declaration->get_expression();

            // Здесь будем хранить IR-объект с начальным значением переменной
            std::shared_ptr<IRObject> initial_value;

            // Если переменная объявлена с начальным значением
            if (expression) {

                // Преобразуем выражение инициализации в операции IR
                initial_value = translate_expression(*expression, function, variables, function_signatures, temp_counter);
            }

            // Создаём IR-объект для объявленной переменной
            auto variable = std::make_shared<IRObject>(IRObjectKind::VARIABLE, type, name);

            // Добавляем переменную в общий список локальных объектов функции
            function.add_object(variable);

            // Добавляем переменную в текущую область видимости
            variables.back().emplace(name, variable);

            // Если у переменной есть начальное значение, записываем его
            if (initial_value) {

                // Создаём операцию присваивания начального значения переменной
                // Например: ASSIGN t1, a
                auto operation = std::make_shared<IROperation>(
                    IROperationKind::ASSIGN,
                    std::vector<IRValue>{initial_value, variable}
                );

                // Проверяем корректность созданной операции
                operation->validate();

                // Добавляем операцию в последовательность операций функции
                function.add_operation(std::move(operation));
            }

            return;
        }


    // Присваивание = или +=
        if (const auto* assignment = dynamic_cast<const AssignNode*>(&statement)) {

            // Получаем левую часть присваивания
            // Например, для a = 10 левой частью будет переменная a
            const ASTNode* target_expression = assignment->get_target();

            if (!target_expression || !assignment->get_value()) {
                throw std::runtime_error("Invalid assignment!");
            }

            // Если левая часть — элемент массива
            if (const auto* target_array = dynamic_cast<const ArrayAccessNode*>(target_expression)) {

                auto target_pointer = translate_array_element_address(*target_array, function, variables, function_signatures, temp_counter);

                TypeInfo target_type = target_pointer->get_type();

                if (target_type.modifiers.empty() ||
                    target_type.modifiers.front() != TypeModifier::POINTER) {
                    throw std::runtime_error("Invalid assignment target!");
                }

                target_type.modifiers.erase(target_type.modifiers.begin());

                auto value = translate_expression(*assignment->get_value(), function, variables, function_signatures, temp_counter);

                if (!same_type(value->get_type(), target_type)) {
                    throw std::runtime_error("Assignment type mismatch!");
                }

                if (assignment->is_add_assign()) {

                    if (target_type.base_type != VarType::I32 ||
                        !target_type.modifiers.empty()) {
                        throw std::runtime_error("+= requires i32!");
                    }

                    auto current_value = create_temporary(target_type, function, temp_counter);

                    auto load_operation = std::make_shared<IROperation>(
                        IROperationKind::LOAD,
                        std::vector<IRValue>{target_pointer, current_value}
                    );

                    load_operation->validate();
                    function.add_operation(std::move(load_operation));

                    auto result = create_temporary(target_type, function, temp_counter);

                    auto add_operation = std::make_shared<IROperation>(
                        IROperationKind::ADD,
                        std::vector<IRValue>{current_value, value, result}
                    );

                    add_operation->validate();
                    function.add_operation(std::move(add_operation));

                    auto store_operation = std::make_shared<IROperation>(
                        IROperationKind::STORE,
                        std::vector<IRValue>{target_pointer, result}
                    );

                    store_operation->validate();
                    function.add_operation(std::move(store_operation));
                }
                else {

                    auto store_operation = std::make_shared<IROperation>(
                        IROperationKind::STORE,
                        std::vector<IRValue>{target_pointer, value}
                    );

                    store_operation->validate();
                    function.add_operation(std::move(store_operation));
                }

                return;
            }

            // Проверяем, что левая часть является именем обычной переменной
            const auto* target_name = dynamic_cast<const NameNode*>(target_expression);

            if (!target_name) {
                throw std::runtime_error("Unsupported assignment target!");
            }

            // Находим IR-объект переменной, которой присваиваем значение
            auto target = find_variable(target_name->get_name(), variables);

            // Получаем и преобразуем правую часть присваивания
            // Например, для a = b + 5 сначала создаются операции вычисления b + 5
            auto value = translate_expression(*assignment->get_value(), function, variables, function_signatures, temp_counter);

            // Проверяем, используется ли сокращённое присваивание +=
            if (assignment->is_add_assign()) {

                // Создаём временный объект для хранения результата сложения
                // Например, для a += 5 результат сначала попадёт во временную переменную t1
                auto result = create_temporary(target->get_type(), function, temp_counter);

                // Создаём операцию сложения текущего значения переменной и нового значения
                // Например: ADD a, t1, t2
                auto add_operation = std::make_shared<IROperation>(
                    IROperationKind::ADD,
                    std::vector<IRValue>{target, value, result}
                );

                // Проверяем корректность операции сложения
                add_operation->validate();

                // Добавляем сложение в последовательность операций функции
                function.add_operation(std::move(add_operation));

                // Создаём операцию записи результата обратно в исходную переменную
                // Например: ASSIGN t2, a
                auto assign_operation = std::make_shared<IROperation>(
                    IROperationKind::ASSIGN,
                    std::vector<IRValue>{result, target}
                );

                // Проверяем корректность присваивания
                assign_operation->validate();

                // Добавляем присваивание в последовательность операций функции
                function.add_operation(std::move(assign_operation));
            }
            else {

                // Обычное присваивание без дополнительных вычислений
                // Например: ASSIGN t1, a
                auto operation = std::make_shared<IROperation>(
                    IROperationKind::ASSIGN,
                    std::vector<IRValue>{value, target}
                );

                // Проверяем корректность операции
                operation->validate();

                // Добавляем операцию в последовательность операций функции
                function.add_operation(std::move(operation));
            }

            return;
        }


    // Возврат из функции
        if (const auto* return_node = dynamic_cast<const ReturnNode*>(&statement)) {

            // Получаем выражение, которое необходимо вернуть
            const ASTNode* expression = return_node->get_expression();

            // Проверяем, есть ли возвращаемое значение
            // Например: return; — функция завершается без возвращаемого значения
            if (!expression) {

                // Проверяем, что функция действительно возвращает VOID
                const TypeInfo& return_type = function.get_return_type();

                if (return_type.base_type != VarType::VOID ||
                    !return_type.modifiers.empty()) {
                    throw std::runtime_error("Non-void function must return a value!");
                }

                // Создаём операцию RETURN без аргументов
                auto operation = std::make_shared<IROperation>(IROperationKind::RETURN, std::vector<IRValue>{});

                // Проверяем корректность операции
                operation->validate();

                // Добавляем RETURN в последовательность операций функции
                function.add_operation(std::move(operation));

                return;
            }

            // Преобразуем возвращаемое выражение в операции IR
            // Например: return a + b — сначала вычисляем a + b
            auto value = translate_expression(*expression, function, variables, function_signatures, temp_counter);

            // Проверяем соответствие возвращаемого значения типу функции
            if (!same_type(value->get_type(), function.get_return_type())) {
                throw std::runtime_error("Return type mismatch!");
            }

            // Создаём операцию возврата полученного значения
            auto operation = std::make_shared<IROperation>(
                IROperationKind::RETURN,
                std::vector<IRValue>{value}
            );

            // Проверяем корректность операции
            operation->validate();

            // Добавляем RETURN в последовательность операций функции
            function.add_operation(std::move(operation));

            return;
        }

    // Цикл while
        if (const auto* while_node = dynamic_cast<const WhileNode*>(&statement)) {

            // Получаем условие и тело цикла
            const ASTNode* condition_expression = while_node->get_condition();
            const ASTNode* body = while_node->get_body();

            // Проверяем, что оба узла существуют
            if (!condition_expression || !body) {
                throw std::runtime_error("Invalid while statement!");
            }

            // Создаём три метки для организации цикла
            auto condition_label = create_label(label_counter);
            auto body_label = create_label(label_counter);
            auto end_label = create_label(label_counter);

        // Проверка условия цикла

            // Создаём метку начала проверки условия
            auto condition_operation = std::make_shared<IROperation>(IROperationKind::LABEL, std::vector<IRValue>{condition_label});

            condition_operation->validate();
            function.add_operation(std::move(condition_operation));

            // Преобразуем условие цикла в операции IR (while (a < 10))
            auto condition = translate_expression(*condition_expression, function, variables, function_signatures, temp_counter);

            // Создаём условный переход
            auto branch_operation = std::make_shared<IROperation>(IROperationKind::BRANCH, std::vector<IRValue>{condition, body_label, end_label});

            branch_operation->validate();
            function.add_operation(std::move(branch_operation));


        // Тело цикла

            // Создаём метку начала тела цикла
            auto body_operation = std::make_shared<IROperation>(IROperationKind::LABEL, std::vector<IRValue>{body_label});

            body_operation->validate();
            function.add_operation(std::move(body_operation));

            // Преобразуем инструкции внутри тела цикла
            translate_statement(*body, function, variables, function_signatures, temp_counter, label_counter);


        // Возврат к проверке условия

            // После выполнения тела возвращаемся к проверке условия
            auto jump_operation = std::make_shared<IROperation>(IROperationKind::JUMP, std::vector<IRValue>{condition_label});

            jump_operation->validate();
            function.add_operation(std::move(jump_operation));


        // Выход из цикла

            // Создаём метку, на которую переходим при ложном условии
            auto end_operation = std::make_shared<IROperation>(IROperationKind::LABEL, std::vector<IRValue>{end_label});

            end_operation->validate();
            function.add_operation(std::move(end_operation));

            return;
        }

    // Условный оператор if-elif-else
        if (const auto* if_node = dynamic_cast<const IfNode*>(&statement)) {

            // Получаем все ветки условий
            const auto& branches = if_node->get_branches();

            // Получаем тело else, если оно существует
            const ASTNode* else_body = if_node->get_else_body();

            if (branches.empty()) {
                throw std::runtime_error("If statement has no branches!");
            }

            // Проверяем, завершаются ли все ветки возвратом из функции
            bool all_paths_return = (else_body != nullptr);

            for (const auto& branch : branches) {

                if (!branch.condition || !branch.body) {
                    throw std::runtime_error("Invalid if branch!");
                }

                if (!statement_always_returns(*branch.body)) {
                    all_paths_return = false;
                }
            }

            if (else_body && !statement_always_returns(*else_body)) {
                all_paths_return = false;
            }

            // Общая метка выхода нужна только если после if возможно продолжение выполнения
            std::shared_ptr<IRLabel> end_label;

            if (!all_paths_return) {
                end_label = create_label(label_counter);
            }

            // Обрабатываем каждую ветку if и elif
            for (size_t i = 0; i < branches.size(); ++i) {

                const auto& current_branch = branches[i];

                // Метка начала тела текущей ветки
                auto then_label = create_label(label_counter);

                // Проверяем, есть ли следующие ветки или else
                bool has_next_branch = (i + 1 < branches.size()) || (else_body != nullptr);

                // Если есть следующая ветка, создаём её метку.
                // Иначе ложное условие сразу ведёт к выходу.
                auto next_label = has_next_branch ? create_label(label_counter) : end_label;


                // Преобразуем условие текущей ветки
                auto condition = translate_expression(*current_branch.condition, function, variables, function_signatures, temp_counter);


                // Создаём условный переход
                auto branch_operation = std::make_shared<IROperation>(
                    IROperationKind::BRANCH,
                    std::vector<IRValue>{condition, then_label, next_label}
                );

                branch_operation->validate();
                function.add_operation(std::move(branch_operation));


                // Создаём метку начала тела текущей ветки
                auto then_operation = std::make_shared<IROperation>(
                    IROperationKind::LABEL,
                    std::vector<IRValue>{then_label}
                );

                then_operation->validate();
                function.add_operation(std::move(then_operation));


                // Преобразуем тело текущей ветки
                translate_statement(*current_branch.body, function, variables, function_signatures, temp_counter, label_counter);


                // Если ветка не завершается возвратом, переходим к общему выходу
                if (!statement_always_returns(*current_branch.body)) {

                    auto jump_operation = std::make_shared<IROperation>(
                        IROperationKind::JUMP,
                        std::vector<IRValue>{end_label}
                    );

                    jump_operation->validate();
                    function.add_operation(std::move(jump_operation));
                }


                // Если есть следующая ветка, объявляем её метку
                if (has_next_branch) {

                    auto next_operation = std::make_shared<IROperation>(
                        IROperationKind::LABEL,
                        std::vector<IRValue>{next_label}
                    );

                    next_operation->validate();
                    function.add_operation(std::move(next_operation));
                }
            }


            // Если существует ветка else, преобразуем её тело
            if (else_body) {

                translate_statement(*else_body, function, variables, function_signatures, temp_counter, label_counter);
            }


            // Создаём общую метку выхода, если она необходима
            if (end_label) {

                auto end_operation = std::make_shared<IROperation>(
                    IROperationKind::LABEL,
                    std::vector<IRValue>{end_label}
                );

                end_operation->validate();
                function.add_operation(std::move(end_operation));
            }

            return;
}

        // Если встретился неподдерживаемый тип инструкции, сообщаем об ошибке
        throw std::runtime_error("Unsupported AST statement!");
    }


// Преобразование определения функции из AST в IR
    std::shared_ptr<IRFunction> translate_function(const FuncDefNode& ast_function, const FunctionSignatures& function_signatures) const {

        // Создаём IR-функцию с именем и возвращаемым типом из AST
        auto ir_function = std::make_shared<IRFunction>(
            ast_function.get_name(),
            ast_function.get_return_type()
        );

        // Создаём первую область видимости функции
        // В ней будут находиться параметры функции
        VariableScopes variables;
        variables.emplace_back();

        // Переносим параметры функции из AST в IR
        for (const FuncParam& parameter : ast_function.get_parameters()) {

            // Проверяем, что имя параметра ещё не занято
            if (variables.back().count(parameter.name)) {
                throw std::runtime_error("Duplicate function parameter!");
            }

            // Создаём IR-объект параметра
            auto ir_parameter = std::make_shared<IRObject>(
                IRObjectKind::VARIABLE,
                parameter.type,
                parameter.name
            );

            // Добавляем параметр в IR-функцию
            // Он также автоматически попадёт в список локальных объектов
            ir_function->add_parameter(ir_parameter);

            // Сохраняем соответствие имени параметра и его IR-объекта
            variables.back().emplace(parameter.name, ir_parameter);
        }

        // Получаем тело функции из AST
        const ASTNode* body = ast_function.get_body();

        // Проверяем, что тело функции существует
        if (!body) {
            throw std::runtime_error("Function body is null!");
        }

        // Начальный номер временного объекта
        size_t temp_counter = 1;

        // Начальный номер метки
        size_t label_counter = 1;

        // Преобразуем все инструкции тела функции в операции IR
        translate_statement(*body, *ir_function, variables, function_signatures, temp_counter, label_counter);
        // Возвращаем готовую IR-функцию
        return ir_function;
    }


public:

    // Преобразование всей программы из AST в IR
    IRTranslationUnit generate(const RootNode& ast_root) const {

        // Собираем информацию обо всех функциях программы
        FunctionSignatures function_signatures;

        for (const auto& ast_function : ast_root.get_functions()) {

            if (!ast_function) {
                throw std::runtime_error("AST contains a null function!");
            }

            const auto* function =
                dynamic_cast<const FuncDefNode*>(ast_function.get());

            if (!function) {
                throw std::runtime_error("Unexpected AST node in RootNode!");
            }

            FunctionSignature signature;

            signature.return_type = function->get_return_type();

            for (const FuncParam& parameter : function->get_parameters()) {
                signature.parameter_types.push_back(parameter.type);
            }

            if (!function_signatures.emplace(function->get_name(), std::move(signature)).second) {
                throw std::runtime_error("Duplicate function name!");
            }
        }

        // Создаём пустую единицу трансляции
        IRTranslationUnit translation_unit;

        // Проходим по всем узлам функций в корне AST
        for (const auto& ast_function : ast_root.get_functions()) {

            // Проверяем, что узел существует
            if (!ast_function) {
                throw std::runtime_error("AST contains a null function!");
            }

            // Проверяем, что узел является определением функции
            const auto* function =
                dynamic_cast<const FuncDefNode*>(ast_function.get());

            if (!function) {
                throw std::runtime_error("Unexpected AST node in RootNode!");
            }

            // Преобразуем функцию AST в IR-функцию
            auto ir_function = translate_function(*function, function_signatures);

            // Проверяем правильность порядка операций
            ir_function->validate_operation_order(
                translation_unit.get_global_objects()
            );

            // Добавляем готовую функцию в единицу трансляции
            translation_unit.add_function(std::move(ir_function));
        }

        // Возвращаем готовое промежуточное представление программы
        return translation_unit;
    }

};