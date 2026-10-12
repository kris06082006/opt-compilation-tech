%{
#include "AST.h"
#include <iostream>
#include <string>
#include "parser.tab.hpp"
%}

%option noyywrap
%option yylineno

DIGIT   [0-9]+
NAME    [a-zA-Z_][a-zA-Z0-9_]* 
STRING  \"[^\"]*\"
CHAR    \'[^\']\'

%%

[ \t\r\n]+                {/*Skip space*/}

"i32"                   { return TOKEN_I32; }
"char"                  { return TOKEN_CHAR; }
"bool"                  { return TOKEN_BOOL; }
"ptr$"                  { return TOKEN_PTR; }

"if"                    { return TOKEN_IF; }
"elif"                  { return TOKEN_ELIF; }
"else"                  { return TOKEN_ELSE; }
"while"                 { return TOKEN_WHILE; }
"return"                { return TOKEN_RETURN; }
"true"                  { return TOKEN_TRUE; }
"false"                 { return TOKEN_FALSE; }

"+="                    { return TOKEN_ADD_ASSIGN; }
"=="                    { return TOKEN_EQ; }
"!="                    { return TOKEN_NEQ; }
"<="                    { return TOKEN_LEQ; }
">="                    { return TOKEN_GEQ; }
"+"                     { return TOKEN_PLUS; }
"-"                     { return TOKEN_MINUS; }
"*"                     { return TOKEN_STAR; }
"/"                     { return TOKEN_SLASH; }
"="                     { return TOKEN_ASSIGN; }
"<"                     { return TOKEN_LT; }
">"                     { return TOKEN_GT; }

"["                     { return TOKEN_LBRACKET; }
"]"                     { return TOKEN_RBRACKET; }
"("                     { return TOKEN_LPAREN; }
")"                     { return TOKEN_RPAREN; }
"{"                     { return TOKEN_LBRACE; }
"}"                     { return TOKEN_RBRACE; }
";"                     { return TOKEN_SEMI; }
","                     { return TOKEN_COMMA; }

{DIGIT}                 { 
                            yylval.int_val = std::stoi(yytext); 
                            return TOKEN_NUMBER; 
                        }
    
{NAME}                  { 
                            yylval.str_val = new std::string(yytext); 
                            return TOKEN_NAME; 
                        }

{STRING}                { 
                            std::string s(yytext);
                            yylval.str_val = new std::string(s.substr(1, s.length() - 2)); // обрезаем ковычки: начинаем с 1 индекса, длина - 2 (без ковычек)
                            return TOKEN_STRING; 
                        }

{CHAR}                  { 
                            yylval.char_val = yytext[1]; 
                            return TOKEN_CHAR_LITERAL; // извлекаем символ из ковычек ('A', yytext[1] == A)
                        }

.                       {
                            std::cerr << "Lexical error: undefined symbol '" << yytext << "'\n";
                            exit(1);
                        }
%%
