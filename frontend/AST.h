#pragma once

#include <iostream>
#include <string>
#include <map>
#include <vector>
#include <stdexcept>
#include <memory>

class ASTNode;

// Фундаментальные типы: целочисленные, bool, char
enum class VarType {
    I32, 
    CHAR,
    BOOL,
    VOID
};

// Сложные типы: массивы с элементами любого типа, указатели
enum class TypeModifier {
    POINTER, // Указатель (ptr$)
    ARRAY    // Массив ([])
};

// Информация о типе переменной или возвращаемом значении
struct TypeInfo {
    VarType base_type;                   // Базовый тип данных (i32, char, bool)
    std::vector<TypeModifier> modifiers; // Хранит всю цепочку модификаторов: ptr$, ptr$, []

    bool is_function = false; 
    std::vector<TypeInfo> param_types;

    std::string to_string() const {
        std::string res = "";
        for (auto mod : modifiers) {
            if (mod == TypeModifier::POINTER) {
                res += "ptr$ ";
            }
        }

        if (base_type == VarType::I32) { res += "i32"; }
        if (base_type == VarType::CHAR) { res += "char"; }
        if (base_type == VarType::BOOL) { res += "bool"; }

        for (auto mod : modifiers) {
            if (mod == TypeModifier::ARRAY) {
                res += "[]";
            }
        }
        return res;
    }
};

// Таблица символов
class SymbolTable {
private:
    std::vector<std::map<std::string, TypeInfo>> scopes;

public:
    SymbolTable() {
        enter_scope();
    }

    void enter_scope() {
        scopes.push_back({});
    }

    void exit_scope() {
        if (scopes.size() > 1) {  // проверка от удаления глобальной области видимости 
            scopes.pop_back();
        }
    }

    void declare_variable(const std::string& name, TypeInfo type) {
        if (scopes.back().count(name)) {
            throw std::runtime_error("Semantic Error: Variable '" + name + "' is already declared in this scope!");
        }
        scopes.back()[name] = type;
    }

    TypeInfo get_type(const std::string& name) {
        for (auto it = scopes.rbegin(); it != scopes.rend(); it++) {
            if (it->count(name)) {
                return it->at(name);
            }
        }
        throw std::runtime_error("Semantic Error: Use of undeclared variable or function '" + name + "'");

    }
};

// Набор операторов: бинарные арифметические, побитовые, сравнения
enum class BinaryOp {
    ADD, SUB, MUL, DIV,          // Арифметика (+, -, *, /)
    BIT_AND, BIT_OR, BIT_XOR,    // Побитовые (&, |, ^)
    EQ, NEQ, LT, GT, LEQ, GEQ    // Сравнение (==, !=, <, >, <=, >=)
};

// Унарныу операторы: 
enum class UnaryOp {
    MINUS, // (-)
    PLUS   // (+)
};

inline std::string op_to_string(BinaryOp op) {
    switch (op) {
        case BinaryOp::ADD: return "+"; 
        case BinaryOp::SUB: return "-";
        case BinaryOp::MUL: return "*"; 
        case BinaryOp::DIV: return "/";
        case BinaryOp::BIT_AND: return "&"; 
        case BinaryOp::BIT_OR: return "|"; 
        case BinaryOp::BIT_XOR: return "^";
        case BinaryOp::EQ: return "=="; 
        case BinaryOp::NEQ: return "!=";
        case BinaryOp::LT: return "<"; 
        case BinaryOp::GT: return ">";
        case BinaryOp::LEQ: return "<="; 
        case BinaryOp::GEQ: return ">=";
        default: return "OP";
    }
}

// Базовый класс для всех узлов абстрактного синтаксического дерева
class ASTNode {
protected:
    // Помощник для форматированного вывода дерева (отступы)
    void print_spaces(int level) const {
        for (int i = 0; i < level; i++) {
            std::cout << "  ";
        }
    }
public:
    virtual ~ASTNode() = default;

    // Виртуальный метод для обхода и печати узла
    virtual void print_tree(int level = 0) const = 0;

