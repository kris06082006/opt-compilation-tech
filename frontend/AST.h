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
    BOOL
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

// Набор операторов: бинарные арифметические, побитовые, сравнения
enum class BinaryOp {
    ADD, SUB, MUL, DIV,          // Арифметика (+, -, *, /)
    BIT_AND, BIT_OR, BIT_XOR,    // Побитовые (&, |, ^)
    EQ, NEQ, LT, GT, LEQ, GEQ    // Сравнение (==, !=, <, >, <=, >=)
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
};

// Символьный литерал
class CharNode : public ASTNode {
private:
    char _value; // Значение символа
public:
    CharNode(char value) : _value(value) {}
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "Char('" << _value << "')\n";
    }
};

// Логический литерал
class BoolNode : public ASTNode {
private:
    bool _value; // Булево значение (true/false)
public:
    BoolNode(bool value) : _value(value) {}
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "Bool(" << (_value ? "true" : "false") << ")\n";
    }
};

// Строковый литерал
class StringNode : public ASTNode {
private:
    std::string _value; // Строковое значение
public:
    StringNode(const std::string& value) : _value(value) {}
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "String(\"" << _value << "\")\n";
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
};

class StringLiteralNode : public ASTNode {
    std::string value;
public:
    StringLiteralNode(const std::string& val) : value(val) {}
    
    void print_tree(int level = 0) const override {
        print_spaces(level);
        std::cout << "StringLiteral: \"" << value << "\"\n";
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
    void print_tree(int level = 0) const override {
        print_spaces(level);
        std::cout << "ArrayAccess:\n";
        _array_expression->print_tree(level + 1);
        _index_expression->print_tree(level + 1);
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
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "FuncCall(" << _function_name << ")\n";
        for (const auto& argument : _arguments) argument->print_tree(level + 1);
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
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << "Block:\n";
        for (const auto& statement : _statements) statement->print_tree(level + 1);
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
    void print_tree(int level = 0) const override {
        print_spaces(level); 
        std::cout << (_is_add_assign ? "AddAssign (+=):\n" : "Assign (=):\n");
        print_spaces(level + 1); std::cout << "Target:\n";
        _target->print_tree(level + 2);
        print_spaces(level + 1); std::cout << "Value:\n";
        _value->print_tree(level + 2);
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
    
    void print_tree(int level = 0) const override {
        std::cout << "ProgramAST Root:\n";
        
        for (const auto& function : _functions) {
            function->print_tree(level + 1);
        }
    }
};