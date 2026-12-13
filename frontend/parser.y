%{
#include <iostream>
#include <string>
#include <vector>
#include "AST.h"

extern int yylex();
extern int yylineno;  //счетчик строк из лексера (при выводе ошибок)   

// Функция для вывода синтаксических ошибок
void yyerror(const char* message) {
    std::cerr << "Syntax error: " << message << std::endl;
    exit(1);
}

RootNode* root = nullptr;
%}

%code requires {
    #include <vector>
    #include "AST.h"

    struct ElifBranch {
        ASTNode* condition;
        ASTNode* body;
    };
}

%union {
    int int_val;                   
    char char_val;                 
    std::string* str_val;          
    
    ASTNode* ast_node;             
    std::vector<ASTNode*>* node_list; 
    
    TypeInfo* type_info;           
    std::vector<TypeModifier>* modifiers; 
    
    FuncParam* func_param;         
    std::vector<FuncParam>* param_list; 
    std::vector<ElifBranch>* elif_list;
}

// Объявление токенов
%token TOKEN_I32 TOKEN_CHAR TOKEN_BOOL TOKEN_PTR
%token TOKEN_IF TOKEN_ELIF TOKEN_ELSE TOKEN_WHILE TOKEN_RETURN TOKEN_TRUE TOKEN_FALSE
%token TOKEN_ADD_ASSIGN TOKEN_EQ TOKEN_NEQ TOKEN_LEQ TOKEN_GEQ
%token TOKEN_PLUS TOKEN_MINUS TOKEN_STAR TOKEN_SLASH TOKEN_ASSIGN
%token TOKEN_LT TOKEN_GT
%token TOKEN_LBRACKET TOKEN_RBRACKET TOKEN_LPAREN TOKEN_RPAREN TOKEN_LBRACE TOKEN_RBRACE
%token TOKEN_SEMI TOKEN_COMMA

%token <int_val> TOKEN_NUMBER
%token <char_val> TOKEN_CHAR_LITERAL
%token <str_val> TOKEN_NAME TOKEN_STRING

// Нетерминал
%type <ast_node> program function_def statement block expression
%type <ast_node> var_decl assignment if_statement while_statement return_statement
%type <type_info> type_specifier
%type <func_param> parameter
%type <param_list> parameter_list
%type <node_list> argument_list statements
%type <elif_list> elif_list

// Приоритеты операций
%left TOKEN_EQ TOKEN_NEQ
%left TOKEN_LT TOKEN_GT TOKEN_LEQ TOKEN_GEQ
%left TOKEN_PLUS TOKEN_MINUS
%left TOKEN_STAR TOKEN_SLASH
%right UMINUS UPLUS

%%

// Правила грамматики

// Главный узел: программа состоит из функций
program:
    /* skip */             { root = new RootNode(); }
    | program function_def { root->add_function($2); }
    ;

// Определение функции
function_def:
    type_specifier TOKEN_NAME TOKEN_LPAREN parameter_list TOKEN_RPAREN block {
        $$ = new FuncDefNode(*$1, *$2, *$4, $6);
        delete $1; delete $2; delete $4; 
    }
    ;

// Список параметров
parameter_list:
    /* skip */  { $$ = new std::vector<FuncParam>(); }
    | parameter {
        $$ = new std::vector<FuncParam>();
        $$->push_back(*$1);
        delete $1;
    }
    | parameter_list TOKEN_COMMA parameter {
        $1->push_back(*$3);
        $$ = $1;
        delete $3;
    }
    ;

// Один параметр ( i32 x )
parameter:
    type_specifier TOKEN_NAME {
        $$ = new FuncParam{*$1, *$2};
        delete $1; delete $2;
    }
    ;

// Типы данных
type_specifier:
    TOKEN_I32  { $$ = new TypeInfo{VarType::I32, {}}; }
    | TOKEN_CHAR { $$ = new TypeInfo{VarType::CHAR, {}}; }
    | TOKEN_BOOL { $$ = new TypeInfo{VarType::BOOL, {}}; }
    ;

// Блок кода в фигурных скобках
block:
    TOKEN_LBRACE statements TOKEN_RBRACE {
        BlockNode* b = new BlockNode();
        for (ASTNode* stmt : *$2) {
            b->add_statement(stmt);
        }
        delete $2;
        $$ = b;
    }
    ;

// Список инструкций внутри блока
statements:
    /* skip */ { $$ = new std::vector<ASTNode*>(); }
    | statements statement { $1->push_back($2); $$ = $1; }
    ;

// Одна инструкция
statement:
    var_decl                { $$ = $1; }
    | assignment            { $$ = $1; }
    | while_statement       { $$ = $1; }
    | if_statement          { $$ = $1; } 
    | return_statement      { $$ = $1; }
    | expression TOKEN_SEMI { $$ = $1; } // Например, простой вызов printi(5);
    | block                 { $$ = $1; }
    ;