    // ID узла на основе его адреса в памяти
    size_t id() const { return reinterpret_cast<size_t>(this); }
    
    // Виртуальный метод для формата Graphviz DOT
    virtual void to_dot(std::ostream& out) const = 0;

    // Виртуальный метод для возвращения узлом своего типа 
    virtual TypeInfo check_semantics(SymbolTable& table) const = 0;
};

// Класс для работы унарных операторов
class UnaryOpNode : public ASTNode {
private:
    UnaryOp _operation;
    ASTNode* _operand;
public:
    UnaryOpNode(UnaryOp operation, ASTNode* expr) : _operation(operation), _operand(expr) {}

    // геттер вида унарной операции
    UnaryOp get_operation() const {
        return _operation;
    }

    // геттер выражения, к которому применяется унарная операция
    const ASTNode* get_operand() const {
        return _operand;
    }

    void print_tree(int level = 0) const override {
        print_spaces(level);
        std::cout << "UnaryOp(";
        std::cout << (_operation == UnaryOp::MINUS ? "-" : "+");
        std::cout << ")\n";
        
        if (_operand) {
            _operand->print_tree(level + 1);
        }
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"UnaryOp (" << (_operation == UnaryOp::MINUS ? "-" : "+") << ")\", fillcolor=orange];\n";
        if (_operand) {
            out << "  node_" << id() << " -> node_" << _operand->id() << ";\n";
            _operand->to_dot(out);
        }
    }
    TypeInfo check_semantics(SymbolTable& table) const override {
        return _operand->check_semantics(table);
    }
};

// Числовой литерал
class NumNode : public ASTNode {
private:
    int _value; // Целочисленное значение
public:
    NumNode(int value) : _value(value) {}
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "Num(" << _value << ")\n";
    }

    int get_value() const {
        return _value;
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"Num: " << _value << "\", fillcolor=lightblue];\n";
    }

    TypeInfo check_semantics(SymbolTable& teble) const override {
        return TypeInfo{VarType::I32, {}};
    }
};

// Символьный литерал
class CharNode : public ASTNode {
private:
    char _value; // Значение символа
public:
    CharNode(char value) : _value(value) {}

    // геттер значения
    char get_value() const {
        return _value;
    }
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "Char('" << _value << "')\n";
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"Char: '" << _value << "'\", fillcolor=lightblue];\n";
    }

    TypeInfo check_semantics(SymbolTable& table) const override { 
        return TypeInfo{VarType::CHAR, {}}; 
    }
};

// Логический литерал
class BoolNode : public ASTNode {
private:
    bool _value; // Булево значение (true/false)
public:
    BoolNode(bool value) : _value(value) {}

    // Геттер булевого значения 
    bool get_value() const {
        return _value;
    }

    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "Bool(" << (_value ? "true" : "false") << ")\n";
    }
    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"Bool: " << (_value ? "true" : "false") << "\", fillcolor=lightblue];\n";
    }

    TypeInfo check_semantics(SymbolTable& table) const override { 
        return TypeInfo{VarType::BOOL, {}}; 
    }
};

// Строковый литерал
class StringNode : public ASTNode {
private:
    std::string _value; // Строковое значение
public:
    StringNode(const std::string& value) : _value(value) {}

    // Геттер значения строкового литерала
    const std::string& get_value() const {
        return _value;
    }

    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "String(\"" << _value << "\")\n";
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"String: \\\"" << _value << "\\\"\", fillcolor=lightblue];\n";
    }

    TypeInfo check_semantics(SymbolTable& table) const override { 
        return TypeInfo{VarType::CHAR, {TypeModifier::ARRAY}}; 
    }
};

// Идентификатор (имя переменной или функции)
class NameNode : public ASTNode {
private:
    std::string _name; // Текст идентификатора
public:
    NameNode(const std::string& name) : _name(name) {}
    const std::string& get_name() const { return _name; }
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "Name(" << _name << ")\n"; 
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"Name: " << _name << "\", fillcolor=lightblue];\n";
    }

    TypeInfo check_semantics(SymbolTable& table) const override {
        return table.get_type(_name); 
    }
};

class StringLiteralNode : public ASTNode {
    std::string value;
public:
    StringLiteralNode(const std::string& val) : value(val) {}

    // Возвращаем значение строкового литерала
    const std::string& get_value() const {
        return value;
    }
    
    void print_tree(int level = 0) const override {
        print_spaces(level);
        std::cout << "StringLiteral: \"" << value << "\"\n";
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"StringLiteral: \\\"" << value << "\\\"\", fillcolor=lightblue];\n";
    }
    TypeInfo check_semantics(SymbolTable& table) const override { 
        return TypeInfo{VarType::CHAR, {TypeModifier::ARRAY}}; 
    }
};

// Доступ к элементу массива (argv[i])
class ArrayAccessNode : public ASTNode {
private:
    std::unique_ptr<ASTNode> _array_expression; // Выражение, к которому применяется индексация (массив)
    std::unique_ptr<ASTNode> _index_expression; // Индекс элемента массива
public:
    ArrayAccessNode(ASTNode* array_expression, ASTNode* index_expression) 
        : _array_expression(array_expression), _index_expression(index_expression) {}
        
    // Геттер выражения массива
    const ASTNode* get_array_expression() const {
        return _array_expression.get();
    }

    // Геттер выражения индекса
    const ASTNode* get_index_expression() const {
        return _index_expression.get();
    }

    void print_tree(int level = 0) const override {
        print_spaces(level);
        std::cout << "ArrayAccess:\n";
        _array_expression->print_tree(level + 1);
        _index_expression->print_tree(level + 1);
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"ArrayAccess\"];\n";
        if (_array_expression) {
            out << "  node_" << id() << " -> node_" << _array_expression->id() << " [label=\"array\"];\n";
            _array_expression->to_dot(out);
        }
        if (_index_expression) {
            out << "  node_" << id() << " -> node_" << _index_expression->id() << " [label=\"index\"];\n";
            _index_expression->to_dot(out);
        }
    }

    TypeInfo check_semantics(SymbolTable& table) const override {
        TypeInfo array_type = _array_expression->check_semantics(table);
        TypeInfo index_type = _index_expression->check_semantics(table);

        if (index_type.base_type != VarType::I32) {
            throw std::runtime_error("Semantic Error: Array index must be an integer (i32)!");
        }
        if (array_type.modifiers.empty()) {
            throw std::runtime_error("Semantic Error: Trying to index a non-array variable!");
        }
        
        // Убираем один модификатор массива/указателя, возвращая базовый тип (например, из i32[] получаем i32)
        array_type.modifiers.pop_back();
        return array_type;
    }
};

// Бинарная операция (i < argc, a + b)
class BinaryOpNode : public ASTNode {
private:
    BinaryOp _operation;                        // Тип операции
    std::unique_ptr<ASTNode> _left_expression;  // Левый операнд
    std::unique_ptr<ASTNode> _right_expression; // Правый операнд
public:
    BinaryOpNode(BinaryOp operation, ASTNode* left_expression, ASTNode* right_expression) 
        : _operation(operation), _left_expression(left_expression), _right_expression(right_expression) {}
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "BinaryOp(" << op_to_string(_operation) << "):\n";
        _left_expression->print_tree(level + 1);
        _right_expression->print_tree(level + 1);
    }

    BinaryOp get_operation() const {
        return _operation;
    }

    const ASTNode* get_left_expression() const {
        return _left_expression.get();
    }

    const ASTNode* get_right_expression() const {
        return _right_expression.get();
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"BinaryOp (" << op_to_string(_operation) << ")\", fillcolor=orange];\n";
        if (_left_expression) {
            out << "  node_" << id() << " -> node_" << _left_expression->id() << " [label=\"L\"];\n";
            _left_expression->to_dot(out);
        }
        if (_right_expression) {
            out << "  node_" << id() << " -> node_" << _right_expression->id() << " [label=\"R\"];\n";
            _right_expression->to_dot(out);
        }
    }

    TypeInfo check_semantics(SymbolTable& table) const override {
        TypeInfo left_type = _left_expression->check_semantics(table);
        TypeInfo right_type = _right_expression->check_semantics(table);

        if (left_type.base_type != right_type.base_type) {
            throw std::runtime_error("Semantic Error: Type mismatch in binary operation!");
        }

        if (_operation == BinaryOp::LT || _operation == BinaryOp::GT || 
            _operation == BinaryOp::LEQ || _operation == BinaryOp::GEQ ||
            _operation == BinaryOp::EQ || _operation == BinaryOp::NEQ) {
            return TypeInfo{VarType::BOOL, {}};
        }
        return left_type; 
    }
};