// Создание переменной
var_decl:
    type_specifier TOKEN_NAME TOKEN_ASSIGN expression TOKEN_SEMI {
        $$ = new VarDeclNode(*$1, *$2, $4);
        delete $1; delete $2;
    }
    | type_specifier TOKEN_NAME TOKEN_SEMI {
        $$ = new VarDeclNode(*$1, *$2, nullptr); 
        delete $1; delete $2;
    }
    ;

// Присваивание
assignment:
    expression TOKEN_ASSIGN expression TOKEN_SEMI {
        $$ = new AssignNode($1, $3, false);
    }
    | expression TOKEN_ADD_ASSIGN expression TOKEN_SEMI {
        $$ = new AssignNode($1, $3, true);
    }
    ;

// Цикл while
while_statement:
    TOKEN_WHILE TOKEN_LPAREN expression TOKEN_RPAREN block {
        $$ = new WhileNode($3, $5);
    }
    ;

// Условие if (с else и без)
// Условие if-elif-else
if_statement:

    TOKEN_IF TOKEN_LPAREN expression TOKEN_RPAREN block elif_list {
        IfNode* if_node = new IfNode($3, $5);

        // Добавляем все ветки elif
        for (const auto& branch : *$6) {
            if_node->add_branch(branch.condition, branch.body);
        }

        delete $6;
        $$ = if_node;
    }

    | TOKEN_IF TOKEN_LPAREN expression TOKEN_RPAREN block elif_list TOKEN_ELSE block {
        IfNode* if_node = new IfNode($3, $5);

        // Добавляем все ветки elif
        for (const auto& branch : *$6) {
            if_node->add_branch(branch.condition, branch.body);
        }

        delete $6;

        // Добавляем ветку else
        if_node->set_else($8);

        $$ = if_node;
    }
    ;


// Список дополнительных веток elif
elif_list:

    /* skip */ {
        $$ = new std::vector<ElifBranch>();
    }

    | elif_list TOKEN_ELIF TOKEN_LPAREN expression TOKEN_RPAREN block {
        $1->push_back({$4, $6});
        $$ = $1;
    }
    ;

// return
return_statement:
    TOKEN_RETURN expression TOKEN_SEMI { $$ = new ReturnNode($2); }
    | TOKEN_RETURN TOKEN_SEMI { $$ = new ReturnNode(nullptr); }
    ;

// Выражения и математика
expression:
    TOKEN_NUMBER { 
        $$ = new NumNode($1); 
    }
    | TOKEN_CHAR_LITERAL { 
        $$ = new CharNode($1); 
    }
    | TOKEN_STRING { 
        $$ = new StringLiteralNode(*$1); 
        delete $1; 
    }
    | TOKEN_NAME { 
        $$ = new NameNode(*$1); 
        delete $1; 
    }
    | TOKEN_TRUE {
        $$ = new BoolNode(true);
    }
    | TOKEN_FALSE {
        $$ = new BoolNode(false);
    }
    | expression TOKEN_PLUS expression { 
        $$ = new BinaryOpNode(BinaryOp::ADD, $1, $3); 
    }
    | expression TOKEN_MINUS expression { 
        $$ = new BinaryOpNode(BinaryOp::SUB, $1, $3); 
    }
    | expression TOKEN_STAR expression { 
        $$ = new BinaryOpNode(BinaryOp::MUL, $1, $3); 
    }
    | expression TOKEN_SLASH expression { 
        $$ = new BinaryOpNode(BinaryOp::DIV, $1, $3); 
    }
    | expression TOKEN_LT expression { 
        $$ = new BinaryOpNode(BinaryOp::LT, $1, $3); 
    }
    | expression TOKEN_EQ expression { 
        $$ = new BinaryOpNode(BinaryOp::EQ, $1, $3); 
    }
    | TOKEN_NAME TOKEN_LPAREN argument_list TOKEN_RPAREN {
        $$ = new FuncCallNode(*$1, *$3);
        delete $1; delete $3;
    }
    | TOKEN_MINUS expression %prec UMINUS {
        $$ = new UnaryOpNode(UnaryOp::MINUS, $2);
    }
    | TOKEN_PLUS expression %prec UPLUS {
        $$ = new UnaryOpNode(UnaryOp::PLUS, $2);
    }
    | expression TOKEN_GT expression {
    $$ = new BinaryOpNode(BinaryOp::GT, $1, $3);
    }
    | expression TOKEN_LEQ expression {
        $$ = new BinaryOpNode(BinaryOp::LEQ, $1, $3);
    }
    | expression TOKEN_GEQ expression {
        $$ = new BinaryOpNode(BinaryOp::GEQ, $1, $3);
    }
    | expression TOKEN_NEQ expression {
        $$ = new BinaryOpNode(BinaryOp::NEQ, $1, $3);
    }
    ;

// Аргументы для вызова функции
argument_list:
    /* skip */   { $$ = new std::vector<ASTNode*>(); }
    | expression { 
        $$ = new std::vector<ASTNode*>(); 
        $$->push_back($1); 
    }
    | argument_list TOKEN_COMMA expression { 
        $1->push_back($3); 
        $$ = $1; 
    }
    ;

%%