// Вызов функции (printi(i))
class FuncCallNode : public ASTNode {
private:
    std::string _function_name;                       // Имя вызываемой функции
    std::vector<std::unique_ptr<ASTNode>> _arguments; // Список передаваемых аргументов
public:
    FuncCallNode(const std::string& function_name, std::vector<ASTNode*> arguments) 
        : _function_name(function_name) {
        for (auto argument : arguments) {
            _arguments.push_back(std::unique_ptr<ASTNode>(argument));
        }
    }

    // Геттер имени вызываемой функции
    const std::string& get_function_name() const {
        return _function_name;
    }

    // Геттер аргументов функции
    const std::vector<std::unique_ptr<ASTNode>>& get_arguments() const {
        return _arguments;
    }

    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "FuncCall(" << _function_name << ")\n";
        for (const auto& argument : _arguments) argument->print_tree(level + 1);
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"FuncCall: " << _function_name << "()\"];\n";
        int arg_idx = 0;
        for (const auto& argument : _arguments) {
            out << "  node_" << id() << " -> node_" << argument->id() << " [label=\"arg" << arg_idx++ << "\"];\n";
            argument->to_dot(out);
        }
    }

    TypeInfo check_semantics(SymbolTable& table) const override {
        TypeInfo func_info = table.get_type(_function_name);
        if (!func_info.is_function) throw std::runtime_error("Semantic Error: '" + _function_name + "' is not a function!");
        if (_arguments.size() != func_info.param_types.size()) throw std::runtime_error("Semantic Error: Incorrect argument count for '" + _function_name + "'!");

        for (size_t i = 0; i < _arguments.size(); ++i) {
            TypeInfo passed = _arguments[i]->check_semantics(table);
            TypeInfo expected = func_info.param_types[i];
            if (passed.base_type != expected.base_type) throw std::runtime_error("Semantic Error: Argument type mismatch!");
        }

        func_info.is_function = false; 
        func_info.param_types.clear();
        return func_info;
    }
};

// Блок кода в фигурных скобках { }
class BlockNode : public ASTNode {
private:
    std::vector<std::unique_ptr<ASTNode>> _statements; // Набор инструкций внутри блока
public:
    void add_statement(ASTNode* statement) {
        if (statement) _statements.push_back(std::unique_ptr<ASTNode>(statement));
    }

    const std::vector<std::unique_ptr<ASTNode>>& get_statements() const {
        return _statements;
    }

    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "Block:\n";
        for (const auto& statement : _statements) statement->print_tree(level + 1);
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"Block {}\"];\n";
        for (const auto& statement : _statements) {
            out << "  node_" << id() << " -> node_" << statement->id() << ";\n";
            statement->to_dot(out);
        }
    }

    TypeInfo check_semantics(SymbolTable& table) const override {
        table.enter_scope(); 
        for (const auto& statement : _statements) statement->check_semantics(table);
        table.exit_scope();
        return TypeInfo{VarType::VOID, {}};
    }
};

// Объявление переменной (i32 i = 0)
class VarDeclNode : public ASTNode {
private:
    TypeInfo _type;                       // Тип объявляемой переменной
    std::string _name;                    // Имя переменной
    std::unique_ptr<ASTNode> _expression; // Выражение (может быть nullptr)
public:
    VarDeclNode(TypeInfo type, const std::string& name, ASTNode* expression = nullptr)
        : _type(type), _name(name), _expression(expression) {}
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "VarDecl(" << _type.to_string() << " " << _name << ")\n";
        if (_expression) _expression->print_tree(level + 1);
    }

    // Возвращаем тип объявляемой переменной
    const TypeInfo& get_type() const {
        return _type;
    }

    // Возвращаем имя объявляемой переменной
    const std::string& get_name() const {
        return _name;
    }

    // Возвращаем выражение инициализации
    const ASTNode* get_expression() const {
        return _expression.get();
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"VarDecl\\n" << _type.to_string() << " " << _name << "\"];\n";
        if (_expression) {
            out << "  node_" << id() << " -> node_" << _expression->id() << " [label=\"init\"];\n";
            _expression->to_dot(out);
        }
    }

    TypeInfo check_semantics(SymbolTable& table) const override {
        if (_expression) {
            TypeInfo expr_type = _expression->check_semantics(table);
            if (expr_type.base_type != _type.base_type) throw std::runtime_error("Semantic Error: Initialization type mismatch for '" + _name + "'!");
        }
        table.declare_variable(_name, _type);
        return TypeInfo{VarType::VOID, {}};
    }
};

// Присваивание: i = 0 или i += 1
class AssignNode : public ASTNode { 
private:
    std::unique_ptr<ASTNode> _target;  // Целевой узел для записи (переменная или элемент массива)
    std::unique_ptr<ASTNode> _value;   // Присваиваемое значение
    bool _is_add_assign;               // Флаг операции: true для '+=', false для '='
public:
    AssignNode(ASTNode* target, ASTNode* value, bool add_assign = false)
        : _target(target), _value(value), _is_add_assign(add_assign) {}

    // Возвращаем объект, которому присваиваем значение
    const ASTNode* get_target() const {
        return _target.get();
    }

    // Возвращаем выражение, значение которого присваиваем
    const ASTNode* get_value() const {
        return _value.get();
    }

    // Проверяем, используется ли сокращённое присваивание +=
    bool is_add_assign() const {
        return _is_add_assign;
    }
    
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << (_is_add_assign ? "AddAssign (+=):\n" : "Assign (=):\n");
        print_spaces(level + 1); std::cout << "Target:\n";
        _target->print_tree(level + 2);
        print_spaces(level + 1); std::cout << "Value:\n";
        _value->print_tree(level + 2);
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"" << (_is_add_assign ? "AddAssign (+=)" : "Assign (=)") << "\"];\n";
        if (_target) {
            out << "  node_" << id() << " -> node_" << _target->id() << " [label=\"target\"];\n";
            _target->to_dot(out);
        }
        if (_value) {
            out << "  node_" << id() << " -> node_" << _value->id() << " [label=\"value\"];\n";
            _value->to_dot(out);
        }
    }

    TypeInfo check_semantics(SymbolTable& table) const override {
        TypeInfo target_type = _target->check_semantics(table);
        TypeInfo value_type = _value->check_semantics(table);
        if (target_type.base_type != value_type.base_type) throw std::runtime_error("Semantic Error: Assign type mismatch!");
        return TypeInfo{VarType::VOID, {}};
    }
}; 

// Возврат из функции (return)
class ReturnNode : public ASTNode {
private:
    std::unique_ptr<ASTNode> _expression; // Возвращаемое выражение (может отсутствовать)
public:
    ReturnNode(ASTNode* expression = nullptr) : _expression(expression) {}
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "Return:\n";
        if (_expression) _expression->print_tree(level + 1);
    }

    const ASTNode* get_expression() const {
        return _expression.get();
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"Return\"];\n";
        if (_expression) {
            out << "  node_" << id() << " -> node_" << _expression->id() << ";\n";
            _expression->to_dot(out);
        }
    }
    TypeInfo check_semantics(SymbolTable& table) const override {
        if (_expression) _expression->check_semantics(table);
        return TypeInfo{VarType::VOID, {}};
    }
};

// Цикл while
class WhileNode : public ASTNode {
private:
    std::unique_ptr<ASTNode> _condition; // Условие цикла
    std::unique_ptr<ASTNode> _body;      // Тело цикла
public:
    WhileNode(ASTNode* condition, ASTNode* body) : _condition(condition), _body(body) {}
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "While:\n";
        print_spaces(level + 1); std::cout << "Condition:\n";
        _condition->print_tree(level + 2);
        print_spaces(level + 1); std::cout << "Body:\n";
        _body->print_tree(level + 2);
    }

    // геттер условия
    const ASTNode* get_condition() const {
        return _condition.get();
    }

    // геттер тела
    const ASTNode* get_body() const {
        return _body.get();
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"While\", fillcolor=lightpink];\n";
        if (_condition) {
            out << "  node_" << id() << " -> node_" << _condition->id() << " [label=\"condition\"];\n";
            _condition->to_dot(out);
        }
        if (_body) {
            out << "  node_" << id() << " -> node_" << _body->id() << " [label=\"body\"];\n";
            _body->to_dot(out);
        }
    }
    TypeInfo check_semantics(SymbolTable& table) const override {
        TypeInfo cond_type = _condition->check_semantics(table);
        if (cond_type.base_type != VarType::BOOL) throw std::runtime_error("Semantic Error: While condition must be bool!");
        _body->check_semantics(table);
        return TypeInfo{VarType::VOID, {}};
    }
};

// Условный оператор if-elif-else
class IfNode : public ASTNode {
public:
    struct Branch {  // Структура для хранения одной ветки (условие и тело)
        std::unique_ptr<ASTNode> condition;
        std::unique_ptr<ASTNode> body;
    };
private:
    std::vector<Branch> _branches;       // Цепочка условий: первый элемент - if, последующие - elif
    std::unique_ptr<ASTNode> _else_body; // Тело ветки else 
public:
    IfNode(ASTNode* first_condition, ASTNode* first_body) {
        add_branch(first_condition, first_body);
    }

    // геттер всех веток
    // Первая ветка соответствует if, следующие - elif
    const std::vector<Branch>& get_branches() const {
        return _branches;
    }

    // Возвращаем тело ветки else
    const ASTNode* get_else_body() const {
        return _else_body.get();
    }


    void add_branch(ASTNode* condition, ASTNode* body) {
        _branches.push_back({std::unique_ptr<ASTNode>(condition), std::unique_ptr<ASTNode>(body)}); 
    }

    void set_else(ASTNode* body) {
        _else_body = std::unique_ptr<ASTNode>(body);
    }

    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "IfChain:\n";
        
        for (size_t i = 0; i < _branches.size(); ++i) {
            print_spaces(level + 1); 
            std::cout << (i == 0 ? "If:\n" : "Elif:\n");
            _branches[i].condition->print_tree(level + 2);
            
            print_spaces(level + 1); 
            std::cout << "Then:\n";
            _branches[i].body->print_tree(level + 2);
        }
        
        if (_else_body) {
            print_spaces(level + 1); 
            std::cout << "Else:\n";
            _else_body->print_tree(level + 2); 
        }
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"IfChain\", fillcolor=lightpink];\n";
        int branch_idx = 0;
        for (const auto& branch : _branches) {
            std::string prefix = (branch_idx == 0) ? "If" : "Elif";
            if (branch.condition) {
                out << "  node_" << id() << " -> node_" << branch.condition->id() << " [label=\"" << prefix << " Cond\"];\n";
                branch.condition->to_dot(out);
            }
            if (branch.body) {
                out << "  node_" << id() << " -> node_" << branch.body->id() << " [label=\"" << prefix << " Body\"];\n";
                branch.body->to_dot(out);
            }
            branch_idx++;
        }
        if (_else_body) {
            out << "  node_" << id() << " -> node_" << _else_body->id() << " [label=\"Else\"];\n";
            _else_body->to_dot(out);
        }
    }

    TypeInfo check_semantics(SymbolTable& table) const override {
        for (const auto& branch : _branches) {
            TypeInfo cond_type = branch.condition->check_semantics(table);
            if (cond_type.base_type != VarType::BOOL) throw std::runtime_error("Semantic Error: If condition must be bool!");
            branch.body->check_semantics(table);
        }
        if (_else_body) _else_body->check_semantics(table);
        return TypeInfo{VarType::VOID, {}};
    }
};

// Параметр функции
struct FuncParam {
    TypeInfo type;    // Тип параметра
    std::string name; // Имя параметра
};

// Определение функции
class FuncDefNode : public ASTNode {
private:
    TypeInfo _return_type;               // Возвращаемый тип функции
    std::string _name;                   // Имя функции
    std::vector<FuncParam> _parameters;  // Список параметров
    std::unique_ptr<ASTNode> _body;      // Тело функции
public:
    FuncDefNode(TypeInfo return_type, const std::string& name, 
                const std::vector<FuncParam>& parameters, ASTNode* body)
        : _return_type(return_type), _name(name), _parameters(parameters), _body(body) {}

    // геттер для возвращаемого типа 
    const TypeInfo& get_return_type() const {
        return _return_type;
    }

    // геттер имени 
    const std::string& get_name() const {
        return _name;
    }

    // геттер списка параметров 
    const std::vector<FuncParam>& get_parameters() const {
        return _parameters;
    }

    // геттер тела
    const ASTNode* get_body() const {
        return _body.get(); // получаем обычный указатель из unique_ptr
    }
    
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "FuncDef(" << _return_type.to_string() << " " << _name << ")\n";
        print_spaces(level + 1); std::cout << "Parameters:\n";
        for (const auto& parameter : _parameters) {
            print_spaces(level + 2); 
            std::cout << parameter.type.to_string() << " " << parameter.name << "\n";
        }
        print_spaces(level + 1); std::cout << "Body:\n";
        _body->print_tree(level + 2);
    }

    void to_dot(std::ostream& out) const override {
        std::string params_str = "";
        for (size_t i = 0; i < _parameters.size(); ++i) {
            params_str += _parameters[i].type.to_string() + " " + _parameters[i].name;
            if (i < _parameters.size() - 1) params_str += ", ";
        }
        
        out << "  node_" << id() << " [label=\"FuncDef\\n" 
            << _return_type.to_string() << " " << _name << "(" << params_str << ")\", fillcolor=lightgreen];\n";
            
        if (_body) {
            out << "  node_" << id() << " -> node_" << _body->id() << " [label=\"body\"];\n";
            _body->to_dot(out);
        }
    }

    TypeInfo check_semantics(SymbolTable& table) const override {
        TypeInfo func_info = _return_type;
        func_info.is_function = true;
        for (const auto& param : _parameters) func_info.param_types.push_back(param.type);
        
        table.declare_variable(_name, func_info); 
        table.enter_scope(); 
        for (const auto& param : _parameters) table.declare_variable(param.name, param.type);
        
        _body->check_semantics(table); 
        table.exit_scope();
        return TypeInfo{VarType::VOID, {}};
    }
};

// Корень дерева 
class RootNode : public ASTNode {
private:
    std::vector<std::unique_ptr<ASTNode>> _functions; // Список всех функций, объявленных в программе
public:
    void add_function(ASTNode* function) {
        if (function) {
            _functions.push_back(std::unique_ptr<ASTNode>(function));
        }
    }

    // геттер списка всех функций программы
    const std::vector<std::unique_ptr<ASTNode>>& get_functions() const {
        return _functions;
    }
    
    void print_tree(int level = 0) const override {
        std::cout << "ProgramAST Root:\n";
        
        for (const auto& function : _functions) {
            function->print_tree(level + 1);
        }
    }

    void to_dot(std::ostream& out) const override {
        out << "  node_" << id() << " [label=\"Root (Program)\", fillcolor=lightgreen];\n";
        for (const auto& function : _functions) {
            out << "  node_" << id() << " -> node_" << function->id() << ";\n";
            function->to_dot(out);
        }
    }

    TypeInfo check_semantics(SymbolTable& table) const override {
        for (auto& f : _functions) f->check_semantics(table);
        return TypeInfo{VarType::VOID, {}};
    }
};